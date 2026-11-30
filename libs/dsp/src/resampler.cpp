#include "resampler.hpp"
#include "fft.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdint>
#include <limits>
#include <numbers>
#include <numeric>
#include <stdexcept>
#include <vector>

namespace eq::detail {
namespace {
using Pair = std::complex<double>; // Left samples occupy the real part and right samples the imaginary part.
constexpr double pi = std::numbers::pi_v<double>;

std::size_t prototypeLength(Quality quality) {
    switch (quality) {
    case Quality::LowLatency:
    case Quality::Reconstruction: return 1088;
    case Quality::HQ: return 3776;
    case Quality::Performance: return 2097152;
    case Quality::Ultimate: return 7340032;
    }
    throw std::invalid_argument("Unknown reconstruction filter");
}

double sinc(double x) {
    return std::abs(x) < 1e-14 ? 1.0 : std::sin(pi * x) / (pi * x);
}

// Homomorphic spectral factorization preserves the magnitude specification and
// moves the impulse energy to the front. The modest floor regularizes deep nulls.
void minimumPhase(std::vector<double>& taps) {
    std::size_t n = 1;
    while (n < 16 * taps.size()) n *= 2;
    std::vector<Pair> work(n);
    std::copy(taps.begin(), taps.end(), work.begin());
    fft(work, false);
    for (auto& bin : work) bin = std::log(std::max(1e-11, std::abs(bin)));
    fft(work, true);
    for (std::size_t j = 1; j < n / 2; ++j) work[j] *= 2.0;
    std::fill(work.begin() + n / 2 + 1, work.end(), Pair{});
    fft(work, false);
    for (auto& bin : work) bin = std::exp(bin);
    fft(work, true);
    for (std::size_t j = 0; j < taps.size(); ++j) taps[j] = work[j].real();
}

std::vector<double> reconstruction(Quality quality, unsigned phases, double bandLimit) {
    std::vector<double> taps(prototypeLength(quality));
    const double midpoint = (taps.size() - 1) * 0.5;
    const double cutoff = (quality == Quality::LowLatency ? 0.46 : 0.49) * bandLimit / phases;
    std::vector<double> sums(phases);
    for (std::size_t n = 0; n < taps.size(); ++n) {
        const double a = 2 * pi * n / (taps.size() - 1);
        const double window = 0.35875 - 0.48829 * std::cos(a)
                            + 0.14128 * std::cos(2 * a) - 0.01168 * std::cos(3 * a);
        taps[n] = 2 * cutoff * phases * sinc(2 * cutoff * (double(n) - midpoint)) * window;
    }
    if (quality == Quality::LowLatency) minimumPhase(taps);
    for (std::size_t n = 0; n < taps.size(); ++n) sums[n % phases] += taps[n];
    for (std::size_t n = 0; n < taps.size(); ++n) taps[n] /= sums[n % phases];
    return taps;
}

double groupDelayAt1k(std::span<const double> taps, unsigned rate) {
    const auto step = std::polar(1.0, -2 * pi * 1000 / rate);
    Pair response{}, weighted{}, oscillator{1, 0};
    for (std::size_t n = 0; n < taps.size(); ++n) {
        const auto t = oscillator * taps[n];
        response += t;
        weighted += double(n) * t;
        oscillator *= step;
    }
    return (weighted / response).real();
}

// The direct path has no block delay. A mirrored input history makes every
// phase a contiguous dot product independent of the current write position.
class DirectFir {
public:
    DirectFir(std::span<const double> taps, unsigned phases)
        : stride_((taps.size() + phases - 1) / phases),
          coefficients_(phases * stride_), history_(stride_ * 2) {
        for (std::size_t n = 0; n < taps.size(); ++n)
            coefficients_[(n % phases) * stride_ + n / phases] = taps[n];
    }
    void input(Pair x) noexcept {
        cursor_ = cursor_ ? cursor_ - 1 : stride_ - 1;
        history_[cursor_] = history_[cursor_ + stride_] = x;
    }
    Pair get(unsigned phase) const noexcept {
        Pair sum{};
        const auto* h = coefficients_.data() + phase * stride_;
        const auto* samples = history_.data() + cursor_;
        for (std::size_t i = 0; i < stride_; ++i) sum += samples[i] * h[i];
        return sum;
    }
private:
    std::size_t stride_, cursor_ = 0;
    std::vector<double> coefficients_;
    std::vector<Pair> history_;
};

// Uniformly partitioned overlap-add works at the input rate. All polyphases
// share one time-history spectrum. Its real and imaginary components carry two
// independent channels through the same real filter. Partition accumulation
// for a block is spread across the next block to avoid a single large burst.
class PartitionedFir {
public:
    PartitionedFir(std::span<const double> taps, unsigned phases, std::size_t block)
        : phases_(phases), b_(block), n_(block*2),
          parts_((taps.size() + phases*block - 1)/(phases*block)),
          tasks_(phases*(parts_+2)), latest_(parts_-1),
          filters_(phases*parts_*(b_+1)), spectra_(parts_*n_),
          nonzero_(parts_), input_(b_), work_(n_), tail_(phases*b_),
          ready_(phases*b_), next_(phases*b_) {
        for (unsigned p = 0; p < phases; ++p) {
            for (std::size_t k = 0; k < parts_; ++k) {
                std::fill(work_.begin(), work_.end(), Pair{});
                for (std::size_t i = 0; i < b_; ++i) {
                    const auto tap = (k*b_ + i)*phases + p;
                    if (tap < taps.size()) work_[i] = taps[tap];
                }
                fft(work_, false);
                std::copy_n(work_.begin(), b_+1, filters_.begin() + (p*parts_+k)*(b_+1));
            }
        }
    }
    Pair get(unsigned phase) const noexcept { return ready_[position_*phases_ + phase]; }
    std::size_t latency() const noexcept { return 2 * b_; }
    void advance(Pair value) noexcept {
        input_[position_] = value;
        inputNonzero_ |= value != Pair{};
        const auto target = (++position_ * tasks_) / b_;
        if (working_)
            while (task_ < target) runTask(task_++);
        if (position_ != b_) return;

        latest_ = (latest_ + 1) % parts_;
        nonzero_[latest_] = inputNonzero_;
        if (inputNonzero_) {
            auto spectrum = std::span<Pair>(spectra_).subspan(latest_*n_, n_);
            std::copy(input_.begin(), input_.end(), spectrum.begin());
            std::fill(spectrum.begin()+b_, spectrum.end(), Pair{});
            fft(spectrum, false);
        }
        ready_.swap(next_);
        working_ = true;
        inputNonzero_ = false;
        position_ = task_ = 0;
    }
private:
    void runTask(std::size_t task) noexcept {
        const auto phase = task / (parts_+2);
        const auto stage = task % (parts_+2);
        if (stage == 0) {
            active_ = false;
            std::fill(work_.begin(), work_.end(), Pair{});
        } else if (stage <= parts_) {
            const auto part = stage - 1;
            const auto slot = (latest_ + parts_ - part) % parts_;
            if (!nonzero_[slot]) return;
            active_ = true;
            const auto* x = spectra_.data() + slot*n_;
            const auto* h = filters_.data() + (phase*parts_+part)*(b_+1);
            work_[0] += x[0]*h[0].real();
            work_[b_] += x[b_]*h[b_].real();
            for (std::size_t j = 1; j < b_; ++j) {
                work_[j] += x[j] * h[j];
                work_[n_-j] += x[n_-j] * std::conj(h[j]);
            }
        } else {
            if (active_) fft(work_, true);
            for (std::size_t i = 0; i < b_; ++i) {
                auto& tail = tail_[phase*b_+i];
                next_[i*phases_+phase] = tail + work_[i];
                tail = work_[b_+i];
            }
        }
    }
    std::size_t phases_, b_, n_, parts_, tasks_, latest_, position_ = 0, task_ = 0;
    bool working_ = false, active_ = false, inputNonzero_ = false;
    std::vector<Pair> filters_, spectra_;
    std::vector<unsigned char> nonzero_;
    std::vector<Pair> input_, work_, tail_, ready_, next_;
};

// The integer polyphase stage has already bandlimited to the source Nyquist.
// Resample that bandlimited intermediate signal on the DAC's exact rational
// clock using a Blackman-windowed fractional delay. Canonical clock families
// use exact table phases. Arbitrary rates use linearly interpolated phases.
class FractionalClock {
public:
    static constexpr unsigned half = 32, width = half*2;
    FractionalClock(unsigned intermediate, unsigned output)
        : step_(intermediate), denominator_(output),
          phases_(std::min(2048u, output/std::gcd(intermediate,output))),
          table_((phases_+1)*width) {
        for (unsigned p = 0; p <= phases_; ++p) {
            double sum = 0;
            for (unsigned j = 0; j < width; ++j) {
                const double x = double(j) + double(p)/phases_ - half;
                const double a = pi*x/half;
                const double w = 0.42+0.5*std::cos(a)+0.08*std::cos(2*a);
                sum += (table_[p*width+j] = sinc(x)*w);
            }
            for (unsigned j = 0; j < width; ++j) table_[p*width+j] /= sum;
        }
    }
    bool push(Pair input, Pair& result) noexcept {
        position_ = position_ ? position_-1 : width-1;
        history_[position_] = history_[position_+width] = input;
        bool due = time_ < denominator_;
        if (due) {
            const std::uint64_t phase = std::uint64_t(time_)*phases_;
            const auto index = phase / denominator_;
            const auto residual = phase % denominator_;
            const double alpha = double(residual)/denominator_;
            const auto* a = table_.data() + index*width;
            const auto* x = history_.data() + position_;
            result = {};
            if (residual == 0) {
                for (unsigned j = 0; j < width; ++j) result += x[j]*a[j];
            } else {
                for (unsigned j = 0; j < width; ++j) result += x[j]*(a[j]+alpha*(a[width+j]-a[j]));
            }
            time_ += step_;
        }
        time_ -= denominator_;
        return due;
    }
private:
    unsigned step_, denominator_, phases_, time_ = 0, position_ = 0;
    std::array<Pair, 2*width> history_{};
    std::vector<double> table_;
};
} // namespace

struct Resampler::Impl {
    explicit Impl(unsigned input, unsigned output, Quality quality) {
        if (input < 8000 || input > 768000 || output < 8000 || output > 768000)
            throw std::invalid_argument("PCM conversion supports sample rates from 8000 to 768000 Hz");
        if (input == output) return;
        phases = (output + input - 1) / input;
        const unsigned intermediate = phases * input;
        const auto taps = reconstruction(quality, phases, std::min(1.0, double(output) / input));
        double delay = quality == Quality::LowLatency ? groupDelayAt1k(taps, intermediate) : (taps.size()-1)*0.5;
        if (quality == Quality::Performance || quality == Quality::Ultimate) {
            const unsigned block = quality == Quality::Performance ? 2048 : 4096;
            partitioned = std::make_unique<PartitionedFir>(taps, phases, block);
            delay += partitioned->latency() * phases;
        } else {
            direct = std::make_unique<DirectFir>(taps, phases);
        }
        if (intermediate != output) {
            clock = std::make_unique<FractionalClock>(intermediate, output);
            delay += FractionalClock::half;
        }
        outputDelay = delay * output / intermediate;
    }

    std::size_t push(Pair input, double* output, std::size_t capacity) noexcept {
        if (phases == 0) {
            if (capacity == 0 || output == nullptr) return 0;
            output[0] = input.real(); output[1] = input.imag();
            return 1;
        }
        if (direct) direct->input(input);
        std::size_t written = 0;
        for (unsigned p = 0; p < phases; ++p) {
            const Pair sample = direct ? direct->get(p) : partitioned->get(p);
            Pair y = sample;
            if (clock && !clock->push(sample, y)) continue;
            if (output && written < capacity) {
                output[2*written] = y.real(); output[2*written+1] = y.imag();
                ++written;
            }
        }
        if (partitioned) partitioned->advance(input);
        return written;
    }

    unsigned phases{};
    double outputDelay{};
    std::unique_ptr<DirectFir> direct;
    std::unique_ptr<PartitionedFir> partitioned;
    std::unique_ptr<FractionalClock> clock;
};

Resampler::Resampler(unsigned inputRate, unsigned outputRate, Quality quality)
    : impl_(std::make_unique<Impl>(inputRate, outputRate, quality)) {}
Resampler::~Resampler() = default;
Resampler::Resampler(Resampler&&) noexcept = default;
Resampler& Resampler::operator=(Resampler&&) noexcept = default;
std::size_t Resampler::push(double l, double r, double* output, std::size_t capacity) noexcept {
    return impl_->push({l,r}, output, capacity);
}
double Resampler::latencyFrames() const noexcept { return impl_->outputDelay; }
} // namespace eq::detail
