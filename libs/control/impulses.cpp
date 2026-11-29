#include "config.hpp"
#include <QFile>
#include <QFileInfo>
#include <QTemporaryFile>
#include <QtEndian>
#include <zlib.h>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <optional>
#include <stdexcept>

namespace studio {
namespace {
constexpr quint32 maxEntryBytes = 256u * 1024u * 1024u;
quint16 u16(const char* p) {
    return qFromLittleEndian<quint16>(p);
}
quint32 u32(const char* p) {
    return qFromLittleEndian<quint32>(p);
}
std::filesystem::path fsPath(const QString& p) {
#ifdef _WIN32
    return p.toStdWString();
#else
    return p.toStdString();
#endif
}
QByteArray unpack(const QByteArray& archive, const char* central) {
    auto offset = u32(central + 42), packed = u32(central + 20), size = u32(central + 24);
    if (size > maxEntryBytes || quint64(offset) + 30 > quint64(archive.size()) || u16(central + 8) & 1)
        throw std::runtime_error("Unsupported or oversized ZIP member");
    const char* local = archive.constData() + offset;
    if (u32(local) != 0x04034b50)
        throw std::runtime_error("Invalid ZIP member header");
    quint64 start = quint64(offset) + 30 + u16(local + 26) + u16(local + 28);
    if (start + packed > quint64(archive.size()))
        throw std::runtime_error("Truncated ZIP member");
    const char* input = archive.constData() + start;
    QByteArray out;
    if (u16(central + 10) == 0 && packed == size)
        out = QByteArray(input, size);
    else if (u16(central + 10) == 8) {
        out.resize(size);
        z_stream s{};
        s.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(input));
        s.avail_in = packed;
        s.next_out = reinterpret_cast<Bytef*>(out.data());
        s.avail_out = size;
        if (inflateInit2(&s, -MAX_WBITS) != Z_OK)
            throw std::runtime_error("Cannot open ZIP decoder");
        int rc = inflate(&s, Z_FINISH);
        inflateEnd(&s);
        if (rc != Z_STREAM_END || s.total_out != size)
            throw std::runtime_error("Damaged WAV in ZIP");
    } else
        throw std::runtime_error("Unsupported ZIP compression");
    if (crc32(0, reinterpret_cast<const Bytef*>(out.constData()), size) != u32(central + 16))
        throw std::runtime_error("IR checksum mismatch");
    return out;
}
eq::Impulse fromZip(QString path, unsigned rate) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > 512ll * 1024 * 1024)
        throw std::runtime_error("Cannot open IR archive or archive exceeds 512 MiB");
    auto bytes = file.readAll();
    const char* base = bytes.constData();
    qsizetype end = bytes.size() - 22;
    for (; end >= 0 && end >= bytes.size() - 65557; --end)
        if (u32(base + end) == 0x06054b50 && end + 22 + u16(base + end + 20) == bytes.size())
            break;
    if (end < 0 || end < bytes.size() - 65557 || u16(base + end + 4) != 0 || u16(base + end + 6) != 0)
        throw std::runtime_error("Invalid ZIP directory");
    quint64 pos = u32(base + end + 16), budget = 0;
    std::optional<eq::Impulse> best;
    for (unsigned i = 0; i < u16(base + end + 10); ++i) {
        if (pos + 46 > quint64(end) || u32(base + pos) != 0x02014b50)
            throw std::runtime_error("Truncated ZIP directory");
        const char* entry = base + pos;
        pos += 46u + u16(entry + 28) + u16(entry + 30) + u16(entry + 32);
        if (pos > quint64(end))
            throw std::runtime_error("Invalid member name");
        QString name = QString::fromUtf8(entry + 46, u16(entry + 28));
        if (!name.endsWith(".wav", Qt::CaseInsensitive) || name.startsWith("__MACOSX/"))
            continue;
        budget += u32(entry + 24);
        if (budget > 1024ull * 1024 * 1024)
            throw std::runtime_error("IR archive exceeds its expansion budget");
        const auto raw = unpack(bytes, entry);
        QTemporaryFile tmp;
        if (!tmp.open() || tmp.write(raw) != raw.size() || !tmp.flush())
            throw std::runtime_error("Cannot read temporary IR");
        tmp.close();
        auto candidate = eq::loadWav(fsPath(tmp.fileName()));
        if (candidate.sampleRate == rate)
            return candidate;
        if (!best || std::abs(std::log(double(candidate.sampleRate) / rate)) <
                         std::abs(std::log(double(best->sampleRate) / rate)))
            best = std::move(candidate);
    }
    if (!best)
        throw std::runtime_error("Archive contains no WAV impulse responses");
    return std::move(*best);
}
std::vector<double> changeRate(const std::vector<double>& src, double ratio, bool extend) {
    if (src.empty())
        return {};
    const size_t n = static_cast<size_t>(std::ceil(src.size() * ratio));
    if (n > 32u * 1024u * 1024u)
        throw std::runtime_error("Resampled IR exceeds 32 million taps");
    std::vector<double> result(n);
    const double cutoff = std::min(1.0, ratio);
    constexpr int radius = 24;
    auto sinc = [](double x) {
        return std::abs(x) < 1e-12 ? 1. : std::sin(std::numbers::pi * x) / (std::numbers::pi * x);
    };
    for (size_t i = 0; i < n; ++i) {
        double t = i / ratio;
        auto center = static_cast<ptrdiff_t>(std::floor(t));
        for (ptrdiff_t j = std::max<ptrdiff_t>(0, center - radius + 1);
             j < std::min<ptrdiff_t>(src.size(), center + radius + 1); ++j) {
            double x = t - j;
            result[i] += src[j] * cutoff * sinc(x * cutoff) * sinc(x / radius) / ratio;
        }
    }
    if (extend) {
        // Preserve DC gain, and carry the old signed Nyquist gain into the newly exposed high band.
        double dc = 0, sum = 0, nyquist = 0;
        for (size_t i = 0; i < src.size(); ++i) {
            dc += src[i];
            nyquist += (i % 2 ? -1 : 1) * src[i];
        }
        if (ratio > 1 && n > 2u * radius) {
            size_t peak = std::max_element(result.begin(), result.end(),
                                           [](double a, double b) { return std::abs(a) < std::abs(b); }) -
                          result.begin();
            for (int k = -radius; k <= radius; ++k) {
                auto j = static_cast<ptrdiff_t>(peak) + k;
                if (j < 0 || size_t(j) >= n)
                    continue;
                result[j] += nyquist * ((k == 0 ? 1. : 0.) -
                                        sinc(k / ratio) * sinc(double(k) / (radius + 1)) / ratio);
            }
        }
        for (double v : result)
            sum += v;
        result[0] += dc - sum;
    }
    return result;
}
} // namespace
std::shared_ptr<const eq::Impulse> impulseAt(const QString& path, unsigned rate, bool extend) {
    if (path.isEmpty())
        return {};
    auto ir =
        path.endsWith(".zip", Qt::CaseInsensitive) ? fromZip(path, rate) : eq::loadWav(fsPath(path));
    if (ir.sampleRate != rate) {
        const double ratio = double(rate) / ir.sampleRate;
        ir.left = changeRate(ir.left, ratio, extend);
        ir.right = changeRate(ir.right, ratio, extend);
        ir.alignmentDelayFrames = unsigned(std::llround(ir.alignmentDelayFrames * ratio));
        ir.sampleRate = rate;
    }
    return std::make_shared<eq::Impulse>(std::move(ir));
}
} // namespace studio
