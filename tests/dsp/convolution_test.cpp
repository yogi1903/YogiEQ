#include <eq/dsp.hpp>
#include "../../libs/dsp/src/convolution.hpp"
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <span>
#include <stdexcept>
#include <vector>

namespace {
void check(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

void compareConvolver() {
    constexpr size_t frames = 12700;
    eq::Impulse ir{48000, std::vector<double>(9705), std::vector<double>(7318)};
    std::vector<size_t> nonzero = {0, 1, 9, 63, 64, 127, 128, 255, 300, 1024, 4095, 4096, 4199, 5003, 7317, 8192, 9704};
    for (size_t i : nonzero) {
        ir.left[i] = .11 + .61 * std::cos(double(i));
        if (i < ir.right.size()) ir.right[i] = .22 + .31 * std::sin(double(i));
    }
    std::vector<double> a(frames), b(frames);
    for (size_t i = 0; i < frames; ++i) {
        a[i] = std::cos(.19 * double(i)) + .18 * std::sin(.157 * double(i));
        b[i] = std::sin(.313 * double(i));
    }
    for (bool swap : {false, true}) {
        eq::detail::Convolver convolution(&ir, swap);
        for (size_t i = 0; i < frames; ++i) {
            double left = a[i], right = b[i], expectedL = 0, expectedR = 0;
            convolution.process(left, right);
            const auto& lh = swap ? ir.right : ir.left;
            const auto& rh = swap ? ir.left : ir.right;
            for (size_t j : nonzero) {
                if (j <= i && j < lh.size()) expectedL += a[i-j] * lh[j];
                if (j <= i && j < rh.size()) expectedR += b[i-j] * rh[j];
            }
            check(std::abs(left - expectedL) < 1e-9 && std::abs(right - expectedR) < 1e-9,
                  "partitioned output differs from zero-delay direct convolution");
        }
    }
    eq::Impulse mono{44100, {.2}, {}};
    eq::detail::Convolver monoConv(&mono, true);
    double left = 1, right = 2;
    monoConv.process(left, right);
    check(left == .2 && right == .4, "mono is shared");
    eq::detail::Convolver bypass(nullptr, false);
    bypass.process(left, right);
    check(left == .2 && right == .4, "empty convolver passes through");
    eq::Impulse timed{48000, std::vector<double>(101), {}};
    timed.left[40] = 1;
    timed.alignmentDelayFrames = 40;
    auto converted = eq::resampleImpulse(timed, 96000);
    check(converted.sampleRate == 96000, "resampling updates rate");
    auto peak = std::max_element(converted.left.begin(), converted.left.end());
    check(size_t(peak - converted.left.begin()) == converted.alignmentDelayFrames, "resampled impulse alignment");
    check(std::abs(eq::impulseResponseDb(converted, 0, eq::Channel::Left)) < 1e-9, "resampling preserves DC");
    eq::Impulse fractional{44100, {0, .4, -.2, .8}, {}};
    for (unsigned rate : {32000u, 48000u, 88200u}) {
        const auto rational = eq::resampleImpulse(fractional, rate);
        check(std::abs(eq::impulseResponseDb(rational, 0)) < 1e-10, "noninteger resampling preserves DC");
    }
    eq::Impulse grid{48000, {.1,.2,.3}, {.6,-.3,.2}};
    const std::vector<double> axis{20, 100, 1000, 4000, 11000, 20000};
    for (eq::Channel side : {eq::Channel::Left, eq::Channel::Right, eq::Channel::Both}) {
        const auto response = eq::impulseResponseGridDb(grid, axis, side);
        for (size_t i = 0; i < axis.size(); ++i)
            check(std::abs(response[i]-eq::impulseResponseDb(grid, axis[i], side)) < .0001, "graph vs analytic response");
    }
    eq::Impulse opposite{48000, {1}, {-1}};
    check(std::abs(eq::impulseResponseDb(opposite, 1000, eq::Channel::Both)) < 1e-10, "stereo energy");
}

void writeBytes(std::ostream& out, uint64_t value, unsigned count) {
    for (unsigned i = 0; i < count; ++i) out.put(char((value >> (i * 8)) & 255u));
}

void checkWave(const std::filesystem::path& path, unsigned kind, unsigned bits, uint64_t encoded,
               bool extensible = false) {
    const unsigned bytes = bits / 8;
    unsigned dataLength = 2 * bytes;
    unsigned fmtSize = extensible ? 40 : 16;
    std::ofstream f(path, std::ios::binary);
    f.write("RIFF", 4);
    writeBytes(f, 4 + 10 + 8 + fmtSize + 8 + dataLength, 4);
    f.write("WAVEJUNK", 8);
    writeBytes(f, 1, 4);
    writeBytes(f, 77, 2);
    f.write("fmt ", 4);
    writeBytes(f, fmtSize, 4);
    writeBytes(f, extensible ? 0xfffe : kind, 2);
    writeBytes(f, 2, 2); writeBytes(f, 48000, 4);
    writeBytes(f, 96000 * bytes, 4); writeBytes(f, 2 * bytes, 2); writeBytes(f, bits, 2);
    if (extensible) {
        writeBytes(f, 22, 2); writeBytes(f, bits, 2); writeBytes(f, 3, 4);
        writeBytes(f, kind, 4); writeBytes(f, 0, 2); writeBytes(f, 0x10, 2);
        for (unsigned char c : {0x80,0,0,0xaa,0,0x38,0x9b,0x71}) f.put(char(c));
    }
    f.write("data", 4); writeBytes(f, dataLength, 4);
    writeBytes(f, encoded, bytes); writeBytes(f, 0, bytes); f.close();
    const auto ir = eq::loadWav(path);
    check(ir.sampleRate == 48000 && ir.left.size() == 1 && ir.right.size() == 1, "WAV shape");
    check(ir.left[0] == -.5 && ir.right[0] == 0, "WAV stereo sample or encoding");
}

void finalOddData(const std::filesystem::path& path) {
    // Some common WAV writers omit the final pad byte at the RIFF boundary.
    std::ofstream f(path, std::ios::binary);
    f.write("RIFF", 4); writeBytes(f, 39, 4); f.write("WAVEfmt ", 8);
    writeBytes(f, 16, 4); writeBytes(f, 1, 2); writeBytes(f, 1, 2); writeBytes(f, 48000, 4);
    writeBytes(f, 144000, 4); writeBytes(f, 3, 2); writeBytes(f, 24, 2);
    f.write("data", 4); writeBytes(f, 3, 4); writeBytes(f, 0xc00000, 3);
    f.close();
    auto ir = eq::loadWav(path);
    check(ir.left.size() == 1 && ir.left[0] == -.5 && ir.right.empty(), "odd mono data payload");
}

void alignmentCue(const std::filesystem::path& path,uint32_t id,uint32_t offset,unsigned expected) {
    std::ofstream f(path,std::ios::binary);
    f.write("RIFF",4);writeBytes(f,88,4);f.write("WAVEfmt ",8);
    writeBytes(f,16,4);writeBytes(f,3,2);writeBytes(f,1,2);writeBytes(f,48000,4);
    writeBytes(f,192000,4);writeBytes(f,4,2);writeBytes(f,32,2);
    f.write("data",4);writeBytes(f,16,4);
    for(unsigned i=0;i<4;i++) writeBytes(f,0,4);
    f.write("cue ",4);writeBytes(f,28,4);writeBytes(f,1,4);writeBytes(f,id,4);
    writeBytes(f,0,4);f.write("data",4);writeBytes(f,0,4);writeBytes(f,0,4);writeBytes(f,offset,4);
    f.close();
    check(eq::loadWav(path).alignmentDelayFrames==expected,"generated WAV delay cue");
}

void waveTests() {
    const auto path = std::filesystem::temp_directory_path() /
        ("eq-ir-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".wav");
    try {
        alignmentCue(path,0x5145444c,2,2);
        alignmentCue(path,0x5145444c,999,3);
        alignmentCue(path,7,2,0);
        finalOddData(path);
        checkWave(path, 1, 16, 0xc000);
        checkWave(path, 1, 24, 0xc00000);
        checkWave(path, 1, 32, 0xc0000000);
        checkWave(path, 3, 32, std::bit_cast<uint32_t>(-.5f));
        checkWave(path, 3, 64, std::bit_cast<uint64_t>(-.5));
        checkWave(path, 1, 24, 0xc00000, true);
        std::filesystem::resize_file(path, std::filesystem::file_size(path) - 1);
        bool rejected = false;
        try { (void) eq::loadWav(path); } catch (const std::exception&) { rejected = true; }
        check(rejected, "truncated RIFF must fail");
    } catch (...) {
        std::filesystem::remove(path);
        throw;
    }
    std::filesystem::remove(path);
}
}
int main() {
    try { compareConvolver(); waveTests(); std::cout << "convolution and WAV tests passed\n"; }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
