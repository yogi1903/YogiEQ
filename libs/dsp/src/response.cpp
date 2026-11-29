#include <eq/dsp.hpp>
#include "filters.hpp"
#include <cmath>
#include <cstring>

namespace eq {
namespace {
double stereoDb(double l, double r) { return detail::decibels(std::hypot(l,r)*std::sqrt(0.5)); }
Channel irSide(bool swap,unsigned side) {
    return (side==0)!=swap ? Channel::Left : Channel::Right;
}
}
double responseDb(const Settings& s,double sampleRate,double frequency,Channel side) {
    detail::FilterBank bank(s,sampleRate);
    const auto magnitude=[&](unsigned c){
        double m=bank.magnitude(frequency,c);
        if(s.convolutionEnabled && s.impulse && !s.impulse->left.empty())
            m*=detail::amplitude(impulseResponseDb(*s.impulse,frequency,irSide(s.swapIR,c)));
        return m;
    };
    if(side==Channel::Both) return stereoDb(magnitude(0),magnitude(1));
    return detail::decibels(magnitude(side==Channel::Right));
}

std::vector<double> responseGridDb(const Settings& s,double rate,std::span<const double> frequencies,Channel side) {
    detail::FilterBank bank(s,rate);
    std::vector<double> output(frequencies.size());
    std::vector<double> irLeft,irRight;
    if(s.convolutionEnabled && s.impulse && !s.impulse->left.empty()) {
        if(side!=Channel::Right) irLeft=impulseResponseGridDb(*s.impulse,frequencies,irSide(s.swapIR,0));
        if(side!=Channel::Left) irRight=impulseResponseGridDb(*s.impulse,frequencies,irSide(s.swapIR,1));
    }
    for(std::size_t i=0;i<frequencies.size();i++) {
        const double f=frequencies[i];
        const double l=bank.magnitude(f,0)*(irLeft.empty()?1:detail::amplitude(irLeft[i]));
        const double r=bank.magnitude(f,1)*(irRight.empty()?1:detail::amplitude(irRight[i]));
        output[i]=side==Channel::Both?stereoDb(l,r):detail::decibels(side==Channel::Left?l:r);
    }
    return output;
}

bool copyBypass(std::span<const std::byte> in,std::span<std::byte> out) noexcept {
    if(in.size()>out.size()) return false;
    if(!in.empty()) std::memmove(out.data(),in.data(),in.size());
    return true;
}
} // namespace eq
