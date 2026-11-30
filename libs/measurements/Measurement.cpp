#include "eq/Library.hpp"
#include "Curve.hpp"
#include <QFileInfo>
#include <QRegularExpression>
#include <QTextStream>
#include <numbers>

namespace eq::library {
using namespace detail;

static Curve parseRows(const QByteArray& data, QString& error, QVariantMap& meta) {
    if (data.size() > 16 * 1024 * 1024) {
        error = "Measurement exceeds 16 MiB";
        return {};
    }
    QString text = QString::fromUtf8(data);
    text.remove(QChar::ByteOrderMark);
    QTextStream lines(&text);
    int fcol = 0, dcol = 1;
    static const QRegularExpression delim("[,;\\t ]+"),
        smooth("smoothing(?: applied)?\\s*[:=]\\s*([^,;\\r\\n]+)",
               QRegularExpression::CaseInsensitiveOption);
    Curve out;
    while (!lines.atEnd()) {
        QString row = lines.readLine().trimmed();
        if (row.isEmpty())
            continue;
        if (row.startsWith('*') || row.startsWith('#') || row.startsWith("//")) {
            auto match = smooth.match(row);
            if (match.hasMatch()) {
                meta["smoothingKnown"] = true;
                meta["sourceSmoothing"] = match.captured(1).trimmed();
            }
            continue;
        }
        QStringList cols = row.toLower().split(delim, Qt::SkipEmptyParts);
        // REW headers may contain annotation text. A named AutoEq row selects raw SPL explicitly.
        if (cols.isEmpty())
            continue;
        bool numeric = false;
        cols.first().toDouble(&numeric);
        if (!numeric) {
            if (cols.contains("frequency") || cols.contains("freq") || cols.contains("freq(hz)")) {
                int raw = cols.indexOf("raw"), db = cols.indexOf("db");
                if (raw >= 0)
                    dcol = raw;
                else if (cols.contains("smoothed")) {
                    dcol = cols.indexOf("smoothed");
                    meta["smoothingKnown"] = true;
                    meta["sourceSmoothing"] = "already smoothed";
                } else if (cols.contains("spl"))
                    dcol = cols.indexOf("spl");
                else if (db >= 0)
                    dcol = db;
                else if (cols.contains("target"))
                    dcol = cols.indexOf("target");
                else if (cols.contains("error") || cols.contains("equalization")) {
                    error = "No measured SPL column in this file";
                    return {};
                }
            }
            continue;
        }
        if (cols.size() <= std::max(fcol, dcol))
            continue;
        bool ok1 = false, ok2 = false;
        double hz = cols[fcol].toDouble(&ok1), db = cols[dcol].toDouble(&ok2);
        if (!ok1 || !ok2 || !std::isfinite(hz) || !std::isfinite(db) || hz <= 0) {
            error = "Invalid frequency or SPL";
            return {};
        }
        if (out.size() >= 400000) {
            error = "Measurement exceeds point limit";
            return {};
        }
        out.push_back({hz, db});
    }
    std::sort(out.begin(), out.end(), [](auto a, auto b) { return a.hz < b.hz; });
    Curve dedup;
    for (qsizetype i = 0; i < out.size();) {
        qsizetype j = i + 1;
        double sum = out[i].db;
        while (j < out.size() && out[j].hz == out[i].hz)
            sum += out[j++].db;
        dedup.push_back({out[i].hz, sum / double(j - i)});
        i = j;
    }
    if (dedup.size() < 2)
        error = "At least two distinct positive frequencies are required";
    return dedup;
}
static Curve resourceCurve(const QString& path) {
    QString e;
    QVariantMap m;
    return parseRows(read(path), e, m);
}
static Curve calibratedGrid(const Curve& raw, const Curve& cal, const Curve& right, double anchor,
                            double smoothOctaves) {
    const double low = std::max({20., raw.front().hz, right.empty() ? 0. : right.front().hz});
    const double high = std::min({20000., raw.back().hz, right.empty() ? 1e9 : right.back().hz});
    if (low >= high)
        return {};
    auto response = [&](double hz) {
        return (right.empty() ? at(raw, hz) : (at(raw, hz) + at(right, hz)) / 2.) - at(cal, hz);
    };
    Curve c;
    auto add = [&](double hz) {
        double value = response(hz);
        if (smoothOctaves > 0) {
            value = 0;
            for (int j = -6; j <= 6; j++)
                value += response(std::clamp(hz * std::exp2(smoothOctaves * j / 12.), low, high));
            value /= 13.;
        }
        c.push_back({hz, value});
    };
    add(low);
    for (int i = 0; i < 480; i++) {
        double f = 20 * std::exp2(i / 48.);
        if (f > low * (1. + 1e-10) && f < high * (1. - 1e-10))
            add(f);
    }
    add(high);
    double offset = at(c, std::clamp(anchor, low, high));
    for (auto& pt : c)
        pt.db -= offset;
    return c;
}
QVariantMap Library::parseMeasurement(const QByteArray& bytes, QVariantMap opts) const {
    QVariantMap m = opts;
    QString e;
    m["smoothingKnown"] = false;
    auto raw = parseRows(bytes, e, m);
    if (!e.isEmpty())
        return failure(e);
    m["rawPoints"] = points(raw);
    return prepareMeasurement(m, opts);
}
QVariantMap Library::importMeasurement(const QString& path, QVariantMap options) const {
    options["name"] = options.value("name", QFileInfo(path).completeBaseName());
    if (!options.contains("rightPath")) {
        static QRegularExpression side(R"((.*[ _-])([LR])(\d*)(\.(?:csv|txt))$)",
                                       QRegularExpression::CaseInsensitiveOption);
        auto match = side.match(path);
        if (match.hasMatch()) {
            QString partner = match.captured(1) + (match.captured(2).toUpper() == "L" ? "R" : "L") +
                              match.captured(3) + match.captured(4);
            if (QFileInfo::exists(partner))
                options["rightPath"] = partner;
        }
    }
    if (options.contains("rightPath")) {
        QString e;
        QVariantMap tmp;
        auto r = parseRows(read(options["rightPath"].toString()), e, tmp);
        if (!e.isEmpty())
            return failure(e);
        options["rightPoints"] = points(r);
    }
    return parseMeasurement(read(path), options);
}
QVariantMap Library::prepareMeasurement(QVariantMap m, QVariantMap opts) const {
    auto localCalibrationPath = [](const QVariant& value) {
        const QString path = value.toString();
        const QUrl url(path);
        return url.isLocalFile() ? url.toLocalFile() : path;
    };
    const QString oldPath = localCalibrationPath(m.value("calibrationPath"));
    const bool useBuiltIn = opts.take("useBuiltInCalibration").toBool();
    if (opts.contains("calibrationPath")) {
        const QString nextPath = localCalibrationPath(opts.value("calibrationPath"));
        opts["calibrationPath"] = nextPath;
        if (nextPath != oldPath)
            m.remove("calibrationPoints");
    }
    for (auto it = opts.constBegin(); it != opts.constEnd(); ++it)
        m[it.key()] = it.value();
    m.remove("useBuiltInCalibration");
    if (useBuiltIn ||
        (opts.contains("calibrationPath") && opts.value("calibrationPath").toString().isEmpty())) {
        m.remove("calibrationPoints");
        m.remove("calibrationPath");
    }
    if (m.contains("calibrationPath"))
        m["calibrationPath"] = localCalibrationPath(m.value("calibrationPath"));
    auto raw = curve(m.value("rawPoints", m.value("points")));
    if (raw.size() < 2)
        return failure("Measurement has no usable points");
    Curve cal, right = curve(m.value("rightPoints"));
    QString rig = m.value("rig").toString();
    QString lower = rig.toLower();
    bool compensate = m.value("compensate", true).toBool() && !m.value("preCompensated", false).toBool() &&
                      !lower.startsWith("don'") && lower != "none";
    bool iem = m.value("form").toString().contains("iem", Qt::CaseInsensitive) ||
               m.value("form").toString() == "in-ear";
    if (m.contains("calibrationPoints")) {
        cal = curve(m.value("calibrationPoints"));
        if (cal.size() < 2 || cal.size() != m["calibrationPoints"].toList().size() ||
            std::adjacent_find(cal.cbegin(), cal.cend(), [](Point a, Point b) { return a.hz == b.hz; }) !=
                cal.cend())
            return failure("The pinned calibration needs distinct frequencies and finite levels");
    } else if (m.contains("calibrationPath")) {
        QString error;
        QVariantMap metadata;
        cal = parseRows(read(m["calibrationPath"].toString()), error, metadata);
        if (!error.isEmpty())
            return failure("Could not read the selected rig calibration: " + error);
        m["calibrationPoints"] = points(cal);
    }
    if (!compensate)
        cal.clear();
    else if (cal.isEmpty()) {
        if (lower.contains("5128") && !iem)
            cal = resourceCurve(":/eq-library/rigs/bk5128.csv");
        else if (!iem && (lower.contains("kb006") || (lower.contains("kemar") && lower.contains("large"))))
            cal = resourceCurve(":/eq-library/rigs/gras-kemar-large.csv");
    }
    double anchor = m.value("normalizeHz", 1000).toDouble();
    if (anchor != 500. && anchor != 1000.)
        anchor = 1000.;
    double smoothing = m.value("smoothingOctaves", 0.).toDouble();
    auto prepared = calibratedGrid(raw, cal, right, anchor, std::clamp(smoothing, 0., 1.));
    if (prepared.size() < 2)
        return failure("Measurement channels have no common audible range");
    m["points"] = points(prepared);
    m["rawPoints"] = points(raw);
    m["normalizeHz"] = anchor;
    m["compensationApplied"] = !cal.empty();
    m["compensationStatus"] =
        !compensate ? "Disabled" : (!cal.empty() ? "Applied" : "No matching calibration");
    return m;
}
QVariantList Library::availableTargets() const {
    const Curve rig = resourceCurve(":/eq-library/rigs/bk5128.csv");
    const Curve harman = resourceCurve(":/eq-library/targets/harman2018-5128.csv");
    const Curve lowData = resourceCurve(":/eq-library/targets/preference-low.csv");
    const Curve highData = resourceCurve(":/eq-library/targets/preference-high.csv");
    Curve tilted, center, lo, hi;
    for (int i = 0; i <= 480; i++) {
        double f = 20 * std::pow(1000., i / 480.);
        double db = -std::log2(f / 1000.);
        tilted.push_back({f, db});
        double low = at(lowData, f), high = at(highData, f);
        center.push_back({f, (low + high) / 2.});
        lo.push_back({f, low});
        hi.push_back({f, high});
    }
    QVariantList out{
        QVariantMap{{"id", "bounds"},
                    {"name", "Preference bounds center"},
                    {"points", points(center)},
                    {"lower", points(lo)},
                    {"upper", points(hi)}},
        QVariantMap{{"id", "df-tilt"}, {"name", "Diffuse field −1 dB/octave"}, {"points", points(tilted)}}};
    if (!rig.empty() && !harman.empty())
        out.push_back(QVariantMap{{"id", "harman2018-5128"},
                                  {"name", "Harman 2018 · 5128 study approximation"},
                                  {"rig", "B&K 5128"},
                                  {"form", "over-ear"},
                                  {"rawPoints", points(harman)},
                                  {"points", points(calibratedGrid(harman, rig, {}, 1000, 0))},
                                  {"source", "https://doi.org/10.5281/zenodo.8388242"}});
    return out;
}
} // namespace eq::library
