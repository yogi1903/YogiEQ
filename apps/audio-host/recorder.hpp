#pragma once

#include "device.hpp"
#include <QVariantMap>
#include <memory>

class DiagnosticRecorder {
  public:
    struct Limits {
        unsigned segmentSeconds = 60;
        unsigned totalSeconds = 300;
        std::uint64_t totalBytes = 256ull * 1024 * 1024;
    };

    DiagnosticRecorder();
    explicit DiagnosticRecorder(Limits limits);
    ~DiagnosticRecorder();
    // The owner serializes configure and telemetry on its control threads.
    void configure(bool enabled, const QString& directory);
    QVariantMap telemetry() const;

    // Single non-blocking producer. begin copies input before an in-place render
    // can overwrite it. Every successful begin must be paired with one finish.
    bool begin(const void* source, std::size_t inputFrames, eq::io::Format input,
               std::size_t outputFrames, eq::io::Format output) noexcept;
    void finish(const void* output) noexcept;

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
