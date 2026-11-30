#pragma once
#include <eq/dsp.hpp>
#include "filters.hpp"
#include <array>
#include <cstdint>
#include <vector>

namespace eq::detail {
class GainRamp {
public:
    explicit GainRamp(double initial=0) noexcept : current_(initial),target_(initial) {}
    void set(double target, unsigned frames) noexcept {
        if (target==target_) return;
        target_=target;
        remaining_=frames;
        if (!frames) current_=target;
        else step_=(target-current_)/frames;
    }
    double next() noexcept {
        if (remaining_) {
            current_+=step_;
            if (!--remaining_) current_=target_;
        }
        return current_;
    }
private:
    double current_,target_,step_=0;
    unsigned remaining_=0;
};

class ToneGenerator {
public:
    ToneGenerator(const Tone&,unsigned rate);
    void set(const Tone&) noexcept;
    void process(double& l,double& r) noexcept;
private:
    double white() noexcept;
    unsigned rate_,fadeFrames_;
    double phase_=0;
    GainRamp phaseStep_,sourceMix_,left_,right_,pinkMix_;
    bool bandLimited_=false;
    Biquad bandpass_;
    std::array<double,16> pinkRows_{};
    double pinkSum_=0;
    std::uint32_t seed_=0xa6c59631u,counter_=0;
};

class StereoDelay {
public:
    explicit StereoDelay(std::size_t frames):samples_(frames){}
    std::array<double,2> push(double l,double r) noexcept {
        if(samples_.empty()) return {l,r};
        auto old=samples_[position_]; samples_[position_]={l,r};
        if(++position_==samples_.size()) position_=0;
        return old;
    }
private:
    std::vector<std::array<double,2>> samples_;
    std::size_t position_=0;
};

class Headroom {
public:
    Headroom(unsigned rate,bool enabled);
    void process(double& l,double& r) noexcept;
    unsigned latency() const noexcept { return delayFrames_; }
    double gain() const noexcept { return gain_; }
private:
    struct Peak { std::uint64_t frame=0; double value=0; };
    unsigned delayFrames_;
    StereoDelay delay_;
    std::vector<Peak> peaks_;
    std::size_t first_=0,end_=0;
    std::uint64_t frame_=0;
    double gain_=1,release_;
};
} // namespace eq::detail
