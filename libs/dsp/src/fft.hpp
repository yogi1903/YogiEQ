#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>
#include <span>

namespace eq::detail {
// In-place radix-2 transform. The caller supplies power-of-two storage.
inline void fft(std::span<std::complex<double>> x, bool inverse) noexcept {
    const auto n = x.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        auto bit = n >> 1;
        while (j & bit) { j ^= bit; bit >>= 1; }
        j ^= bit;
        if (i < j) std::swap(x[i], x[j]);
    }
    for (std::size_t width = 2; width <= n; width <<= 1) {
        const double angle = (inverse ? 2.0 : -2.0) * std::numbers::pi / double(width);
        const std::complex<double> step{std::cos(angle), std::sin(angle)};
        for (std::size_t base = 0; base < n; base += width) {
            std::complex<double> weight{1.0, 0.0};
            for (std::size_t j = 0; j < width / 2; ++j) {
                auto& a = x[base + j];
                auto& b = x[base + j + width / 2];
                const auto odd = b * weight;
                b = a - odd;
                a += odd;
                weight *= step;
            }
        }
    }
    if (inverse && n) {
        const double scale = 1.0 / double(n);
        for (auto& v : x) v *= scale;
    }
}
}
