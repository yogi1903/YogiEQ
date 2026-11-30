#include <eq/dsp.hpp>
#include "fft.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <numbers>
#include <stdexcept>
#include <vector>

namespace {
thread_local bool forbidAllocations=false;
void require(bool result,const char* message) {
    if (!result) { std::fprintf(stderr,"%s\n",message); std::exit(1); }
}

void checkHighSweepArtifacts() {
    constexpr unsigned rate = 48000, blockFrames = 512, window = 32768;
    eq::Settings settings;
    settings.tone.enabled = true;
    settings.tone.frequency = 17700;
    eq::Engine engine(rate, rate, blockFrames, settings);
    const std::array<double, 2 * blockFrames> silence{};
    std::array<double, 2 * blockFrames> result{};
    std::vector<std::complex<double>> spectrum(window);
    for (unsigned pass = 0; pass <= window / blockFrames; ++pass) {
        settings.tone.frequency = pass % 2 ? 19800 : 17700;
        forbidAllocations = true;
        engine.setTone(settings.tone);
        engine.process(silence, result);
        forbidAllocations = false;
        if (!pass)
            continue;
        for (unsigned i = 0; i < blockFrames; ++i) {
            const auto at = (pass - 1) * blockFrames + i;
            const double hann = .5 - .5 * std::cos(2 * std::numbers::pi * at / (window - 1));
            spectrum[at] = result[2 * i] * hann;
        }
    }
    eq::detail::fft(spectrum, false);
    double lowPower = 0, signalPower = 0;
    for (unsigned i = 0; i <= window / 2; ++i) {
        const double power = std::norm(spectrum[i]);
        signalPower += power;
        if (i < 10000. * window / rate)
            lowPower += power;
    }
    require(signalPower > 0 && lowPower / signalPower < 1.e-8,
            "fast treble sweeps suppress audible low-frequency pitch-change artifacts below -80 dBc");
}
}
void* operator new(std::size_t n) {
    if (forbidAllocations) std::abort();
    if (auto p=std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p,std::size_t) noexcept { std::free(p); }

int main() {
    checkHighSweepArtifacts();
    constexpr unsigned rate=48000, frames=256;
    eq::Settings s;
    s.bands.push_back({eq::FilterType::Peak,eq::Channel::Left,1000,6.0,1.0,true});
    require(std::abs(eq::responseDb(s,rate,1000,eq::Channel::Left)-6)<1e-7,"PEQ response");
    require(std::abs(eq::responseDb(s,rate,1000,eq::Channel::Right))<1e-10,"independent channel");
    std::array<double,frames*2> input{},output{};
    eq::Engine engine(rate,rate,frames,s);
    for(unsigned block=0;block<24;block++){
        for(unsigned i=0;i<frames;i++) input[2*i]=input[2*i+1]=0.1*std::sin(2*std::numbers::pi*1000*(i+block*frames)/rate);
        forbidAllocations=true;
        auto n=engine.process(input,output);
        forbidAllocations=false;
        require(n==frames,"frame preservation");
    }
    double leftPower=0,rightPower=0;
    for(unsigned i=0;i<frames;i++){ leftPower+=output[2*i]*output[2*i]; rightPower+=output[2*i+1]*output[2*i+1]; }
    require(std::abs(10*std::log10(leftPower/rightPower)-6)<1e-5,"rendered response agrees with graph");

    eq::Settings flat,reference; reference.trimDb=6;
    flat.match=true;
    eq::Engine matched(rate,rate,frames,flat,reference);
    require(std::abs(matched.matchDb()+6)<0.001,"idle A-weighted reference matching");
    input.fill(0.1);
    for(bool held:{false,true,true,false}) {
        matched.process(input,output,held);
        require(std::abs(output.back()-0.1)<1e-8,"held compare level and return");
    }
    flat.match=false;
    eq::Engine compare(rate,rate,frames,flat,reference);
    compare.process(input,output,true);
    require(std::abs(output.back()-0.1*std::pow(10.0,6.0/20.0))<1e-8,"unmatched B trim");
    compare.process(input,output,false);
    require(std::abs(output.back()-0.1)<1e-8,"A restored");

    flat.tiltDbOct=1;
    double lo=eq::responseDb(flat,rate,40),hi=eq::responseDb(flat,rate,15000);
    require(lo < -2 && hi > 2,"whole-range tilt");
    flat.excludeMidrange=true;
    require(std::abs(eq::responseDb(flat,rate,1000))<0.15,"midrange tilt pivot");
    flat={};flat.tone.enabled=true;flat.tone.frequency=1000;flat.tone.levelDb=-20;flat.tone.channel=eq::Channel::Left;
    eq::Engine tone(rate,rate,frames,flat); input.fill(0);tone.process(input,output);
    double maximum=0;
    for(unsigned i=0;i<frames;i++){maximum=std::max(maximum,std::abs(output[2*i]));require(output[2*i+1]==0,"tone channel isolation");}
    require(std::abs(maximum-0.1)<0.002,"tone amplitude");

    flat={};flat.ahr=true;
    eq::Engine limited(rate,rate,frames,flat);
    input.fill(0);input[0]=2.0;input[1]=1.0;
    limited.process(input,output);
    auto delay=static_cast<size_t>(limited.latencyFrames());
    require(delay<frames && std::abs(output[2*delay]-1)<1e-12 && std::abs(output[2*delay+1]-.5)<1e-12,"first stereo peak protected");
    require(limited.meter().wouldClip && !limited.meter().clipped,"protected clipping meter");
    flat.ahr=false;
    eq::Engine unlimited(rate,rate,frames,flat);unlimited.process(input,output);
    require(unlimited.meter().clipped,"unprotected clip meter");
    flat.mute=true;eq::Engine muted(rate,rate,frames,flat);muted.process(input,output);
    require(std::all_of(output.begin(),output.end(),[](double x){return x==0;}),"mute");
    std::array<std::byte,17> raw{},copied{};
    for(unsigned i=0;i<raw.size();i++) raw[i]=std::byte(i*11);
    require(eq::copyBypass(raw,copied)&&raw==copied,"exact raw bypass");
    require(!eq::copyBypass(raw,std::span(copied).first(8)),"bypass capacity");
    std::array<double,4> tooSmall{};
    require(muted.process(input,tooSmall)==0,"reject insufficient space");
    eq::Engine controls(rate,rate,frames,eq::Settings{},reference);
    input.fill(0.1);
    forbidAllocations=true;
    controls.setLevels(-6,1,false);
    controls.process(input,output);
    forbidAllocations=false;
    require(output.front()>0.09 && output[0] < 0.1 && output[2*frames-2]==0, "level and balance ramp");
    require(std::abs(output.back()-.1*std::pow(10.,-6./20))<1e-12, "live master volume");
    controls.setLevels(-6,1,true);
    controls.process(input,output);
    require(output[1]>0 && output[2*64+1]==0, "fast mute ramp");
    controls.setLevels(0,0,false);
    controls.setMatch(true,1.0);
    require(std::abs(controls.matchDb()+5)<1e-7, "match estimate prepared while disabled");
    controls.process(input,output,true);
    require(std::abs(output.back()-.1*std::pow(10.,1./20))<1e-10, "live match offset");
    controls.setMatch(false,0);
    controls.process(input,output,true);
    require(std::abs(output.back()-.1*std::pow(10.,6./20))<1e-10, "disable match during playback");

    eq::Tone controlTone;
    controlTone.enabled=true;controlTone.levelDb=-12;controlTone.frequency=986;
    flat={};flat.tone=controlTone;
    eq::Engine sweep(rate,rate,frames,flat), fixed(rate,rate,frames,flat);
    input.fill(0);
    sweep.process(input,output);fixed.process(input,output);
    controlTone.frequency=2171;
    forbidAllocations=true;
    sweep.setTone(controlTone);
    std::array<double,frames*2> fixedOut{};
    sweep.process(input,output);fixed.process(input,fixedOut);
    forbidAllocations=false;
    require(std::abs(output[0]-fixedOut[0])<1e-12 && std::abs(output[128]-fixedOut[128])>.001,
            "changing tone frequency preserves phase and begins the glide in the current block");
    controlTone.enabled=false;
    sweep.setTone(controlTone);
    input.fill(.2);sweep.process(input,output);
    require(output.back()==.2, "generator fades back to programme audio");
    input.fill(0);
    for(unsigned i=0;i<10;i++) unlimited.process(input,output);
    require(unlimited.meter().clipped && unlimited.meter().wouldClip && unlimited.meter().peakDbfs>5.9,
            "meter holds transient beyond UI poll");
    for(unsigned i=0;i<100;i++) unlimited.process(input,output);
    require(!unlimited.meter().clipped && !unlimited.meter().wouldClip, "clipping hold times out");
    eq::Settings bass;
    bass.bands.push_back({eq::FilterType::Peak,eq::Channel::Both,20,12,8,true});
    eq::Engine original(rate,rate,frames,bass),continuous(rate,rate,frames,bass),replacement(rate,rate,frames,bass);
    std::array<double,frames*2> controlOut{};
    for(unsigned n=0;n<32;n++) {
        for(unsigned i=0;i<frames;i++) input[2*i]=input[2*i+1]=.1*std::sin(2*std::numbers::pi*20*(n*frames+i)/rate);
        original.process(input,output);continuous.process(input,controlOut);
    }
    replacement.continueFrom(original,true,true);
    input.fill(0);
    forbidAllocations=true;
    replacement.process(input,output);continuous.process(input,controlOut);
    forbidAllocations=false;
    for(std::size_t i=0;i<output.size();i++) require(std::abs(output[i]-controlOut[i])<1e-9,"retain unchanged low-frequency histories on graph replacement");

    return 0;
}
