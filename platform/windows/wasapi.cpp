#include "device.hpp"
#include <windows.h>
#include <audioclient.h>
#include <avrt.h>
#include <mmdeviceapi.h>
#include <functiondiscoverykeys_devpkey.h>
#include <winioctl.h>
#include <ks.h>
#include <ksmedia.h>
#include <setupapi.h>
#include <wrl/client.h>
#include "../../drivers/windows-wavert/bridge.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <limits>
#include <memory>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <thread>
#include <utility>

namespace eq::io {
namespace {
using Microsoft::WRL::ComPtr;
struct Failure : std::runtime_error {
    const char* message; HRESULT code;
    Failure(const char* text,HRESULT hr):std::runtime_error(text),message(text),code(hr) {}
};
void check(HRESULT hr, const char* message) { if (FAILED(hr)) throw Failure{message,hr}; }

struct Apartment {
    HRESULT result = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    Apartment() { if (result!=RPC_E_CHANGED_MODE) check(result,"COM initialization failed"); }
    ~Apartment() { if (SUCCEEDED(result)) CoUninitialize(); }
};
struct Handle {
    HANDLE h = nullptr;
    Handle() = default;
    explicit Handle(HANDLE value):h(value) {}
    Handle(Handle&& other) noexcept :h(std::exchange(other.h,nullptr)) {}
    Handle(const Handle&) = delete;
    ~Handle() { if (h && h!=INVALID_HANDLE_VALUE) CloseHandle(h); }
    explicit operator bool() const { return h && h!=INVALID_HANDLE_VALUE; }
};
struct SetupList {
    HDEVINFO value;
    ~SetupList() { if (value!=INVALID_HANDLE_VALUE) SetupDiDestroyDeviceInfoList(value); }
};
struct TaskMemory {
    void operator()(void* p) const { CoTaskMemFree(p); }
};
std::string utf8(const wchar_t* text) {
    if (!text) return {};
    const int n=WideCharToMultiByte(CP_UTF8,0,text,-1,nullptr,0,nullptr,nullptr);
    if (n<2) return {};
    std::string s(static_cast<size_t>(n),'\0');
    WideCharToMultiByte(CP_UTF8,0,text,-1,s.data(),n,nullptr,nullptr);
    s.pop_back(); return s;
}
std::wstring wide(const std::string& s) {
    const int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),nullptr,0);
    std::wstring w(n,L'\0');
    if (n) MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),static_cast<int>(s.size()),w.data(),n);
    return w;
}
ComPtr<IMMDeviceEnumerator> enumerator() {
    ComPtr<IMMDeviceEnumerator> e;
    check(CoCreateInstance(__uuidof(MMDeviceEnumerator),nullptr,CLSCTX_ALL,IID_PPV_ARGS(&e)),"Cannot enumerate audio devices");
    return e;
}
Device describe(IMMDevice* device) {
    LPWSTR id=nullptr;
    check(device->GetId(&id),"Cannot read output identifier");
    std::unique_ptr<wchar_t,TaskMemory> owned(id);
    ComPtr<IPropertyStore> props;
    check(device->OpenPropertyStore(STGM_READ,&props),"Cannot read output properties");
    const PROPERTYKEY virtualMark{EqPropertySet,42};
    PROPVARIANT v{};
    if (SUCCEEDED(props->GetValue(virtualMark,&v)) && v.vt==VT_UI4 && v.ulVal==1) {
        PropVariantClear(&v); return {};
    }
    PropVariantClear(&v);
    props->GetValue(PKEY_DeviceInterface_FriendlyName,&v);
    const auto adapter=v.vt==VT_LPWSTR?utf8(v.pwszVal):"";
    PropVariantClear(&v);
    props->GetValue(PKEY_Device_FriendlyName,&v);
    auto name=v.vt==VT_LPWSTR?utf8(v.pwszVal):utf8(id);
    PropVariantClear(&v);
    if (adapter=="YogiEQ Virtual Output" || name.find("YogiEQ Virtual Output")!=std::string::npos) return {};
    return {utf8(id),std::move(name)};
}
bool property(HANDLE h, uint32_t id, uint32_t generation, void* bytes, DWORD size, bool set=false) {
    EqRequest req{};
    req.property.Set=EqPropertySet;
    req.property.Id=id;
    req.property.Flags=set?KSPROPERTY_TYPE_SET:KSPROPERTY_TYPE_GET;
    req.generation=generation;
    DWORD transferred=0;
    return DeviceIoControl(h,IOCTL_KS_PROPERTY,&req,sizeof(req),bytes,size,&transferred,nullptr) &&
        (set || transferred==size);
}
Handle openBridge() {
    SetupList list{SetupDiGetClassDevsW(&KSCATEGORY_RENDER,nullptr,nullptr,DIGCF_PRESENT|DIGCF_DEVICEINTERFACE)};
    for (DWORD i=0;list.value!=INVALID_HANDLE_VALUE;++i) {
        SP_DEVICE_INTERFACE_DATA d{}; d.cbSize=sizeof(d);
        if (!SetupDiEnumDeviceInterfaces(list.value,nullptr,&KSCATEGORY_RENDER,i,&d)) break;
        DWORD size=0;
        SetupDiGetDeviceInterfaceDetailW(list.value,&d,nullptr,0,&size,nullptr);
        if (size<sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W)) continue;
        std::vector<BYTE> data(size);
        auto* detail=reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(data.data());
        detail->cbSize=sizeof(*detail);
        if (!SetupDiGetDeviceInterfaceDetailW(list.value,&d,detail,size,nullptr,nullptr)) continue;
        const std::wstring path(detail->DevicePath);
        constexpr wchar_t suffix[]=L"\\WaveLocalEQ";
        constexpr auto count=sizeof(suffix)/sizeof(wchar_t)-1;
        if (path.size()<count || _wcsicmp(path.c_str()+path.size()-count,suffix)!=0) continue;
        Handle file(CreateFileW(path.c_str(),GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,nullptr,OPEN_EXISTING,0,nullptr));
        EqFormatState s{};
        if (file && property(file.h,EqGetStatus,0,&s,sizeof(s)) && s.version==1) return file;
    }
    return {};
}
WAVEFORMATEXTENSIBLE wave(Format f) {
    WAVEFORMATEXTENSIBLE w{};
    auto& b=w.Format;
    b.wFormatTag=WAVE_FORMAT_EXTENSIBLE; b.nChannels=2; b.nSamplesPerSec=f.rate;
    b.wBitsPerSample=f.bits; b.nBlockAlign=static_cast<WORD>(f.bits/4);
    b.nAvgBytesPerSec=f.rate*b.nBlockAlign; b.cbSize=sizeof(w)-sizeof(b);
    w.Samples.wValidBitsPerSample=f.validBits;
    w.dwChannelMask=SPEAKER_FRONT_LEFT|SPEAKER_FRONT_RIGHT;
    w.SubFormat=f.floatingPoint?KSDATAFORMAT_SUBTYPE_IEEE_FLOAT:KSDATAFORMAT_SUBTYPE_PCM;
    return w;
}
struct OpenedFormat { WAVEFORMATEXTENSIBLE w; Format f; };
OpenedFormat chooseFormat(IAudioClient* client, Format input, const RouteConfig& c) {
    uint32_t rate=input.rate;
    if (!c.strictBypass && c.maxRate) while (rate<=c.maxRate/2 && rate<=384000) rate*=2;
    for (;;) {
        Format native=input; native.rate=rate;
        std::vector<Format> candidates;
        if (!c.strictBypass && (c.bits==16 || c.bits==24 || c.bits==32))
            candidates.push_back({rate,static_cast<uint16_t>(c.bits),static_cast<uint16_t>(c.bits),false});
        else candidates.push_back(native);
        if (c.strictBypass && !input.floatingPoint) {
            for (const auto f: {Format{rate,32,24,false},Format{rate,24,24,false},Format{rate,32,32,false}})
                if (f.validBits>=input.validBits && f!=native) candidates.push_back(f);
        }
        if (!c.strictBypass) {
            for (const auto f: {Format{rate,32,24,false},Format{rate,24,24,false},Format{rate,32,32,false},
                Format{rate,32,32,true},Format{rate,16,16,false}}) {
                if (!c.bits || f.validBits==c.bits) candidates.push_back(f);
            }
        }
        for (const auto f:candidates) {
            auto w=wave(f);
            if (c.shared || client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE,&w.Format,nullptr)==S_OK) return {w,f};
            if (f.bits==f.validBits) {
                w.Format.wFormatTag=f.floatingPoint?WAVE_FORMAT_IEEE_FLOAT:WAVE_FORMAT_PCM;
                w.Format.cbSize=0;
                if (client->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE,&w.Format,nullptr)==S_OK) return {w,f};
            }
        }
        if (rate==input.rate) break;
        rate/=2;
    }
    throw Failure{"DAC does not support the requested exclusive PCM format",AUDCLNT_E_UNSUPPORTED_FORMAT};
}
class Backend final: public DeviceBackend {
public:
    Backend():stopEvent(CreateEventW(nullptr,TRUE,FALSE,nullptr)) {
        if (!stopEvent) throw std::runtime_error("Cannot create audio stop event");
    }
    ~Backend() override {stop();}
    std::vector<Device> devices() override {
        Apartment com;
        auto e=enumerator();
        ComPtr<IMMDeviceCollection> list;
        check(e->EnumAudioEndpoints(eRender,DEVICE_STATE_ACTIVE,&list),"Cannot list outputs");
        UINT n=0; list->GetCount(&n);
        std::vector<Device> result;
        for (UINT i=0;i<n;++i) {
            ComPtr<IMMDevice> item;
            if (FAILED(list->Item(i,&item))) continue;
            auto d=describe(item.Get());
            if (!d.id.empty()) result.push_back(std::move(d));
        }
        return result;
    }
    void start(const RouteConfig& c,Render r,void* context) override {
        stop(); ResetEvent(stopEvent.h);
        {std::lock_guard lock(statusMutex); detail="Opening Windows audio route";}
        if (!r) throw std::invalid_argument("Audio callback is required");
        thread=std::thread([this,c,r,context] { run(c,r,context); });
    }
    void stop() noexcept override {
        SetEvent(stopEvent.h);
        if (thread.joinable()) thread.join();
        active=false;
    }
    std::string status() override {
        std::lock_guard lock(statusMutex);
        auto s=detail;
        if (active && glitches.load()) s+=" · discontinuities "+std::to_string(glitches.load());
        return s;
    }
private:
    Handle stopEvent;
    std::thread thread;
    std::mutex statusMutex;
    std::string detail="Stopped";
    std::atomic_bool active=false;
    std::atomic_uint glitches=0;
    void state(std::string s) { std::lock_guard lock(statusMutex);detail=std::move(s); }
    bool stopped(DWORD wait=0) const {return WaitForSingleObject(stopEvent.h,wait)==WAIT_OBJECT_0;}
    void run(const RouteConfig& c,Render render,void* context) noexcept;
    void play(IMMDevice* dac,HANDLE bridge,const EqFormatState& source,const RouteConfig& c,Render render,void* context);
};

void Backend::run(const RouteConfig& c, Render render, void* context) noexcept {
    try {
        Apartment com;
        Handle owner(CreateMutexW(nullptr,FALSE,L"Local\\YogiEQ-AudioHost-PCM"));
        if (!owner || GetLastError()==ERROR_ALREADY_EXISTS) throw Failure{"Another YogiEQ audio host is active",HRESULT_FROM_WIN32(ERROR_BUSY)};
        auto e=enumerator();
        while (!stopped()) {
            auto bridge=openBridge();
            if (!bridge && !c.toneActive) {
                state("Waiting for YogiEQ WaveRT driver");
                if (stopped(500)) break;
                continue;
            }
            while (!stopped()) {
                EqFormatState source{};
                if (bridge && !property(bridge.h,EqGetStatus,0,&source,sizeof(source))) break;
                if (!source.rate && !c.toneActive) {
                    state("Waiting for player on YogiEQ Virtual Output");
                    if (stopped(15)) break;
                    continue;
                }
                try {
                    ComPtr<IMMDevice> device;
                    if (c.device.empty()) {
                        check(e->GetDefaultAudioEndpoint(eRender,eMultimedia,&device),"No default physical output");
                        if (describe(device.Get()).id.empty()) {
                            auto physical=devices();
                            if (physical.empty()) throw Failure{"Waiting for a physical DAC",AUDCLNT_E_DEVICE_INVALIDATED};
                            device.Reset();
                            check(e->GetDevice(wide(physical.front().id).c_str(),&device),"Physical output disconnected");
                        }
                    }
                    else check(e->GetDevice(wide(c.device).c_str(),&device),"Selected DAC is disconnected");
                    if (describe(device.Get()).id.empty()) throw Failure{"Choose a physical DAC in Output Settings",E_INVALIDARG};
                    play(device.Get(),bridge.h,source,c,render,context);
                } catch (const Failure& ex) {
                    std::ostringstream s;
                    s<<ex.message<<" (0x"<<std::hex<<static_cast<unsigned>(ex.code)<<")";
                    state(s.str());
                    if (stopped(350)) break;
                }
                active=false;
                if (!bridge) break;
            }
        }
        state("Stopped");
    } catch (const Failure& ex) {state(ex.message);}
      catch (const std::exception& ex) {state(ex.what());}
}

void Backend::play(IMMDevice* dac, HANDLE bridge, const EqFormatState& source,
                   const RouteConfig& c, Render render, void* context) {
    if (source.protectedContent) throw Failure{"Protected content cannot use the PCM bridge",E_ACCESSDENIED};
    ComPtr<IAudioClient> client;
    const auto activate=[&]{
        client.Reset();
        check(dac->Activate(__uuidof(IAudioClient),CLSCTX_ALL,nullptr,reinterpret_cast<void**>(client.GetAddressOf())),"Cannot activate selected DAC");
    };
    activate();
    Format input{source.rate,static_cast<uint16_t>(source.bits),static_cast<uint16_t>(source.validBits),source.floatingPoint!=0};
    if (!source.rate) {
        WAVEFORMATEX* mix=nullptr;
        check(client->GetMixFormat(&mix),"Could not query DAC rate for tone generator");
        std::unique_ptr<WAVEFORMATEX,TaskMemory> format(mix);
        input={mix->nSamplesPerSec,32,32,true};
    }
    if ((source.rate && source.channels!=2) || !input.rate || (input.bits!=16 && input.bits!=24 && input.bits!=32))
        throw Failure{"Unsupported virtual input format",AUDCLNT_E_UNSUPPORTED_FORMAT};
    auto chosen=chooseFormat(client.Get(),input,c);
    const uint32_t factor=chosen.f.rate/input.rate;
    const auto mode=c.shared?AUDCLNT_SHAREMODE_SHARED:AUDCLNT_SHAREMODE_EXCLUSIVE;
    DWORD flags=AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
    if (c.shared) flags|=AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM|AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
    REFERENCE_TIME defaultPeriod=0,minPeriod=0;
    check(client->GetDevicePeriod(&defaultPeriod,&minPeriod),"Cannot determine DAC period");
    const bool prefer=c.preferredPeriodMs>0;
    const int requestMs=std::clamp(prefer?c.preferredPeriodMs:c.latencyMs,1,160);
    REFERENCE_TIME period=std::max<REFERENCE_TIME>(minPeriod,10000LL*requestMs);
    auto init=[&]{return client->Initialize(mode,flags,period,c.shared?0:period,&chosen.w.Format,nullptr);};
    HRESULT hr=E_NOINTERFACE;
    UINT32 enginePeriodFrames=0;
    if (c.shared && prefer) {
        ComPtr<IAudioClient3> lowLatency;
        UINT32 normal=0,step=0,minimum=0,maximum=0;
        if (SUCCEEDED(client.As(&lowLatency)) &&
            SUCCEEDED(lowLatency->GetSharedModeEnginePeriod(&chosen.w.Format,&normal,&step,&minimum,&maximum)) &&
            step && minimum<=maximum) {
            const UINT32 requested=static_cast<UINT32>((uint64_t(requestMs)*chosen.f.rate+500)/1000);
            const UINT32 rounded=((requested+step/2)/step)*step;
            enginePeriodFrames=std::clamp(rounded,minimum,maximum);
            hr=lowLatency->InitializeSharedAudioStream(AUDCLNT_STREAMFLAGS_EVENTCALLBACK,enginePeriodFrames,&chosen.w.Format,nullptr);
        }
    }
    if (FAILED(hr)) {
        if (enginePeriodFrames) activate();
        enginePeriodFrames=0;
        hr=init();
    }
    if (!c.shared && prefer && hr==AUDCLNT_E_INVALID_DEVICE_PERIOD) {
        period=std::max(defaultPeriod,minPeriod);
        activate(); hr=init();
    }
    if (!c.shared && hr==AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED) {
        UINT32 aligned=0;
        check(client->GetBufferSize(&aligned),"Cannot align DAC buffer");
        period=static_cast<REFERENCE_TIME>((10000000ULL*aligned+chosen.f.rate/2)/chosen.f.rate);
        activate(); hr=init();
    }
    check(hr,"Cannot open selected DAC with the configured mode and PCM format");
    Handle event(CreateEventW(nullptr,FALSE,FALSE,nullptr));
    if (!event) throw Failure{"Cannot create DAC event",HRESULT_FROM_WIN32(GetLastError())};
    check(client->SetEventHandle(event.h),"DAC does not support event notifications");
    ComPtr<IAudioRenderClient> out;
    ComPtr<IAudioClock> clock;
    check(client->GetService(IID_PPV_ARGS(&out)),"Cannot obtain DAC render client");
    check(client->GetService(IID_PPV_ARGS(&clock)),"Cannot obtain DAC clock");
    UINT64 clockHz=0; check(clock->GetFrequency(&clockHz),"Cannot read DAC clock frequency");
    UINT32 bufferFrames=0; check(client->GetBufferSize(&bufferFrames),"Cannot read DAC buffer size");
    if (!bufferFrames || !factor || !clockHz) throw Failure{"Invalid DAC buffer or clock",E_INVALIDARG};
    const size_t inStride=input.bits/4, outStride=chosen.f.bits/4;
    const size_t maxInput=(bufferFrames+factor-1)/factor;
    if (c.prepare && !c.prepare(context,input,chosen.f,maxInput)) throw Failure{"DSP cannot prepare this route",E_FAIL};
    std::vector<BYTE> inBlock(maxInput*inStride,0), rendered((bufferFrames+factor)*outStride,0);
    DWORD queuedTarget=static_cast<DWORD>(maxInput*inStride);
    uint32_t generation=source.generation;
    const uint32_t firstLost=source.lostChunks;
    const auto queueTarget=std::min<DWORD>(524288,2*queuedTarget);
    if (source.rate) {
        EqFormatState s;
        while (!stopped()) {
            if (!property(bridge,EqGetStatus,0,&s,sizeof(s)) || s.generation!=generation) return;
            if (s.protectedContent) throw Failure{"Protected content cannot use the PCM bridge",E_ACCESSDENIED};
            if (s.draining || s.queuedBytes>=queueTarget) break;
            if (stopped(1)) return;
        }
    }
    BYTE* prime=nullptr;
    check(out->GetBuffer(bufferFrames,&prime),"Cannot prime physical output");
    check(out->ReleaseBuffer(bufferFrames,AUDCLNT_BUFFERFLAGS_SILENT),"Cannot prime physical output");
    state(std::string(c.shared?"Shared mixer · ":"Exclusive DAC · ")+std::to_string(input.rate)+" → "+
          std::to_string(chosen.f.rate)+" Hz · "+std::to_string(chosen.f.validBits)+" bit · "+
          (source.rate?"player mode unverified":"tone generator")+
          (enginePeriodFrames?" · engine period "+std::to_string(enginePeriodFrames)+" frames":
            !c.shared?" · period "+std::to_string(bufferFrames)+" frames":" · shared device period"));
    check(client->Start(),"DAC refused playback");
    struct Running { IAudioClient* p; ~Running(){p->Stop();} } running{client.Get()};
    DWORD mmIndex=0;
    struct Scheduling { HANDLE task; ~Scheduling(){if(task)AvRevertMmThreadCharacteristics(task);} }
        scheduling{AvSetMmThreadCharacteristicsW(L"Pro Audio",&mmIndex)};
    active=true; glitches=0;
    size_t pending=0,offset=0;
    DWORD prevLost=firstLost;
    UINT64 oldPos=0,oldTime=0;
    double clockPpm=0;
    bool haveClock=false;
    std::chrono::steady_clock::time_point idleSince{};
    HANDLE handles[]={stopEvent.h,event.h};
    while (!stopped()) {
        const DWORD result=WaitForMultipleObjects(2,handles,FALSE,2000);
        if (result==WAIT_OBJECT_0) return;
        if (result!=WAIT_OBJECT_0+1) throw Failure{"DAC stopped producing events",AUDCLNT_E_DEVICE_INVALIDATED};
        EqFormatState s{};
        if (bridge && !property(bridge,EqGetStatus,0,&s,sizeof(s))) throw Failure{"WaveRT bridge disconnected",E_HANDLE};
        if (s.protectedContent) throw Failure{"Protected content cannot use the PCM bridge",E_ACCESSDENIED};
        bool retire=false;
        if (s.rate) {
            idleSince={};
            if (s.generation!=generation) {
                const Format next{s.rate,static_cast<uint16_t>(s.bits),static_cast<uint16_t>(s.validBits),s.floatingPoint!=0};
                if (next==input && s.channels==2) {
                    generation=s.generation;
                    prevLost=s.lostChunks;
                } else retire=true;
            }
        } else if (!c.toneActive) {
            const auto now=std::chrono::steady_clock::now();
            if (idleSince==std::chrono::steady_clock::time_point{}) idleSince=now;
            retire=now-idleSince>=std::chrono::seconds(c.holdSeconds);
        }
        if (retire && !pending) {
            // The exclusive path alternates two packets. Wait for the device to consume
            // the last submitted packet before stopping or changing its format.
            if (!c.shared) WaitForMultipleObjects(2,handles,FALSE,2000);
            else {
                UINT32 pad=0;
                while (!stopped(1) && SUCCEEDED(client->GetCurrentPadding(&pad)) && pad) {}
            }
            return;
        }
        UINT32 frames=bufferFrames;
        if (c.shared) {
            UINT32 padding=0; check(client->GetCurrentPadding(&padding),"Physical output disconnected");
            frames=padding<=bufferFrames?bufferFrames-padding:0;
        }
        if (!frames) continue;
        if (s.lostChunks!=prevLost) { ++glitches; prevLost=s.lostChunks; }
        // Consume integral source frames. Keep the last interpolated frames when the DAC
        // period is not divisible by the selected reconstruction factor.
        const size_t old=std::min<size_t>(pending,frames);
        size_t needed=frames-old;
        size_t inputFrames=retire?0:(needed+factor-1)/factor;
        if (s.draining) inputFrames=std::min(inputFrames,size_t(s.queuedBytes)/inStride);
        bool available=true;
        if (inputFrames && s.rate && !property(bridge,EqGetAudio,generation,inBlock.data(),static_cast<DWORD>(inputFrames*inStride))) {
            ++glitches; available=false;
        }
        BYTE* output=nullptr;
        check(out->GetBuffer(frames,&output),"Cannot acquire DAC buffer");
        if (old) std::memcpy(output,rendered.data()+offset*outStride,old*outStride);
        pending-=old; offset+=old;
        if (inputFrames) {
            if (!available || !s.rate) std::memset(inBlock.data(),0,inputFrames*inStride);
            render(context,{inBlock.data(),rendered.data(),inputFrames,input,chosen.f,inputFrames*factor,false,!c.shared});
            const size_t produced=inputFrames*factor;
            const size_t take=std::min(needed,produced);
            std::memcpy(output+old*outStride,rendered.data(),take*outStride);
            if (take<needed) std::memset(output+(old+take)*outStride,0,(needed-take)*outStride);
            pending=produced-take; offset=take;
        } else if (needed) std::memset(output+old*outStride,0,needed*outStride);
        check(out->ReleaseBuffer(frames,0),"DAC rejected PCM buffer");
        if (s.rate) {
            UINT64 pos=0,time=0;
            if (clock->GetPosition(&pos,&time)==S_OK) {
                if (haveClock && time>oldTime+5000000 && pos>=oldPos) {
                    const double speed=(double(pos-oldPos)/double(clockHz))/(double(time-oldTime)/10000000.0);
                    if (speed>0.99 && speed<1.01) clockPpm=0.75*clockPpm+0.25*((speed-1.0)*1000000);
                    const double queueError=double(s.queuedBytes)-queueTarget;
                    EqPace pace{static_cast<int32_t>(std::clamp(clockPpm-queueError*50000.0/(input.rate*inStride),-5000.0,5000.0))};
                    property(bridge,EqSetPace,generation,&pace,sizeof(pace),true);
                    oldPos=pos;oldTime=time;
                } else if (!haveClock) {oldPos=pos;oldTime=time;haveClock=true;}
            }
        }
    }
}
} // namespace
std::unique_ptr<DeviceBackend> makeBackend() { return std::make_unique<Backend>(); }
} // namespace eq::io
