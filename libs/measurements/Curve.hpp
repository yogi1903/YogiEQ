#pragma once
#include <QVariant>
#include <QFile>
#include <QSaveFile>
#include <QVector>
#include <algorithm>
#include <cmath>
namespace eq::library::detail {
struct Point {
    double hz;
    double db;
};
using Curve = QVector<Point>;
inline QVariantMap failure(QString msg) {
    return {{"error", std::move(msg)}};
}
inline QVariantList points(const Curve& c) {
    QVariantList result;
    result.reserve(c.size());
    for (auto [f, v] : c)
        result.push_back(QVariantMap{{"frequency", f}, {"db", v}});
    return result;
}
inline Curve curve(const QVariant& list) {
    Curve out;
    for (const auto& entry : list.toList()) {
        auto m = entry.toMap();
        bool a = false, b = false;
        double f = m["frequency"].toDouble(&a), db = m["db"].toDouble(&b);
        if (a && b && f > 0 && std::isfinite(f) && std::isfinite(db))
            out.push_back({f, db});
    }
    std::sort(out.begin(), out.end(), [](Point a, Point b) { return a.hz < b.hz; });
    return out;
}
inline double at(const Curve& c, double f) {
    if (c.empty())
        return 0;
    auto hi = std::lower_bound(c.begin(), c.end(), f, [](Point p, double x) { return p.hz < x; });
    if (hi == c.begin())
        return hi->db;
    if (hi == c.end())
        return c.back().db;
    auto lo = hi - 1;
    return lo->db + (hi->db - lo->db) * std::log(f / lo->hz) / std::log(hi->hz / lo->hz);
}
inline QByteArray read(const QString& path, qint64 limit = 16 * 1024 * 1024) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || file.size() > limit)
        return {};
    return file.readAll();
}
inline QString write(const QString& path, const QByteArray& bytes) {
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(bytes) != bytes.size() || !file.commit())
        return file.errorString();
    return {};
}
} // namespace eq::library::detail
