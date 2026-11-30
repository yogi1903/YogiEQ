#include "eq/Library.hpp"
#include "Curve.hpp"
#include <complex>
#include <numbers>

namespace eq::library {
using namespace detail;
using Complex = std::complex<double>;
static constexpr double pi = std::numbers::pi_v<double>;

struct Correction {
    Curve measurement, target;
    double low, high, boost, cut;
    double eval(double hz) const {
        if (hz < low || hz > high)
            return 0;
        return std::clamp(at(target, hz) - at(measurement, hz), -cut, boost);
    }
};
static Correction correction(const QVariantMap& m, const QVariantMap& target, const QVariantMap& opts) {
    Correction c{curve(m.value("points")),
                 curve(target.value("points")),
                 opts.value("minHz", 20.).toDouble(),
                 opts.value("maxHz", 1000.).toDouble(),
                 std::clamp(opts.value("maxBoost", 6.).toDouble(), 0., 24.),
                 std::clamp(opts.value("maxCut", 18.).toDouble(), 0., 36.)};
    if (!c.measurement.empty()) {
        c.low = std::max(c.low, c.measurement.front().hz);
        c.high = std::min(c.high, c.measurement.back().hz);
    }
    return c;
}
static double gainAt(double center, double gain, double q, double hz, double fs) {
    double w = 2 * pi * center / fs, a = std::pow(10., gain / 40.), alpha = std::sin(w) / (2 * q);
    Complex z = std::polar(1., -2 * pi * hz / fs), z2 = z * z;
    Complex mid = -2 * std::cos(w) * z;
    return 20 * std::log10(std::abs((1. + alpha * a + mid + (1. - alpha * a) * z2) /
                                    (1. + alpha / a + mid + (1. - alpha / a) * z2)));
}
QVariantList Library::fitParametric(const QVariantMap& m, const QVariantMap& target,
                                    QVariantMap opts) const {
    Correction c = correction(m, target.isEmpty() ? availableTargets().first().toMap() : target, opts);
    QVariantList bands;
    if (c.measurement.size() < 2 || !(c.low < c.high))
        return bands;
    double fs = std::clamp(opts.value("sampleRate", 48000).toDouble(), 8000., 768000.);
    c.high = std::min(c.high, fs * 0.475);
    QVector<double> freqs, residual;
    for (double f = std::max(10., c.low / 2.); f <= std::min(fs * .49, c.high * 2.);
         f *= std::exp2(1. / 24.)) {
        freqs << f;
        residual << c.eval(f);
    }
    int limit = std::clamp(opts.value("maxBands", 8).toInt(), 1, 24);
    for (int n = 0; n < limit; n++) {
        double best = 0, bf = 0, bg = 0, bq = 0;
        for (int i = 0; i < freqs.size(); i += 2) {
            if (freqs[i] < c.low || freqs[i] > c.high || std::abs(residual[i]) < 0.12)
                continue;
            for (double q : {0.35, 0.55, 0.8, 1.2, 1.8, 2.8, 4., 7.}) {
                double g = std::clamp(residual[i], -c.cut, c.boost), improvement = 0;
                for (int j = 0; j < freqs.size(); j++) {
                    double v = gainAt(freqs[i], g, q, freqs[j], fs);
                    improvement += v * (2 * residual[j] - v);
                }
                if (improvement > best) {
                    best = improvement;
                    bf = freqs[i];
                    bg = g;
                    bq = q;
                }
            }
        }
        if (best < .02)
            break;
        bands << QVariantMap{{"type", "Peak"}, {"channel", "Both"}, {"frequency", bf},
                             {"gain", bg},     {"q", bq},           {"enabled", true}};
        for (int j = 0; j < freqs.size(); j++)
            residual[j] -= gainAt(bf, bg, bq, freqs[j], fs);
    }
    return bands;
}
static void inverseFFT(QVector<Complex>& x) {
    int n = int(x.size());
    for (int i = 1, j = 0; i < n; i++) {
        int k = n >> 1;
        for (; j & k; k >>= 1)
            j ^= k;
        j ^= k;
        if (i < j)
            std::swap(x[i], x[j]);
    }
    for (int len = 2; len <= n; len *= 2) {
        Complex step = std::polar(1., 2 * pi / len);
        for (int i = 0; i < n; i += len) {
            Complex phase(1.);
            for (int j = 0; j < len / 2; j++) {
                auto u = x[i + j], v = phase * x[i + j + len / 2];
                x[i + j] = u + v;
                x[i + j + len / 2] = u - v;
                phase *= step;
            }
        }
    }
}
QVector<double> Library::fitConvolution(const QVariantMap& m, const QVariantMap& target, double fs,
                                        QVariantMap opts) const {
    Correction c = correction(m, target.isEmpty() ? availableTargets().first().toMap() : target, opts);
    if (c.measurement.size() < 2 || !(c.low < c.high) || !std::isfinite(fs) || fs < 8000 || fs > 768000)
        return {};
    int n = 1;
    int requested = std::clamp(opts.value("taps", 16384).toInt(), 1024, 262144);
    while (n < requested)
        n *= 2;
    QVector<Complex> spectrum(n);
    QVector<double> ir(n);
    for (int k = 0; k <= n / 2; k++) {
        double f = k * fs / n;
        // Taper the correction to unity at the edited boundaries to avoid ringing.
        double db = c.eval(f);
        if (db != 0) {
            double lower = c.low <= 20. ? 1. : std::clamp(std::log2(f / c.low) * 6., 0., 1.);
            double upper = std::clamp(std::log2(c.high / f) * 6., 0., 1.);
            double t = std::min(lower, upper);
            db *= .5 - .5 * std::cos(pi * t);
        }
        spectrum[k] = std::pow(10., db / 20.);
        if (k && k < n / 2)
            spectrum[n - k] = spectrum[k];
    }
    inverseFFT(spectrum);
    for (int i = 0; i < n; i++) {
        double w = .5 - .5 * std::cos(2 * pi * i / n);
        ir[i] = spectrum[(i + n / 2) % n].real() * w / n;
    }
    return ir;
}
} // namespace eq::library
