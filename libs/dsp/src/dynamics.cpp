#include "dynamics.hpp"
#include <algorithm>
#include <bit>
#include <cmath>
#include <numbers>

namespace eq::detail {
namespace {
double phaseIncrement(double frequency, unsigned rate) noexcept {
    return 2 * std::numbers::pi * bounded(frequency, 10, rate * .495, 1000) / rate;
}
}
ToneGenerator::ToneGenerator(const Tone& tone,unsigned rate)
    :rate_(rate),fadeFrames_(std::max(1u,rate/250)),phaseStep_(phaseIncrement(tone.frequency,rate)) {
    for(double& v:pinkRows_) {v=white(); pinkSum_+=v;}
    set(tone);
}

void ToneGenerator::set(const Tone& tone) noexcept {
    const double step=phaseIncrement(tone.frequency,rate_);
    // Glide between intermittent UI updates to suppress the audible sidebands of a pitch jump.
    phaseStep_.set(step,rate_*6/1000);
    const double level=amplitude(bounded(tone.levelDb,-120,0,-20));
    left_.set(tone.channel==Channel::Right?0:level,fadeFrames_);
    right_.set(tone.channel==Channel::Left?0:level,fadeFrames_);
    sourceMix_.set(tone.enabled?1:0,fadeFrames_);
    pinkMix_.set(tone.waveform==Waveform::Pink?1:0,fadeFrames_);
    bandLimited_=tone.bandwidthOct>0;
    if(bandLimited_) {
        const double width=std::exp2(bounded(tone.bandwidthOct,1.0/12,8,1));
        const double q=std::sqrt(width)/(width-1);
        const double alpha=std::sin(step)/(2*q),a0=1+alpha;
        // Retain the filter state across movement of the frequency control.
        bandpass_.b0=alpha/a0;
        bandpass_.b1=0;
        bandpass_.b2=-alpha/a0;
        bandpass_.a1=-2*std::cos(step)/a0;
        bandpass_.a2=(1-alpha)/a0;
    }
}

double ToneGenerator::white() noexcept {
    seed_^=seed_<<13; seed_^=seed_>>17; seed_^=seed_<<5;
    return static_cast<double>(seed_)/2147483648.0-1;
}

void ToneGenerator::process(double& l,double& r) noexcept {
    const double sourceMix=sourceMix_.next();
    const double leftGain=left_.next(),rightGain=right_.next(),pinkMix=pinkMix_.next();
    const double step=phaseStep_.next();
    if(sourceMix==0) return;
    double value=std::sin(phase_);
    phase_+=step;
    if(phase_>=2*std::numbers::pi) phase_-=2*std::numbers::pi;
    if(pinkMix>0) {
        auto row=std::min<int>(15,std::countr_zero(++counter_));
        pinkSum_-=pinkRows_[row]; pinkRows_[row]=white(); pinkSum_+=pinkRows_[row];
        double noise=(pinkSum_+white())/17.0;
        if(bandLimited_) noise=bandpass_.run(noise);
        value=std::lerp(value,noise,pinkMix);
    }
    l=std::lerp(l,value*leftGain,sourceMix);
    r=std::lerp(r,value*rightGain,sourceMix);
}

Headroom::Headroom(unsigned rate,bool enabled)
    :delayFrames_(enabled?std::max(1u,rate/1000):0),delay_(delayFrames_),
     peaks_(enabled?delayFrames_+3:0),release_(1-std::exp(-1.0/(rate*0.080))) {}

void Headroom::process(double& l,double& r) noexcept {
    if(!delayFrames_) return;
    const auto delayed=delay_.push(l,r);
    const double peak=std::max(std::abs(l),std::abs(r));
    // Monotone deque gives the maximum over the lookahead window in amortized O(1).
    if(frame_>=delayFrames_) {
        const auto oldest=frame_-delayFrames_;
        while(first_!=end_ && peaks_[first_].frame<oldest) first_=(first_+1)%peaks_.size();
    }
    while(first_!=end_) {
        const auto last=(end_+peaks_.size()-1)%peaks_.size();
        if(peaks_[last].value>peak) break;
        end_=last;
    }
    peaks_[end_]={frame_++,peak};
    end_=(end_+1)%peaks_.size();
    const double maximum=peaks_[first_].value;
    const double target=maximum>1?1/maximum:1;
    gain_=target<gain_?target:gain_+release_*(target-gain_);
    l=delayed[0]*gain_; r=delayed[1]*gain_;
}
} // namespace eq::detail
