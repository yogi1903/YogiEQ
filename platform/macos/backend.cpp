#include "device.hpp"
#include "connection.hpp"
#include "format.hpp"
#include <AudioToolbox/AudioToolbox.h>
#include <CoreAudio/CoreAudio.h>
#include <mach/mach_time.h>
#include <unistd.h>
#include <array>
#include <chrono>
#include <stdexcept>
#include <string>
#include <thread>

namespace eq::io {
namespace {
using namespace yogi::bridge;
using namespace std::chrono_literals;
using Clock=std::chrono::steady_clock;
constexpr auto global=kAudioObjectPropertyScopeGlobal;
constexpr auto output=kAudioDevicePropertyScopeOutput;
void check(OSStatus e,const char* what){if(e)throw std::runtime_error(std::string(what)+" ("+std::to_string(e)+")");}
AudioObjectPropertyAddress address(AudioObjectPropertySelector selector,AudioObjectPropertyScope scope=global){return {selector,scope,0};}
template<class T> T get(AudioObjectID o,AudioObjectPropertySelector p,AudioObjectPropertyScope scope=global){
    T val{};auto a=address(p,scope);UInt32 n=sizeof(val);check(AudioObjectGetPropertyData(o,&a,0,nullptr,&n,&val),"Read Core Audio property");return val;
}
template<class T> std::vector<T> list(AudioObjectID o,AudioObjectPropertySelector p,AudioObjectPropertyScope scope=global){
    auto a=address(p,scope);UInt32 n=0;check(AudioObjectGetPropertyDataSize(o,&a,0,nullptr,&n),"Read Core Audio property size");
    std::vector<T> data(n/sizeof(T));if(n)check(AudioObjectGetPropertyData(o,&a,0,nullptr,&n,data.data()),"Read Core Audio list");
    data.resize(n/sizeof(T));return data;
}
template<class T> OSStatus set(AudioObjectID o,AudioObjectPropertySelector p,T value){
    auto a=address(p);return AudioObjectSetPropertyData(o,&a,0,nullptr,sizeof(T),&value);
}
std::string stringProperty(AudioObjectID obj,AudioObjectPropertySelector key) {
    auto s=get<CFStringRef>(obj,key);
    if(!s)return {};
    auto cap=CFStringGetMaximumSizeForEncoding(CFStringGetLength(s),kCFStringEncodingUTF8)+1;
    std::string result(static_cast<size_t>(cap),'\0');
    bool ok=CFStringGetCString(s,result.data(),cap,kCFStringEncodingUTF8);CFRelease(s);
    if(!ok)return {};result.resize(std::strlen(result.c_str()));return result;
}
std::vector<std::pair<AudioDeviceID,Device>> inventory() {
    std::vector<std::pair<AudioDeviceID,Device>> all;
    for(auto id:list<AudioDeviceID>(kAudioObjectSystemObject,kAudioHardwarePropertyDevices)){
        try{
            auto streams=list<AudioStreamID>(id,kAudioDevicePropertyStreams,output);
            if(streams.empty()||!get<UInt32>(id,kAudioDevicePropertyDeviceIsAlive))continue;
            auto key=stringProperty(id,kAudioDevicePropertyDeviceUID);
            if(!key.empty()&&key!=uid)all.push_back({id,{std::move(key),stringProperty(id,kAudioObjectPropertyName)}});
        }catch(const std::exception&){ /* device removed during enumeration */ }
    }
    return all;
}
Format format(uint64_t word) {auto a=asbd(word);return {rateOf(word),uint16_t(width(word)*8),uint16_t(a.mBitsPerChannel),bool(a.mFormatFlags&kAudioFormatFlagIsFloat)};}
bool samePCM(AudioStreamBasicDescription a,AudioStreamBasicDescription b){
    auto af=fromAsbd(a),bf=fromAsbd(b);return af&&bf&&((*af&~uint64_t(0x8000))==(*bf&~uint64_t(0x8000)));
}
class MacBackend final:public DeviceBackend {
    Connection bridge;
    std::thread worker;
    std::atomic<bool> quitting{};
    std::mutex lock;
    std::string message="Waiting for a route";
    RouteConfig config;
    Render render{};void* context{};
    AudioDeviceID dac{};
    AudioStreamID stream{};
    AudioUnit unit{};
    bool held=false,changedFormat=false,changedRate=false,changedBuffer=false,certifiable=false;
    double oldRate{},routeRate{};
    UInt32 beforeFrames{},routeFrames{};
    AudioStreamBasicDescription beforePhysical{},routePhysical{};
    uint64_t inputWord{},generation{},initialOverruns{};
    Format inputFmt{},outputFmt{};
    std::vector<std::byte> inputBuffer;
    Reader reader;
    uint64_t remainder{};
    ClockAnchor anchor{};
    double lastDacFrame{};
    uint64_t lastDacHost{};
    double nominalTicks{};
    std::atomic<uint64_t> underflows{};
    void report(std::string text){std::scoped_lock guard(lock);message=std::move(text);}
    // Only the device thread opens and closes the output. Uninitialize waits for the last render callback.
    void closeOutput() noexcept {
        if(unit){AudioOutputUnitStop(unit);AudioUnitUninitialize(unit);AudioComponentInstanceDispose(unit);unit=nullptr;}
        if(dac && held){
            try{
                if(changedFormat && samePCM(get<AudioStreamBasicDescription>(stream,kAudioStreamPropertyPhysicalFormat),routePhysical))
                    set(stream,kAudioStreamPropertyPhysicalFormat,beforePhysical);
                if(changedRate && get<Float64>(dac,kAudioDevicePropertyNominalSampleRate)==routeRate)
                    set(dac,kAudioDevicePropertyNominalSampleRate,oldRate);
                if(changedBuffer && get<UInt32>(dac,kAudioDevicePropertyBufferFrameSize)==routeFrames)
                    set(dac,kAudioDevicePropertyBufferFrameSize,beforeFrames);
            }catch(...) {}
            set(dac,kAudioDevicePropertyHogMode,pid_t(-1));
        }
        held=changedFormat=changedRate=changedBuffer=certifiable=false;
        dac=stream=0;anchor={};lastDacHost=0;lastDacFrame=0;remainder=0;
    }
    void selectDac(){
        auto all=inventory();
        if(config.device.empty()){
            auto defaultId=get<AudioDeviceID>(kAudioObjectSystemObject,kAudioHardwarePropertyDefaultOutputDevice);
            for(auto& [id,dev]:all)if(id==defaultId){dac=id;return;}
            throw std::runtime_error("Select a physical output");
        }
        for(auto& [id,dev]:all)if(dev.id==config.device){dac=id;return;}
        throw std::runtime_error("Selected output disconnected");
    }
    AudioStreamBasicDescription exclusiveFormat(uint64_t requested){
        pid_t self=getpid();
        check(set(dac,kAudioDevicePropertyHogMode,self),"Acquire exclusive DAC");
        held=true;
        if(get<pid_t>(dac,kAudioDevicePropertyHogMode)!=self)throw std::runtime_error("DAC is busy");
        oldRate=get<Float64>(dac,kAudioDevicePropertyNominalSampleRate);
        auto streams=list<AudioStreamID>(dac,kAudioDevicePropertyStreams,output);
        if(streams.empty())throw std::runtime_error("DAC has no output stream");
        stream=streams.front();
        beforePhysical=get<AudioStreamBasicDescription>(stream,kAudioStreamPropertyPhysicalFormat);
        auto formats=list<AudioStreamRangedDescription>(stream,kAudioStreamPropertyAvailablePhysicalFormats);
        auto in=asbd(requested);
        unsigned cap=config.strictBypass||!config.maxRate?rateOf(requested):config.maxRate;
        AudioStreamBasicDescription best{};int bestScore=-1;
        for(auto v:formats){
            for(unsigned multiplier=1;multiplier<=32;multiplier*=2){
                unsigned rate=rateOf(requested)*multiplier;
                if(rate>cap||rate>768000||rate<v.mSampleRateRange.mMinimum||rate>v.mSampleRateRange.mMaximum)continue;
                auto test=v.mFormat;test.mSampleRate=rate;auto word=fromAsbd(test);
                if(!word)continue;
                if(config.bits && test.mBitsPerChannel!=unsigned(config.bits))continue;
                bool exact=samePCM(test,in);
                bool widen=!(test.mFormatFlags&kAudioFormatFlagIsFloat)&&!(in.mFormatFlags&kAudioFormatFlagIsFloat)&&test.mBitsPerChannel>=in.mBitsPerChannel;
                if(config.strictBypass&&!exact&&!widen)continue;
                int score=int(rate)+1000*exact+int(test.mBitsPerChannel)+(test.mFormatFlags&kAudioFormatFlagIsNonMixable?1:0);
                if(score>bestScore){bestScore=score;best=test;}
            }
        }
        if(bestScore<0)throw std::runtime_error("DAC cannot open the requested stereo rate and word format");
        routeRate=best.mSampleRate;routePhysical=best;
        if(oldRate!=routeRate){check(set(dac,kAudioDevicePropertyNominalSampleRate,routeRate),"Set DAC rate");changedRate=true;}
        if(!samePCM(beforePhysical,best) || beforePhysical.mFormatFlags!=best.mFormatFlags){
            check(set(stream,kAudioStreamPropertyPhysicalFormat,best),"Set physical PCM");changedFormat=true;
        }
        bool verified=false;
        for(int i=0;i<100&&!quitting;++i){
            if(get<Float64>(dac,kAudioDevicePropertyNominalSampleRate)==routeRate &&
               samePCM(get<AudioStreamBasicDescription>(stream,kAudioStreamPropertyPhysicalFormat),best)){verified=true;break;}
            std::this_thread::sleep_for(5ms);
        }
        if(!verified)throw std::runtime_error("DAC format negotiation failed readback");
        beforeFrames=get<UInt32>(dac,kAudioDevicePropertyBufferFrameSize);
        auto range=get<AudioValueRange>(dac,kAudioDevicePropertyBufferFrameSizeRange);
        routeFrames=UInt32(std::clamp(routeRate*std::clamp(config.latencyMs,1,500)/1000.,range.mMinimum,range.mMaximum));
        if(beforeFrames!=routeFrames){
            changedBuffer=set(dac,kAudioDevicePropertyBufferFrameSize,routeFrames)==noErr;
            if(changedBuffer)routeFrames=get<UInt32>(dac,kAudioDevicePropertyBufferFrameSize);
        }
        // Hogging alone cannot certify any format conversion between the AU and the DAC.
        auto virtualPCM=get<AudioStreamBasicDescription>(stream,kAudioStreamPropertyVirtualFormat);
        certifiable=samePCM(virtualPCM,best);
        return best;
    }
    static OSStatus callback(void* p,AudioUnitRenderActionFlags*,const AudioTimeStamp* t,UInt32,UInt32 frames,AudioBufferList* out){
        return static_cast<MacBackend*>(p)->pump(*t,frames,*out);
    }
    OSStatus pump(const AudioTimeStamp& t,unsigned frames,AudioBufferList& out) noexcept {
        for(unsigned i=0;i<out.mNumberBuffers;++i)if(out.mBuffers[i].mData)std::memset(out.mBuffers[i].mData,0,out.mBuffers[i].mDataByteSize);
        if(!frames||out.mNumberBuffers!=1||!out.mBuffers[0].mData||out.mBuffers[0].mDataByteSize<size_t(frames)*2*(outputFmt.bits/8))return noErr;
        auto lease=bridge.lease();auto* r=lease.ring;
        if(!r||r->generation.load()!=generation||r->format.load()!=inputWord)return noErr;
        // Computing inputs with an integer remainder prevents one-frame slips at nonintegral rate ratios.
        uint64_t scaled=uint64_t(frames)*inputFmt.rate+remainder;
        unsigned needed=unsigned(scaled/outputFmt.rate);remainder=scaled%outputFmt.rate;
        auto bytes=size_t(needed)*2*(inputFmt.bits/8);
        if(!needed||bytes>inputBuffer.size())return noErr;
        unsigned got=reader.pull(*r,inputBuffer.data(),needed,inputWord,generation);
        if(got!=needed){
            auto offset=size_t(got)*2*(inputFmt.bits/8);
            std::memset(inputBuffer.data()+offset,0,bytes-offset);
            if(r->active.load())underflows.fetch_add(1,std::memory_order_relaxed);
        }
        bool exactStream=got==needed && initialOverruns==r->overruns.load(std::memory_order_relaxed) &&
                         underflows.load(std::memory_order_relaxed)==0 && r->exclusive.load();
        AudioBlock block{inputBuffer.data(),out.mBuffers[0].mData,needed,inputFmt,outputFmt,frames,exactStream,certifiable};
        render(context,block);
        if((t.mFlags&(kAudioTimeStampSampleTimeValid|kAudioTimeStampHostTimeValid))==(kAudioTimeStampSampleTimeValid|kAudioTimeStampHostTimeValid)){
            auto h=t.mHostTime;
            if(!lastDacHost){
                auto begin=r->beginHost.load();
                anchor={h,generation,std::max(0.,(double(h)-double(begin))/nominalTicks),nominalTicks};
            }else if(h>lastDacHost&&t.mSampleTime>lastDacFrame){
                double measured=(h-lastDacHost)/(t.mSampleTime-lastDacFrame)*outputFmt.rate/inputFmt.rate;
                if(measured>nominalTicks*0.98&&measured<nominalTicks*1.02){
                    anchor.frames+=(double(h)-double(anchor.host))/anchor.ticks;
                    anchor.host=h;anchor.ticks+=0.025*(measured-anchor.ticks);
                }
            }
            publish(*r,anchor);lastDacHost=h;lastDacFrame=t.mSampleTime;
        }
        return noErr;
    }
    void openOutput(Ring& r){
        selectDac();
        inputWord=r.format.load();generation=r.generation.load();inputFmt=format(inputWord);
        initialOverruns=r.overruns.load();underflows=0;
        if(inputFmt.rate<8000||inputFmt.rate>768000||!width(inputWord))throw std::runtime_error("Invalid virtual device format");
        auto a=config.shared?asbd(encode(unsigned(get<Float64>(dac,kAudioDevicePropertyNominalSampleRate)),Encoding::float32)):exclusiveFormat(inputWord);
        a.mFormatFlags&=~kAudioFormatFlagIsNonMixable;
        outputFmt=format(*fromAsbd(a));
        AudioComponentDescription desc{kAudioUnitType_Output,kAudioUnitSubType_HALOutput,kAudioUnitManufacturer_Apple,0,0};
        auto component=AudioComponentFindNext(nullptr,&desc);
        if(!component)throw std::runtime_error("Core Audio HAL output unit unavailable");
        check(AudioComponentInstanceNew(component,&unit),"Create DAC client");
        check(AudioUnitSetProperty(unit,kAudioOutputUnitProperty_CurrentDevice,kAudioUnitScope_Global,0,&dac,sizeof(dac)),"Select DAC");
        check(AudioUnitSetProperty(unit,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Input,0,&a,sizeof(a)),"Set client PCM format");
        UInt32 size=sizeof(a);AudioStreamBasicDescription readback{};
        check(AudioUnitGetProperty(unit,kAudioUnitProperty_StreamFormat,kAudioUnitScope_Input,0,&readback,&size),"Read client format");
        if(!samePCM(a,readback))throw std::runtime_error("Core Audio changed the client format");
        AURenderCallbackStruct cb{callback,this};
        check(AudioUnitSetProperty(unit,kAudioUnitProperty_SetRenderCallback,kAudioUnitScope_Input,0,&cb,sizeof(cb)),"Attach audio callback");
        check(AudioUnitInitialize(unit),"Initialize DAC");
        UInt32 maxFrames=0;size=sizeof(maxFrames);
        check(AudioUnitGetProperty(unit,kAudioUnitProperty_MaximumFramesPerSlice,kAudioUnitScope_Global,0,&maxFrames,&size),"Read maximum buffer size");
        auto capacity=size_t(std::ceil(double(maxFrames)*inputFmt.rate/outputFmt.rate))+1;
        if(capacity>1048576||!capacity)throw std::runtime_error("Unsupported device period");
        inputBuffer.assign(capacity*2*(inputFmt.bits/8),std::byte{0});
        if(config.prepare && !config.prepare(context,inputFmt,outputFmt,capacity))throw std::runtime_error("DSP preparation failed");
        if(config.strictBypass&&!config.shared&&!certifiable)throw std::runtime_error("Strict bypass requires matching client and physical PCM at the DAC");
        mach_timebase_info_data_t tb{};mach_timebase_info(&tb);
        nominalTicks=(1e9*tb.denom/tb.numer)/inputFmt.rate;
        check(AudioOutputUnitStart(unit),"Start DAC");
        report(std::string(config.shared?"Shared output":"Exclusive output")+" · "+std::to_string(outputFmt.rate)+" Hz");
    }
    void run(){
        auto lastActive=Clock::now();
        Ring* currentRing=nullptr;
        bool hadRoute=false;
        while(!quitting){
            try{
                auto lease=bridge.lease();auto* r=lease.ring;
                if(!r){
                    closeOutput();currentRing=nullptr;report("Waiting for installed YogiEQ transport");hadRoute=false;
                }else{
                    if(currentRing!=r){closeOutput();reader={};currentRing=r;hadRoute=false;}
                    bool playing=r->active.load()!=0||config.toneActive;
                    bool tail=r->read.load()!=r->write.load();
                    if(playing||tail)lastActive=Clock::now();
                    if(unit && (generation!=r->generation.load()||inputWord!=r->format.load()||
                        !get<UInt32>(dac,kAudioDevicePropertyDeviceIsAlive)))closeOutput();
                    if(!unit && (playing||tail)){openOutput(*r);hadRoute=true;}
                    else if(unit && !playing && !tail && Clock::now()-lastActive>=std::chrono::seconds(config.holdSeconds)){
                        closeOutput();report("Waiting for audio");hadRoute=false;
                    }else if(!unit && !hadRoute)report("Waiting for audio");
                }
            }catch(const std::exception& e){closeOutput();report(e.what());for(int i=0;i<20&&!quitting;++i)std::this_thread::sleep_for(25ms);}
            std::this_thread::sleep_for(10ms);
        }
        closeOutput();
    }
public:
    ~MacBackend() override {stop();}
    std::vector<Device> devices() override{std::vector<Device> list;for(auto& entry:inventory())list.push_back(std::move(entry.second));return list;}
    void start(const RouteConfig& cfg,Render f,void* p) override {
        stop();if(!f)throw std::invalid_argument("Missing audio callback");
        if(cfg.strictBypass&&cfg.toneActive)throw std::invalid_argument("Stop tone generation before raw bypass");
        config=cfg;render=f;context=p;quitting=false;bridge.start(false);worker=std::thread([this]{run();});
    }
    void stop() noexcept override {quitting=true;if(worker.joinable())worker.join();report("Stopped");}
    std::string status() override {std::scoped_lock guard(lock);return message;}
};
}
std::unique_ptr<DeviceBackend> makeBackend(){return std::make_unique<MacBackend>();}
}

