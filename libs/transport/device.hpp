#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace eq::io {
struct Device {
    std::string id, name;
};
struct Format {
    std::uint32_t rate{};
    std::uint16_t bits{}, validBits{};
    bool floatingPoint{};
    bool operator==(const Format&) const = default;
};
struct RouteConfig {
    std::string device;
    bool shared = false;
    std::uint32_t maxRate = 0;
    int bits = 0, latencyMs = 30, holdSeconds = 0;
    bool strictBypass = false;
    bool (*prepare)(void*, Format, Format, std::size_t) = nullptr;
    bool toneActive = false;
    int preferredPeriodMs = 0;
};
struct AudioBlock {
    const void* input;
    void* output;
    std::size_t frames;
    Format format;
    Format outputFormat{};
    std::size_t outputFrames = 0;
    bool exclusiveInput = false, exclusiveOutput = false;
};
using Render = void (*)(void*, const AudioBlock&) noexcept;
class DeviceBackend {
  public:
    virtual ~DeviceBackend() = default;
    virtual std::vector<Device> devices() = 0;
    virtual void start(const RouteConfig&, Render, void*) = 0;
    virtual void stop() noexcept = 0;
    virtual std::string status() = 0;
};
std::unique_ptr<DeviceBackend> makeBackend();
} // namespace eq::io
