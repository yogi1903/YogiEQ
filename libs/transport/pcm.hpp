#pragma once
#include "device.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <span>

namespace eq::io {
// The native bridges expose interleaved little-endian stereo with significant bits left aligned.
inline bool supported(Format f) noexcept {
    if (f.rate == 0 || f.validBits == 0 || f.validBits > f.bits)
        return false;
    if (f.floatingPoint)
        return f.validBits == f.bits && (f.bits == 32 || f.bits == 64);
    return f.bits == 16 || f.bits == 24 || f.bits == 32;
}
inline void decode(const void* src, std::span<double> samples, Format f) noexcept {
    auto p = static_cast<const unsigned char*>(src);
    for (auto& value : samples) {
        if (f.floatingPoint && f.bits == 64)
            std::memcpy(&value, p, 8);
        else if (f.floatingPoint) {
            float v;
            std::memcpy(&v, p, 4);
            value = v;
        } else {
            std::int64_t word = 0;
            for (unsigned i = 0; i < f.bits / 8; ++i)
                word |= std::int64_t(p[i]) << (8 * i);
            if (word & (std::int64_t{1} << (f.bits - 1)))
                word -= std::int64_t{1} << f.bits;
            value = std::ldexp(static_cast<double>(word >> (f.bits - f.validBits)), 1 - f.validBits);
        }
        p += f.bits / 8;
    }
}
inline void encode(std::span<const double> samples, void* dst, Format f) noexcept {
    auto p = static_cast<unsigned char*>(dst);
    for (double value : samples) {
        if (!std::isfinite(value))
            value = 0;
        if (f.floatingPoint && f.bits == 64)
            std::memcpy(p, &value, 8);
        else if (f.floatingPoint) {
            auto v = static_cast<float>(value);
            std::memcpy(p, &v, 4);
        } else {
            const auto scale = std::int64_t{1} << (f.validBits - 1);
            auto word = static_cast<std::uint32_t>(std::clamp<std::int64_t>(
                            std::llround(std::clamp(value, -1.0, 1.0) * scale), -scale, scale - 1))
                        << (f.bits - f.validBits);
            for (unsigned i = 0; i < f.bits / 8; ++i)
                p[i] = static_cast<unsigned char>(word >> (8 * i));
        }
        p += f.bits / 8;
    }
}
} // namespace eq::io
