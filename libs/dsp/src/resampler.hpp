#pragma once
#include "eq/dsp.hpp"
#include <cstddef>
#include <memory>

namespace eq::detail {
// Preparation and destruction belong to the control thread. push() consumes one
// stereo input frame. Provide ceil(outputRate/inputRate) output frame slots.
class Resampler {
public:
    Resampler(unsigned inputRate, unsigned outputRate, Quality quality);
    ~Resampler();
    Resampler(Resampler&&) noexcept;
    Resampler& operator=(Resampler&&) noexcept;
    Resampler(const Resampler&) = delete;
    Resampler& operator=(const Resampler&) = delete;
    std::size_t push(double left, double right, double* output, std::size_t frameCapacity) noexcept;
    // Output samples. LowLatency uses its group delay at 1 kHz, as it is minimum-phase.
    double latencyFrames() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
}
