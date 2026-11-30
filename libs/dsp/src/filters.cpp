#include "filters.hpp"
#include <algorithm>
#include <complex>
#include <numbers>
#include <stdexcept>

namespace eq::detail {
double bounded(double value,double minimum,double maximum,double fallback) noexcept {
    return std::clamp(std::isfinite(value)?value:fallback,minimum,maximum);
}

double Biquad::magnitude(double omega) const noexcept {
    auto z=std::polar(1.0,-omega);
    return std::abs((b0+z*(b1+z*b2))/(1.0+z*(a1+z*a2)));
}

Biquad biquad(const Band& band,double rate) {
    const double f=bounded(band.frequency,1,rate*0.499,1000),q=bounded(band.q,0.05,100,1);
    const double omega=2*std::numbers::pi*f/rate, c=std::cos(omega);
    const double alpha=std::sin(omega)/(2*q);
    const double A=std::pow(10.0,bounded(band.gain,-60,60,0)/40);
    double b0=1,b1=0,b2=0,a0=1,a1=0,a2=0;
    switch(band.type) {
        case FilterType::Peak:
            b0=1+alpha*A; b1=-2*c; b2=1-alpha*A;
            a0=1+alpha/A; a1=-2*c; a2=1-alpha/A;
            break;
        case FilterType::LowShelf: {
            const double t=2*std::sqrt(A)*alpha;
            b0=A*((A+1)-(A-1)*c+t); b1=2*A*((A-1)-(A+1)*c); b2=A*((A+1)-(A-1)*c-t);
            a0=(A+1)+(A-1)*c+t; a1=-2*((A-1)+(A+1)*c); a2=(A+1)+(A-1)*c-t;
            break;
        }
        case FilterType::HighShelf: {
            const double t=2*std::sqrt(A)*alpha;
            b0=A*((A+1)+(A-1)*c+t); b1=-2*A*((A-1)+(A+1)*c); b2=A*((A+1)+(A-1)*c-t);
            a0=(A+1)-(A-1)*c+t; a1=2*((A-1)-(A+1)*c); a2=(A+1)-(A-1)*c-t;
            break;
        }
        case FilterType::LowPass:
            b0=(1-c)/2; b1=1-c; b2=b0;
            a0=1+alpha; a1=-2*c; a2=1-alpha;
            break;
        case FilterType::HighPass:
            b0=(1+c)/2; b1=-(1+c); b2=b0;
            a0=1+alpha; a1=-2*c; a2=1-alpha;
            break;
        case FilterType::Notch:
            b0=1; b1=-2*c; b2=1;
            a0=1+alpha; a1=-2*c; a2=1-alpha;
            break;
    }
    return {b0/a0,b1/a0,b2/a0,a1/a0,a2/a0};
}

FilterBank::FilterBank(const Settings& s,double rate):rate_(rate),gain_(amplitude(bounded(s.trimDb,-120,60,0))) {
    if(!std::isfinite(rate)||rate<8000||rate>768000) throw std::invalid_argument("Unsupported PCM rate");
    for(const Band& band:s.bands) {
        if(!band.enabled) continue;
        const auto section=biquad(band,rate);
        if(band.channel!=Channel::Right) sections_[0].push_back(section);
        if(band.channel!=Channel::Left) sections_[1].push_back(section);
    }
    // A shelf at each octave creates a near-linear slope in dB/octave. Omitting interior
    // shelves provides a flat midband. Normalize the tilt independently of all user filters.
    double slope=bounded(s.tiltDbOct,-6,6,0);
    if(slope==0) return;
    const double pivot=2*std::numbers::pi*1000/rate;
    for(double center=20*std::sqrt(2.0);center<20000 && center<rate*0.49;center*=2) {
        if(s.excludeMidrange && center>=150 && center<3500) continue;
        Biquad shelf=biquad({FilterType::HighShelf,Channel::Both,center,slope,0.6,true},rate);
        gain_/=shelf.magnitude(pivot);
        for(auto& sections:sections_) sections.push_back(shelf);
    }
}

void FilterBank::retainState(const FilterBank& previous) noexcept {
    for(unsigned side=0;side<sections_.size();side++) {
        auto& next=sections_[side];
        const auto& old=previous.sections_[side];
        for(std::size_t i=0;i<std::min(next.size(),old.size());i++) {
            auto& a=next[i];const auto& b=old[i];
            if(a.b0==b.b0 && a.b1==b.b1 && a.b2==b.b2 && a.a1==b.a1 && a.a2==b.a2) {
                a.z1=b.z1;a.z2=b.z2;
            }
        }
    }
}

void FilterBank::process(double& l,double& r) noexcept {
    l*=gain_; r*=gain_;
    for(auto& section:sections_[0]) l=section.run(l);
    for(auto& section:sections_[1]) r=section.run(r);
}

double FilterBank::magnitude(double f,unsigned side) const noexcept {
    double magnitude=gain_;
    const double radians=2*std::numbers::pi*std::clamp(f,0.0,rate_/2)/rate_;
    for(const auto& section:sections_[side]) magnitude*=section.magnitude(radians);
    return magnitude;
}
} // namespace eq::detail
