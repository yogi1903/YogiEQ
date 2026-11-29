#pragma once
// Linux ALSA endpoint bridge. One producer and one DAC-driven consumer per login.
// Open/prepare/close run off the audio thread. Transfer uses only lock-free atomics and memcpy.
#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <new>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

namespace yogi::linux_audio {
struct Stream {
    bool active=false,exclusive=false;
    std::uint32_t rate=0;
    std::uint16_t bits=0,validBits=0;
    bool floatingPoint=false;
    std::uint64_t generation=0;
};
inline constexpr std::size_t capacityFrames=65536;
namespace bridge {
using U64=std::atomic<std::uint64_t>;
static_assert(U64::is_always_lock_free);
constexpr std::uint64_t signature=0x3151474e49525159ull;
enum State:unsigned { Empty,Prepared,Playing,Ended };
struct Bank {
    alignas(64) U64 written{0},consumed{0},format{0},rate{0},state{Empty};
    alignas(64) unsigned char samples[capacityFrames*16];
};
struct Shared {
    std::uint64_t magic=signature;
    alignas(64) U64 epoch{0},reading{0};
    Bank banks[2];
};
inline bool supported(const Stream& s) noexcept {
    return s.rate>=8000 && s.rate<=768000 && s.validBits>0 && s.validBits<=s.bits &&
        (s.floatingPoint ? (s.bits==32 || s.bits==64) && s.validBits==s.bits
                         : (s.bits==16 || s.bits==24 || s.bits==32));
}
inline std::uint64_t format(const Stream& s) noexcept {
    return std::uint64_t(s.bits)|(std::uint64_t(s.validBits)<<8)|(std::uint64_t(s.floatingPoint)<<16)|
           (std::uint64_t(s.exclusive)<<17);
}
inline Stream unpack(std::uint64_t f,std::uint64_t rate,std::uint64_t epoch,bool active) noexcept {
    return {active,bool((f>>17)&1),std::uint32_t(rate),std::uint16_t(f&255),std::uint16_t((f>>8)&255),
            bool((f>>16)&1),epoch};
}
class Mapping {
protected:
    int fd_=-1;
    Shared* ring_=nullptr;
    bool openRole(int role) noexcept {
        const char* path=std::getenv("XDG_RUNTIME_DIR");
        char fallback[64];
        if(!path||!*path){
            std::snprintf(fallback,sizeof(fallback),"/run/user/%lu",static_cast<unsigned long>(geteuid()));
            path=fallback;
        }
        if(path[0]!='/') {errno=ENOENT;return false;}
        int dir=::open(path,O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC|O_RDONLY);
        if(dir<0) return false;
        struct stat st{};
        if(fstat(dir,&st)<0 || st.st_uid!=geteuid() || (st.st_mode&0077)) {
            ::close(dir);errno=EACCES;return false;
        }
        int fd=openat(dir,"yogieq-input-v1",O_RDWR|O_CREAT|O_NOFOLLOW|O_CLOEXEC,0600);
        ::close(dir);
        if(fd<0) return false;
        auto fail=[&](int e){::close(fd);errno=e;return false;};
        // flock serializes initialization only; OFD byte locks own the two independent roles.
        if(flock(fd,LOCK_EX)<0 || fstat(fd,&st)<0) return fail(errno);
        if(!S_ISREG(st.st_mode)||st.st_uid!=geteuid()||(st.st_mode&0077)||st.st_nlink!=1) return fail(EACCES);
        bool fresh=st.st_size==0;
        if(fresh && ftruncate(fd,sizeof(Shared))<0) return fail(errno);
        if(!fresh && st.st_size!=sizeof(Shared)) return fail(EPROTO);
        struct flock lk{};lk.l_type=F_WRLCK;lk.l_whence=SEEK_SET;lk.l_start=role;lk.l_len=1;
        if(fcntl(fd,F_OFD_SETLK,&lk)<0) return fail(EBUSY);
        void* ptr=mmap(nullptr,sizeof(Shared),PROT_READ|PROT_WRITE,MAP_SHARED|MAP_POPULATE,fd,0);
        if(ptr==MAP_FAILED) return fail(errno);
        auto* shared=static_cast<Shared*>(ptr);
        // Recover a creator killed after ftruncate and before header initialization.
        if(fresh || !shared->magic) ::new(shared) Shared{};
        if(shared->magic!=signature){munmap(ptr,sizeof(Shared));return fail(EPROTO);}
        flock(fd,LOCK_UN);fd_=fd;ring_=shared;return true;
    }
    bool ownsOtherRole(int role) const noexcept {
        if(fd_<0) return false;
        struct flock lk{};lk.l_type=F_WRLCK;lk.l_whence=SEEK_SET;lk.l_start=role;lk.l_len=1;
        return fcntl(fd_,F_OFD_GETLK,&lk)==0&&lk.l_type!=F_UNLCK;
    }
    void unmap() noexcept {
        if(ring_) {munmap(ring_,sizeof(Shared));ring_=nullptr;}
        if(fd_>=0){::close(fd_);fd_=-1;}
    }
    Mapping()=default;
    Mapping(const Mapping&)=delete;
    Mapping& operator=(const Mapping&)=delete;
    ~Mapping(){unmap();}
};
}

class Reader:private bridge::Mapping {
    mutable std::uint64_t observed_=0,lastWrite_=0;
    mutable unsigned stalledPolls_=0;
    mutable bool writerPresent_=true;
public:
    bool open() noexcept {
        if(ring_) return true;
        if(!openRole(1)) return false;
        // If a previous reader died mid-copy, its OFD lock has already been released.
        ring_->reading.store(0);observed_=0;return true;
    }
    void close() noexcept {if(ring_)ring_->reading.store(0);observed_=0;unmap();}
    ~Reader(){close();}
    Stream stream() const noexcept {
        if(!ring_) return {};
        for(unsigned attempt=0;attempt<2;attempt++){
            const auto epoch=ring_->epoch.load();
            if(!epoch) return {};
            const auto& b=ring_->banks[epoch&1];
            auto s=bridge::unpack(b.format.load(),b.rate.load(),epoch,b.state.load()==bridge::Playing);
            if(epoch==ring_->epoch.load()){
                if(!bridge::supported(s)){observed_=0;return {};}
                const auto written=b.written.load(std::memory_order_relaxed);
                if(observed_!=epoch || lastWrite_!=written){
                    lastWrite_=written;stalledPolls_=0;writerPresent_=true;
                } else if(s.active && ++stalledPolls_>=32) {
                    // Only probe an idle writer. Its OFD reservation is released on process death.
                    writerPresent_=ownsOtherRole(2);stalledPolls_=0;
                }
                observed_=epoch;
                s.active=s.active && writerPresent_;
                return s;
            }
        }
        return {};
    }
    std::size_t available() const noexcept {
        if(!ring_ || !observed_ || ring_->epoch.load()!=observed_) return 0;
        const auto& b=ring_->banks[observed_&1];
        if(b.state.load()<bridge::Playing) return 0;
        const auto rd=b.consumed.load(),wr=b.written.load();
        return wr>=rd?std::min<std::uint64_t>(wr-rd,capacityFrames):0;
    }
    std::size_t read(void* output,std::size_t frames) noexcept {
        if(!ring_||!observed_||!output||!frames) return 0;
        const auto bank=observed_&1;
        ring_->reading.store(bank+1);
        auto& b=ring_->banks[bank];
        const auto n=std::min(frames,available());
        if(n) {
            const auto rd=b.consumed.load(std::memory_order_relaxed);
            const auto bits=b.format.load()&255;
            if(bits!=16 && bits!=24 && bits!=32 && bits!=64) {ring_->reading.store(0);return 0;}
            const auto stride=bits/8*2;
            const auto offset=rd%capacityFrames,first=std::min<std::size_t>(n,capacityFrames-offset);
            std::memcpy(output,b.samples+offset*stride,first*stride);
            std::memcpy(static_cast<unsigned char*>(output)+first*stride,b.samples,(n-first)*stride);
            b.consumed.store(rd+n,std::memory_order_release);
        }
        ring_->reading.store(0);return n;
    }
};

class Writer:private bridge::Mapping {
    bridge::Bank* bank_=nullptr;
    std::size_t stride_=0;
    std::uint64_t finalPosition_=0;
public:
    bool prepare(Stream s) noexcept {
        if(!bridge::supported(s)){errno=EINVAL;return false;}
        if(!ring_&&!openRole(2)) return false;
        const auto previous=ring_->epoch.load();
        const auto next=previous+1;
        if(ring_->reading.load()==(next&1)+1){errno=EAGAIN;return false;}
        if(previous && !bank_) {
            auto& old=ring_->banks[previous&1];
            if(old.state.load()==bridge::Ended && old.written.load()>old.consumed.load() && ownsOtherRole(1)){
                unmap();errno=EBUSY;return false;
            }
        }
        bank_=&ring_->banks[next&1];
        bank_->state.store(bridge::Prepared);bank_->consumed.store(0);bank_->written.store(0);
        bank_->rate.store(s.rate);bank_->format.store(bridge::format(s));
        stride_=2*(s.bits/8);finalPosition_=0;
        ring_->epoch.store(next);return true;
    }
    bool ready() const noexcept {return bank_!=nullptr;}
    bool hasReader() const noexcept {return ownsOtherRole(1);}
    void start() noexcept {if(bank_)bank_->state.store(bridge::Playing);}
    std::size_t pending() const noexcept {
        if(!bank_)return 0;
        const auto wr=bank_->written.load(),rd=bank_->consumed.load();
        return wr>=rd?std::min<std::uint64_t>(wr-rd,capacityFrames):0;
    }
    std::uint64_t consumed() const noexcept {return bank_?bank_->consumed.load():finalPosition_;}
    std::size_t write(const void* input,std::size_t frames) noexcept {
        if(!bank_||!input)return 0;
        const auto n=std::min(frames,capacityFrames-pending());
        const auto wr=bank_->written.load(std::memory_order_relaxed),offset=wr%capacityFrames;
        const auto first=std::min<std::size_t>(n,capacityFrames-offset);
        std::memcpy(bank_->samples+offset*stride_,input,first*stride_);
        std::memcpy(bank_->samples,static_cast<const unsigned char*>(input)+first*stride_,(n-first)*stride_);
        bank_->written.store(wr+n,std::memory_order_release);return n;
    }
    void finish(bool discard=false) noexcept {
        if(bank_){
            finalPosition_=bank_->consumed.load();
            bank_->state.store(discard?bridge::Empty:bridge::Ended);bank_=nullptr;
        }
        unmap();
    }
    ~Writer(){finish();}
};
} // namespace yogi::linux_audio
