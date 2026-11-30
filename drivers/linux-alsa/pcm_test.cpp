#include "bridge.hpp"
#include <alsa/asoundlib.h>
#include <atomic>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <thread>
#include <vector>

void require(bool ok,const char* reason){if(!ok){std::cerr<<reason<<"\n";std::exit(1);}}
int main(int argc,char** argv){
    require(argc==2,"provide ALSA module path");
    char dir[]="/tmp/yogieq-ioplug-XXXXXX";
    require(mkdtemp(dir)!=nullptr,"runtime directory");
    setenv("XDG_RUNTIME_DIR",dir,1);
    auto conf=std::filesystem::path(dir)/"alsa.conf";
    std::ofstream cfg(conf);
    cfg<<"pcm_type.yogieq { lib \""<<argv[1]<<"\" }\n";
    cfg<<"pcm.yogieq { type yogieq exclusive true }\npcm.yogieq_desktop { type yogieq exclusive false }\n";
    cfg.close();setenv("ALSA_CONFIG_PATH",conf.c_str(),1);
    yogi::linux_audio::Reader reader;require(reader.open(),"host read endpoint");
    for(int test=0;test<4;test++){
        const bool shared=test==1;
        const auto fmt=test==0?SND_PCM_FORMAT_S16_LE:test==1?SND_PCM_FORMAT_FLOAT_LE:
                       test==2?SND_PCM_FORMAT_S24_LE:SND_PCM_FORMAT_S24_3LE;
        const unsigned rate=test%2?48000:44100;
        const auto sampleBytes=snd_pcm_format_physical_width(fmt)/8;
        const auto ringBytes=fmt==SND_PCM_FORMAT_S24_LE?3:sampleBytes;
        snd_pcm_t* pcm=nullptr;
        require(snd_pcm_open(&pcm,shared?"yogieq_desktop":"yogieq",SND_PCM_STREAM_PLAYBACK,0)==0,"open actual ALSA PCM plugin");
        require(snd_pcm_set_params(pcm,fmt,SND_PCM_ACCESS_RW_INTERLEAVED,2,rate,0,20000)==0,"negotiate native stereo input");
        constexpr std::size_t frames=8193;
        std::vector<unsigned char> source(frames*2*sampleBytes),expected(frames*2*ringBytes),captured(expected.size());
        for(std::size_t i=0;i<source.size();i++)source[i]=static_cast<unsigned char>(i*153+31);
        for(std::size_t i=0;i<frames*2;i++)std::memcpy(expected.data()+i*ringBytes,source.data()+i*sampleBytes,ringBytes);
        std::atomic<bool> started{false};
        std::thread consumer([&]{
            auto until=std::chrono::steady_clock::now()+std::chrono::seconds(8);
            std::size_t done=0;
            while(done<frames && std::chrono::steady_clock::now()<until){
                auto stream=reader.stream();
                if(stream.active && stream.rate==rate && stream.bits==ringBytes*8){
                    require(stream.exclusive==!shared,"shared desktop provenance");started=true;
                }
                if(started) done+=reader.read(captured.data()+done*ringBytes*2,std::min<std::size_t>(frames-done,101));
                std::this_thread::sleep_for(std::chrono::microseconds(250));
            }
            require(done==frames,"consume exact frame count");
        });
        std::size_t sent=0;
        while(sent<frames){
            const auto got=snd_pcm_writei(pcm,source.data()+sent*sampleBytes*2,std::min<std::size_t>(frames-sent,137));
            if(got<0)std::cerr<<snd_strerror(static_cast<int>(got))<<"\n";
            require(got>0,"native ALSA transfer");sent+=got;
        }
        require(snd_pcm_drain(pcm)==0,"drain final tail");
        snd_pcm_close(pcm);consumer.join();
        require(started && expected==captured,"whole original digital signal");
    }
    reader.close();snd_config_update_free_global();std::filesystem::remove_all(dir);
}
