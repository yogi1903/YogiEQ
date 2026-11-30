#include "studio.hpp"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>
#include <cmath>
#include <limits>

namespace {
QString dataDir() {
    auto override = qEnvironmentVariable("YOGIEQ_DATA_DIR");
    return override.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation)
                              : override;
}
QString sessionFile(const eq::library::Library& library) {
    return QDir(library.rootPath()).filePath("session.json");
}
const QStringList presetFields = {
    "bands",        "tiltDbOct",     "excludeMidrange", "trimDb",          "convolution", "irPath",
    "irName",       "irInfo",        "irSwap",          "irLong",          "irExtend",    "ahr",
    "upsampleTier", "upsampleRate",  "measurement",     "measurementName", "target",      "customTargets",
    "curveOffset",  "displayBounds", "displayOriginal", "displayMeasured"};
const QStringList auditionFields = {
    "volumeDb", "mute",          "balance",   "bypass",   "match",       "matchOffset",  "comparePreset",
    "tone",     "toneFrequency", "toneLevel", "toneWave", "toneChannel", "toneBandwidth"};
} // namespace
Studio::Studio(bool launch, QObject* parent)
    : QObject(parent), library(dataDir()), doc(studio::defaults()) {
    QFile f(sessionFile(library));
    if (f.open(QIODevice::ReadOnly)) {
        auto session = QJsonDocument::fromJson(f.readAll()).object().toVariantMap();
        for (auto it = doc.begin(); it != doc.end(); ++it)
            if (session.contains(it.key()))
                it.value() = session[it.key()];
        doc["customTargets"] = session.value("customTargets");
        doc["deviceOptions"] = session.value("deviceOptions");
    }
    doc["recordAudio"] = false;
    doc["recordingDirectory"] = QDir(library.rootPath()).filePath("Taps");
    doc["tone"] = false;
    doc["compareHeld"] = false;
    normalizeOutputMode();
    sendTimer.setSingleShot(true);
    sendTimer.setInterval(12);
    saveTimer.setSingleShot(true);
    saveTimer.setInterval(350);
    connect(&sendTimer, &QTimer::timeout, this, &Studio::sendState);
    connect(&saveTimer, &QTimer::timeout, this, &Studio::saveSession);
    connect(&library, &eq::library::Library::measurementReady, this, [this](QVariantMap m) {
        if (doc["locked"].toBool())
            return;
        past.append(historyState());
        future.clear();
        doc["measurement"] = m;
        doc["measurementName"] = m.value("name", m.value("model", "Measurement"));
        changed();
    });
    connect(&library, &eq::library::Library::resultsChanged, this, [this](QVariantList r) {
        results = std::move(r);
        emit searchChanged();
    });
    connect(&library, &eq::library::Library::errorOccurred, this, &Studio::note);
    reference = library.loadPreset(doc["comparePreset"].toString());
    if (reference.contains("error"))
        reference.clear();
    connect(&library, &eq::library::Library::targetReady, this, [this](QVariantMap t) {
        if (doc["locked"].toBool())
            return;
        past.append(historyState());
        future.clear();
        auto custom = doc.value("customTargets").toList();
        t["id"] = QUuid::createUuid().toString();
        custom << t;
        doc["customTargets"] = custom;
        doc["target"] = t.value("name", "Imported target");
        updateTargets();
        changed();
    });
    updateTargets();
    normalizeSelection();
    if (launch)
        startAudioHost();
}
Studio::~Studio() {
    saveSession();
    server.close();
    if (socket)
        socket->disconnectFromServer();
    if (host.state() != QProcess::NotRunning && !host.waitForFinished(1200)) {
        host.terminate();
        host.waitForFinished(1000);
    }
}
QVariantMap Studio::state() const {
    auto s = doc;
    for (auto it = telemetry.begin(); it != telemetry.end(); ++it)
        s[it.key()] = it.value();
    int remembered = 0;
    const auto deviceOptions = doc.value("deviceOptions").toMap();
    for (const auto& options : deviceOptions) {
        const auto option = options.toMap();
        if (option.value("ignore").toBool() || option.value("autoSwitch").toBool() ||
            !option.value("preset").toString().isEmpty())
            ++remembered;
    }
    s["rememberedDeviceCount"] = remembered;
    s["volumeKeyStatus"] = volumeKeyStatus;
    s["canUndo"] = !past.isEmpty();
    s["canRedo"] = !future.isEmpty();
    s["dirty"] = dirty;
    QStringList names;
    for (const auto& t : targets)
        names << t.toMap()["name"].toString();
    s["targets"] = names;
    s["apoText"] = library.exportApo(portableState());
    s["sourcesJson"] =
        QString::fromUtf8(QJsonDocument::fromVariant(library.registry()).toJson(QJsonDocument::Indented));
    return s;
}
QVariantMap Studio::portableState() const {
    QVariantMap m;
    for (const auto& k : presetFields)
        if (doc.contains(k))
            m.insert(k, doc[k]);
    m["version"] = 1;
    return m;
}
QVariantMap Studio::historyState() const {
    auto m = portableState();
    QVariantMap audition;
    for (const auto& key : auditionFields)
        audition.insert(key, doc.value(key));
    m["audition"] = audition;
    m["reference"] = reference;
    m["selected"] = doc.value("selected");
    m["presetName"] = doc.value("presetName");
    return m;
}
void Studio::restoreHistory(const QVariantMap& m) {
    ++impulseRequest;
    if (m.contains("audition")) {
        const auto audition = m.value("audition").toMap();
        for (const auto& key : auditionFields)
            doc[key] = audition.value(key);
        reference = m.value("reference").toMap();
    }
    for (const auto& k : presetFields) {
        if (m.contains(k))
            doc[k] = m[k];
        else
            doc.remove(k);
    }
    doc["selected"] = m.value("selected", -1);
    doc["presetName"] = m.value("presetName", "Blank");
    normalizeSelection();
    updateTargets();
}
void Studio::applyDoc(QVariantMap m) {
    if (m.contains("error")) {
        note(m["error"].toString());
        return;
    }
    auto base = studio::defaults();
    for (const auto& key : presetFields)
        if (m.contains(key))
            base[key] = m[key];
    auto b = base.value("bands").toList();
    for (auto& item : b)
        item = studio::cleanBand(item.toMap());
    base["bands"] = b;
    base["presetName"] = m.value("presetName", m.value("name", "Imported"));
    base["selected"] = b.isEmpty() ? -1 : 0;
    past.append(historyState());
    future.clear();
    restoreHistory(base);
    changed();
}
void Studio::updateTargets() {
    targets = library.availableTargets();
    targets += doc.value("customTargets").toList();
}
void Studio::normalizeSelection() {
    const int n = doc["bands"].toList().size();
    doc["selected"] = n ? std::clamp(doc["selected"].toInt(), 0, n - 1) : -1;
}
void Studio::normalizeOutputMode() {
#ifdef Q_OS_LINUX
    if (doc.value("device") == "default") {
        doc["shared"] = true;
        doc["bits"] = 0;
    }
#endif
}
void Studio::sortBands() {
    auto rows = doc["bands"].toList();
    int selected = doc["selected"].toInt();
    QVariantMap chosen;
    if (selected >= 0 && selected < rows.size())
        chosen = rows[selected].toMap();
    bool desc = doc["sortDescending"].toBool();
    std::stable_sort(rows.begin(), rows.end(), [desc](auto& a, auto& b) {
        auto av = a.toMap().value("frequency").toDouble(), bv = b.toMap().value("frequency").toDouble();
        return desc ? av > bv : av < bv;
    });
    doc["bands"] = rows;
    doc["selected"] = int(rows.indexOf(chosen));
    normalizeSelection();
}
void Studio::changed(bool save) {
    ++revision;
    autoPreview.clear();
    doc.remove("fitInfo");
    responseCache.clear();
    if (save) {
        dirty = true;
        saveTimer.start();
    }
    if (!sendTimer.isActive())
        sendTimer.start();
    emit stateChanged();
}
void Studio::configureStartup(bool registered, bool tray, std::function<QString(bool)> change) {
    changeLogin = std::move(change);
    doc["startAtLogin"] = registered;
    doc["startupSupported"] = true;
    doc["traySupported"] = tray;
    emit stateChanged();
}
void Studio::promptStartupDefault() {
    doc["askStartupDefault"] = true;
    emit stateChanged();
}
void Studio::setVolumeKeyStatus(const QString& status) {
    if (volumeKeyStatus == status)
        return;
    volumeKeyStatus = status;
    emit stateChanged();
}
void Studio::note(QString value) {
    if (message == value)
        return;
    message = std::move(value);
    emit statusChanged();
}
void Studio::saveSession() {
    QDir().mkpath(library.rootPath());
    QSaveFile f(sessionFile(library));
    auto persisted = doc;
    for (const auto* ephemeral :
         {"recordAudio", "recordingDirectory", "askStartupDefault", "startupSupported", "traySupported"})
        persisted.remove(ephemeral);

    persisted.remove("suggestedDevice");
    persisted.remove("suggestedPreset");
    persisted.remove("fitInfo");
    if (f.open(QIODevice::WriteOnly)) {
        auto bytes = QJsonDocument::fromVariant(persisted).toJson(QJsonDocument::Compact);
        if (f.write(bytes) != bytes.size() || !f.commit())
            note("Could not save session");
    }
}
QVariantMap Studio::engineState(const QVariantMap& src) const {
    auto out = src;
    for (const auto& k : {"measurement", "customTargets", "deviceOptions", "suggestedDevice"})
        out.remove(k);
    return out;
}
void Studio::startAudioHost() {
    QString name = "YogiEQ-" + QUuid::createUuid().toString(QUuid::WithoutBraces);
    server.setSocketOptions(QLocalServer::UserAccessOption);
    if (!server.listen(name)) {
        note(server.errorString());
        return;
    }
    connect(&server, &QLocalServer::newConnection, this, [this] {
        socket = server.nextPendingConnection();
        server.close();
        connect(socket, &QLocalSocket::readyRead, this, &Studio::readHost);
        sendState();
    });
    connect(&host, &QProcess::errorOccurred, this,
            [this](auto) { note("Audio host: " + host.errorString()); });
    connect(&host, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, [this](int, auto) {
        telemetry.clear();
        responseCache.clear();
        emit stateChanged();
        note("Audio host stopped");
    });
    QString path = QCoreApplication::applicationDirPath() + "/yogieq-host";
#ifdef _WIN32
    path += ".exe";
#endif
    host.start(path, {"--socket", name});
}
void Studio::sendState() {
    if (!socket || socket->state() != QLocalSocket::ConnectedState)
        return;
    QVariantMap m = {
        {"kind", "state"}, {"active", engineState(doc)}, {"reference", engineState(reference)}};
    socket->write(QJsonDocument::fromVariant(m).toJson(QJsonDocument::Compact) + '\n');
}
void Studio::readHost() {
    while (socket && socket->canReadLine()) {
        const auto full = QJsonDocument::fromJson(socket->readLine()).object().toVariantMap();
        if (full.value("kind") != "telemetry")
            continue;
        auto data = full;
        const auto list = data.take("devices").toList();
        data.remove("kind");
        if (list != deviceList) {
            QSet<QString> ids;
            for (const auto& item : list) {
                auto d = item.toMap();
                auto id = d.value("id").toString();
                ids.insert(id);
                if (haveDevices && !knownDevices.contains(id) && doc.value("device") != id) {
                    auto saved = doc.value("deviceOptions").toMap().value(id).toMap();
                    if (saved.value("autoSwitch").toBool())
                        command("configureDevice", d);
                    else if (!saved.value("ignore").toBool())
                        doc["suggestedDevice"] = d;
                }
            }
            knownDevices = ids;
            deviceList = list;
            emit devicesChanged();
            if (doc["device"].toString().isEmpty() && !list.isEmpty()) {
                doc["device"] = list.first().toMap()["id"];
                doc.remove("suggestedDevice");
                normalizeOutputMode();
                changed();
            }
        }
        haveDevices = true;
        QString name;
        for (const auto& device : list)
            if (device.toMap()["id"] == doc["device"])
                name = device.toMap()["name"].toString();
        data["deviceName"] = name;
        data["peakDb"] = data.value("peakDbfs", -160.);
        data["clipping"] = data.value("clipped", false);
        auto in = data.value("inputRate").toUInt(), out = data.value("outputRate").toUInt();
        data["streamInfo"] = in ? QString::number(in) + " Hz" : "No stream";
        data["outputInfo"] =
            out ? QString("%1 Hz · %2").arg(out).arg(data.value("mode").toString()) : QString();
        data["comparisonInfo"] = QString("%1 dB").arg(data.value("matchDb").toDouble(), 0, 'f', 1);
        data["diagnosticsInfo"] =
            QString("Input %1 · output %2 · %3 frames")
                .arg(data.value("exclusiveInput").toBool() ? "exclusive" : "unconfirmed/shared")
                .arg(data.value("exclusiveOutput").toBool() ? "exclusive" : "shared")
                .arg(data.value("frames").toULongLong());
        if (out)
            data["upsamplingInfo"] =
                QString("%1 Hz · %2 ms processing delay")
                    .arg(out)
                    .arg(1000 * data.value("latencyFrames").toDouble() / out, 0, 'f', 2);
        const QString oldRoute = telemetry.value("routeStatus").toString();
        if (data != telemetry) {
            if (data.value("inputRate") != telemetry.value("inputRate"))
                responseCache.clear();
            telemetry = data;
            emit stateChanged();
        }
        if (message.isEmpty() || message == oldRoute || !data.value("error").toString().isEmpty())
            note(data.value("error").toString().isEmpty() ? data.value("routeStatus").toString()
                                                          : data.value("error").toString());
    }
}
QVariantMap Studio::target() const {
    const auto wanted = doc.value("target").toString();
    for (const auto& c : targets)
        if (c.toMap()["id"] == wanted || c.toMap()["name"] == wanted)
            return c.toMap();
    if (wanted == "Preference bounds center" || wanted == "None")
        for (const auto& c : targets)
            if (c.toMap().contains("lower"))
                return c.toMap();
    return {};
}
