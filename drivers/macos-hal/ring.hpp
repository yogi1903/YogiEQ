#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace yogi::bridge {
constexpr unsigned slots=256, period=512;
constexpr char service[]="app.yogieq.transport";
constexpr char uid[]="app.yogieq.virtual-output";
constexpr uint32_t version=1;
enum class Encoding : uint32_t { float32=1, int16, int24, int24in32, int32 };
constexpr uint64_t encode(unsigned rate,Encoding kind) { return uint64_t(rate)<<32 | uint32_t(kind); }
constexpr unsigned rateOf(uint64_t format){return unsigned(format>>32);}
constexpr unsigned width(uint64_t format){
    switch(Encoding(uint32_t(format)&0xff)){
        case Encoding::int16:return 2;
        case Encoding::int24:return 3;
        case Encoding::int24in32:case Encoding::int32:case Encoding::float32:return 4;
    }
    return 0;
}
static_assert(std::atomic<uint64_t>::is_always_lock_free);
struct Packet {
    uint64_t generation{},format{};
    unsigned frames{};
    alignas(16) std::array<std::byte,period*8> data;
};
struct Ring {
    uint32_t abi=version;
    alignas(64) std::atomic<uint64_t> write{},read{},overruns{};
    alignas(64) std::atomic<uint64_t> format{encode(48000,Encoding::float32)},generation{},active{},exclusive{},beginHost{};
    // Single DAC writer publishes an affine map (source frames at a host instant, ticks per frame).
    alignas(64) std::atomic<uint64_t> clockSequence{}, clockGeneration{},clockHost{},clockFrameBits{},ticksPerFrameBits{};
    alignas(64) std::array<Packet,slots> packets;
};
inline bool push(Ring& r,const void* input,unsigned frames,uint64_t fmt,uint64_t generation) noexcept {
    const unsigned stride=2*width(fmt);
    if(!stride || !input || frames>slots*period) return false;
    auto w=r.write.load(std::memory_order_relaxed);
    const unsigned count=(frames+period-1)/period;
    if(w-r.read.load(std::memory_order_acquire)+count>slots) {r.overruns.fetch_add(1,std::memory_order_relaxed);return false;}
    const auto* p=static_cast<const std::byte*>(input);
    while(frames){auto& packet=r.packets[w++%slots];auto n=std::min(frames,period);
        packet.generation=generation;packet.format=fmt;packet.frames=n;
        std::memcpy(packet.data.data(),p,n*stride);p+=n*stride;frames-=n;
    }
    r.write.store(w,std::memory_order_release);
    return true;
}
struct Reader {
    unsigned offset{};
    unsigned pull(Ring& r,void* output,unsigned frames,uint64_t fmt,uint64_t generation) noexcept {
        auto tail=r.read.load(std::memory_order_relaxed);
        auto end=r.write.load(std::memory_order_acquire);
        auto* p=static_cast<std::byte*>(output);
        const unsigned stride=width(fmt)*2;
        unsigned got=0;
        while(got<frames && tail!=end){
            const auto& packet=r.packets[tail%slots];
            if(packet.generation>generation) break;
            if(packet.generation==generation && packet.format==fmt && packet.frames<=period && offset<packet.frames){
                auto n=std::min(packet.frames-offset,frames-got);
                std::memcpy(p+got*stride,packet.data.data()+offset*stride,n*stride);
                got+=n; offset+=n;
                if(offset!=packet.frames)break;
            }
            offset=0;++tail;
        }
        r.read.store(tail,std::memory_order_release);
        return got;
    }
};
inline uint64_t bits(double x) noexcept {uint64_t n;std::memcpy(&n,&x,8);return n;}
inline double unbits(uint64_t x) noexcept {double n;std::memcpy(&n,&x,8);return n;}
struct ClockAnchor {uint64_t host{},generation{};double frames{},ticks{};};
inline void publish(Ring& r,ClockAnchor a) noexcept {
    r.clockSequence.fetch_add(1,std::memory_order_acq_rel);
    r.clockHost.store(a.host,std::memory_order_relaxed); r.clockGeneration.store(a.generation,std::memory_order_relaxed);
    r.clockFrameBits.store(bits(a.frames),std::memory_order_relaxed);r.ticksPerFrameBits.store(bits(a.ticks),std::memory_order_relaxed);
    r.clockSequence.fetch_add(1,std::memory_order_release);
}
inline bool clock(const Ring& r,ClockAnchor& a) noexcept {
    auto seq=r.clockSequence.load(std::memory_order_acquire); if(seq&1)return false;
    a={r.clockHost.load(std::memory_order_relaxed),r.clockGeneration.load(std::memory_order_relaxed),
       unbits(r.clockFrameBits.load(std::memory_order_relaxed)),unbits(r.ticksPerFrameBits.load(std::memory_order_relaxed))};
    std::atomic_thread_fence(std::memory_order_acquire);
    return seq==r.clockSequence.load(std::memory_order_relaxed)&&a.host&&std::isfinite(a.ticks)&&a.ticks>0;
}
}

