#include "capture_wav.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <array>
#include <iostream>
#include <limits>
#include <stdexcept>
#ifdef Q_OS_UNIX
#include <csignal>
#include <sys/resource.h>
#endif

namespace {
void require(bool condition, const char* reason) {
    if (!condition)
        throw std::runtime_error(reason);
}

unsigned read16(const QByteArray& bytes, qsizetype pos) {
    return quint8(bytes.at(pos)) | (quint32(quint8(bytes.at(pos + 1))) << 8);
}

quint32 read32(const QByteArray& bytes, qsizetype pos) {
    return read16(bytes, pos) | (quint32(read16(bytes, pos + 2)) << 16);
}

QByteArray readFile(const QString& path) {
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "could not reopen the capture");
    return file.readAll();
}

// Walk the RIFF chunks independently. This also catches wrong lengths, offsets, or padding.
void inspect(const QString& path, eq::io::Format format, const QByteArray& payload) {
    const auto file = readFile(path);
    require(file.size() >= 44 && file.startsWith("RIFF") && file.mid(8, 4) == "WAVE", "RIFF signature");
    require(read32(file, 4) == quint64(file.size() - 8), "RIFF length");
    const unsigned frameBytes = 2 * (format.bits / 8);
    bool gotFormat = false, gotData = false, gotFact = false;
    for (qsizetype cursor = 12; cursor < file.size();) {
        require(cursor + 8 <= file.size(), "truncated chunk");
        const auto name = file.mid(cursor, 4);
        const auto len = read32(file, cursor + 4);
        cursor += 8;
        require(len <= quint64(file.size() - cursor), "chunk exceeds file");
        if (name == "fmt ") {
            require(!gotFormat && len >= 16, "format chunk");
            gotFormat = true;
            const auto tag = read16(file, cursor);
            require(read16(file, cursor + 2) == 2, "channel count");
            require(read32(file, cursor + 4) == format.rate, "sample rate");
            require(read32(file, cursor + 8) == format.rate * frameBytes, "byte rate");
            require(read16(file, cursor + 12) == frameBytes, "frame alignment");
            require(read16(file, cursor + 14) == format.bits, "container bits");
            if (tag == 0xfffe) {
                require(!format.floatingPoint && len == 40 && read16(file, cursor + 16) == 22, "extensible format");
                require(read16(file, cursor + 18) == format.validBits && read32(file, cursor + 20) == 3, "valid bits and FL/FR mask");
                require(file.mid(cursor + 24, 16).toHex() == "0100000000001000800000aa00389b71", "PCM GUID");
            } else if (format.floatingPoint) {
                require(tag == 3 && len == 18 && read16(file, cursor + 16) == 0, "IEEE float extended format");
            } else {
                require(tag == 1 && len == 16 && format.validBits == format.bits, "PCM format");
            }
        } else if (name == "fact") {
            require(len >= 4 && read32(file, cursor) == quint64(payload.size()) / frameBytes, "fact frame count");
            gotFact = true;
        } else if (name == "data") {
            require(!gotData && gotFormat && file.mid(cursor, len) == payload, "literal interleaved payload");
            gotData = true;
        }
        cursor += len + (len & 1);
    }
    require(gotFormat && gotData && (!format.floatingPoint || gotFact), "required WAV chunks");
}

void roundTrip(const QTemporaryDir& dir, eq::io::Format format, int number) {
    const auto path = dir.filePath(QString::number(number) + ".wav");
    const auto frameBytes = 2 * (format.bits / 8);
    auto payload = QByteArray(5 * frameBytes, '\0');
    for (int i = 0; i < payload.size(); ++i)
        payload[i] = char((i * 47 + 139) & 255);
    CaptureWav writer;
    QString error;
    require(writer.open(path, format, error) && error.isEmpty(), "open valid format");
#ifdef Q_OS_UNIX
    constexpr auto others = QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ExeGroup |
                            QFileDevice::ReadOther | QFileDevice::WriteOther | QFileDevice::ExeOther;
    require(!(QFile::permissions(path) & others), "capture file must be private at creation");
#endif
    require(!writer.open(path, format, error) && !error.isEmpty(), "reject double open");
    require(writer.append(nullptr, 0, error), "empty append");
    require(writer.append(payload.constData(), 2, error), "first block");
    require(!writer.append(nullptr, 1, error), "reject missing input");
    require(!writer.append(payload.constData(), std::numeric_limits<std::size_t>::max(), error), "RIFF bound before multiplication or read");
    require(writer.append(payload.constData() + 2 * frameBytes, 3, error), "second block");
    require(writer.close(error) && error.isEmpty(), "finalize");
    inspect(path, format, payload);
    require(!writer.append(payload.constData(), 1, error), "reject append after close");
    require(!writer.open(path, format, error), "preserve prior capture");
    inspect(path, format, payload);
}

#if defined(Q_OS_UNIX) && defined(RLIMIT_FSIZE)
void shortWrite(const QTemporaryDir& dir) {
    CaptureWav writer;
    QString error;
    const QString path = dir.filePath("short.wav");
    const eq::io::Format format{48000, 16, 16, false};
    const QByteArray good = QByteArray::fromHex("beef1234");
    require(writer.open(path, format, error) && writer.append(good.constData(), 1, error), "open partial capture");

    rlimit previous{};
    require(getrlimit(RLIMIT_FSIZE, &previous) == 0 && previous.rlim_cur >= 128, "get file quota");
    auto quota = previous;
    quota.rlim_cur = 128;
    const auto oldSignal = std::signal(SIGXFSZ, SIG_IGN);
    require(oldSignal != SIG_ERR && setrlimit(RLIMIT_FSIZE, &quota) == 0, "set temporary file quota");
    const QByteArray tooBig(1024, 'z');
    const bool rejected = !writer.append(tooBig.constData(), 256, error) && !error.isEmpty();
    const bool quotaRestored = setrlimit(RLIMIT_FSIZE, &previous) == 0;
    std::signal(SIGXFSZ, oldSignal);

    require(quotaRestored && rejected, "short write must report a disk error");
    require(!writer.close(error) && !error.isEmpty(), "finalization must preserve the disk error");
    inspect(path, format, good);
}
#endif
} // namespace

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    try {
        require(dir.isValid(), "temporary directory");
        const std::array<eq::io::Format, 8> formats{{
            {44100, 16, 16, false}, {48000, 24, 24, false}, {96000, 32, 24, false}, {48000, 24, 20, false},
            {192000, 32, 32, false}, {768000, 32, 32, true}, {44100, 64, 64, true}, {48000, 16, 12, false}}};
        for (int i = 0; i < int(formats.size()); ++i)
            roundTrip(dir, formats[i], i);

        CaptureWav writer;
        QString error;
        const auto path = dir.filePath("empty.wav");
        const std::array<eq::io::Format, 4> invalid{{
            {0, 16, 16, false}, {48000, 32, 24, true}, {48000, 24, 28, false}, {0xffffffff, 64, 64, true}}};
        for (auto format : invalid)
            require(!writer.open(path, format, error) && !error.isEmpty() && !QFile::exists(path), "reject invalid format");
        require(!writer.open(dir.filePath("missing/child.wav"), formats[0], error) && !error.isEmpty(), "path error");
        require(writer.open(path, formats[6], error) && writer.close(error), "finalize empty capture");
        inspect(path, formats[6], {});
#if defined(Q_OS_UNIX) && defined(RLIMIT_FSIZE)
        shortWrite(dir);
#endif
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
    return 0;
}
