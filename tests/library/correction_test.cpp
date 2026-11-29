#include "eq/Library.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <complex>
#include <numbers>
#include <iostream>
using namespace eq::library;
#define CHECK(x) do { if (!(x)) { std::cerr << __LINE__ << ": " << #x << '\n'; return 1; } } while (false)
int main(int argc,char** argv) {
    QCoreApplication app(argc,argv);QTemporaryDir data;Library lib(data.path());
    auto measured=lib.parseMeasurement("20,8\n300,8\n500,0\n1000,0\n20000,0\n");
    auto target=lib.parseMeasurement("20,0\n20000,0\n");
    auto ir=lib.fitConvolution(measured,target,48000);
    auto mag=[&](double hz){
        std::complex<double> sum(0);
        for(int i=0;i<ir.size();i++)sum+=ir[i]*std::polar(1.,-2*std::numbers::pi*hz*i/48000.);
        return 20*std::log10(std::abs(sum));
    };
    CHECK(std::abs(mag(125)+8.)<.15);
    CHECK(std::abs(mag(2000))<.02);
    auto bands=lib.fitParametric(measured,target,{{"maxBands",4},{"maxHz",1000}});
    CHECK(!bands.empty()&&bands.size()<=4); for(auto v:bands)CHECK(v.toMap()["frequency"].toDouble()<=1000.);
    auto targets=lib.availableTargets();auto bounds=targets[0].toMap();auto low=bounds["lower"].toList(),high=bounds["upper"].toList(),center=bounds["points"].toList();
    for(int i=0;i<center.size();i++)CHECK(std::abs((low[i].toMap()["db"].toDouble()+high[i].toMap()["db"].toDouble())*.5-center[i].toMap()["db"].toDouble())<1.e-10);
    CHECK(lib.prepareMeasurement(measured,{{"rig","B&K 5128"},{"form","Headphone"}})["compensationApplied"].toBool());
    CHECK(!lib.prepareMeasurement(measured,{{"rig","B&K 5128"},{"preCompensated",true}})["compensationApplied"].toBool());
    CHECK(lib.prepareMeasurement(measured,{{"rig","Clone KB006x + 711"},{"form","Headphone"}})["compensationApplied"].toBool());
    return 0;
}
