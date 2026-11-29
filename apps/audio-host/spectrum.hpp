#pragma once
#include "../../libs/dsp/src/fft.hpp"
#include <QVariantList>
#include <array>
#include <atomic>
#include <bit>
#include <vector>

// Single producer (render) and single consumer (telemetry). The middle slot
// transfers ownership; neither thread reads a page owned by the other.
class OutputSpectrum {
  public:
    void append(const double* stereo, size_t frames, unsigned rate) noexcept {
        if (rate != producerRate_) {
            count_ = 0;
            producerRate_ = rate;
        }
        const unsigned length = std::min(maxWindow, std::bit_ceil(std::max(256u, rate / 12)));
        while (frames) {
            auto& page = pages_[writer_];
            const auto copy = std::min<size_t>(length - count_, frames);
            std::copy_n(stereo, 2 * copy, page.samples.data() + 2 * count_);
            stereo += 2 * copy;
            count_ += copy;
            frames -= copy;
            if (count_ == length) {
                page.length = length;
                page.rate = rate;
                writer_ = exchange_.exchange(writer_ | ready, std::memory_order_acq_rel) & ~ready;
                count_ = 0;
            }
        }
    }
    void resetProducer() noexcept {
        count_ = 0;
    }
    QVariantList levels(bool enabled, unsigned rate) {
        const bool fresh = exchange_.load(std::memory_order_acquire) & ready;
        if (fresh)
            reader_ = exchange_.exchange(reader_, std::memory_order_acq_rel) & ~ready;
        if (!enabled || cachedRate_ != rate)
            cached_.clear();
        if (!enabled || !fresh)
            return cached_;
        const auto& page = pages_[reader_];
        if (page.rate != rate)
            return {};
        cachedRate_ = rate;
        const auto n = page.length;
        buffer_.resize(n);
        for (unsigned i = 0; i < n; ++i) {
            const double hann = 0.5 - 0.5 * std::cos(2 * std::numbers::pi * i / n);
            buffer_[i] = hann * std::complex<double>(page.samples[2 * i], page.samples[2 * i + 1]);
        }
        eq::detail::fft(buffer_, false);
        std::array<double, 64> power{};
        // Pack L and R into one complex transform. Positive/negative bins
        // recover mean stereo power even for a perfectly anti-phase signal.
        const double scale = 4.0 / (double(n) * n);
        for (unsigned k = 1; k < n / 2; ++k) {
            const double hz = double(k) * page.rate / n;
            if (hz < 20 || hz > 20000)
                continue;
            const auto bin =
                std::clamp<long>(std::lround(63 * std::log(hz / 20) / std::log(1000.0)), 0, 63);
            power[bin] =
                std::max(power[bin], scale * (std::norm(buffer_[k]) + std::norm(buffer_[n - k])));
        }
        cached_.clear();
        cached_.reserve(power.size());
        for (const auto value : power)
            cached_.append(std::clamp(10 * std::log10(std::max(value, 1.e-12)), -120.0, 24.0));
        return cached_;
    }

  private:
    static constexpr unsigned maxWindow = 65536;
    static constexpr unsigned ready = 4;
    struct Page {
        std::array<double, 2 * maxWindow> samples;
        unsigned length = 0, rate = 0;
    };
    std::array<Page, 3> pages_;
    static_assert(std::atomic<unsigned>::is_always_lock_free);
    std::atomic<unsigned> exchange_{1};
    unsigned writer_ = 0, reader_ = 2, producerRate_ = 0, cachedRate_ = 0;
    size_t count_ = 0;
    std::vector<std::complex<double>> buffer_;
    QVariantList cached_;
};
