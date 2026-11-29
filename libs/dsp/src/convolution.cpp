#include "convolution.hpp"
#include "fft.hpp"
#include <eq/dsp.hpp>
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <complex>
#include <numbers>
#include <stdexcept>

namespace eq {
namespace {
using Complex = std::complex<double>;
using Buffer = std::vector<Complex>;
constexpr size_t headSize = 64;
constexpr size_t largestHop = 4096;

struct FirStage {
    size_t hop;
    std::vector<Buffer> spectra;

    FirStage(size_t block, std::span<const double> taps) : hop(block) {
        for (size_t off = 0; off < taps.size(); off += hop) {
            auto& spectrum = spectra.emplace_back(2 * hop);
            const size_t count = std::min(hop, taps.size() - off);
            std::copy_n(taps.begin() + off, count, spectrum.begin());
            detail::fft(spectrum, false);
        }
    }
};

struct Kernel {
    std::vector<double> head;
    std::vector<FirStage> stages;
    explicit Kernel(std::span<const double> taps) {
        if (std::any_of(taps.begin(), taps.end(), [](double v) { return !std::isfinite(v); }))
            throw std::invalid_argument("The impulse response contains a non-finite coefficient.");
        head.assign(taps.begin(), taps.begin() + std::min(taps.size(), headSize));
        // Every stage starts exactly one hop into the impulse. Its first answer is
        // due immediately after its first input block has completed.
        for (size_t hop = headSize; hop < taps.size(); hop *= 2) {
            const size_t count = hop == largestHop ? taps.size() - hop : std::min(hop, taps.size() - hop);
            stages.emplace_back(hop, taps.subspan(hop, count));
            if (hop == largestHop) break;
        }
    }
};

class StageState {
public:
    explicit StageState(const FirStage& kernel)
        : kernel_(kernel), history_(kernel.spectra.size(), Buffer(2 * kernel.hop)),
          sum_(2 * kernel.hop), output_(kernel.hop), overlap_(kernel.hop) {}

    double push(double sample) noexcept {
        const double delayed = output_[index_];
        history_[head_][index_] = sample;
        if (++index_ == kernel_.hop) {
            index_ = 0;
            completeBlock();
        }
        return delayed;
    }
private:
    void completeBlock() noexcept {
        const size_t hop = kernel_.hop;
        auto& newest = history_[head_];
        std::fill(newest.begin() + hop, newest.end(), Complex{});
        detail::fft(newest, false);
        std::fill(sum_.begin(), sum_.end(), Complex{});
        size_t slot = head_;
        for (const auto& response : kernel_.spectra) {
            const auto& input = history_[slot];
            for (size_t bin = 0; bin < sum_.size(); ++bin) sum_[bin] += input[bin] * response[bin];
            slot = slot ? slot - 1 : history_.size() - 1;
        }
        detail::fft(sum_, true);
        for (size_t i = 0; i < hop; ++i) {
            output_[i] = sum_[i].real() + overlap_[i];
            overlap_[i] = sum_[hop + i].real();
        }
        if (++head_ == history_.size()) head_ = 0;
    }
    const FirStage& kernel_;
    std::vector<Buffer> history_;
    Buffer sum_;
    std::vector<double> output_, overlap_;
    size_t index_ = 0, head_ = 0;
};

class Lane {
public:
    explicit Lane(const Kernel& k) : kernel_(k) {
        for (const auto& stage : k.stages) stages_.emplace_back(stage);
    }
    double push(double sample) noexcept {
        samples_[position_] = sample;
        double result = 0.0;
        size_t cursor = position_;
        for (double coefficient : kernel_.head) {
            result += coefficient * samples_[cursor];
            cursor = (cursor - 1) & (headSize - 1);
        }
        position_ = (position_ + 1) & (headSize - 1);
        for (auto& stage : stages_) result += stage.push(sample);
        return result;
    }
private:
    const Kernel& kernel_;
    std::vector<StageState> stages_;
    std::array<double, headSize> samples_{};
    size_t position_ = 0;
};

double responsePower(std::span<const double> taps, double omega) {
    // Horner evaluation avoids a trigonometric evaluation per tap.
    const Complex phase = std::polar(1.0, -omega);
    Complex response{};
    for (auto it = taps.rbegin(); it != taps.rend(); ++it) response = response * phase + *it;
    return std::norm(response);
}

double dbPower(double power) { return 10 * std::log10(std::max(1e-30, power)); }

std::vector<double> gridPower(std::span<const double> taps, unsigned rate, std::span<const double> frequencies) {
    // Folding computes the exact DFT on this grid even for IRs longer than the FFT.
    constexpr size_t maxGrid = 1u << 20;
    const size_t desired = std::max({size_t(4096), size_t(rate) / 2, 2 * std::min(taps.size(), maxGrid / 2)});
    const size_t n = std::bit_ceil(std::min(desired, maxGrid));
    Buffer bins(n);
    for (size_t i = 0; i < taps.size(); ++i) bins[i & (n - 1)] += taps[i];
    detail::fft(bins, false);
    std::vector<double> result;
    result.reserve(frequencies.size());
    for (double f : frequencies) {
        double x = std::clamp(f, 0., rate / 2.) * n / rate;
        const size_t i = std::isfinite(x) ? size_t(x) : 0;
        const size_t j = std::min(i + 1, n / 2);
        result.push_back(std::lerp(std::norm(bins[i]), std::norm(bins[j]), x - i));
    }
    return result;
}
}

namespace detail {
struct Convolver::Impl {
    Kernel first;
    std::unique_ptr<Kernel> second;
    Lane left, right;
    Impl(const Impulse& ir, bool swap)
        : first(ir.left), second(ir.right.empty() ? nullptr : std::make_unique<Kernel>(ir.right)),
          left(swap && second ? *second : first), right(swap || !second ? first : *second) {}
};
Convolver::Convolver(const Impulse* ir, bool swap) {
    if (ir && !ir->left.empty()) impl_ = std::make_unique<Impl>(*ir, swap);
}
Convolver::~Convolver() = default;
Convolver::Convolver(Convolver&&) noexcept = default;
Convolver& Convolver::operator=(Convolver&&) noexcept = default;
void Convolver::process(double& l, double& r) noexcept {
    if (impl_) {
        l = impl_->left.push(l);
        r = impl_->right.push(r);
    }
}
}

double impulseResponseDb(const Impulse& ir, double hz, Channel side) {
    if (ir.left.empty() || !ir.sampleRate) return 0;
    const double omega = 2 * std::numbers::pi * std::clamp(hz, 0., ir.sampleRate / 2.) / ir.sampleRate;
    if (side == Channel::Left || ir.right.empty()) return dbPower(responsePower(ir.left, omega));
    const double r = responsePower(ir.right, omega);
    if (side == Channel::Right) return dbPower(r);
    return dbPower((responsePower(ir.left, omega) + r) * .5);
}

std::vector<double> impulseResponseGridDb(const Impulse& ir, std::span<const double> hz, Channel side) {
    if (ir.left.empty() || !ir.sampleRate || hz.empty()) return std::vector<double>(hz.size());
    auto values = gridPower(side == Channel::Right && !ir.right.empty() ? ir.right : ir.left, ir.sampleRate, hz);
    if (side == Channel::Both && !ir.right.empty()) {
        const auto other = gridPower(ir.right, ir.sampleRate, hz);
        for (size_t i = 0; i < values.size(); ++i) values[i] = (values[i] + other[i]) * .5;
    }
    for (auto& value : values) value = dbPower(value);
    return values;
}
}
