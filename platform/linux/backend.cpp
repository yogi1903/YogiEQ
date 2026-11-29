#include "device.hpp"
#include "bridge.hpp"
#include <alsa/asoundlib.h>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cstring>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>

namespace eq::io {
namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
using yogi::linux_audio::Reader;
using yogi::linux_audio::Stream;

void require(int code, const char* action) {
    if (code < 0) throw std::runtime_error(std::string(action) + " — " + snd_strerror(code));
}

std::vector<Device> outputs() {
    std::vector<Device> result;
    snd_ctl_card_info_t* cardInfo;
    snd_pcm_info_t* pcmInfo;
    snd_ctl_card_info_alloca(&cardInfo);
    snd_pcm_info_alloca(&pcmInfo);
    int card = -1;
    while (snd_card_next(&card) >= 0 && card >= 0) {
        auto name = "hw:" + std::to_string(card);
        snd_ctl_t* cardHandle{};
        if (snd_ctl_open(&cardHandle, name.c_str(), SND_CTL_NONBLOCK) < 0) continue;
        std::unique_ptr<snd_ctl_t, decltype(&snd_ctl_close)> ctl(cardHandle, snd_ctl_close);
        if (snd_ctl_card_info(ctl.get(), cardInfo) < 0) continue;
        int dev = -1;
        while (snd_ctl_pcm_next_device(ctl.get(), &dev) >= 0 && dev >= 0) {
            snd_pcm_info_set_device(pcmInfo, dev);
            snd_pcm_info_set_subdevice(pcmInfo, 0);
            snd_pcm_info_set_stream(pcmInfo, SND_PCM_STREAM_PLAYBACK);
            if (snd_ctl_pcm_info(ctl.get(), pcmInfo) < 0) continue;
            std::string id = std::string("hw:CARD=") + snd_ctl_card_info_get_id(cardInfo) + ",DEV=" + std::to_string(dev);
            std::string label = std::string(snd_ctl_card_info_get_name(cardInfo)) + " · " + snd_pcm_info_get_name(pcmInfo);
            result.push_back({std::move(id), std::move(label)});
        }
    }
    result.push_back({"default", "System default mixer"});
    return result;
}

struct Word {
    snd_pcm_format_t alsa;
    uint16_t bits, valid;
    bool floating, lowAligned;
};
// ALSA S24_LE places its payload in the low three bytes. The engine expects high-aligned PCM.
constexpr std::array words = {
    Word{SND_PCM_FORMAT_S32_LE, 32, 32, false, false},
    Word{SND_PCM_FORMAT_S24_3LE, 24, 24, false, false},
    Word{SND_PCM_FORMAT_S24_LE, 32, 24, false, true},
    Word{SND_PCM_FORMAT_FLOAT64_LE, 64, 64, true, false},
    Word{SND_PCM_FORMAT_FLOAT_LE, 32, 32, true, false},
    Word{SND_PCM_FORMAT_S16_LE, 16, 16, false, false}
};

bool preserves(Format in, Format out) {
    if (in.rate != out.rate) return false;
    if (in.floatingPoint || out.floatingPoint) return in == out;
    return out.validBits >= in.validBits;
}

QByteArray pulseQuery(const QStringList& args) {
    QProcess query;
    query.start(QStringLiteral("pactl"),args);
    if(!query.waitForStarted(250))return {};
    if(!query.waitForFinished(600)){query.kill();query.waitForFinished();return {};}
    return query.exitStatus()==QProcess::NormalExit && query.exitCode()==0 ? query.readAllStandardOutput().trimmed() : QByteArray{};
}

std::string defaultHardwareSink() {
    auto name=pulseQuery({"get-default-sink"});
    if(!name.startsWith("alsa_output.")&&!name.startsWith("bluez_output.")&&!name.startsWith("bluez_sink."))return {};
    for(char c:name)if(!std::isalnum(static_cast<unsigned char>(c)) && c!='.' && c!='-' && c!='_')return {};
    auto inventory=QJsonDocument::fromJson(pulseQuery({"--format=json","list","sinks"})).array();
    for(auto sink:inventory){
        auto object=sink.toObject();
        if(object["name"].toString().toUtf8()!=name)continue;
        auto props=object["properties"].toObject();
        auto api=props["device.api"].toString();
        if(props["node.virtual"].toVariant().toBool() || props["device.class"].toString()=="filter")return {};
        if(api=="alsa"||api=="bluez5"||api=="bluez"||props.contains("alsa.card"))
            return "pulse:DEVICE="+name.toStdString();
    }
    return {};
}

bool fileToNull() {
    // File PCMs used for offline digital captures are safe when their sole slave is null.
    snd_config_t *root=nullptr,*def=nullptr,*slave=nullptr,*leaf=nullptr,*type=nullptr;
    if(snd_config_update_ref(&root)<0)return false;
    const char *name=nullptr,*kind=nullptr;
    bool ok=snd_config_search_definition(root,"pcm","default",&def)>=0 &&
            snd_config_search(def,"slave.pcm",&slave)>=0 && snd_config_get_string(slave,&name)>=0 &&
            snd_config_search_definition(root,"pcm",name,&leaf)>=0 &&
            snd_config_search(leaf,"type",&type)>=0 && snd_config_get_string(type,&kind)>=0 &&
            std::strcmp(kind,"null")==0;
    if(leaf)snd_config_delete(leaf);
    if(def)snd_config_delete(def);
    snd_config_unref(root);
    return ok;
}

class Sink {
    snd_pcm_t* pcm{};
    Word word{};
    bool softwareClock{};
    Clock::time_point origin;
    uint64_t written{};
    size_t pendingOffset{}, pendingFrames{};
    uint64_t remainder{};
    unsigned period{}, bufferSize{};
    std::vector<std::byte> inputBytes, outputBytes;

    bool negotiate(snd_pcm_hw_params_t* hw, unsigned rate, const Word& w) {
        return snd_pcm_hw_params_any(pcm,hw) >= 0 &&
               snd_pcm_hw_params_set_access(pcm,hw,SND_PCM_ACCESS_RW_INTERLEAVED) >= 0 &&
               snd_pcm_hw_params_set_channels(pcm,hw,2) >= 0 &&
               snd_pcm_hw_params_set_format(pcm,hw,w.alsa) >= 0 &&
               snd_pcm_hw_params_set_rate(pcm,hw,rate,0) >= 0;
    }
    void selectFormat(snd_pcm_hw_params_t* hw, const RouteConfig& cfg) {
        const unsigned maxRate = cfg.strictBypass || !cfg.maxRate ? input.rate : std::max(input.rate,std::min(768000u,cfg.maxRate));
        auto selectedWords = words;
        auto score = [&](Word w) {
            if (cfg.strictBypass) return (w.bits == input.bits && w.valid == input.validBits && w.floating == input.floatingPoint ? 100 : 0) + int(w.valid);
            return int(w.valid) + (w.floating ? 0 : 40);
        };
        std::stable_sort(selectedWords.begin(), selectedWords.end(), [&](Word a, Word b) { return score(a)>score(b); });
        unsigned top = input.rate;
        while (top <= maxRate/2) top *= 2;
        for (unsigned rate=top; rate>=input.rate; rate/=2) {
            for (const auto& w:selectedWords) {
                if (cfg.bits && cfg.bits != w.valid) continue;
                Format trial{rate,w.bits,w.valid,w.floating};
                if (cfg.strictBypass && !preserves(input,trial)) continue;
                if (!negotiate(hw,rate,w)) continue;
                auto significant = snd_pcm_hw_params_get_sbits(hw);
                if (!w.floating && significant>0 && significant<w.valid) trial.validBits=uint16_t(significant);
                if (cfg.strictBypass && !preserves(input,trial)) continue;
                if (cfg.bits && cfg.bits!=trial.validBits) continue;
                output=trial;
                word=w;
                return;
            }
        }
        throw std::runtime_error("Output cannot open the requested stereo PCM rate and word size");
    }
    void finishPending() {
        auto stride = size_t(output.bits/8)*2;
        auto rv = snd_pcm_writei(pcm, outputBytes.data()+pendingOffset*stride, pendingFrames);
        if (rv == -EAGAIN || rv == -EINTR) return;
        if (rv < 0) {
            continuous=false;
            require(snd_pcm_recover(pcm,int(rv),1),"Recover ALSA playback");
            return;
        }
        written += size_t(rv);
        pendingOffset += size_t(rv);
        pendingFrames -= size_t(rv);
    }
public:
    Format input{}, output{};
    bool exclusive{}, continuous=true;
    size_t maxInput{};
    uint64_t generation{};
    Sink()=default;
    Sink(const Sink&)=delete;
    ~Sink() { if (pcm) {snd_pcm_drop(pcm);snd_pcm_close(pcm);} }
    void open(const RouteConfig& cfg, Format source, uint64_t gen, void* ctx) {
        input=source;generation=gen;
        if (input.rate<8000 || input.rate>768000 || input.bits%8 || !input.validBits || input.validBits>input.bits ||
            (input.floatingPoint ? (input.bits!=32 && input.bits!=64) : (input.bits!=16 && input.bits!=24 && input.bits!=32)))
            throw std::runtime_error("Unsupported Linux input format");
        if (!cfg.shared && !cfg.device.starts_with("hw:"))
            throw std::runtime_error("Select a hardware DAC for exclusive output, or enable Shared for the system mixer");
        std::string destination=cfg.device;
        if(cfg.shared && cfg.device.starts_with("hw:")){
            // The enumerated card identifier is generated by ALSA; pin dmix to this physical card.
            if(cfg.device.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_=:,-")!=std::string::npos)
                throw std::runtime_error("Invalid ALSA hardware ID");
            destination="plug:SLAVE='dmix:"+cfg.device.substr(3)+"'";
        }else if(cfg.shared)destination="default";
        int mode = SND_PCM_NONBLOCK;
        if (!cfg.shared) mode |= SND_PCM_NO_AUTO_CHANNELS | SND_PCM_NO_AUTO_FORMAT | SND_PCM_NO_AUTO_RESAMPLE;
        require(snd_pcm_open(&pcm,destination.c_str(),SND_PCM_STREAM_PLAYBACK,mode),"Open ALSA playback");
        auto type = snd_pcm_type(pcm);
        if(cfg.shared && destination=="default" && type!=SND_PCM_TYPE_HW && type!=SND_PCM_TYPE_DMIX &&
           type!=SND_PCM_TYPE_NULL && !(type==SND_PCM_TYPE_FILE && fileToNull())) {
            // A default graph can point back at YogiEQ Desktop. Bind to a verified physical
            // server sink explicitly so a later default change cannot redirect this stream.
            snd_pcm_close(pcm);pcm=nullptr;
            auto target=defaultHardwareSink();
            if(target.empty())throw std::runtime_error("Select a hardware DAC or set the system default to a physical output");
            require(snd_pcm_open(&pcm,target.c_str(),SND_PCM_STREAM_PLAYBACK,mode),"Open physical PulseAudio/PipeWire sink");
            type=snd_pcm_type(pcm);
        }
        exclusive=!cfg.shared && type==SND_PCM_TYPE_HW;
        if (!cfg.shared && !exclusive) throw std::runtime_error("Selected ALSA route is not a hardware PCM");
        softwareClock = type==SND_PCM_TYPE_NULL || type==SND_PCM_TYPE_FILE;
        snd_pcm_hw_params_t* hw;snd_pcm_hw_params_alloca(&hw);
        selectFormat(hw,cfg);
        unsigned latency = unsigned(std::clamp(cfg.latencyMs,2,500));
        unsigned periodTime = 1000u*unsigned(std::clamp(cfg.preferredPeriodMs>0 ? cfg.preferredPeriodMs : int(latency/3),1,250));
        unsigned duration = std::max(2*periodTime,latency*1000u);
        require(snd_pcm_hw_params_set_period_time_near(pcm,hw,&periodTime,nullptr),"Set ALSA period");
        require(snd_pcm_hw_params_set_buffer_time_near(pcm,hw,&duration,nullptr),"Set ALSA buffer");
        require(snd_pcm_hw_params(pcm,hw),"Commit ALSA format");
        unsigned realRate{};
        snd_pcm_format_t realWord{};
        require(snd_pcm_hw_params_current(pcm,hw),"Read ALSA configuration");
        require(snd_pcm_hw_params_get_rate(hw,&realRate,nullptr),"Read ALSA rate");
        require(snd_pcm_hw_params_get_format(hw,&realWord),"Read ALSA word size");
        if (realRate!=output.rate || realWord!=word.alsa) throw std::runtime_error("ALSA changed the requested PCM format");
        auto bits=snd_pcm_hw_params_get_sbits(hw);
        if (!word.floating && bits>0 && bits<output.validBits) output.validBits=uint16_t(bits);
        if (cfg.strictBypass && !preserves(input,output)) throw std::runtime_error("DAC precision is insufficient for bypass");
        snd_pcm_uframes_t frames{}, chunk{};
        require(snd_pcm_get_params(pcm,&frames,&chunk),"Read ALSA buffer and period");
        if (!chunk || chunk>1048576 || frames>8388608) throw std::runtime_error("Unsupported ALSA period");
        period=unsigned(chunk);bufferSize=unsigned(frames);
        snd_pcm_sw_params_t* sw;snd_pcm_sw_params_alloca(&sw);
        require(snd_pcm_sw_params_current(pcm,sw),"Read ALSA software parameters");
        require(snd_pcm_sw_params_set_start_threshold(pcm,sw,period),"Set ALSA playback threshold");
        require(snd_pcm_sw_params(pcm,sw),"Set ALSA playback parameters");
        maxInput=std::max<uint64_t>(1,uint64_t(period)*input.rate/output.rate);
        auto maxOutput=(maxInput*output.rate+input.rate-1)/input.rate;
        inputBytes.resize(maxInput*2*(input.bits/8));
        outputBytes.resize(maxOutput*2*(output.bits/8));
        if (cfg.prepare && !cfg.prepare(ctx,input,output,maxInput)) throw std::runtime_error("DSP preparation failed");
        require(snd_pcm_prepare(pcm),"Prepare ALSA playback");
        origin=Clock::now();
    }
    bool pending() const {return pendingFrames!=0;}
    void drain(const std::atomic<bool>& stop) {
        auto deadline=Clock::now()+std::chrono::milliseconds(250+1000*bufferSize/output.rate);
        while (!stop && Clock::now()<deadline) {
            auto e=snd_pcm_drain(pcm);
            if (e!=-EAGAIN && e!=-EINTR) break;
            std::this_thread::sleep_for(1ms);
        }
    }
    // One invocation advances at most one ALSA period. All storage already belongs to this route.
    bool pump(Reader& reader, Stream state, const RouteConfig& cfg, Render render, void* ctx) {
        if (softwareClock) {
            auto elapsed=std::chrono::duration<double>(Clock::now()-origin).count();
            if (double(written)>elapsed*output.rate+bufferSize) return false;
        }
        if (pending()) {
            auto before=pendingFrames;
            finishPending();
            return before!=pendingFrames;
        }
        auto avail=snd_pcm_avail_update(pcm);
        if (avail<0) {continuous=false;require(snd_pcm_recover(pcm,int(avail),1),"Recover ALSA device");return false;}
        if (avail==0) {
            auto ready=snd_pcm_wait(pcm,4);
            if (ready<0 && ready!=-EINTR) {continuous=false;require(snd_pcm_recover(pcm,ready,1),"Wait for ALSA device");}
            return true;
        }
        size_t inputLimit=std::min<uint64_t>(maxInput,uint64_t(avail)*input.rate/output.rate);
        if (!inputLimit) return false;
        // A running direct player should supply the samples. Advance a tone through silence while idle.
        size_t got=reader.read(inputBytes.data(),inputLimit);
        if (reader.stream().generation!=state.generation) return false;
        if (!got && cfg.toneActive) {
            got=inputLimit;
            std::memset(inputBytes.data(),0,got*2*(input.bits/8));
        }
        if (!got) return false;
        auto scaled=uint64_t(got)*output.rate+remainder;
        size_t frames=scaled/input.rate;remainder=scaled%input.rate;
        AudioBlock block{inputBytes.data(),outputBytes.data(),got,input,output,frames,
                         state.exclusive && continuous && !cfg.toneActive,exclusive};
        render(ctx,block);
        if (word.lowAligned) {
            for (size_t i=0;i<2*frames;++i) {
                auto* b=outputBytes.data()+4*i;
                b[0]=b[1];b[1]=b[2];b[2]=b[3];b[3]=std::byte{0};
            }
        }
        pendingOffset=0;pendingFrames=frames;finishPending();
        return true;
    }
};

class LinuxBackend final : public DeviceBackend {
    mutable std::mutex mutex;
    std::string message="Waiting for audio";
    std::atomic<bool> quit{};
    std::thread worker;
    void status(std::string s) {std::lock_guard guard(mutex);message=std::move(s);}
    void run(RouteConfig cfg,Render render,void* ctx) {
        Reader reader;
        std::unique_ptr<Sink> sink;
        auto last=Clock::now();
        bool attached=false,waiting=false;
        while (!quit) {
            try {
                if (!attached && !(attached=reader.open())) {
                    status("Waiting for Linux input transport in XDG_RUNTIME_DIR");
                    for(int i=0;i<20 && !quit;++i)std::this_thread::sleep_for(10ms);
                    continue;
                }
                auto state=reader.stream();
                bool activity=state.active || reader.available() || cfg.toneActive;
                Format source=state.rate ? Format{state.rate,state.bits,state.validBits,state.floatingPoint}
                                         : Format{48000,32,32,true};
                if (sink && !sink->pending() && (state.generation!=sink->generation || source!=sink->input)) {
                    sink->drain(quit);sink.reset();
                }
                if (!activity && (!sink || !sink->pending())) {
                    if (sink && Clock::now()-last>=std::chrono::seconds(cfg.holdSeconds)) {sink->drain(quit);sink.reset();}
                    if (!waiting) {status("Waiting for audio");waiting=true;}
                    std::this_thread::sleep_for(2ms);
                    continue;
                }
                last=Clock::now();
                if (!sink) {
                    sink=std::make_unique<Sink>();
                    sink->open(cfg,source,state.generation,ctx);
                    waiting=true;
                }
                if (waiting) {
                    status(std::string(sink->exclusive ? "Exclusive ALSA" : "Shared ALSA") + " · " + std::to_string(sink->output.rate)+" Hz");
                    waiting=false;
                }
                if (!sink->pump(reader,state,cfg,render,ctx)) std::this_thread::sleep_for(1ms);
            } catch (const std::exception& e) {
                sink.reset();status(e.what());waiting=false;
                for(int i=0;i<50 && !quit;++i)std::this_thread::sleep_for(10ms);
            }
        }
        sink.reset();
        reader.close();
    }
public:
    ~LinuxBackend() override { stop(); }
    std::vector<Device> devices() override {return outputs();}
    void start(const RouteConfig& cfg,Render render,void* ctx) override {
        stop();
        if(!render)throw std::invalid_argument("Missing render callback");
        if(!cfg.shared&&!cfg.device.starts_with("hw:"))
            throw std::invalid_argument("Select a hardware DAC for exclusive output, or enable Shared for the system mixer");
        quit=false;
        worker=std::thread(&LinuxBackend::run,this,cfg,render,ctx);
    }
    void stop() noexcept override {quit=true;if(worker.joinable()) worker.join();}
    std::string status() override {std::lock_guard guard(mutex);return message;}
};
}
std::unique_ptr<DeviceBackend> makeBackend() {return std::make_unique<LinuxBackend>();}
}

