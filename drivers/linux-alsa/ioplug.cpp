#include "bridge.hpp"
#include <alsa/asoundlib.h>
#include <alsa/pcm_external.h>
#include <algorithm>
#include <chrono>
#include <limits>
#include <new>
#include <poll.h>
#include <sys/timerfd.h>
#include <vector>

namespace {
using yogi::linux_audio::Stream;
using yogi::linux_audio::Writer;
struct Device {
    snd_pcm_ioplug_t io{};
    Writer producer;
    bool exclusive=true;
    std::uint64_t consumed=0;
    std::chrono::steady_clock::time_point progress;
    int timer=-1;
    snd_pcm_uframes_t boundary=0;
    std::vector<unsigned char> packed;
    ~Device(){if(timer>=0)::close(timer);}
};
Device& owner(snd_pcm_ioplug_t* io){return *static_cast<Device*>(io->private_data);}
Stream format(snd_pcm_ioplug_t* io) {
    unsigned bits=snd_pcm_format_physical_width(io->format);
    // ALSA S24_LE uses 24 LSB-aligned bits in 32 bits. The bridge transports those exact
    // three bytes packed, which makes their significance unambiguous on the DAC side.
    if(io->format==SND_PCM_FORMAT_S24_LE)bits=24;
    return {false,owner(io).exclusive,io->rate,static_cast<uint16_t>(bits),static_cast<uint16_t>(bits),
            io->format==SND_PCM_FORMAT_FLOAT_LE||io->format==SND_PCM_FORMAT_FLOAT64_LE,0};
}
int configure(snd_pcm_ioplug_t* io) {
    auto& d=owner(io);
    if(io->buffer_size>yogi::linux_audio::capacityFrames)return -EINVAL;
    try{
        if(io->format==SND_PCM_FORMAT_S24_LE)d.packed.resize(io->buffer_size*6);
    }catch(const std::bad_alloc&){return -ENOMEM;}
    return d.producer.prepare(format(io))?0:-errno;
}
int play(snd_pcm_ioplug_t* io) {
    auto& d=owner(io);
    if(!d.producer.ready()) return -EBADFD;
    // Poll wakes ALSA clients, but DAC consumption alone advances the frame clock.
    const auto ns=std::clamp<std::uint64_t>(std::uint64_t(io->period_size)*1000000000ull/io->rate,500000,5000000);
    itimerspec spec{};spec.it_interval.tv_nsec=ns;spec.it_value=spec.it_interval;
    if(timerfd_settime(d.timer,0,&spec,nullptr)<0)return -errno;
    d.producer.start();d.consumed=d.producer.consumed();d.progress=std::chrono::steady_clock::now();return 0;
}
int stop(snd_pcm_ioplug_t* io) {
    auto& d=owner(io);
    itimerspec off{};timerfd_settime(d.timer,0,&off,nullptr);
    d.producer.finish(true);return 0;
}
snd_pcm_sframes_t pointer(snd_pcm_ioplug_t* io) {
    auto& d=owner(io);
    const auto position=d.producer.consumed();
    if(io->state==SND_PCM_STATE_RUNNING && d.producer.pending()>=io->period_size) {
        auto now=std::chrono::steady_clock::now();
        if(d.consumed!=position){d.consumed=position;d.progress=now;}
        auto elapsed=now-d.progress;
        if(elapsed>std::chrono::milliseconds(500) && !d.producer.hasReader())return -ENODEV;
        if(elapsed>std::chrono::seconds(8))return -ETIMEDOUT;
    }
    return position%(d.boundary?d.boundary:io->buffer_size);
}
snd_pcm_sframes_t transfer(snd_pcm_ioplug_t* io,const snd_pcm_channel_area_t* a,
                           snd_pcm_uframes_t offset,snd_pcm_uframes_t frames) {
    auto& d=owner(io);
    if(!d.producer.ready())return -EBADFD;
    const auto sampleBytes=static_cast<unsigned>(snd_pcm_format_physical_width(io->format)/8);
    if(!a[0].addr || a[0].first%8 || a[0].step!=sampleBytes*2*8 ||
       a[1].addr!=a[0].addr || a[1].first!=a[0].first+sampleBytes*8 || a[1].step!=a[0].step)return -EINVAL;
    const unsigned char* src=static_cast<const unsigned char*>(a[0].addr)+a[0].first/8+offset*(a[0].step/8);
    if(io->format==SND_PCM_FORMAT_S24_LE){
        frames=std::min<snd_pcm_uframes_t>(frames,d.packed.size()/6);
        for(std::size_t i=0;i<2*frames;i++)std::memcpy(d.packed.data()+3*i,src+4*i,3);
        src=d.packed.data();
    }
    auto n=d.producer.write(src,frames);
    return n||!frames?static_cast<snd_pcm_sframes_t>(n):-EAGAIN;
}
int drain(snd_pcm_ioplug_t* io) {
    auto& d=owner(io);
    if(!d.producer.ready()||!d.producer.pending())return 0;
    int err=play(io);if(err<0)return err;
    if(io->nonblock)return -EAGAIN;
    auto lastProgress=std::chrono::steady_clock::now();
    auto previous=d.producer.pending();
    while(auto pending=d.producer.pending()) {
        if(!d.producer.hasReader())return -ENODEV;
        auto now=std::chrono::steady_clock::now();
        if(previous!=pending){lastProgress=now;previous=pending;}
        if(now-lastProgress>std::chrono::seconds(5))return -ETIMEDOUT;
        pollfd fd{d.timer,POLLIN,0};int polled=::poll(&fd,1,20);
        if(polled<0 && errno!=EINTR)return -errno;
        std::uint64_t ticks;
        if(fd.revents&POLLIN) (void)::read(d.timer,&ticks,sizeof(ticks));
    }
    return 0;
}
int pollEvents(snd_pcm_ioplug_t* io,pollfd* fds,unsigned count,unsigned short* events) {
    if(count!=1)return -EINVAL;
    *events=fds[0].revents&(POLLERR|POLLHUP|POLLNVAL);
    if(fds[0].revents&POLLIN){
        std::uint64_t ticks;(void)::read(owner(io).timer,&ticks,sizeof(ticks));
        *events|=POLLOUT;
    }
    return 0;
}
snd_pcm_ioplug_callback_t callbacks() {
    snd_pcm_ioplug_callback_t c{};
    c.start=play;c.stop=stop;c.pointer=pointer;c.transfer=transfer;c.prepare=configure;c.drain=drain;
    c.hw_free=[](snd_pcm_ioplug_t* io){owner(io).producer.finish(true);return 0;};
    c.sw_params=[](snd_pcm_ioplug_t* io,snd_pcm_sw_params_t* p){return snd_pcm_sw_params_get_boundary(p,&owner(io).boundary);};
    c.delay=[](snd_pcm_ioplug_t* io,snd_pcm_sframes_t* result){*result=owner(io).producer.pending();return 0;};
    c.poll_revents=pollEvents;
    c.close=[](snd_pcm_ioplug_t* io){delete &owner(io);return 0;};
    return c;
}
const auto operations=callbacks();
int constraints(snd_pcm_ioplug_t* io) {
    const unsigned accesses[]={SND_PCM_ACCESS_RW_INTERLEAVED};
    const unsigned formats[]={SND_PCM_FORMAT_S16_LE,SND_PCM_FORMAT_S24_3LE,SND_PCM_FORMAT_S24_LE,
                              SND_PCM_FORMAT_S32_LE,SND_PCM_FORMAT_FLOAT_LE,SND_PCM_FORMAT_FLOAT64_LE};
    int rc=snd_pcm_ioplug_set_param_list(io,SND_PCM_IOPLUG_HW_ACCESS,1,accesses);
    if(rc>=0)rc=snd_pcm_ioplug_set_param_list(io,SND_PCM_IOPLUG_HW_FORMAT,std::size(formats),formats);
    if(rc>=0)rc=snd_pcm_ioplug_set_param_minmax(io,SND_PCM_IOPLUG_HW_CHANNELS,2,2);
    if(rc>=0)rc=snd_pcm_ioplug_set_param_minmax(io,SND_PCM_IOPLUG_HW_RATE,8000,768000);
    if(rc>=0)rc=snd_pcm_ioplug_set_param_minmax(io,SND_PCM_IOPLUG_HW_PERIOD_BYTES,32,131072);
    if(rc>=0)rc=snd_pcm_ioplug_set_param_minmax(io,SND_PCM_IOPLUG_HW_BUFFER_BYTES,64,262144);
    if(rc>=0)rc=snd_pcm_ioplug_set_param_minmax(io,SND_PCM_IOPLUG_HW_PERIODS,2,32);
    return rc;
}
}
extern "C" {
SND_PCM_PLUGIN_DEFINE_FUNC(yogieq) {
    (void)root;
    if(stream!=SND_PCM_STREAM_PLAYBACK)return -EINVAL;
    bool exclusive=true;
    snd_config_iterator_t iter,next;
    snd_config_for_each(iter,next,conf) {
        auto* entry=snd_config_iterator_entry(iter);const char* key;
        if(snd_config_get_id(entry,&key)<0)return -EINVAL;
        if(!std::strcmp(key,"type")||!std::strcmp(key,"hint")||!std::strcmp(key,"comment"))continue;
        if(std::strcmp(key,"exclusive"))return -EINVAL;
        int setting=snd_config_get_bool(entry);if(setting<0)return setting;exclusive=setting!=0;
    }
    auto* device=new(std::nothrow) Device;
    if(!device)return -ENOMEM;
    device->exclusive=exclusive;
    device->timer=timerfd_create(CLOCK_MONOTONIC,TFD_NONBLOCK|TFD_CLOEXEC);
    if(device->timer<0){int e=errno;delete device;return -e;}
    auto& io=device->io;
    io.version=SND_PCM_IOPLUG_VERSION;io.name="YogiEQ virtual stereo output";io.callback=&operations;
    io.private_data=device;io.flags=SND_PCM_IOPLUG_FLAG_MONOTONIC|SND_PCM_IOPLUG_FLAG_BOUNDARY_WA;
    io.poll_fd=device->timer;io.poll_events=POLLIN;
    int error=snd_pcm_ioplug_create(&io,name,stream,mode);
    if(error<0){delete device;return error;}
    error=constraints(&io);
    if(error<0){snd_pcm_ioplug_delete(&io);return error;}
    *pcmp=io.pcm;return 0;
}
SND_PCM_PLUGIN_SYMBOL(yogieq);
}
