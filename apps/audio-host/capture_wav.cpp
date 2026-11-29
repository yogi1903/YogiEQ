#include "capture_wav.hpp"
#include "pcm.hpp"
#include <QDataStream>
#include <QtEndian>
#include <limits>

namespace {
constexpr quint32 riffLimit = std::numeric_limits<quint32>::max();

quint16 stereoFrameBytes(eq::io::Format format) {
    return 2 * (format.bits / 8);
}

QByteArray waveHeader(eq::io::Format format, quint32 dataBytes) {
    const auto frameBytes = stereoFrameBytes(format);
    const bool extensible = !format.floatingPoint && (format.validBits != format.bits || format.bits > 16);
    const quint32 fmtSize = extensible ? 40 : format.floatingPoint ? 18 : 16;
    const quint16 formatTag = extensible ? 0xfffe : format.floatingPoint ? 3 : 1;

    QByteArray bytes;
    QDataStream out(&bytes, QIODevice::WriteOnly);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("RIFF", 4);
    out << quint32(0);
    out.writeRawData("WAVEfmt ", 8);
    out << fmtSize << formatTag << quint16(2) << quint32(format.rate)
        << quint32(format.rate * frameBytes) << frameBytes << quint16(format.bits);
    if (extensible) {
        out << quint16(22) << quint16(format.validBits) << quint32(3); // FL, FR
        // KSDATAFORMAT_SUBTYPE_PCM, as a little-endian Windows GUID.
        out << quint32(1) << quint16(0) << quint16(0x10);
        out.writeRawData("\x80\x00\x00\xaa\x00\x38\x9b\x71", 8);
    } else if (format.floatingPoint) {
        out << quint16(0);
    }
    if (extensible || format.floatingPoint) {
        out.writeRawData("fact", 4);
        out << quint32(4) << quint32(dataBytes / frameBytes);
    }
    out.writeRawData("data", 4);
    out << dataBytes;
    qToLittleEndian<quint32>(quint32(bytes.size() - 8) + dataBytes, bytes.data() + 4);
    return bytes;
}

bool writeAll(QFile& file, const char* data, qint64 length) {
    while (length > 0) {
        const auto written = file.write(data, length);
        if (written <= 0)
            return false;
        data += written;
        length -= written;
    }
    return true;
}

QString fileError(const QFile& file) {
    return QStringLiteral("%1: %2").arg(file.fileName(), file.errorString());
}
} // namespace

CaptureWav::~CaptureWav() {
    if (file_.isOpen()) {
        QString ignored;
        close(ignored);
    }
}

bool CaptureWav::open(const QString& path, eq::io::Format format, QString& error) {
    error.clear();
    if (file_.isOpen()) {
        error = QStringLiteral("A capture file is already open.");
        return false;
    }
    if (!eq::io::supported(format) || quint64(format.rate) * stereoFrameBytes(format) > riffLimit) {
        error = QStringLiteral("The negotiated stereo format cannot be represented in a WAV file.");
        return false;
    }
    file_.setFileName(path);
    if (!file_.open(QIODevice::WriteOnly | QIODevice::NewOnly | QIODevice::Unbuffered,
                    QFileDevice::ReadOwner | QFileDevice::WriteOwner)) {
        error = fileError(file_);
        return false;
    }
    const auto header = waveHeader(format, 0);
    if (!writeAll(file_, header.constData(), header.size())) {
        error = fileError(file_);
        file_.remove();
        return false;
    }
    format_ = format;
    headerBytes_ = quint32(header.size());
    dataBytes_ = 0;
    writeError_.clear();
    return true;
}

bool CaptureWav::append(const void* source, std::size_t frames, QString& error) {
    error.clear();
    if (!file_.isOpen() || (!source && frames)) {
        error = QStringLiteral("Appending capture frames requires an open file and valid sample data.");
        return false;
    }
    if (!writeError_.isEmpty()) {
        error = writeError_;
        return false;
    }
    const auto frameBytes = stereoFrameBytes(format_);
    const auto remaining = riffLimit - (headerBytes_ - 8) - dataBytes_;
    if (frames > remaining / frameBytes) {
        error = QStringLiteral("Capture exceeds the RIFF/WAVE 4 GiB limit.");
        return false;
    }
    const auto bytes = quint32(frames * frameBytes);
    if (!writeAll(file_, static_cast<const char*>(source), bytes)) {
        writeError_ = fileError(file_);
        // Keep a short write from becoming an unreported partial audio frame.
        if (!file_.resize(qint64(headerBytes_) + dataBytes_))
            writeError_ += QStringLiteral(" Could not truncate the incomplete audio block.");
        error = writeError_;
        return false;
    }
    dataBytes_ += bytes;
    return true;
}

bool CaptureWav::close(QString& error) {
    error.clear();
    if (!file_.isOpen())
        return true;
    const auto header = waveHeader(format_, dataBytes_);
    error = writeError_;
    if (!file_.seek(0) || !writeAll(file_, header.constData(), header.size()) || !file_.flush()) {
        const auto detail = QStringLiteral("Could not finalize the capture. ") + fileError(file_);
        error = error.isEmpty() ? detail : error + ' ' + detail;
    }
    file_.close();
    if (file_.error() != QFileDevice::NoError && error.isEmpty())
        error = fileError(file_);
    return error.isEmpty();
}
