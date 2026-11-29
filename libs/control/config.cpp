#include "config.hpp"
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QUrl>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

namespace studio {
QString localPath(QString url) {
    QUrl u(url);
    return u.isLocalFile() ? u.toLocalFile() : url;
}
QVariantMap defaults() {
    return {{"version", 1},
            {"bands", QVariantList{}},
            {"selected", -1},
            {"presetName", "Blank"},
            {"volumeDb", -12.0},
            {"trimDb", 0.0},
            {"balance", 0.0},
            {"tiltDbOct", 0.0},
            {"excludeMidrange", false},
            {"ahr", false},
            {"mute", false},
            {"bypass", false},
            {"locked", false},
            {"editChannel", "Both"},
            {"sortDescending", false},
            {"zoomDb", 20},
            {"compareHeld", false},
            {"match", false},
            {"matchOffset", 0},
            {"comparePreset", "No EQ"},
            {"tone", false},
            {"toneFrequency", 1000},
            {"toneLevel", -20},
            {"toneWave", "Sine"},
            {"toneChannel", "Both"},
            {"toneBandwidth", "Full"},
            {"convolution", false},
            {"irName", ""},
            {"irPath", ""},
            {"irSwap", false},
            {"irLong", false},
            {"irExtend", true},
            {"upsampleTier", "Off"},
            {"upsampleRate", 768000},
            {"device", ""},
            {"shared", false},
            {"bits", 0},
            {"period", "Auto"},
            {"diagnostics", false},
            {"presetMemory", "Ask"},
            {"latencyMs", 30},
            {"holdSeconds", 0},
            {"target", "None"},
            {"spectrumEnabled", true},
            {"displayBounds", true},
            {"displayOriginal", false},
            {"displayMeasured", true},
            {"curveOffset", 0},
            {"startAtLogin", false},
            {"startInTray", false},
            {"startupDevicePolicy", "Never"},
            {"recordAudio", false},
            {"volumeKeys", false},
            {"volumeStep", 0.5},
            {"measurement", QVariantMap{}},
            {"measurementName", ""}};
}
QString typeName(QString t) {
    t.remove(' ');
    t = t.toLower();
    if (t == "lowshelf")
        return "LowShelf";
    if (t == "highshelf")
        return "HighShelf";
    if (t == "lowpass")
        return "LowPass";
    if (t == "highpass")
        return "HighPass";
    if (t == "notch")
        return "Notch";
    return "Peak";
}
QVariantMap cleanBand(QVariantMap b) {
    b["type"] = typeName(b.value("type").toString());
    if (b["channel"] != "Left" && b["channel"] != "Right")
        b["channel"] = "Both";
    auto bound = [&](const QString& key, double fallback, double low, double high) {
        bool ok = false;
        const double n = b.value(key).toDouble(&ok);
        b[key] = ok && std::isfinite(n) ? std::clamp(n, low, high) : fallback;
    };
    bound("frequency", 1000, 20, 20000);
    bound("gain", 0, -36, 36);
    bound("q", 1, .1, 50);
    b["enabled"] = b.value("enabled", true).toBool();
    return b;
}
static eq::Channel channel(const QString& c) {
    if (c == "Left")
        return eq::Channel::Left;
    if (c == "Right")
        return eq::Channel::Right;
    return eq::Channel::Both;
}
eq::Settings dspSettings(const QVariantMap& s) {
    using namespace eq;
    Settings cfg;
    const QMap<QString, FilterType> types = {
        {"Peak", FilterType::Peak},           {"LowShelf", FilterType::LowShelf},
        {"HighShelf", FilterType::HighShelf}, {"LowPass", FilterType::LowPass},
        {"HighPass", FilterType::HighPass},   {"Notch", FilterType::Notch}};
    for (const auto& item : s.value("bands").toList()) {
        auto b = cleanBand(item.toMap());
        cfg.bands.push_back({types.value(b["type"].toString()), channel(b["channel"].toString()),
                             b["frequency"].toDouble(), b["gain"].toDouble(), b["q"].toDouble(),
                             b["enabled"].toBool()});
    }
    cfg.trimDb = s.value("trimDb").toDouble();
    cfg.volumeDb = s.value("volumeDb").toDouble();
    cfg.tiltDbOct = s.value("tiltDbOct").toDouble();
    cfg.balance = s.value("balance").toDouble();
    cfg.excludeMidrange = s.value("excludeMidrange").toBool();
    cfg.mute = s.value("mute").toBool();
    cfg.ahr = s.value("ahr").toBool();
    cfg.match = s.value("match").toBool();
    cfg.matchOffsetDb = s.value("matchOffset").toDouble();
    cfg.swapIR = s.value("irSwap").toBool();
    cfg.convolutionEnabled = s.value("convolution").toBool();
    auto bw = s.value("toneBandwidth").toString();
    cfg.tone = {s.value("tone").toBool(),
                s.value("toneFrequency", 1000).toDouble(),
                s.value("toneLevel", -20).toDouble(),
                channel(s.value("toneChannel").toString()),
                s.value("toneWave").toString().startsWith("Pink") ? Waveform::Pink : Waveform::Sine,
                bw.startsWith("1/3") || bw.contains(QChar(0x2153)) ? 1. / 3
                : bw.startsWith("1")                               ? 1.
                                                                   : 0.};
    return cfg;
}
eq::Quality quality(const QString& s) {
    if (s == "Ultra" || s == "Ultimate")
        return eq::Quality::Ultimate;
    if (s == "High" || s == "Performance")
        return eq::Quality::Performance;
    if (s == "Balanced" || s == "HQ")
        return eq::Quality::HQ;
    if (s == "Reconstruction")
        return eq::Quality::Reconstruction;
    return eq::Quality::LowLatency;
}
QString persistAsset(const QString& path, const QString& root) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        throw std::runtime_error(f.errorString().toStdString());
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&f) || !f.seek(0))
        throw std::runtime_error("Could not read asset");
    QDir d(root);
    if (!d.mkpath("assets"))
        throw std::runtime_error("Cannot create local asset directory");
    QString dest =
        d.filePath("assets/" + hash.result().toHex() + "." + QFileInfo(path).suffix().toLower());
    if (QFileInfo::exists(dest))
        return dest;
    QSaveFile out(dest);
    if (!out.open(QIODevice::WriteOnly))
        throw std::runtime_error(out.errorString().toStdString());
    while (!f.atEnd()) {
        auto block = f.read(1 << 18);
        if (block.isEmpty() || out.write(block) != block.size())
            throw std::runtime_error("Asset copy failed");
    }
    if (!out.commit())
        throw std::runtime_error(out.errorString().toStdString());
    return dest;
}
QString storeKernel(const QVector<double>& taps, unsigned rate, const QString& root) {
    QByteArray b;
    auto u32 = [&](quint32 v) {
        v = qToLittleEndian(v);
        b.append(reinterpret_cast<const char*>(&v), 4);
    };
    auto u16 = [&](quint16 v) {
        v = qToLittleEndian(v);
        b.append(reinterpret_cast<const char*>(&v), 2);
    };
    auto n = quint32(taps.size() * 8);
    b += "RIFF";
    u32(72 + n);
    b += "WAVEfmt ";
    u32(16);
    u16(3);
    u16(1);
    u32(rate);
    u32(rate * 8);
    u16(8);
    u16(64);
    b += "cue ";
    u32(28);
    u32(1);
    u32(0x5145444c);
    u32(0);
    b += "data";
    u32(0);
    u32(0);
    u32(taps.size() / 2);
    b += "data";
    u32(n);
    for (double v : taps) {
        quint64 bits;
        std::memcpy(&bits, &v, 8);
        bits = qToLittleEndian(bits);
        b.append(reinterpret_cast<const char*>(&bits), 8);
    }
    QDir dir(root);
    dir.mkpath("assets");
    QString path = dir.filePath("assets/" +
                                QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex() + ".wav");
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(b) != b.size() || !f.commit())
        throw std::runtime_error("Could not save generated IR");
    return path;
}
} // namespace studio
