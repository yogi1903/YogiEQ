#include "studio.hpp"
#include <QClipboard>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QUrl>
#include <QUuid>
#include <QtConcurrent>
#include <algorithm>
#include <cmath>

namespace {
QVariant number(const QVariant& value, double lo, double hi) {
    bool ok = false;
    double v = value.toDouble(&ok);
    return ok && std::isfinite(v) ? QVariant(std::clamp(v, lo, hi)) : QVariant();
}
const QMap<QString, QPair<double, double>> ranges = {{"volumeDb", {-100, 0}},
                                                     {"trimDb", {-48, 24}},
                                                     {"balance", {-1, 1}},
                                                     {"tiltDbOct", {-3, 3}},
                                                     {"curveOffset", {-36, 36}},
                                                     {"toneFrequency", {20, 20000}},
                                                     {"toneLevel", {-90, 0}},
                                                     {"volumeStep", {.1, 12}},
                                                     {"matchOffset", {-24, 24}},
                                                     {"zoomDb", {5, 60}},
                                                     {"upsampleRate", {44100, 768000}}};
} // namespace
void Studio::command(QString action, QVariant value) {
    try {
        auto args = value.toMap();
        auto rows = doc.value("bands").toList();
        auto key = args.value("key").toString();
        auto val = args.value("value");
        bool locked = doc.value("locked").toBool();
        if (action == "copyApo") {
            QGuiApplication::clipboard()->setText(library.exportApo(portableState()));
            note("EQ copied");
            return;
        }
        if (action == "exportPreset") {
            auto err = library.exportPreset(studio::localPath(value.toString()), portableState());
            note(err.isEmpty() ? "Preset exported" : err);
            return;
        }
        if (action == "savePreset") {
            auto name = value.toString().trimmed();
            auto err = library.savePreset(name, portableState());
            if (err.isEmpty()) {
                doc["presetName"] = name;
                auto opts = doc.value("deviceOptions").toMap();
                auto id = doc["device"].toString();
                auto config = opts.value(id).toMap();
                config["preset"] = name;
                opts[id] = config;
                doc["deviceOptions"] = opts;
                dirty = false;
                saveSession();
                emit presetsChanged();
                emit stateChanged();
            }
            note(err.isEmpty() ? "Saved " + name : err);
            return;
        }
        if (action == "acceptStartupDefault" || action == "declineStartupDefault") {
            bool pending = doc.take("askStartupDefault").toBool();
            emit stateChanged();
            if (pending && action == "acceptStartupDefault")
                emit systemDefaultRequested();
            return;
        }
        if (action == "dismissPreset") {
            doc.remove("suggestedPreset");
            emit stateChanged();
            return;
        }
        if (action == "dismissDevice") {
            if (args.value("remember").toBool()) {
                auto opts = doc.value("deviceOptions").toMap();
                auto id = doc.value("suggestedDevice").toMap().value("id").toString();
                auto item = opts.value(id).toMap();
                item["ignore"] = true;
                opts[id] = item;
                doc["deviceOptions"] = opts;
                saveTimer.start();
            }
            doc.remove("suggestedDevice");
            emit stateChanged();
            return;
        }
        if (locked && !(action == "set" && (key == "volumeDb" || key == "locked" || key == "mute"))) {
            if (action == "endGesture")
                gesture.reset();
            return;
        }
        const auto before = historyState();
        auto checkpoint = [&] {
            if (!gesture && historyState() != before) {
                past.append(before);
                future.clear();
            }
        };
        if (action == "beginGesture") {
            if (!gesture)
                gesture = before;
            return;
        }
        if (action == "endGesture") {
            if (gesture && *gesture != before) {
                past.append(*gesture);
                future.clear();
                changed();
            }
            gesture.reset();
            return;
        }
        if (action == "undo" || action == "redo") {
            auto& take = (action == "undo" ? past : future);
            auto& give = (action == "undo" ? future : past);
            if (take.isEmpty())
                return;
            give.append(before);
            restoreHistory(take.takeLast());
            changed();
            return;
        }
        if (action == "set") {
            if (!doc.contains(key) || key == "bands" || key == "measurement" || key == "irPath")
                return;
            if (ranges.contains(key)) {
                auto bounds = ranges[key];
                val = number(val, bounds.first, bounds.second);
                if (!val.isValid())
                    return;
            }
            if (doc[key] == val)
                return;
            if (key == "startAtLogin") {
                if (!changeLogin)
                    return;
                auto error = changeLogin(val.toBool());
                if (!error.isEmpty()) {
                    note(error);
                    emit stateChanged();
                    return;
                }
            }
            if (key == "comparePreset") {
                auto next =
                    val.toString() == "No EQ" ? QVariantMap{} : library.loadPreset(val.toString());
                if (next.contains("error")) {
                    note(next["error"].toString());
                    return;
                }
                reference = next;
            }
            doc[key] = val;
            if (key == "selected")
                normalizeSelection();
            if (key == "sortDescending")
                sortBands();
            if (key == "bypass" && val.toBool()) {
                doc["tone"] = false;
                doc["compareHeld"] = false;
            }
            if (key == "tone" && val.toBool())
                doc["bypass"] = false;
            if (key != "selected")
                checkpoint();
            changed(key != "compareHeld" && key != "selected");
            return;
        }
        if (action == "forgetDeviceChoices") {
            auto options = doc.value("deviceOptions").toMap();
            for (auto it = options.begin(); it != options.end(); ++it) {
                auto device = it.value().toMap();
                for (const auto* key : {"ignore", "autoSwitch", "preset", "presetMemory"})
                    device.remove(key);
                it.value() = device;
            }
            doc["deviceOptions"] = options;
            doc["presetMemory"] = "Ask";
            saveTimer.start();
            emit stateChanged();
            return;
        }
        if (action == "configureDevice") {
            QString id = args.value("device", args.value("id", doc["device"])).toString();
            auto opts = doc.value("deviceOptions").toMap();
            auto saved = opts.value(id).toMap();
            const bool switched = id != doc.value("device").toString();
            for (const auto& k : {"shared", "bits", "latencyMs", "holdSeconds", "period", "diagnostics",
                                  "autoSwitch", "presetMemory"})
                if (args.contains(k))
                    saved[k] = args[k];
            if (args.value("remember").toBool())
                saved["autoSwitch"] = true;
            opts[id] = saved;
            doc["deviceOptions"] = opts;
            doc["device"] = id;
            for (const auto& k : {"shared", "bits", "latencyMs", "holdSeconds", "period", "diagnostics"})
                doc[k] = saved.value(k, studio::defaults().value(k));
            normalizeOutputMode();
            if (switched && saved.contains("preset") &&
                saved.value("preset") != doc.value("presetName")) {
                const auto memory = saved.value("presetMemory", "Ask").toString();
                if (memory == "Remember")
                    command("loadPreset", saved.value("preset"));
                else if (memory == "Ask")
                    doc["suggestedPreset"] = saved.value("preset");
            }
            doc.remove("suggestedDevice");
            changed();
            return;
        }
        if (action == "reset") {
            doc["bands"] = QVariantList{};
            doc["selected"] = -1;
            doc["tiltDbOct"] = 0.;
            doc["excludeMidrange"] = false;
        } else if (action == "addBand" || action == "tonePeak" || action == "toneDip") {
            QVariantMap b = args;
            b["channel"] = doc.value("editChannel");
            b["id"] = QUuid::createUuid().toString(QUuid::WithoutBraces);
            if (action.startsWith("tone")) {
                double hz = doc["toneFrequency"].toDouble();
                b["frequency"] = hz;
                b["q"] = args.value("broad").toBool() ? 1.4 : hz >= 10000 ? 7. : 5.;
                b.remove("broad");
                b["gain"] = action == "tonePeak" ? -4. : 4.;
                if (doc["toneChannel"] != "Both")
                    b["channel"] = doc["toneChannel"];
            }
            rows << studio::cleanBand(b);
            doc["bands"] = rows;
            doc["selected"] = rows.size() - 1;
        } else if (action == "band" || action == "deleteBand" || action == "swapBand" ||
                   action == "linkBand") {
            int index = action == "band" ? args.take("index").toInt() : value.toInt();
            if (index < 0 || index >= rows.size())
                return;
            QVariantMap b = rows[index].toMap();
            if (action == "deleteBand")
                rows.removeAt(index);
            else {
                if (action == "band") {
                    for (auto it = args.begin(); it != args.end(); ++it)
                        b[it.key()] = it.value();
                }
                if (action == "linkBand")
                    b["channel"] = "Both";
                if (action == "swapBand")
                    b["channel"] = b.value("channel") == "Left" ? "Right" : "Left";
                rows[index] = studio::cleanBand(b);
            }
            doc["bands"] = rows;
            doc["selected"] = index;
            normalizeSelection();
        } else if (action == "importPreset" || action == "loadPreset") {
            auto state = action == "importPreset"
                             ? library.importPreset(studio::localPath(value.toString()))
                             : library.loadPreset(value.toString());
            if (action == "loadPreset")
                state["presetName"] = value.toString();
            applyDoc(state);
            return;
        } else if (action == "deletePreset") {
            auto err = library.deletePreset(value.toString());
            if (err.isEmpty()) {
                if (doc["presetName"] == value)
                    doc["presetName"] = "Blank";
                emit presetsChanged();
                changed();
            }
            note(err.isEmpty() ? "Preset deleted" : err);
            return;
        } else if (action == "importMeasurement" || action == "loadTarget" ||
                   action == "prepareMeasurement" || action == "importTargetUrl") {
            QVariantMap options = args;
            auto p = studio::localPath(action == "loadTarget" ? value.toString()
                                                              : args.value("url").toString());
            options["form"] = args.value("type", "Headphone");
            options["normalizeHz"] = args.value("normalization", 1000);
            const auto smooth = args.value("smoothing").toString();
            if (smooth == "Off" || smooth == "No")
                options["smoothingOctaves"] = 0.;
            else if (smooth == "On" || smooth == "Yes")
                options["smoothingOctaves"] = 1. / 12;
            else
                options.remove("smoothingOctaves");
            auto rig = args.value("rig").toString();
            if (rig.contains("compensat", Qt::CaseInsensitive) || action == "loadTarget")
                options["compensate"] = false;
            bool isTarget = action == "loadTarget" || action == "importTargetUrl";
            if (action == "importTargetUrl" && QUrl(args.value("url").toString()).scheme() == "https") {
                library.importTargetUrl(QUrl(args.value("url").toString()), options);
                return;
            }
            auto previous = doc.value("measurement").toMap();
            if (args.contains("calibrationPath"))
                options["calibrationPath"] = studio::localPath(args.value("calibrationPath").toString());
            if (args.contains("rightPath"))
                options["rightPath"] = studio::localPath(args.value("rightPath").toString());
            if (rig != "Don't Compensate" && !rig.contains("compensat", Qt::CaseInsensitive) &&
                !rig.isEmpty())
                options["compensate"] = true;
            if (action == "prepareMeasurement" && !options.contains("smoothingOctaves"))
                previous.remove("smoothingOctaves");
            auto m = action == "prepareMeasurement" ? library.prepareMeasurement(previous, options)
                                                    : library.importMeasurement(p, options);
            if (m.contains("error")) {
                note(m["error"].toString());
                return;
            }
            auto name = action == "prepareMeasurement" ? doc.value("measurementName").toString()
                                                       : QFileInfo(p).completeBaseName();
            m["name"] = name;
            if (isTarget) {
                auto custom = doc.value("customTargets").toList();
                m["id"] = QUuid::createUuid().toString();
                custom << m;
                doc["customTargets"] = custom;
                doc["target"] = name;
                updateTargets();
            } else {
                doc["measurement"] = m;
                doc["measurementName"] = name;
            }
        } else if (action == "removeMeasurement") {
            doc["measurement"] = QVariantMap{};
            doc["measurementName"] = "";
        } else if (action == "setGitHubToken") {
            library.setGitHubToken(value.toString());
            note("GitHub token set for this session");
            return;
        } else if (action == "selectMeasurement") {
            const auto i = value.toInt();
            if (i >= 0 && i < results.size())
                library.selectResult(results[i].toMap());
            return;
        } else if (action == "saveSources") {
            QJsonParseError e;
            auto json = QJsonDocument::fromJson(value.toString().toUtf8(), &e);
            if (e.error != QJsonParseError::NoError || !json.isArray()) {
                note("Enter a JSON array of measurement sources");
                return;
            }
            auto err = library.setRegistry(json.toVariant().toList());
            note(err.isEmpty() ? "Sources saved" : err);
            emit stateChanged();
            return;
        } else if (action == "loadIr") {
            const auto path = studio::localPath(value.toString());
            const auto root = library.rootPath();
            unsigned rate = telemetry.value("inputRate", 48000).toUInt();
            if (!rate)
                rate = 48000;
            const auto ticket = ++impulseRequest;
            const bool extend = doc.value("irExtend", true).toBool(),
                       allowLong = doc.value("irLong").toBool();
            auto watcher = new QFutureWatcher<QVariantMap>(this);
            connect(watcher, &QFutureWatcher<QVariantMap>::finished, this, [this, watcher, ticket] {
                const auto result = watcher->result();
                watcher->deleteLater();
                if (ticket != impulseRequest || doc.value("locked").toBool())
                    return;
                if (result.contains("error")) {
                    note(result.value("error").toString());
                    return;
                }
                past.append(historyState());
                future.clear();
                for (auto it = result.begin(); it != result.end(); ++it)
                    doc.insert(it.key(), it.value());
                changed();
                note("Impulse response loaded");
            });
            note("Loading impulse response…");
            watcher->setFuture(QtConcurrent::run([path, rate, extend, allowLong, root]() -> QVariantMap {
                try {
                    const auto ir = studio::impulseAt(path, rate, extend);
                    if (!ir)
                        throw std::runtime_error("Select an impulse response");
                    if (ir->left.size() > 65536 && !allowLong)
                        throw std::runtime_error(
                            "Enable long impulse responses before loading this filter");
                    return {{"irPath", studio::persistAsset(path, root)},
                            {"irName", QFileInfo(path).fileName()},
                            {"irInfo", QString("%1 · %2 taps · %3 Hz")
                                           .arg(ir->right.empty() ? "Mono" : "Stereo")
                                           .arg(ir->left.size())
                                           .arg(ir->sampleRate)},
                            {"convolution", true}};
                } catch (const std::exception& e) {
                    return {{"error", QString::fromUtf8(e.what())}};
                }
            }));
            return;
        } else if (action == "unloadIr") {
            ++impulseRequest;
            doc["irPath"] = "";
            doc["irName"] = "";
            doc["irInfo"] = "";
            doc["convolution"] = false;
        } else if (action == "autoEq" || action == "previewAutoEq") {
            fit(args, action == "autoEq");
            return;
        } else
            return;
        checkpoint();
        changed();
    } catch (const std::exception& e) {
        note(QString::fromUtf8(e.what()));
    }
}
void Studio::fit(QVariantMap options, bool apply) {
    auto measurement = doc.value("measurement").toMap();
    if (measurement.value("points").toList().isEmpty()) {
        note("Load a measurement first");
        return;
    }
    auto desired = target();
    if (desired.isEmpty()) {
        note("Select a target or preference bounds");
        return;
    }
    const bool precise = options.value("mode").toString() == "Precise";
    options["minHz"] = options.value("minimum", 20);
    options["maxHz"] = options.value("maximum", 1000);
    options["maxBoost"] = options.value("maxBoost", 6);
    options["maxBands"] = options.value("maxBands", 10);
    unsigned rate = telemetry.value("inputRate", 48000).toUInt();
    if (!rate)
        rate = 48000;
    options["sampleRate"] = rate;
    const quint64 ticket = ++fitRequest;
    const auto generation = revision;
    const QString root = library.rootPath();
    auto watcher = new QFutureWatcher<QVariantMap>(this);
    connect(watcher, &QFutureWatcher<QVariantMap>::finished, this,
            [this, watcher, ticket, generation, apply] {
                auto result = watcher->result();
                watcher->deleteLater();
                if (ticket != fitRequest || generation != revision || doc["locked"].toBool())
                    return;
                if (result.contains("error")) {
                    note(result["error"].toString());
                    return;
                }
                if (apply) {
                    past.append(historyState());
                    future.clear();
                    doc["bands"] = QVariantList{};
                    doc["convolution"] = false;
                    doc["irName"] = "";
                    doc["irPath"] = "";
                    doc["tiltDbOct"] = 0.;
                    if (result.contains("bands")) {
                        doc["bands"] = result["bands"];
                        doc["selected"] = 0;
                        normalizeSelection();
                        sortBands();
                    }
                    if (result.contains("irPath")) {
                        doc["irPath"] = result["irPath"];
                        doc["irName"] = "AutoEQ correction";
                        doc["convolution"] = true;
                    }
                    autoPreview.clear();
                    changed();
                    note("AutoEQ applied");
                } else {
                    autoPreview = result;
                    responseCache.clear();
                    emit stateChanged();
                    note("AutoEQ preview ready");
                }
                doc["fitInfo"] = result.value("summary");
                emit stateChanged();
            });
    watcher->setFuture(QtConcurrent::run([measurement, desired, options, precise, rate, root] {
        QVariantMap result;
        try {
            eq::library::Library worker(root);
            eq::Settings correction;
            if (precise) {
                auto kernel = worker.fitConvolution(measurement, desired, rate, options);
                if (kernel.empty())
                    throw std::runtime_error("Could not fit the selected frequency range");
                result["irPath"] = studio::storeKernel(kernel, rate, root);
                correction.impulse = studio::impulseAt(result["irPath"].toString(), rate, false);
                result["summary"] = QString("%1-tap FIR").arg(kernel.size());
            } else {
                auto b = worker.fitParametric(measurement, desired, options);
                result["bands"] = b;
                correction = studio::dspSettings(result);
                result["summary"] = QString("%1 parametric bands").arg(b.size());
            }
            const auto measured = measurement["points"].toList(),
                       targetPoints = desired["points"].toList();
            std::vector<double> frequencies, errors;
            qsizetype j = 0;
            for (const auto& row : measured) {
                auto p = row.toMap();
                double hz = p["frequency"].toDouble();
                if (hz < options["minHz"].toDouble() || hz > options["maxHz"].toDouble() ||
                    targetPoints.isEmpty())
                    continue;
                while (j + 1 < targetPoints.size() &&
                       targetPoints[j + 1].toMap().value("frequency").toDouble() <= hz)
                    ++j;
                auto left = targetPoints[j].toMap();
                double v = left["db"].toDouble();
                if (j + 1 < targetPoints.size()) {
                    auto right = targetPoints[j + 1].toMap();
                    double a = left["frequency"].toDouble(), b = right["frequency"].toDouble();
                    if (a > 0 && b > a)
                        v += std::clamp(std::log(hz / a) / std::log(b / a), 0., 1.) *
                             (right["db"].toDouble() - v);
                }
                frequencies.push_back(hz);
                errors.push_back(p["db"].toDouble() - v);
            }
            auto gains = eq::responseGridDb(correction, rate, frequencies);
            double sum = 0;
            for (size_t i = 0; i < gains.size(); ++i)
                sum += std::pow(errors[i] + gains[i], 2);
            if (!gains.empty())
                result["summary"] =
                    result["summary"].toString() +
                    QString(" · %1 dB RMS error").arg(std::sqrt(sum / gains.size()), 0, 'f', 2);
        } catch (const std::exception& e) {
            result["error"] = QString::fromUtf8(e.what());
        }
        return result;
    }));
}
