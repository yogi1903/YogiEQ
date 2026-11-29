#include <eq/dsp.hpp>
#include "convolution.hpp"
#include "dynamics.hpp"
#include "filters.hpp"
#include "resampler.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace eq {
namespace {
Settings atRate(const Settings& original,unsigned rate) {
    Settings s=original;
    if(s.convolutionEnabled && s.impulse && !s.impulse->left.empty() && s.impulse->sampleRate!=rate) {
        s.impulse=std::make_shared<Impulse>(resampleImpulse(*s.impulse,rate));
    }
    return s;
}

unsigned alignment(const Settings& s) {
    return s.convolutionEnabled && s.impulse && !s.impulse->left.empty()?s.impulse->alignmentDelayFrames:0;
}

struct Branch {
    detail::FilterBank filters, fadingFilters;
    detail::Convolver convolution, fadingIR;
    detail::StereoDelay align;
    unsigned delay,fadeLength,remaining=0;
    bool fadeIR=false;
    Branch(const Settings& s,unsigned rate,unsigned extraDelay)
        :filters(s,rate),fadingFilters({},rate),convolution(s.convolutionEnabled?s.impulse.get():nullptr,s.swapIR),
         fadingIR(nullptr,false),align(extraDelay),delay(extraDelay),fadeLength(std::max(1u,rate/200)) {}
    void resume(Branch& old,bool sameIR) noexcept {
        filters.retainState(old.filters);
        std::swap(fadingFilters,old.filters);
        if(sameIR) std::swap(convolution,old.convolution);
        else std::swap(fadingIR,old.convolution);
        if(delay==old.delay) std::swap(align,old.align);
        fadeIR=!sameIR;
        remaining=fadeLength;
    }
    std::array<double,2> process(double l,double r) noexcept {
        double priorL=l,priorR=r;
        filters.process(l,r);
        if(remaining) {
            fadingFilters.process(priorL,priorR);
            const double wet=1-static_cast<double>(--remaining)/fadeLength;
            if(fadeIR) {
                fadingIR.process(priorL,priorR);
                convolution.process(l,r);
            }
            l=std::lerp(priorL,l,wet);r=std::lerp(priorR,r,wet);
            if(!fadeIR) convolution.process(l,r);
        } else convolution.process(l,r);
        return align.push(l,r);
    }
};

// Pink noise has equal power in equal log-frequency intervals. Integrate both preset
// transfer functions with A-weighted power, so Match also works while playback is idle.
double referenceMatch(const Settings& a,const Settings& b,unsigned rate) {
    constexpr unsigned bins=320;
    std::array<double,bins> frequencies{};
    const double ratio=std::min(20000.0,rate*0.495)/20.0;
    for(unsigned i=0;i<bins;i++) frequencies[i]=20*std::pow(ratio,(i+0.5)/bins);
    auto left=responseGridDb(a,rate,frequencies),right=responseGridDb(b,rate,frequencies);
    double pa=0,pb=0;
    for(unsigned i=0;i<bins;i++) {
        const double f2=frequencies[i]*frequencies[i];
        const double weight=12194.0*12194.0*f2*f2/((f2+20.6*20.6)*
            std::sqrt((f2+107.7*107.7)*(f2+737.9*737.9))*(f2+12194.0*12194.0));
        pa+=weight*weight*std::pow(10.0,left[i]/10);
        pb+=weight*weight*std::pow(10.0,right[i]/10);
    }
    if(!(pa>1e-20 && pb>1e-20)) return 0;
    return 10*std::log10(pa/pb);
}

std::size_t frameCapacity(std::size_t frames,unsigned inRate,unsigned outRate) noexcept {
    if(frames>(std::numeric_limits<std::size_t>::max()-inRate+1)/outRate)
        return std::numeric_limits<std::size_t>::max();
    return (frames*outRate+inRate-1)/inRate;
}
unsigned checkedRate(unsigned rate) {
    if(rate<8000||rate>768000) throw std::invalid_argument("PCM rate must be between 8 kHz and 768 kHz");
    return rate;
}
} // namespace

struct Engine::Impl {
    unsigned inRate,outRate,maxBlock,irDelay;
    Quality tier;
    Branch active,reference;
    detail::ToneGenerator tone;
    const std::shared_ptr<detail::Resampler> src;
    detail::Headroom headroom;
    double baseMatchDb,mix=0,fadeStep;
    detail::GainRamp compareGain,leftGain,rightGain,muteGate;
    unsigned clipHold=0,overHold=0,peakHold=0;
    double heldPeak=0;
    static_assert(std::atomic<double>::is_always_lock_free);
    static_assert(std::atomic<bool>::is_always_lock_free);
    std::atomic<double> matchValue{0},peak{-std::numeric_limits<double>::infinity()},attenuation{0};
    std::atomic<bool> clip{false},over{false};

    Impl(unsigned in,unsigned out,unsigned frames,Settings a,Settings b,Quality quality,const Impl* previous)
        :inRate(in),outRate(out),maxBlock(frames),irDelay(std::max(alignment(a),alignment(b))),tier(quality),
         active(a,in,irDelay-alignment(a)),reference(b,in,irDelay-alignment(b)),tone(a.tone,in),
         src(previous && previous->inRate==in && previous->outRate==out && previous->tier==quality
             ? previous->src : std::make_shared<detail::Resampler>(in,out,quality)),headroom(out,a.ahr),baseMatchDb(referenceMatch(a,b,in)),
         fadeStep(1.0/std::max(1.0,in*0.005)) {
        if(frames==0) throw std::invalid_argument("Maximum audio block size must be positive");
        levels(a.volumeDb,a.balance,a.mute,0,0);
        match(a.match,a.matchOffsetDb,0);
    }
    void levels(double volume,double balance,bool muted,unsigned fade,unsigned muteFade) noexcept {
        const double gain=detail::amplitude(detail::bounded(volume,-160,24,0));
        balance=detail::bounded(balance,-1,1,0);
        leftGain.set(gain*(1-std::max(0.,balance)),fade);
        rightGain.set(gain*(1+std::min(0.,balance)),fade);
        muteGate.set(muted?0.:1.,muteFade);
    }
    double estimateMatch(bool enabled,double offset) const noexcept {
        return detail::bounded((enabled?baseMatchDb:0)+detail::bounded(offset,-60,60,0),-120,120,0);
    }
    void match(bool enabled,double offset,unsigned fade) noexcept {
        const double db=estimateMatch(enabled,offset);
        compareGain.set(detail::amplitude(db),fade);
        matchValue.store(db,std::memory_order_relaxed);
    }
    void meterBlock(double maximum,bool wouldClip,std::size_t n) noexcept {
        // The hold is measured in played output frames, independent of UI poll rate.
        auto advance=[n](unsigned old){return old>n?static_cast<unsigned>(old-n):0u;};
        clipHold=maximum>1+2e-15?outRate/2:advance(clipHold);
        overHold=wouldClip?outRate/2:advance(overHold);
        peakHold=advance(peakHold);
        if(maximum>=heldPeak || !peakHold) {
            heldPeak=maximum;
            peakHold=outRate/4;
        }
        peak.store(heldPeak>0?20*std::log10(heldPeak):-std::numeric_limits<double>::infinity(),std::memory_order_relaxed);
        attenuation.store(-detail::decibels(headroom.gain()),std::memory_order_relaxed);
        clip.store(clipHold>0,std::memory_order_relaxed);
        over.store(overHold>0,std::memory_order_relaxed);
    }
};

Engine::Engine(unsigned in,unsigned out,unsigned frames,const Settings& a,const Settings& b,Quality q,const Engine* transportSource) {
    checkedRate(in); checkedRate(out);
    impl_=std::make_unique<Impl>(in,out,frames,atRate(a,in),atRate(b,in),q,transportSource?transportSource->impl_.get():nullptr);
}
Engine::~Engine()=default;
Engine::Engine(Engine&&) noexcept=default;
Engine& Engine::operator=(Engine&&) noexcept=default;

std::size_t Engine::outputCapacity(std::size_t n) const noexcept {
    return frameCapacity(n,impl_->inRate,impl_->outRate);
}
double Engine::latencyFrames() const noexcept {
    return impl_->src->latencyFrames()+impl_->headroom.latency()+static_cast<double>(impl_->irDelay)*impl_->outRate/impl_->inRate;
}
void Engine::setLevels(double volumeDb,double balance,bool mute) noexcept {
    impl_->levels(volumeDb,balance,mute,std::max(1u,impl_->outRate/200),std::max(1u,impl_->outRate/1000));
}
void Engine::setTone(const Tone& tone) noexcept { impl_->tone.set(tone); }
void Engine::setMatch(bool enabled,double offsetDb) noexcept {
    impl_->match(enabled,offsetDb,std::max(1u,impl_->inRate/200));
}
void Engine::continueFrom(Engine& previous,bool sameActiveIR,bool sameReferenceIR) noexcept {
    auto& next=*impl_;
    auto& old=*previous.impl_;
    if(&next==&old||next.inRate!=old.inRate||next.outRate!=old.outRate) return;
    if(next.tier==old.tier && next.src!=old.src) std::swap(*next.src,*old.src);
    if(next.headroom.latency()==old.headroom.latency()) std::swap(next.headroom,old.headroom);
    next.active.resume(old.active,sameActiveIR);
    next.reference.resume(old.reference,sameReferenceIR);
    std::swap(next.tone,old.tone);
    next.mix=old.mix;
    next.compareGain=old.compareGain;
    next.leftGain=old.leftGain;next.rightGain=old.rightGain;next.muteGate=old.muteGate;
}
double Engine::estimateMatchDb(bool enabled,double offset) const noexcept {return impl_->estimateMatch(enabled,offset);}
double Engine::matchDb() const noexcept { return impl_->matchValue.load(std::memory_order_relaxed); }

Meter Engine::meter() const noexcept {
    using std::memory_order_relaxed;
    return {impl_->peak.load(memory_order_relaxed),impl_->attenuation.load(memory_order_relaxed),
            impl_->clip.load(memory_order_relaxed),impl_->over.load(memory_order_relaxed)};
}

std::size_t Engine::process(std::span<const double> in,std::span<double> out,bool compare) noexcept {
    auto& p=*impl_;
    const auto frames=in.size()/2;
    if(in.size()%2||out.size()%2||frames>p.maxBlock||out.size()/2<outputCapacity(frames)) return 0;
    std::size_t emitted=0;
    double maximum=0;
    bool wouldClip=false;
    for(std::size_t i=0;i<frames;i++) {
        double l=std::isfinite(in[2*i])?in[2*i]:0,r=std::isfinite(in[2*i+1])?in[2*i+1]:0;
        p.tone.process(l,r);
        const auto a=p.active.process(l,r),b=p.reference.process(l,r);
        p.mix=compare?std::min(1.0,p.mix+p.fadeStep):std::max(0.0,p.mix-p.fadeStep);
        const double comparisonGain=p.compareGain.next();
        l=a[0]*(1-p.mix)+b[0]*p.mix*comparisonGain;
        r=a[1]*(1-p.mix)+b[1]*p.mix*comparisonGain;
        double* dest=out.data()+2*emitted;
        const auto written=p.src->push(l,r,dest,out.size()/2-emitted);
        for(std::size_t j=0;j<written;j++) {
            double& left=dest[2*j]; double& right=dest[2*j+1];
            const double gate=p.muteGate.next();
            left*=p.leftGain.next()*gate;
            right*=p.rightGain.next()*gate;
            wouldClip|=std::abs(left)>1 || std::abs(right)>1;
            p.headroom.process(left,right);
            maximum=std::max({maximum,std::abs(left),std::abs(right)});
        }
        emitted+=written;
    }
    if (emitted) p.meterBlock(maximum,wouldClip,emitted);
    return emitted;
}
} // namespace eq
