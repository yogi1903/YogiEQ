#include "../../apps/audio-host/processor.hpp"
#include "config.hpp"
#include <algorithm>
#include <atomic>
#include <new>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <cstring>
#include <thread>
#include <chrono>

thread_local bool onAudioThread = false;
void* operator new(std::size_t n) {
    if (onAudioThread)
        std::abort();
    if (void* result = std::malloc(n ? n : 1))
        return result;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept {
    if (onAudioThread)
        std::abort();
    std::free(p);
}
void operator delete(void* p, std::size_t) noexcept {
    if (onAudioThread)
        std::abort();
    std::free(p);
}

static void require(bool ok, const char* detail) {
    if (!ok) {
        std::fprintf(stderr, "%s\n", detail);
        std::exit(1);
    }
}
int main() {
    {
        Processor analyzer;
        eq::io::Format fmt{48000, 64, 64, true};
        auto state = studio::defaults();
        state["volumeDb"] = -6.;
        analyzer.setState(state, {});
        require(Processor::prepare(&analyzer, fmt, fmt, 4096), "prepare spectral display");
        std::vector<double> input(8192), output(8192);
        for (size_t i = 0; i < 4096; ++i) {
            input[2 * i] = std::sin(2 * 3.141592653589793 * 96 * i / 4096);
            input[2 * i + 1] = -input[2 * i];
        }
        eq::io::AudioBlock block{input.data(), output.data(), 4096, fmt, fmt, 4096, true, true};
        onAudioThread = true;
        Processor::render(&analyzer, block);
        onAudioThread = false;
        auto bins = analyzer.telemetry()["spectrumDb"].toList();
        require(bins.size() == 64, "64 log-frequency bins");
        auto it = std::max_element(bins.begin(), bins.end(),
                                   [](auto a, auto b) { return a.toDouble() < b.toDouble(); });
        auto hz = 20 * std::pow(1000., (it - bins.begin()) / 63.);
        require(hz > 1050 && hz < 1200 && std::abs(it->toDouble() + 6) < .05,
                "meter frequency and level for anti-phase stereo");
        state["spectrumEnabled"] = false;
        analyzer.setState(state, {});
        require(analyzer.telemetry()["spectrumDb"].toList().isEmpty(), "disabled spectral display");
    }
    std::set<eq::Quality> qualityChoices;
    for (const auto* name : {"Low delay", "Reconstruction", "HQ", "Performance", "Ultra"})
        qualityChoices.insert(studio::quality(name));
    require(qualityChoices.size() == 5, "each enabled reconstruction tier maps to a distinct filter");
    constexpr std::size_t frames = 96;
    eq::io::Format f{48000, 32, 24, false}, packed{48000, 24, 24, false};
    Processor p;
    auto state = studio::defaults();
    state["bypass"] = true;
    p.setState(state, {});
    require(Processor::prepare(&p, f, f, frames), "prepare bypass");
    std::array<std::uint32_t, 2 * frames> source{}, dest{};
    for (std::size_t i = 0; i < source.size(); i++)
        source[i] = static_cast<std::uint32_t>(0x91827301u * i + 0x83a02213u);
    eq::io::AudioBlock b{source.data(), dest.data(), frames, f, f, frames, true, true};
    Processor::render(&p, b);
    require(source == dest && p.telemetry()["bitPerfect"].toBool(),
            "raw passthrough and verified status");
    b.exclusiveOutput = false;
    Processor::render(&p, b);
    require(source == dest && !p.telemetry()["bitPerfect"].toBool(), "shared passthrough status");
    require(Processor::prepare(&p, f, packed, frames), "prepare packed");
    std::array<unsigned char, 6 * frames> packedOut{};
    b.output = packedOut.data();
    b.outputFormat = packed;
    b.exclusiveOutput = true;
    Processor::render(&p, b);
    for (std::size_t i = 0; i < source.size(); i++)
        require(std::memcmp(&packedOut[3 * i], reinterpret_cast<unsigned char*>(&source[i]) + 1, 3) == 0,
                "lossless significant bits");
    state["mute"] = true;
    p.setState(state, {});
    Processor::render(&p, b);
    require(std::all_of(packedOut.begin(), packedOut.end(), [](auto v) { return v == 0; }) &&
                !p.telemetry()["bitPerfect"].toBool(),
            "muted bypass");
    eq::io::Format out96{96000, 24, 24, false};
    require(Processor::prepare(&p, f, out96, frames), "prepare mismatch for visible route diagnostics");
    state["mute"] = false;
    p.setState(state, {});
    b.outputFormat = out96;
    std::fill(packedOut.begin(), packedOut.end(), 255);
    Processor::render(&p, b);
    require(std::all_of(packedOut.begin(), packedOut.end(), [](auto v) { return v == 0; }) &&
                !p.telemetry()["bitPerfect"].toBool(),
            "mismatched bypass paused");

    state["bypass"] = false;
    state["volumeDb"] = 0.;
    state["trimDb"] = -6.;
    p.setState(state, {});
    eq::io::Format dbl{48000, 64, 64, true};
    require(Processor::prepare(&p, dbl, dbl, frames), "prepare DSP");
    std::array<double, 2 * frames> x{}, y{};
    x.fill(0.5);
    b = {x.data(), y.data(), frames, dbl, dbl, frames, false, false};
    Processor::render(&p, b);
    require(std::abs(y.back() - .5 * std::pow(10., -6. / 20)) < 1e-9, "double processed output");
    state["compareHeld"] = true;
    p.setState(state, {});
    for (int i = 0; i < 4; i++)
        Processor::render(&p, b);
    require(std::abs(y.back() - .5) < 1e-9, "momentary reference");
    state["volumeDb"] = -12.;
    p.setState(state, {});
    for (int i = 0; i < 4; i++)
        Processor::render(&p, b);
    require(std::abs(y.back() - .5 * std::pow(10., -12. / 20)) < 1e-9, "live levels");

    Processor idle;
    state = studio::defaults();
    state["trimDb"] = 3.;
    state["match"] = true;
    idle.setState(state, {});
    for (unsigned i = 0; i < 200 && idle.telemetry()["preparing"].toBool(); i++)
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    require(std::abs(idle.telemetry()["matchDb"].toDouble() - 3) < 1e-6, "idle reference matching");
    state["matchOffset"] = -0.5;
    idle.setState(state, {});
    require(std::abs(idle.telemetry()["matchDb"].toDouble() - 2.5) < 1e-6, "idle live match offset");
    require(!idle.telemetry()["bitPerfect"].toBool(), "idle has no verified route");

    // Keep the complete reconstruction filter history when a user drags an EQ node.
    state = studio::defaults();
    state["volumeDb"] = 0.;
    state["upsampleTier"] = "HQ";
    p.setState(state, {});
    eq::io::Format high{96000, 64, 64, true};
    require(Processor::prepare(&p, dbl, high, frames), "prepare reconstruction");
    std::array<double, 4 * frames> highOutput{};
    b = {x.data(), highOutput.data(), frames, dbl, high, 2 * frames, false, false};
    x.fill(0);
    x[0] = 1;
    Processor::render(&p, b);
    x[0] = 0;
    Processor::render(&p, b);
    state["trimDb"] = -1.;
    p.setState(state, {});
    require(Processor::prepare(&p, dbl, high, frames), "prepare new EQ at same output clock");
    double highest = 0;
    for (unsigned block = 0; block < 14; block++) {
        Processor::render(&p, b);
        for (auto sample : highOutput)
            highest = std::max(highest, std::abs(sample));
    }
    require(highest > 0.8, "EQ edit retains the delayed reconstruction pulse");

    state = studio::defaults();
    state["volumeDb"] = 0.;
    p.setState(state, {});
    require(Processor::prepare(&p, dbl, dbl, frames), "prepare render stress");
    x.fill(.2);
    b = {x.data(), y.data(), frames, dbl, dbl, frames, false, false};
    std::atomic<bool> running{true};
    std::atomic<unsigned> callbacks{0};
    std::thread audio([&] {
        onAudioThread = true;
        while (running.load(std::memory_order_relaxed)) {
            Processor::render(&p, b);
            require(std::all_of(y.begin(), y.end(), [](double value) { return std::isfinite(value); }),
                    "finite reconfigured output");
            callbacks.fetch_add(1, std::memory_order_relaxed);
        }
        onAudioThread = false;
    });
    while (!callbacks.load(std::memory_order_relaxed))
        std::this_thread::yield();
    for (unsigned edit = 0; edit < 40; edit++) {
        state["trimDb"] = -double(edit) / 10;
        state["volumeDb"] = -double(edit % 6);
        p.setState(state, {});
        if (edit % 4 == 0) {
            require(Processor::prepare(&p, dbl, dbl, frames), "concurrent worker publication");
            (void)p.telemetry();
        }
    }
    running.store(false);
    audio.join();
}
