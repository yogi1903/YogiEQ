#include "resampler.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdlib>
#include <iostream>
#include <numbers>
#include <vector>

using eq::detail::Resampler;
constexpr double pi = std::numbers::pi_v<double>;

static void require(bool ok, const char* message) {
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

static void tone(unsigned rate, unsigned out, eq::Quality quality) {
    Resampler src(rate, out, quality);
    std::array<double, 256> frame{};
    std::vector<double> result;
    for (unsigned i = 0; i < rate / 3; ++i) {
        const double sample = 0.5 * std::sin(2 * pi * 3000 * i / rate);
        auto count = src.push(sample, 0, frame.data(), frame.size() / 2);
        for (std::size_t j = 0; j < count; ++j) {
            require(frame[j * 2 + 1] == 0, "right channel isolation");
            result.push_back(frame[j * 2]);
        }
    }
    require(result.size() == (std::uint64_t(rate / 3) * out + rate - 1) / rate, "rational frame clock");
    const std::size_t count = out / 10;
    std::complex<double> fundamental{}, image{};
    for (std::size_t i = 0; i < count; ++i) {
        const double value = result[result.size() - count + i];
        fundamental += value * std::polar(1.0, -2 * pi * 3000 * i / out);
        image += value * std::polar(1.0, -2 * pi * (rate - 3000) * i / out);
    }
    require(std::abs(2 * std::abs(fundamental) / count - 0.5) < 1e-4, "passband amplitude");
    require(2 * std::abs(image) / count < 1e-5, "first image suppressed");
}

int main() {
    Resampler identity(44100, 44100, eq::Quality::Ultimate);
    double output[256]{};
    require(identity.push(0.875, -0.625, output, 1) == 1 && output[0] == 0.875 && output[1] == -0.625, "unity route");
    require(identity.latencyFrames() == 0, "unity delay");
    tone(44100, 48000, eq::Quality::LowLatency);
    tone(48000, 96000, eq::Quality::HQ);
    tone(44100, 768000, eq::Quality::LowLatency);

    Resampler hq(48000, 96000, eq::Quality::HQ);
    double peak = 0;
    std::size_t peakFrame = 0;
    for (unsigned i = 0; i < 2600; ++i) {
        require(hq.push(i == 0 ? 1 : 0, 0, output, 128) == 2, "integer frame clock");
        for (unsigned j = 0; j < 2; ++j) {
            if (output[2*j] > peak) { peak = output[2*j]; peakFrame = 2*i+j; }
        }
    }
    require(std::abs(double(peakFrame) - hq.latencyFrames()) <= 0.51, "linear-phase latency");
    require(std::abs(hq.latencyFrames() - (3776.0-1)/2) < 1e-7, "HQ reconstruction length");

    Resampler reconstruction(48000,768000,eq::Quality::Reconstruction);
    Resampler low(48000,768000,eq::Quality::LowLatency);
    std::array<double,1088> symmetrical{};
    for (std::size_t i=0;i<symmetrical.size()/16;i++) {
        auto n=reconstruction.push(i==0?1:0,0,output,128);
        require(n==16,"reconstruction clocks sixteen phases");
        for (unsigned j=0;j<n;j++) symmetrical[16*i+j]=output[2*j];
    }
    for (std::size_t i=0;i<symmetrical.size()/2;i++)
        require(std::abs(symmetrical[i]-symmetrical[1087-i])<1e-11,"short reconstruction has symmetric linear phase");
    require(std::abs(reconstruction.latencyFrames()-543.5)<1e-9,"short linear reconstruction group delay");
    require(low.latencyFrames()<76.8 && low.latencyFrames()>0,"reference low-delay 1 kHz group delay under 0.1 ms at 48 to 768 kHz");
    tone(48000,96000,eq::Quality::Reconstruction);

    Resampler large(8000, 768000, eq::Quality::Performance);
    const auto middle = static_cast<std::size_t>(std::round(large.latencyFrames()));
    std::vector<double> center;
    for (std::size_t i = 0; 96*i < middle + 128; ++i) {
        const auto n = large.push(i == 0 ? 1 : 0, 0, output, 128);
        require(n == 96, "production-rate long FIR clock");
        for (std::size_t j = 0; j < n; ++j) {
            const auto at = 96*i+j;
            if (at + 100 >= middle && at <= middle + 100) center.push_back(output[2*j]);
            require(std::abs(output[2*j+1]) < 1e-10, "FFT channel separation");
        }
    }
    auto max = std::max_element(center.begin(), center.end());
    require(std::distance(center.begin(), max) >= 98 && std::distance(center.begin(), max) <= 101 && *max > 0.85, "long FIR impulse shape and reported latency");
    // Exercise the actual largest design at release rates, including preparation
    // of its FFT partitions. This also catches accidental short-kernel fallback.
    {
        Resampler ultimate(48000, 768000, eq::Quality::Ultimate);
        require(ultimate.latencyFrames() >= (7340032.0 - 1) / 2, "Ultimate prototype delay");
        require(ultimate.push(0.25, -0.5, output, 128) == 16, "Ultimate output clock");
    }

    Resampler down(96000, 44100, eq::Quality::HQ);
    double passPower = 0, rejectPower = 0;
    std::size_t downCount = 0, steady = 0;
    for (unsigned i = 0; i < 96000; ++i) {
        const auto n = down.push(std::sin(2*pi*1000*i/96000), std::sin(2*pi*30000*i/96000), output, 1);
        downCount += n;
        if (n && i >= 48000) { passPower += output[0]*output[0]; rejectPower += output[1]*output[1]; ++steady; }
    }
    require(downCount == 44100, "shared-rate downsampling frame count");
    require(std::abs(std::sqrt(2*passPower/steady)-1) < 1e-4 && std::sqrt(2*rejectPower/steady) < 1e-5, "anti-alias filtering before decimation");

    bool refused = false;
    try { Resampler invalid(96000, 4000, eq::Quality::HQ); } catch (const std::exception&) { refused = true; }
    require(refused, "invalid sample clock");
    std::cout << "resampler tests passed\n";
}
