#include "device.hpp"
#include "processor.hpp"
#include "config.hpp"
#include <alsa/asoundlib.h>
#include <QFile>
#include <QTemporaryDir>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

using namespace std::chrono_literals;
namespace {
using Clock=std::chrono::steady_clock;
using eq::io::Format;
void check(bool condition,const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}
template<class F> void until(F f,const char* what) {
    auto end=Clock::now()+4s;
    while (!f()) {
        if (Clock::now()>end) throw std::runtime_error(what);
        std::this_thread::sleep_for(2ms);
    }
}
struct Probe {
    Processor processor;
    std::atomic<unsigned> inputRate{},outputRate{};
    std::atomic<size_t> rendered{};
    std::atomic<bool> direct{},physical{};
    static bool prepare(void* ctx,Format in,Format out,size_t frames) {
        auto& p=*static_cast<Probe*>(ctx);
        p.inputRate=in.rate;p.outputRate=out.rate;
        return Processor::prepare(&p.processor,in,out,frames);
    }
    static void render(void* ctx,const eq::io::AudioBlock& b) noexcept {
        auto& p=*static_cast<Probe*>(ctx);
        Processor::render(&p.processor,b);
        if(b.exclusiveInput)p.direct=true;
        if(b.exclusiveOutput)p.physical=true;
        p.rendered+=b.frames;
    }
};

void play(snd_pcm_format_t format,unsigned rate,const QByteArray& source) {
    snd_pcm_t* raw{};
    auto e=snd_pcm_open(&raw,"yogieq",SND_PCM_STREAM_PLAYBACK,SND_PCM_NONBLOCK);
    check(e>=0,"Opening the ALSA input module: "+std::string(snd_strerror(e)));
    std::unique_ptr<snd_pcm_t,decltype(&snd_pcm_close)> pcm(raw,snd_pcm_close);
    e=snd_pcm_set_params(raw,format,SND_PCM_ACCESS_RW_INTERLEAVED,2,rate,0,20000);
    check(e>=0,"Configuring source PCM: "+std::string(snd_strerror(e)));
    int stride=snd_pcm_format_physical_width(format)/8*2;
    size_t count=size_t(source.size())/stride,pos=0;
    until([&] {
        auto result=snd_pcm_writei(raw,source.data()+pos*stride,count-pos);
        if (result==-EAGAIN||result==-EINTR) return false;
        check(result>=0,"Writing input: "+std::string(snd_strerror(int(result))));
        pos+=size_t(result);
        return pos==count;
    },"Timed out writing to the Linux PCM");
    until([&] {
        int result=snd_pcm_drain(raw);
        if (result==-EAGAIN||result==-EINTR) return false;
        check(result>=0,"Draining source: "+std::string(snd_strerror(result)));
        return true;
    },"Timed out draining the Linux PCM");
}
}
int main(int argc,char** argv) {
    try {
        check(argc==2,"Pass the built ALSA module");
        QTemporaryDir dir;
        check(dir.isValid(),"Create private runtime directory");
        qputenv("XDG_RUNTIME_DIR",dir.path().toUtf8());
        const auto config=dir.filePath("asound.conf");
        const auto captured=dir.filePath("output.raw");
        QFile conf(config);check(conf.open(QIODevice::WriteOnly),"Open test config");
        conf.write("pcm_type.yogieq { lib \""+QByteArray(argv[1])+"\" }\n"
                   "pcm.yogieq { type yogieq exclusive true }\n"
                   "pcm.discard { type null }\n"
                   "pcm.!default { type file slave.pcm discard file \""+captured.toUtf8()+"\" format raw }\n");
        conf.close();qputenv("ALSA_CONFIG_PATH",config.toUtf8());
        Probe probe;
        auto backend=eq::io::makeBackend();
        auto settings=studio::defaults();
        settings["bypass"]=true;
        probe.processor.setState(settings,{});
        eq::io::RouteConfig route;
        route.device="default";route.shared=true;route.strictBypass=true;route.latencyMs=10;route.prepare=Probe::prepare;
        backend->start(route,&Probe::render,&probe);
        until([&]{return QFile::exists(dir.filePath("yogieq-input-v1"));},"Host did not create the transport");
        size_t total=0;
        for(auto [rate,format]:{std::pair{44100u,SND_PCM_FORMAT_S16_LE},std::pair{96000u,SND_PCM_FORMAT_S24_3LE}}) {
            bool muted=rate==96000;
            probe.direct=false;
            settings["mute"]=muted;probe.processor.setState(settings,{});
            const size_t frames=4096;
            QByteArray source(qsizetype(frames*2*snd_pcm_format_physical_width(format)/8),Qt::Uninitialized);
            unsigned seed=0x582fa9u;
            for(auto& byte:source){seed=1664525u*seed+1013904223u;byte=char(seed>>24);}
            play(format,rate,source);
            total+=frames;
            until([&]{return probe.rendered>=total;},"The audio host failed to render the source");
            until([&]{return backend->status()=="Waiting for audio";},"The ALSA host failed to release the idle DAC");
            check(probe.inputRate==rate && probe.outputRate==rate,"The sink did not follow the source rate");
            check(probe.direct,"The direct ALSA PCM was not identified as the source");
            check(!probe.physical,"An ALSA file/shared sink cannot certify exclusive hardware playback");
            QFile output(captured);
            check(output.open(QIODevice::ReadOnly),"Open captured hardware words");
            auto actual=output.readAll();
            auto expected=muted?QByteArray(source.size(),'\0'):source;
            check(actual==expected,"Unexpected captured output at "+std::to_string(rate)+" Hz ("+
                                   std::to_string(actual.size())+" of "+std::to_string(expected.size())+" bytes)");
            output.close();check(output.remove(),"Remove previous capture before rate change");
        }
        backend->stop();
        snd_config_update_free_global();
        return 0;
    } catch(const std::exception& e) {
        std::fprintf(stderr,"%s\n",e.what());
        return 1;
    }
}

