#include "eq/Library.hpp"
#include "Curve.hpp"
#include <QCryptographicHash>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QTextStream>

namespace eq::library {
using namespace detail;
static QString digest(const QByteArray& b) {
    return QString::fromLatin1(QCryptographicHash::hash(b, QCryptographicHash::Sha256).toHex());
}
static QString filename(const QString& root, const QString& name) {
    return QDir(root).filePath("presets/" + digest(name.toUtf8()) + ".json");
}
static QString number(double x) {
    return QString::number(x, 'g', 12);
}
static const QMap<QString, QString> tokens = {
    {"PK", "Peak"},      {"PEQ", "Peak"},      {"LS", "LowShelf"}, {"LSC", "LowShelf"},
    {"HS", "HighShelf"}, {"HSC", "HighShelf"}, {"LP", "LowPass"},  {"LPQ", "LowPass"},
    {"HP", "HighPass"},  {"HPQ", "HighPass"},  {"NO", "Notch"}};
static const QMap<QString, QString> exportTypes = {{"Peak", "PK"},       {"LowShelf", "LSC"},
                                                   {"HighShelf", "HSC"}, {"LowPass", "LPQ"},
                                                   {"HighPass", "HPQ"},  {"Notch", "NO"}};
static bool needsGain(const QString& type) {
    return type == "Peak" || type == "LowShelf" || type == "HighShelf";
}
static QString channelName(QString raw) {
    raw = raw.trimmed().toUpper();
    if (raw == "ALL" || raw == "L R" || raw == "BOTH")
        return "Both";
    if (raw == "L" || raw == "LEFT")
        return "Left";
    if (raw == "R" || raw == "RIGHT")
        return "Right";
    return {};
}
static QString validate(const QVariantMap& state) {
    if (!state.contains("bands") || state["bands"].typeId() != QMetaType::QVariantList)
        return "Expected a bands array";
    if (state["bands"].toList().size() > 4096)
        return "Preset exceeds the band limit";
    for (const auto& value : state["bands"].toList()) {
        auto b = value.toMap();
        auto type = b["type"].toString();
        bool fa = false, ga = false, qa = false;
        double f = b["frequency"].toDouble(&fa), g = b.value("gain", 0.).toDouble(&ga),
               q = b["q"].toDouble(&qa);
        if (!exportTypes.contains(type) || channelName(b.value("channel", "Both").toString()).isEmpty() ||
            !fa || !ga || !qa || !std::isfinite(f) || !std::isfinite(g) || !std::isfinite(q) || f <= 0 ||
            q <= 0)
            return "Invalid EQ band";
    }
    return {};
}
QString Library::exportApo(const QVariantMap& state) const {
    QString txt;
    QTextStream stream(&txt);
    stream << "Preamp: " << number(state.value("trimDb", state.value("trim", 0)).toDouble()) << " dB\n";
    QString channel = "Both";
    int i = 0;
    for (const auto& value : state["bands"].toList()) {
        auto b = value.toMap();
        QString ch = b.value("channel", "Both").toString(), type = b["type"].toString();
        if (ch != channel) {
            stream << "Channel: " << (ch == "Left" ? "L" : ch == "Right" ? "R" : "ALL") << "\n";
            channel = ch;
        }
        stream << "Filter " << ++i << ": " << (b.value("enabled", true).toBool() ? "ON " : "OFF ")
               << exportTypes.value(type) << " Fc " << number(b["frequency"].toDouble()) << " Hz";
        if (needsGain(type))
            stream << " Gain " << number(b["gain"].toDouble()) << " dB";
        stream << " Q " << number(b["q"].toDouble()) << "\n";
    }
    return txt;
}
static QVariantMap apo(const QByteArray& bytes) {
    QString input = QString::fromUtf8(bytes), channel = "Both";
    double trim = 0;
    QVariantList bands;
    QStringList warnings;
    bool recognized = false;
    static QRegularExpression filter(
        R"(^Filter(?:\s+\d+)?\s*:\s*(ON|OFF)\s+(\w+)\s+Fc\s+([-+.\deE]+)\s*Hz(?:\s+Gain\s+([-+.\deE]+)\s*dB)?(?:\s+Q\s+([-+.\deE]+))?\s*$)",
        QRegularExpression::CaseInsensitiveOption);
    static QRegularExpression preamp(R"(^Preamp:\s*([-+.\deE]+)\s*dB\s*$)",
                                     QRegularExpression::CaseInsensitiveOption);
    for (auto row : input.split('\n')) {
        row = row.section('#', 0, 0).trimmed();
        if (row.isEmpty())
            continue;
        if (row.startsWith("Channel:", Qt::CaseInsensitive)) {
            channel = channelName(row.section(':', 1));
            if (channel.isEmpty())
                return failure("Only stereo channels can be imported");
            continue;
        }
        auto pm = preamp.match(row);
        if (pm.hasMatch()) {
            if (channel != "Both")
                return failure("Per-channel preamp cannot be represented by a master trim");
            trim += pm.captured(1).toDouble();
            recognized = true;
            continue;
        }
        auto mm = filter.match(row);
        if (!mm.hasMatch()) {
            if (row.startsWith("Filter", Qt::CaseInsensitive))
                return failure("Unsupported filter line: " + row);
            warnings << row;
            continue;
        }
        QString type = tokens.value(mm.captured(2).toUpper());
        if (type.isEmpty())
            return failure("Unsupported filter type: " + mm.captured(2));
        bands.push_back(
            QVariantMap{{"type", type},
                        {"channel", channel},
                        {"frequency", mm.captured(3).toDouble()},
                        {"gain", mm.captured(4).toDouble()},
                        {"q", mm.captured(5).isEmpty() ? std::sqrt(.5) : mm.captured(5).toDouble()},
                        {"enabled", mm.captured(1).toUpper() == "ON"}});
        recognized = true;
    }
    if (!recognized)
        return failure("No supported PEQ settings found");
    QVariantMap state{{"bands", bands}, {"trim", trim}, {"trimDb", trim}};
    if (!warnings.empty())
        state["warnings"] = warnings;
    QString e = validate(state);
    return e.isEmpty() ? state : failure(e);
}
// Plain-text Peace configurations store per-speaker bands in numbered INI sections.
static QMap<int, QString> peaceTypes{{0, "Peak"},      {1, "LowPass"}, {2, "HighPass"},  {4, "LowShelf"},
                                     {5, "HighShelf"}, {6, "Notch"},   {14, "LowShelf"}, {15, "HighShelf"}};
static QVariantMap peace(const QByteArray& bytes) {
    QMap<QString, QMap<QString, QString>> ini;
    QString section;
    for (auto line : QString::fromUtf8(bytes).split('\n')) {
        line = line.section(';', 0, 0).trimmed();
        if (line.startsWith('[') && line.endsWith(']'))
            section = line.sliced(1, line.size() - 2).toLower();
        else if (line.contains('='))
            ini[section][line.section('=', 0, 0).trimmed().toLower()] = line.section('=', 1).trimmed();
    }
    QVariantList bands;
    QStringList warnings;
    auto g = ini.value("general");
    if (g.value("graphiceq") == "1" || g.contains("routing"))
        return failure("Graphic EQ and channel routing require Equalizer APO");
    for (auto it = ini.cbegin(); it != ini.cend(); ++it) {
        if (!it.key().startsWith("frequencies"))
            continue;
        QString group = it.key().mid(11);
        QString ch = channelName(ini.value("speakers")
                                     .value("speakertargets" + (group.isEmpty() ? QString("0") : group),
                                            group.isEmpty() ? QString("all") : QString()));
        if (ch.isEmpty()) {
            warnings << "Skipped non-stereo group " + group;
            continue;
        }
        QMap<int, QString> frequencies;
        for (auto v = it.value().cbegin(); v != it.value().cend(); ++v)
            if (v.key().startsWith("frequency"))
                frequencies[v.key().mid(9).toInt()] = v.value();
        for (auto f = frequencies.cbegin(); f != frequencies.cend(); ++f) {
            QString n = QString::number(f.key());
            int id = ini.value("filters" + group).value("filter" + n).toInt();
            if (!peaceTypes.contains(id))
                return failure("Unsupported Peace filter " + QString::number(id));
            bands << QVariantMap{
                {"type", peaceTypes[id]},
                {"channel", ch},
                {"frequency", f.value().toDouble()},
                {"gain", ini.value("gains" + group).value("gain" + n).toDouble()},
                {"q", ini.value("qualities" + group).value("quality" + n, "0.70710678").toDouble()},
                {"enabled", ini.value("disabled" + group).value("disabled" + n) != "1"}};
        }
    }
    if (bands.empty())
        return failure("No supported Peace bands found");
    QVariantMap state{
        {"bands", bands}, {"trim", g.value("preamp").toDouble()}, {"trimDb", g.value("preamp").toDouble()}};
    if (!warnings.empty())
        state["warnings"] = warnings;
    QString e = validate(state);
    return e.isEmpty() ? state : failure(e);
}
static QByteArray peaceText(const QVariantMap& state) {
    QString s;
    QTextStream out(&s);
    out << "[General]\nPreAmp=" << number(state.value("trimDb", state.value("trim", 0)).toDouble())
        << "\n[Speakers]\nSpeakerId0=0\nSpeakerTargets0=all\nSpeakerId1=1\nSpeakerTargets1=L\nSpeakerId2="
           "2\nSpeakerTargets2=R\n";
    int g = 0;
    for (const QString& ch : {QString("Both"), QString("Left"), QString("Right")}) {
        QString suffix = g ? QString::number(g) : QString();
        ++g;
        QMap<QString, QStringList> sections;
        int i = 0;
        for (auto entry : state["bands"].toList()) {
            auto b = entry.toMap();
            if (b.value("channel", "Both").toString() != ch)
                continue;
            QString n = QString::number(++i), key = b["type"].toString();
            sections["Frequencies"] << "Frequency" + n + "=" + number(b["frequency"].toDouble());
            sections["Gains"] << "Gain" + n + "=" + number(b["gain"].toDouble());
            sections["Qualities"] << "Quality" + n + "=" + number(b["q"].toDouble());
            int id = key == "LowShelf" ? 14 : key == "HighShelf" ? 15 : peaceTypes.key(key, 0);
            if (id)
                sections["Filters"] << "Filter" + n + "=" + QString::number(id);
            if (!b.value("enabled", true).toBool())
                sections["Disabled"] << "Disabled" + n + "=1";
        }
        for (auto it = sections.cbegin(); it != sections.cend(); ++it)
            out << '[' << it.key() << suffix << "]\n" << it.value().join('\n') << '\n';
    }
    return s.toUtf8();
}
static QString storeIr(const QString& src, const QString& dir, QString& stored) {
    QFile in(src);
    if (!in.open(QIODevice::ReadOnly))
        return "IR asset unavailable: " + src;
    QCryptographicHash hash(QCryptographicHash::Sha256);
    if (!hash.addData(&in))
        return "Cannot hash IR";
    if (!QDir().mkpath(dir))
        return "Cannot create IR asset directory";
    stored = QString::fromLatin1(hash.result().toHex()) + "." + QFileInfo(src).suffix().toLower();
    QString dest = QDir(dir).filePath(stored);
    if (QFileInfo::exists(dest))
        return {};
    if (!in.seek(0))
        return "Cannot read IR";
    QSaveFile out(dest);
    if (!out.open(QIODevice::WriteOnly))
        return out.errorString();
    while (!in.atEnd()) {
        auto data = in.read(1 << 18);
        if (data.isEmpty() || out.write(data) != data.size())
            return "Cannot copy IR asset";
    }
    if (!out.commit())
        return out.errorString();
    return {};
}
static QString jsonSave(const QString& path, QVariantMap state, const QString& assetDir) {
    QVariantMap assetMap;
    for (const QString key : {"irPath", "convolutionPath"}) {
        QString src = state.value(key).toString();
        if (src.isEmpty())
            continue;
        QString file, err = storeIr(src, assetDir, file);
        if (!err.isEmpty())
            return err;
        assetMap[key] =
            QDir(QFileInfo(path).absolutePath()).relativeFilePath(QDir(assetDir).absoluteFilePath(file));
        state.remove(key);
    }
    QJsonObject obj{{"format", "local-desktop-eq"},
                    {"version", 1},
                    {"state", QJsonObject::fromVariantMap(state)},
                    {"assets", QJsonObject::fromVariantMap(assetMap)}};
    return write(path, QJsonDocument(obj).toJson());
}
QVariantMap Library::importPreset(const QString& path) const {
    auto bytes = read(path, 64 * 1024 * 1024);
    if (bytes.isEmpty())
        return failure("Could not read preset");
    if (!bytes.trimmed().startsWith('{'))
        return bytes.trimmed().startsWith('[') ? peace(bytes) : apo(bytes);
    auto doc = QJsonDocument::fromJson(bytes);
    if (!doc.isObject())
        return failure("Invalid JSON preset");
    auto obj = doc.object();
    QVariantMap state;
    if (obj.contains("state")) {
        if (obj.value("format") != "local-desktop-eq" || obj.value("version").toInt() != 1)
            return failure("Unknown preset format or version");
        state = obj["state"].toObject().toVariantMap();
        auto assets = obj["assets"].toObject();
        QDir base(QFileInfo(path).absolutePath());
        for (auto it = assets.begin(); it != assets.end(); ++it) {
            if (it.key() != "irPath" && it.key() != "convolutionPath")
                return failure("Unsupported asset type");
            QString rel = it.value().toString(), local = base.absoluteFilePath(rel);
            if (QDir::isAbsolutePath(rel) || QDir::cleanPath(rel).startsWith("..") ||
                !QFileInfo(local).isFile())
                return failure("Missing or invalid preset asset");
            QString copied;
            QString err = storeIr(local, QDir(root).filePath("assets"), copied);
            if (!err.isEmpty())
                return failure(err);
            state[it.key()] = QDir(root).filePath("assets/" + copied);
        }
    } else
        state = obj.toVariantMap();
    QString e = validate(state);
    return e.isEmpty() ? state : failure(e);
}
QString Library::exportPreset(const QString& path, const QVariantMap& state) const {
    QString err = validate(state);
    if (!err.isEmpty())
        return err;
    QString ext = QFileInfo(path).suffix().toLower();
    if (ext == "json")
        return jsonSave(path, state, path + ".assets");
    if (ext == "peace")
        return write(path, peaceText(state));
    return write(path, exportApo(state).toUtf8());
}
QString Library::savePreset(const QString& name, QVariantMap state) const {
    if (name.trimmed().isEmpty())
        return "Preset name is empty";
    QString err = validate(state);
    if (!err.isEmpty())
        return err;
    if (!QDir().mkpath(QDir(root).filePath("presets")))
        return "Cannot create preset directory";
    if (state.contains("measurement") && !state["measurement"].toMap().isEmpty()) {
        auto id = pinMeasurement(state["measurement"].toMap());
        if (id.isEmpty())
            return "Could not pin measurement";
        state["measurementPin"] = id;
    }
    state["presetName"] = name;
    QString path = filename(root, name);
    return jsonSave(path, state, QFileInfo(path).absolutePath() + "/assets");
}
QString Library::deletePreset(const QString& name) const {
    QFile f(filename(root, name));
    if (!f.exists())
        return "Preset does not exist";
    if (!f.remove())
        return f.errorString();
    return {};
}
QStringList Library::presetNames() const {
    QDir dir(QDir(root).filePath("presets"));
    QStringList names;
    for (const auto& name : dir.entryList({"*.json"}, QDir::Files)) {
        auto obj = QJsonDocument::fromJson(read(dir.filePath(name), 64 * 1024 * 1024)).object();
        QString n = obj["state"].toObject()["presetName"].toString();
        if (!n.isEmpty())
            names << n;
    }
    names.sort(Qt::CaseInsensitive);
    return names;
}
QVariantMap Library::loadPreset(const QString& name) const {
    return importPreset(filename(root, name));
}
QString Library::pinMeasurement(const QVariantMap& m) const {
    if (m["points"].toList().isEmpty())
        return {};
    QByteArray data = QJsonDocument(QJsonObject::fromVariantMap(m)).toJson(QJsonDocument::Compact);
    QString id = digest(data), dir = QDir(root).filePath("pins");
    if (!QDir().mkpath(dir))
        return {};
    return write(QDir(dir).filePath(id + ".json"), data).isEmpty() ? id : QString();
}
} // namespace eq::library
