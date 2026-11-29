#pragma once
#include "device.hpp"
#include <QVariantMap>
#include <memory>

class Processor {
  public:
    Processor();
    ~Processor();
    Processor(const Processor&) = delete;
    Processor& operator=(const Processor&) = delete;
    void setState(QVariantMap active, QVariantMap reference);
    // Called on the native device management thread before the first callback of a format epoch.
    static bool prepare(void*, eq::io::Format input, eq::io::Format output, std::size_t maxFrames);
    static void render(void*, const eq::io::AudioBlock&) noexcept;
    QVariantMap telemetry();

  private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};
