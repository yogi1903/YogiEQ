#include <eq/dsp.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <numbers>
#include <numeric>
#include <stdexcept>

namespace eq {
namespace {
using Byte = unsigned char;

uint32_t u16(const Byte* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8); }
uint32_t u32(const Byte* p) { return u16(p) | (u16(p + 2) << 16); }
void read(std::istream& in, Byte* p, size_t n) {
    if (!in.read(reinterpret_cast<char*>(p), std::streamsize(n))) throw std::runtime_error("Truncated WAV file.");
}
// A generated linear-phase kernel can carry its known delay in a RIFF cue point.
// Ordinary editing markers and sampler loop points have no alignment meaning.
unsigned alignmentCue(std::istream& in,uint32_t size) {
    if(size<4) return 0;
    std::array<Byte,4> count{};
    read(in,count.data(),count.size());
    const auto points=u32(count.data());
    if(points>(size-4)/24) return 0;
    std::array<Byte,24> point{};
    for(uint32_t i=0;i<points;i++) {
        read(in,point.data(),point.size());
        if(u32(point.data())==0x5145444c && !std::memcmp(point.data()+8,"data",4) &&
           !u32(point.data()+12) && !u32(point.data()+16))
            return u32(point.data()+20);
    }
    return 0;
}
struct Format {
    unsigned channels, rate, bits, bytesPerFrame;
    bool floating;
};
Format parseFormat(std::istream& in, uint32_t len) {
    if (len < 16) throw std::runtime_error("Incomplete WAV format.");
    std::array<Byte,40> f{};
    read(in, f.data(), std::min<size_t>(len, f.size()));
    auto type = u16(f.data());
    const unsigned bits = u16(f.data() + 14);
    if (type == 0xfffe) {
        constexpr Byte guidSuffix[]{0,0, 0x10,0, 0x80,0,0,0xaa,0,0x38,0x9b,0x71};
        if (len < 40 || u16(f.data()+16) < 22 || u16(f.data()+18) > bits ||
            std::memcmp(f.data()+28, guidSuffix, sizeof(guidSuffix)) != 0)
            throw std::runtime_error("Invalid extensible PCM WAV format.");
        type = u32(f.data()+24);
    }
    Format format{u16(f.data()+2), u32(f.data()+4), bits, u16(f.data()+12), type == 3};
    const bool validPcm = type == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32);
    const bool validFloat = type == 3 && (bits == 32 || bits == 64);
    if ((!validPcm && !validFloat) || !format.rate || !format.channels || format.channels > 2 ||
        format.bytesPerFrame != format.channels * (bits / 8))
        throw std::runtime_error("The IR must be a mono or stereo uncompressed PCM or IEEE-float WAV file.");
    return format;
}
double decode(const Byte* p, const Format& format) {
    if (format.floating) {
        double value;
        if (format.bits == 32) value = std::bit_cast<float>(u32(p));
        else value = std::bit_cast<double>(uint64_t(u32(p)) | (uint64_t(u32(p+4)) << 32));
        if (!std::isfinite(value)) throw std::runtime_error("Non-finite sample in WAV impulse.");
        return value;
    }
    switch (format.bits) {
        case 8: return (int(p[0]) - 128) / 128.0;
        case 16: return std::bit_cast<int16_t>(uint16_t(u16(p))) / 32768.0;
        case 24: {
            const int raw = int(u16(p) | (uint32_t(p[2]) << 16));
            return ((raw ^ 0x800000) - 0x800000) / 8388608.0;
        }
        default: return std::bit_cast<int32_t>(u32(p)) / 2147483648.0;
    }
}

// A windowed sinc per fractional phase. Each source impulse contributes unit
// area irrespective of the rate ratio, which preserves FIR DC gain.
class RateKernel {
public:
    RateKernel(unsigned from, unsigned to)
        : numerator_(to / std::gcd(from, to)), denominator_(from / std::gcd(from, to)),
          spread_(std::max(1., double(to)/from)), radius_(size_t(std::ceil(32 * spread_))) {
        if (radius_ > 8192) throw std::length_error("IR conversion exceeds supported rate ratio.");
        if (denominator_ <= 1048576 / width()) {
            phases_.resize(denominator_ * width());
            for (unsigned phase = 0; phase < denominator_; ++phase)
                calculate(phase, std::span(phases_).subspan(phase * width(), width()));
        }
    }
    std::vector<double> convert(std::span<const double> source) const {
        if (source.empty()) return {};
        if (source.size() > std::numeric_limits<uint64_t>::max() / numerator_)
            throw std::length_error("IR is too long to resample.");
        const uint64_t last = (source.size()-1) * uint64_t(numerator_) / denominator_;
        if (last > std::vector<double>().max_size() - width()) throw std::length_error("Resampled IR is too long.");
        std::vector<double> out(size_t(last) + width()), scratch(phases_.empty() ? width() : 0);
        for (size_t i = 0; i < source.size(); ++i) {
            if (!std::isfinite(source[i])) throw std::invalid_argument("Non-finite impulse sample.");
            if (!source[i]) continue;
            const uint64_t cursor = uint64_t(i) * numerator_;
            const size_t pos = size_t(cursor / denominator_);
            const unsigned phase = unsigned(cursor % denominator_);
            const double* weights;
            if (phases_.empty()) { calculate(phase, scratch); weights = scratch.data(); }
            else weights = phases_.data() + phase * width();
            for (size_t k = 0; k < width(); ++k) out[pos+k] += source[i] * weights[k];
        }
        return out;
    }
    size_t radius() const { return radius_; }
private:
    size_t width() const { return 2 * radius_ + 1; }
    void calculate(unsigned phase, std::span<double> weights) const {
        const double fraction = double(phase) / denominator_;
        double sum = 0;
        for (size_t k = 0; k < weights.size(); ++k) {
            const double distance = (double(k) - double(radius_) - fraction) / spread_;
            const double z = std::numbers::pi * distance;
            const double window = std::abs(distance) < 32 ?
                .42 + .5 * std::cos(z / 32) + .08 * std::cos(z / 16) : 0.;
            weights[k] = (z == 0 ? 1. : std::sin(z) / z) * window;
            sum += weights[k];
        }
        for (auto& w : weights) w /= sum;
    }
    unsigned numerator_, denominator_;
    double spread_;
    size_t radius_;
    std::vector<double> phases_;
};
}

Impulse loadWav(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary);
    if (!file) throw std::runtime_error("Cannot open WAV impulse file.");
    file.seekg(0, std::ios::end);
    const auto length = file.tellg();
    if (length < 12) throw std::runtime_error("Invalid WAV header.");
    file.seekg(0);
    std::array<Byte,12> header{};
    read(file, header.data(), header.size());
    if (std::memcmp(header.data(), "RIFF", 4) || std::memcmp(header.data()+8, "WAVE", 4))
        throw std::runtime_error("Invalid RIFF/WAVE signature.");
    const uint64_t end = uint64_t(u32(header.data()+4)) + 8;
    if (end > static_cast<uint64_t>(length) || end < 12) throw std::runtime_error("Invalid RIFF size.");
    Format format{};
    uint64_t dataPosition = 0;
    uint32_t dataSize = 0,alignmentDelay=0;
    for (uint64_t pos = 12; pos + 8 <= end;) {
        file.seekg(std::streamoff(pos));
        std::array<Byte,8> chunk{};
        read(file, chunk.data(), chunk.size());
        const uint32_t chunkSize = u32(chunk.data()+4);
        pos += 8;
        const uint64_t payloadEnd = pos + chunkSize;
        if (payloadEnd > end) throw std::runtime_error("WAV chunk extends beyond end of RIFF.");
        const uint64_t next = payloadEnd == end ? end : payloadEnd + (chunkSize & 1u);
        if (!std::memcmp(chunk.data(), "fmt ", 4)) format = parseFormat(file, chunkSize);
        if (!std::memcmp(chunk.data(), "data", 4) && !dataPosition) { dataPosition = pos; dataSize = chunkSize; }
        if (!alignmentDelay && !std::memcmp(chunk.data(), "cue ", 4)) alignmentDelay = alignmentCue(file,chunkSize);
        pos = next;
    }
    if (!format.channels || !dataSize || dataSize % format.bytesPerFrame)
        throw std::runtime_error("Missing or misaligned WAV sample data.");
    const size_t frames = dataSize / format.bytesPerFrame;
    Impulse ir;
    ir.sampleRate = format.rate;
    ir.alignmentDelayFrames=static_cast<unsigned>(std::min<std::size_t>(alignmentDelay,frames-1));
    ir.left.resize(frames);
    if (format.channels == 2) ir.right.resize(frames);
    file.seekg(std::streamoff(dataPosition));
    std::array<Byte,65536> buffer{};
    for (size_t frame = 0; frame < frames;) {
        const size_t count = std::min(frames-frame, buffer.size()/format.bytesPerFrame);
        read(file, buffer.data(), count * format.bytesPerFrame);
        for (size_t i = 0; i < count; ++i) {
            const auto* p = buffer.data() + i * format.bytesPerFrame;
            ir.left[frame+i] = decode(p,format);
            if (format.channels == 2) ir.right[frame+i] = decode(p+format.bits/8,format);
        }
        frame += count;
    }
    return ir;
}

Impulse resampleImpulse(const Impulse& source, unsigned destinationRate) {
    if (!source.sampleRate || !destinationRate) throw std::invalid_argument("Invalid impulse sample rate.");
    if (source.sampleRate == destinationRate) return source;
    RateKernel kernel(source.sampleRate, destinationRate);
    Impulse result;
    result.sampleRate = destinationRate;
    const double latency = std::round(double(source.alignmentDelayFrames) * destinationRate / source.sampleRate) + kernel.radius();
    if (latency > std::numeric_limits<unsigned>::max()) throw std::length_error("IR alignment delay overflow.");
    result.alignmentDelayFrames = unsigned(latency);
    result.left = kernel.convert(source.left);
    result.right = kernel.convert(source.right);
    return result;
}
}
