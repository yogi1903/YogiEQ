#pragma once

#include "device.hpp"
#include <QFile>
#include <QString>

// Worker-thread writer for the native bridge's interleaved little-endian stereo frames.
class CaptureWav {
  public:
    ~CaptureWav();
    bool open(const QString& path, eq::io::Format format, QString& error);
    bool append(const void* source, std::size_t frames, QString& error);
    bool close(QString& error);

  private:
    QFile file_;
    eq::io::Format format_{};
    quint32 headerBytes_{};
    quint32 dataBytes_{};
    QString writeError_;
};
