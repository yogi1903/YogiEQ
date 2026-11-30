#include "studio.hpp"

#include <QCache>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace {
struct Point {
    double hz;
    double db;
};

std::vector<Point> curvePoints(const QVariantList& values) {
    std::vector<Point> out;
    out.reserve(values.size());
    for (const auto& value : values) {
        const auto point = value.toMap();
        const double hz = point.value("frequency").toDouble();
        if (hz > 0)
            out.push_back({hz, point.value("db").toDouble()});
    }
    return out;
}

double interpolate(const std::vector<Point>& points, double hz) {
    const auto right =
        std::lower_bound(points.begin(), points.end(), hz,
                         [](const Point& point, double frequency) { return point.hz < frequency; });
    if (right == points.begin())
        return points.front().db;
    if (right == points.end())
        return points.back().db;
    const auto left = right - 1;
    const double fraction = std::log(hz / left->hz) / std::log(right->hz / left->hz);
    return left->db + (right->db - left->db) * fraction;
}

std::vector<double> logGrid(int count) {
    std::vector<double> frequencies(count);
    for (int i = 0; i < count; ++i)
        frequencies[i] = 20.0 * std::pow(1000.0, double(i) / (count - 1));
    return frequencies;
}

struct GridRequest {
    QString path;
    int sampleRate;
    bool extend;
    int count;

    QString key() const {
        return QStringLiteral("%1/%2/%3/").arg(sampleRate).arg(int(extend)).arg(count) + path;
    }
};

struct IrTransfer {
    std::vector<double> left;
    std::vector<double> right; // Empty for a mono IR.
    QString error;
};

IrTransfer analyseImpulse(const GridRequest& request) {
    try {
        const auto impulse = studio::impulseAt(request.path, request.sampleRate, request.extend);
        const auto frequencies = logGrid(request.count);
        IrTransfer result;
        result.left = eq::impulseResponseGridDb(*impulse, frequencies, eq::Channel::Left);
        if (!impulse->right.empty())
            result.right = eq::impulseResponseGridDb(*impulse, frequencies, eq::Channel::Right);
        return result;
    } catch (const std::exception& e) {
        return {{}, {}, QString::fromUtf8(e.what())};
    }
}

double stereoMeanDb(double left, double right) {
    // Average power. Factoring out the larger value also handles deep channel nulls.
    const double high = std::max(left, right);
    return high + 10.0 * std::log10((1.0 + std::pow(10.0, -std::abs(left - right) / 10.0)) * 0.5);
}

std::vector<double> transferGrid(const eq::Settings& settings, int sampleRate,
                                 const std::vector<double>& frequencies, eq::Channel side,
                                 const IrTransfer* ir, bool irOnly) {
    if (!ir)
        return eq::responseGridDb(settings, sampleRate, frequencies, side);

    const auto& physicalRight = ir->right.empty() ? ir->left : ir->right;
    const auto oneChannel = [&](bool right) {
        const auto& transfer = right != settings.swapIR ? physicalRight : ir->left;
        if (irOnly)
            return transfer;
        auto curve = eq::responseGridDb(settings, sampleRate, frequencies,
                                        right ? eq::Channel::Right : eq::Channel::Left);
        for (size_t i = 0; i < curve.size(); ++i)
            curve[i] = std::max(-300.0, curve[i] + transfer[i]);
        return curve;
    };
    if (side != eq::Channel::Both)
        return oneChannel(side == eq::Channel::Right);
    auto left = oneChannel(false);
    const auto right = oneChannel(true);
    for (size_t i = 0; i < left.size(); ++i)
        left[i] = stereoMeanDb(left[i], right[i]);
    return left;
}
} // namespace

// Only the Qt thread touches the cache, queue and watchers. A worker owns its WAV/ZIP data
// and FFT scratch until it publishes two small response grids, even if the window closes.
class IrGraphCache final : public QObject {
  public:
    using Finished = std::function<void(const QString&, const QString&)>;

    IrGraphCache(QObject* owner, Finished finished) : QObject(owner), finished_(std::move(finished)) {}

    const IrTransfer* lookup(const GridRequest& request) {
        const QString key = request.key();
        if (const auto* result = completed_.object(key))
            return result;
        if (running_ == key)
            return nullptr;
        // Resize events for the same asset supersede waiting work. Retain separate
        // pending assets for active, reference and preview curves.
        waiting_.removeIf([&](const GridRequest& other) { return other.path == request.path; });
        waiting_.append(request);
        if (waiting_.size() > 4)
            waiting_.removeFirst();
        dispatch();
        return nullptr;
    }

  private:
    void dispatch() {
        if (!running_.isEmpty() || waiting_.isEmpty())
            return;
        const auto request = waiting_.takeFirst();
        running_ = request.key();
        auto* watcher = new QFutureWatcher<IrTransfer>(this);
        connect(watcher, &QFutureWatcher<IrTransfer>::finished, this, [this, watcher, request] {
            auto result = watcher->future().takeResult();
            const QString error = result.error;
            completed_.insert(request.key(), new IrTransfer(std::move(result)));
            watcher->deleteLater();
            running_.clear();
            dispatch();
            finished_(request.path, error);
        });
        watcher->setFuture(QtConcurrent::run([request] { return analyseImpulse(request); }));
    }

    QCache<QString, IrTransfer> completed_{16};
    QList<GridRequest> waiting_;
    QString running_;
    Finished finished_;
};

QVariantList Studio::response(int count, int lane) const {
    if (count < 2 || count > 4096 || lane < 0 || lane > 9)
        return {};
    const int key = (count << 4) + lane;
    if (const auto found = responseCache.constFind(key); found != responseCache.cend())
        return *found;

    const int inputRate = telemetry.value("inputRate", 48000).toInt();
    const int sampleRate = inputRate < 8000 ? 48000 : inputRate;
    const auto frequencies = logGrid(count);
    auto source = doc.value("compareHeld").toBool() ? reference : doc;
    const auto measurement = doc.value("measurement").toMap();
    std::vector<Point> points;
    if (lane == 2 || lane == 3 || lane == 8)
        points = curvePoints(measurement.value("points").toList());
    if (lane == 4 || lane == 5) {
        if (measurement.isEmpty())
            return {};
        for (const auto& entry : targets) {
            const auto target = entry.toMap();
            if (target.contains("lower")) {
                points = curvePoints(target.value(lane == 4 ? "lower" : "upper").toList());
                break;
            }
        }
    }
    if (lane == 6) {
        if (doc.value("target") == "None")
            return {};
        points = curvePoints(target().value("points").toList());
    }
    if (lane >= 2 && lane <= 6 && points.empty())
        return {};
    if (lane == 9) {
        const auto bands = doc.value("bands").toList();
        const int selected = doc.value("selected", -1).toInt();
        if (selected < 0 || selected >= bands.size())
            return {};
        source = {{"bands", QVariantList{bands[selected]}}};
    }
    if (lane == 8) {
        if (autoPreview.isEmpty())
            return {};
        source.clear();
        if (autoPreview.contains("bands"))
            source["bands"] = autoPreview["bands"];
        if (autoPreview.contains("irPath")) {
            source["convolution"] = true;
            source["irPath"] = autoPreview["irPath"];
        }
    }

    std::vector<double> response(count, 0);
    const bool dspLane = lane == 0 || lane == 1 || lane == 3 || lane >= 7;
    if (dspLane && (lane >= 7 || !doc.value("bypass").toBool())) {
        const auto settings = studio::dspSettings(source);
        const QString path = source.value("irPath").toString();
        const IrTransfer* ir = nullptr;
        if (lane == 7 && path.isEmpty())
            return {};
        if (!path.isEmpty() && (settings.convolutionEnabled || lane == 7)) {
            if (!irGraphCache) {
                // Public graph queries are const. The cache may notify the view when
                // a previously pending result becomes available on this object's thread.
                auto* owner = const_cast<Studio*>(this);
                irGraphCache =
                    new IrGraphCache(owner, [owner](const QString& asset, const QString& error) {
                        owner->responseCache.clear();
                        if (!error.isEmpty() && asset == owner->doc.value("irPath").toString())
                            owner->note(QStringLiteral("Impulse response graph: ") + error);
                        emit owner->stateChanged();
                    });
            }
            ir = irGraphCache->lookup({path, sampleRate, source.value("irExtend").toBool(), count});
            if (!ir || !ir->error.isEmpty())
                return {};
        }
        eq::Channel side = lane == 1 ? eq::Channel::Right : eq::Channel::Left;
        if (lane == 7)
            side = eq::Channel::Both;
        if (lane == 9)
            side = settings.bands.front().channel == eq::Channel::Right ? eq::Channel::Right
                                                                        : eq::Channel::Left;
        if (lane == 3) {
            const auto edit = doc.value("editChannel").toString();
            side = edit == "Left"    ? eq::Channel::Left
                   : edit == "Right" ? eq::Channel::Right
                                     : eq::Channel::Both;
        }
        response = transferGrid(settings, sampleRate, frequencies, side, ir, lane == 7);
    }
    const double offset = lane == 2 || lane == 3 || lane == 8 ? doc.value("curveOffset").toDouble() : 0;
    QVariantList output;
    output.reserve(count);
    for (int i = 0; i < count; ++i) {
        double db = response[i] + offset;
        if (!points.empty())
            db += interpolate(points, frequencies[i]);
        output.append(std::isfinite(db) ? db : -140.0);
    }
    responseCache.insert(key, output);
    return output;
}
