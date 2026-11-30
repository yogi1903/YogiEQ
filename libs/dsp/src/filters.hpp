#pragma once
#include <eq/dsp.hpp>
#include <array>
#include <cmath>
#include <vector>

namespace eq::detail {
double bounded(double value, double minimum, double maximum, double fallback) noexcept;
inline double amplitude(double db) noexcept {return std::pow(10.0,db/20.0);}
inline double decibels(double magnitude) noexcept {return 20.0*std::log10(std::max(magnitude,1e-15));}

struct Biquad {
    double b0=1,b1=0,b2=0,a1=0,a2=0;
    double z1=0,z2=0;
    double run(double x) noexcept {
        double y=b0*x+z1;
        z1=b1*x-a1*y+z2;
        z2=b2*x-a2*y;
        // Avoid denormal tails on hosts without FTZ.
        if(std::abs(z1)<1e-300) z1=0;
        if(std::abs(z2)<1e-300) z2=0;
        return y;
    }
    double magnitude(double radians) const noexcept;
};
Biquad biquad(const Band& band,double sampleRate);

class FilterBank {
public:
    FilterBank(const Settings&,double sampleRate);
    void retainState(const FilterBank& previous) noexcept;
    void process(double& l,double& r) noexcept;
    double magnitude(double frequency,unsigned side) const noexcept;
private:
    double rate_,gain_;
    std::array<std::vector<Biquad>,2> sections_;
};
} // namespace eq::detail
