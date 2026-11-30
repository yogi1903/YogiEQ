#pragma once

#include <cstddef>
#include <filesystem>
#include <memory>
#include <span>
#include <vector>

namespace eq {

enum class FilterType { Peak, LowShelf, HighShelf, LowPass, HighPass, Notch };
enum class Channel { Both, Left, Right };
enum class Quality { LowLatency, HQ, Performance, Ultimate, Reconstruction };
enum class Waveform { Sine, Pink };

struct Band {
    FilterType type = FilterType::Peak;
    Channel channel = Channel::Both;
    double frequency = 1000.0;
    double gain = 0.0;
    double q = 1.0;
    bool enabled = true;
};

struct Impulse {
    unsigned sampleRate = 0;
    std::vector<double> left;
    std::vector<double> right; // Empty means use the mono left kernel for both channels.
    unsigned alignmentDelayFrames = 0; // Known pure delay, e.g. center of a generated linear-phase FIR.
};

struct Tone {
    bool enabled = false;
    double frequency = 1000.0;
    double levelDb = -20.0;
    Channel channel = Channel::Both;
    Waveform waveform = Waveform::Sine;
    double bandwidthOct = 0.0; // Pink noise: zero is full band; positive values set octave width.
};

struct Settings {
    std::vector<Band> bands;
    double tiltDbOct = 0.0;
    bool excludeMidrange = false;
    double trimDb = 0.0, volumeDb = 0.0, balance = 0.0; // balance -1=L, +1=R.
    bool ahr = false, mute = false, convolutionEnabled = true, swapIR = false;
    bool match = false;
    double matchOffsetDb = 0.0;
    Tone tone;
    std::shared_ptr<const Impulse> impulse;
};

struct Meter {
    double peakDbfs;
    double headroomDb; // Current applied AHR attenuation as a positive number.
    bool clipped;
    bool wouldClip;
};

Impulse loadWav(const std::filesystem::path& path);
Impulse resampleImpulse(const Impulse&, unsigned outputRate);
double impulseResponseDb(const Impulse&, double frequency, Channel side = Channel::Both);
std::vector<double> impulseResponseGridDb(const Impulse&, std::span<const double> frequencies,
                                          Channel side = Channel::Both);

// EQ, tilt, per-preset trim and convolution. Global volume and headroom are excluded.
double responseDb(const Settings&, double sampleRate, double frequency, Channel side = Channel::Both);
std::vector<double> responseGridDb(const Settings&, double sampleRate,
                                   std::span<const double> frequencies, Channel side = Channel::Both);

// Call only after host verifies source and sink PCM representation, channel order, rate and clock.
bool copyBypass(std::span<const std::byte> input, std::span<std::byte> output) noexcept;

class Engine {
public:
    // Construct, replace and destroy on a control thread. Mismatched IRs are resampled during preparation.
    // A compatible transportSource allows graph edits to reuse an expensive prepared FIR.
    // Source and replacement must share a single render lane, never process concurrently.
    Engine(unsigned inputRate, unsigned outputRate, unsigned maxBlockFrames,
           const Settings& active, const Settings& reference = {}, Quality quality = Quality::LowLatency,
           const Engine* transportSource = nullptr);
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;
    Engine(Engine&&) noexcept;
    Engine& operator=(Engine&&) noexcept;

    // Interleaved stereo. Invalid capacity, block size or channel count returns zero without consuming input.
    // Use disjoint input/output storage if rates differ. Only one thread may call process at a time.
    std::size_t process(std::span<const double> inputStereo, std::span<double> outputStereo,
                        bool compareHeld = false) noexcept;
    // Apply on the same audio thread as process. Level changes are de-clicked.
    void setLevels(double volumeDb, double balance, bool mute) noexcept;
    void setTone(const Tone& tone) noexcept;
    void setMatch(bool enabled, double offsetDb) noexcept;
    std::size_t outputCapacity(std::size_t inputFrames) const noexcept;
    double latencyFrames() const noexcept; // In output-rate frames.
    // Transfer a running stream to a freshly prepared graph on the same render thread.
    // Previous is retired after this call. The booleans attest identical routed impulse responses.
    void continueFrom(Engine& previous, bool sameActiveIR, bool sameReferenceIR) noexcept;
    double estimateMatchDb(bool enabled, double offsetDb) const noexcept;
    double matchDb() const noexcept;       // Thread-safe read of the requested signed comparison gain.
    Meter meter() const noexcept;
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace eq
