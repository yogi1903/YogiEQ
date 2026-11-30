#include "processor.hpp"
#include "recorder.hpp"
#include "spectrum.hpp"
#include "config.hpp"
#include "pcm.hpp"
#include <eq/dsp.hpp>
#include <QFileInfo>
#include <QDateTime>
#include <chrono>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <limits>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
using eq::io::Format;
struct Route {
    Format input{}, output{};
    std::size_t maxFrames{};
    bool operator==(const Route&) const = default;
};
struct Live {
    bool bypass = false, compare = false, match = false, mute = false;
    double volume = 0, balance = 0, offset = 0;
    eq::Tone tone;
    bool spectrumEnabled;
};
Live controls(const QVariantMap& map) {
    const auto cfg = studio::dspSettings(map);
    return {map.value("bypass").toBool(),
            map.value("compareHeld").toBool(),
            cfg.match,
            cfg.mute,
            cfg.volumeDb,
            cfg.balance,
            cfg.matchOffsetDb,
            cfg.tone,
            map.value("spectrumEnabled", true).toBool()};
}
bool useShortToneFilter(const QVariantMap& state, eq::Quality quality) {
    return state.value("tone").toBool() && !state.value("bypass").toBool() &&
           (quality == eq::Quality::Performance || quality == eq::Quality::Ultimate);
}
eq::Quality reconstructionQuality(const QVariantMap& state) {
    const auto selected = studio::quality(state.value("upsampleTier").toString());
    // Preserve the DAC rate and the EQ while avoiding seconds of FIR group delay during a sweep.
    return useShortToneFilter(state, selected) ? eq::Quality::LowLatency : selected;
}
QVariantMap graphKey(const QVariantMap& map, bool active) {
    QVariantMap key;
    for (const char* s : {"bands", "trimDb", "tiltDbOct", "excludeMidrange", "convolution", "irSwap",
                          "irPath", "irExtend", "irLong"})
        if (map.contains(s))
            key.insert(s, map.value(s));
    if (active) {
        key.insert("ahr", map.value("ahr", false));
        key.insert("reconstructionQuality", static_cast<int>(reconstructionQuality(map)));
    }
    return key;
}
struct Asset {
    QString path;
    qint64 size = 0, stamp = 0;
    unsigned rate = 0;
    bool extend = false;
    std::shared_ptr<const eq::Impulse> value;
};
eq::Settings branch(const QVariantMap& state, unsigned rate, Asset& asset) {
    auto settings = studio::dspSettings(state);
    auto path = state.value("irPath").toString();
    if (settings.convolutionEnabled && !path.isEmpty()) {
        const bool extend = state.value("irExtend", true).toBool();
        const QFileInfo info(path);
        const auto stamp = info.lastModified().toMSecsSinceEpoch(), size = info.size();
        if (asset.path != path || asset.rate != rate || asset.extend != extend || asset.stamp != stamp ||
            asset.size != size) {
            auto value = studio::impulseAt(path, rate, extend);
            asset = {path, size, stamp, rate, extend, std::move(value)};
        }
        settings.impulse = asset.value;
        if (settings.impulse &&
            std::max(settings.impulse->left.size(), settings.impulse->right.size()) > 65536 &&
            !state.value("irLong", false).toBool())
            throw std::runtime_error("Enable long impulse responses to use this file");
    }
    return settings;
}
bool validRoute(Route r) {
    return eq::io::supported(r.input) && eq::io::supported(r.output) && r.input.rate >= 8000 &&
           r.input.rate <= 768000 && r.output.rate >= 8000 && r.output.rate <= 768000 &&
           r.maxFrames > 0 && r.maxFrames <= 1u << 20;
}
std::size_t stride(Format f) noexcept {
    return 2u * (f.bits / 8);
}
bool lossless(Format in, Format out) noexcept {
    if (in.rate != out.rate || !eq::io::supported(in) || !eq::io::supported(out))
        return false;
    if (in.floatingPoint || out.floatingPoint)
        return in == out;
    return out.validBits >= in.validBits;
}
void repack(const void* source, void* target, std::size_t frames, Format in, Format out) noexcept {
    if (in == out) {
        const auto n = frames * stride(in);
        eq::copyBypass({static_cast<const std::byte*>(source), n}, {static_cast<std::byte*>(target), n});
        return;
    }
    // PCM words are little-endian and significant bits are left-aligned in each container.
    // Keep the original significant bits, zero-filling any additional precision at the sink.
    const auto inputBytes = in.bits / 8, outputBytes = out.bits / 8;
    auto src = static_cast<const unsigned char*>(source);
    auto dst = static_cast<unsigned char*>(target);
    // Widen in-place from the end so writes cannot overwrite unread words.
    const bool reverse = source == target && outputBytes > inputBytes;
    for (std::size_t n = 0; n < frames * 2; n++) {
        const auto i = reverse ? frames * 2 - 1 - n : n;
        std::uint32_t word = 0;
        for (int j = 0; j < inputBytes; j++)
            word |= std::uint32_t(src[i * inputBytes + j]) << (8 * j);
        word >>= in.bits - in.validBits;
        word <<= out.bits - in.validBits;
        for (int j = 0; j < outputBytes; j++)
            dst[i * outputBytes + j] = static_cast<unsigned char>(word >> (8 * j));
    }
}
enum class Mode { Waiting, Processing, Exact, DspBypass, Muted, FormatUnavailable, Starved, Error };
const char* label(Mode m) {
    switch (m) {
    case Mode::Waiting:
        return "Waiting for audio";
    case Mode::Processing:
        return "DSP";
    case Mode::Exact:
        return "Bit-perfect bypass";
    case Mode::DspBypass:
        return "DSP bypass";
    case Mode::Muted:
        return "Muted";
    case Mode::FormatUnavailable:
        return "Paused: incompatible bypass format";
    case Mode::Starved:
        return "Waiting for audio frames";
    case Mode::Error:
        return "Audio format unavailable";
    }
    return "Waiting for audio";
}

struct Graph {
    Route route;
    std::shared_ptr<const eq::Impulse> irA, irB;
    bool swapA, swapB;
    eq::Engine engine;
    std::vector<double> decoded, processed, queue;
    std::size_t head = 0, count = 0;
    std::uint64_t liveRevision = 0;
    Graph(Route r, const eq::Settings& a, const eq::Settings& b, eq::Quality tier, const Graph* previous)
        : route(r), irA(a.impulse), irB(b.impulse), swapA(a.swapIR), swapB(b.swapIR),
          engine(r.input.rate, r.output.rate, static_cast<unsigned>(r.maxFrames), a, b, tier,
                 previous ? &previous->engine : nullptr),
          decoded(2 * r.maxFrames), processed(2 * engine.outputCapacity(r.maxFrames)),
          queue(processed.size() * 2 + 4) {}

    void inherit(Graph& previous) noexcept {
        if (route != previous.route)
            return;
        engine.continueFrom(previous.engine, irA == previous.irA && swapA == previous.swapA,
                            irB == previous.irB && swapB == previous.swapB);
        std::swap(queue, previous.queue);
        head = previous.head;
        count = previous.count;
    }
    void apply(const Live& v, std::uint64_t revision) noexcept {
        if (liveRevision == revision)
            return;
        engine.setLevels(v.volume, v.balance, v.mute);
        engine.setMatch(v.match, v.offset);
        engine.setTone(v.tone);
        liveRevision = revision;
    }
    void resetQueue() noexcept {
        head = 0;
        count = 0;
    }
    bool writeOutput(std::size_t produced, void* output, std::size_t requested) noexcept {
        const auto capacity = queue.size() / 2;
        if (produced > capacity - count) {
            resetQueue();
            std::memset(output, 0, requested * stride(route.output));
            return false;
        }
        const auto tail = (head + count) % capacity;
        const auto first = std::min(produced, capacity - tail);
        std::copy_n(processed.data(), 2 * first, queue.data() + 2 * tail);
        std::copy_n(processed.data() + 2 * first, 2 * (produced - first), queue.data());
        count += produced;
        const auto available = std::min(count, requested),
                   firstOut = std::min(available, capacity - head);
        auto dst = static_cast<unsigned char*>(output);
        eq::io::encode({queue.data() + 2 * head, firstOut * 2}, dst, route.output);
        eq::io::encode({queue.data(), (available - firstOut) * 2}, dst + firstOut * stride(route.output),
                       route.output);
        if (available < requested)
            std::memset(dst + available * stride(route.output), 0,
                        (requested - available) * stride(route.output));
        count -= available;
        head = (head + available) % capacity;
        return available == requested;
    }
};
struct Publication {
    std::shared_ptr<Graph>
        graph; // All ownership changes and reclamation take place off the audio thread.
    Live live;
    std::uint64_t serial;
    Route route;
};

void silence(void* out, std::size_t frames, Format f) noexcept {
    if (out && eq::io::supported(f) && frames <= std::numeric_limits<std::size_t>::max() / stride(f))
        std::memset(out, 0, frames * stride(f));
}
} // namespace

struct Processor::Impl {
    std::mutex mutex;
    std::condition_variable wake;
    bool stop = false, dirty = false, building = false, success = false;
    std::uint64_t generation = 0, finished = 0, serial = 0;
    Route route{};
    QVariantMap active = studio::defaults(), reference, activeKey = graphKey(active, true), referenceKey;
    Live live = controls(active);
    QString error;
    std::shared_ptr<Graph> graph, audioHistoryOwner;
    Asset activeAsset, referenceAsset;
    std::atomic<Graph*> audioHistory{nullptr};
    std::unique_ptr<Publication> current;
    std::vector<std::unique_ptr<Publication>> retired;
    std::atomic<Publication*> published{nullptr}, hazard{nullptr};
    std::atomic_flag rendering = ATOMIC_FLAG_INIT;
    std::atomic<Mode> mode{Mode::Waiting};
    std::atomic<double> peak{-std::numeric_limits<double>::infinity()}, headroom{0}, match{0}, latency{0};
    std::atomic<bool> clipped{false}, wouldClip{false}, sourceExclusive{false}, sinkExclusive{false};
    OutputSpectrum spectrum;
    DiagnosticRecorder recorder;
    std::atomic<std::uint64_t> frameCount{0};
    std::uint64_t lastObservedRender = 0;
    std::atomic<std::uint64_t> renders{0};
    std::chrono::steady_clock::time_point lastActivity{};
    std::thread worker;
    static_assert(std::atomic<Publication*>::is_always_lock_free &&
                  std::atomic<double>::is_always_lock_free);
    Impl() : worker([this] { run(); }) {}
    ~Impl() {
        {
            std::lock_guard lock(mutex);
            stop = true;
            wake.notify_all();
        }
        worker.join();
        // The device must have stopped invoking render before its Processor is destroyed.
    }
    void collect() {
        const auto* inUse = hazard.load();
        const auto* history = audioHistory.load();
        if (audioHistoryOwner.get() != history) {
            audioHistoryOwner.reset();
            if (history) {
                if (current && current->graph.get() == history)
                    audioHistoryOwner = current->graph;
                else
                    for (const auto& p : retired)
                        if (p->graph.get() == history) {
                            audioHistoryOwner = p->graph;
                            break;
                        }
            }
        }
        std::erase_if(retired, [=](const auto& p) { return p.get() != inUse; });
    }
    void publish() {
        auto next = std::make_unique<Publication>(Publication{graph, live, ++serial, route});
        if (current)
            retired.push_back(std::move(current));
        current = std::move(next);
        published.store(current.get());
        collect();
    }
    void requestBuild() {
        ++generation;
        dirty = true;
        wake.notify_all();
    }
    void run() {
        std::unique_lock lock(mutex);
        while (true) {
            wake.wait(lock, [&] { return stop || dirty; });
            if (stop)
                return;
            const auto wanted = generation;
            // UI-only sessions use a private analysis clock for A-weighted matching while idle.
            const Format analysis{48000, 64, 64, true};
            const auto r = route.maxFrames ? route : Route{analysis, analysis, 64};
            const auto a = active, b = reference;
            const auto previous = graph;
            dirty = false;
            building = true;
            lock.unlock();
            std::shared_ptr<Graph> prepared;
            QString failure;
            try {
                auto activeBranch = branch(a, r.input.rate, activeAsset);
                auto referenceBranch = branch(b, r.input.rate, referenceAsset);
                prepared = std::make_shared<Graph>(r, activeBranch, referenceBranch,
                                                   reconstructionQuality(a), previous.get());
            } catch (const std::exception& ex) {
                failure = QString::fromUtf8(ex.what());
            }
            lock.lock();
            building = false;
            if (wanted == generation) {
                success = bool(prepared);
                if (success)
                    graph = std::move(prepared);
                else if (!graph || graph->route != r)
                    graph.reset();
                error = std::move(failure);
                finished = wanted;
                publish();
                if (!success)
                    mode.store(Mode::Error);
            }
            wake.notify_all();
        }
    }
    Publication* acquire() noexcept {
        // A changed pointer retries at most once so control activity cannot stall the audio callback.
        for (int i = 0; i < 2; i++) {
            auto p = published.load();
            hazard.store(p);
            if (p == published.load())
                return p;
        }
        return nullptr;
    }
    void render(const eq::io::AudioBlock& block) noexcept {
        const Format out = block.outputFormat.rate ? block.outputFormat : block.format;
        const std::size_t n = block.outputFormat.rate ? block.outputFrames : block.frames;
        if (!block.output)
            return;
        if (rendering.test_and_set(std::memory_order_acquire)) {
            silence(block.output, n, out);
            return;
        }
        struct Guard {
            Impl& self;
            ~Guard() {
                self.hazard.store(nullptr);
                self.rendering.clear(std::memory_order_release);
            }
        } guard{*this};
        // Copy incoming PCM before a possible in-place render. Commit the final
        // device words on every return, including muted and starved callbacks.
        struct CaptureGuard {
            DiagnosticRecorder& recorder;
            void* output;
            bool active;
            ~CaptureGuard() {
                if (active)
                    recorder.finish(output);
            }
        } capture{recorder, block.output, recorder.begin(block.input, block.frames, block.format, n, out)};
        auto* publication = acquire();
        renders.fetch_add(1, std::memory_order_relaxed);
        sourceExclusive.store(block.exclusiveInput, std::memory_order_relaxed);
        sinkExclusive.store(block.exclusiveOutput, std::memory_order_relaxed);
        if (!publication || publication->route.input != block.format ||
            publication->route.output != out || block.frames > publication->route.maxFrames ||
            !eq::io::supported(out)) {
            silence(block.output, n, out);
            mode.store(Mode::Error);
            return;
        }
        auto* g = publication->graph.get();
        const auto& v = publication->live;
        if (v.bypass) {
            spectrum.resetProducer();
            audioHistory.store(nullptr);
            if (g)
                g->resetQueue();
            peak.store(-std::numeric_limits<double>::infinity());
            headroom.store(0);
            latency.store(0);
            clipped.store(false);
            wouldClip.store(false);
            if (v.mute) {
                silence(block.output, n, out);
                mode.store(Mode::Muted);
                return;
            }
            if (!block.input || block.frames != n || !lossless(block.format, out)) {
                silence(block.output, n, out);
                mode.store(block.input ? Mode::FormatUnavailable : Mode::Starved);
                return;
            }
            repack(block.input, block.output, n, block.format, out);
            frameCount.fetch_add(n, std::memory_order_relaxed);
            mode.store(block.exclusiveInput && block.exclusiveOutput ? Mode::Exact : Mode::DspBypass);
            return;
        }
        if (!g || g->route != publication->route || n > g->queue.size() / 2) {
            silence(block.output, n, out);
            mode.store(Mode::Error);
            return;
        }
        auto* previous = audioHistory.load();
        if (previous != g && previous)
            g->inherit(*previous);
        audioHistory.store(g);
        g->apply(v, publication->serial);
        const auto samples = std::span(g->decoded).first(2 * block.frames);
        if (block.input)
            eq::io::decode(block.input, samples, block.format);
        else
            std::fill(samples.begin(), samples.end(), 0);
        const auto produced = g->engine.process(samples, g->processed, v.compare);
        if (v.spectrumEnabled)
            spectrum.append(g->processed.data(), produced, out.rate);
        else
            spectrum.resetProducer();
        const bool full = g->writeOutput(produced, block.output, n);
        const auto m = g->engine.meter();
        peak.store(m.peakDbfs, std::memory_order_relaxed);
        headroom.store(m.headroomDb, std::memory_order_relaxed);
        clipped.store(m.clipped, std::memory_order_relaxed);
        wouldClip.store(m.wouldClip, std::memory_order_relaxed);
        match.store(g->engine.matchDb(), std::memory_order_relaxed);
        latency.store(g->engine.latencyFrames(), std::memory_order_relaxed);
        frameCount.fetch_add(n, std::memory_order_relaxed);
        mode.store(v.mute ? Mode::Muted : full ? Mode::Processing : Mode::Starved);
    }
};

Processor::Processor() : impl_(std::make_unique<Impl>()) {}
Processor::~Processor() = default;

void Processor::setState(QVariantMap active, QVariantMap reference) {
    const auto a = graphKey(active, true), b = graphKey(reference, false);
    const auto v = controls(active);
    auto& p = *impl_;
    std::lock_guard lock(p.mutex);
    p.recorder.configure(active.value("recordAudio").toBool(), active.value("recordingDirectory").toString());
    bool rebuild = a != p.activeKey || b != p.referenceKey || (!p.graph && !p.dirty && !p.building);
    p.active = std::move(active);
    p.reference = std::move(reference);
    p.activeKey = a;
    p.referenceKey = b;
    p.live = v;
    if (rebuild)
        p.requestBuild();
    p.publish();
}

bool Processor::prepare(void* context, Format input, Format output, std::size_t maxFrames) {
    if (!context)
        return false;
    auto& p = *static_cast<Processor*>(context)->impl_;
    Route r{input, output, maxFrames};
    std::unique_lock lock(p.mutex);
    if (!validRoute(r)) {
        p.error = QStringLiteral("Unsupported PCM format or callback size");
        p.mode.store(Mode::Error);
        return false;
    }
    if (p.route != r) {
        p.route = r;
        p.graph.reset();
        p.error.clear();
        p.mode.store(Mode::Waiting);
        p.requestBuild();
        p.publish();
    } else if (!p.success && !p.building && !p.dirty)
        p.requestBuild();
    p.wake.wait(lock, [&] {
        return p.stop || p.route != r || (!p.dirty && !p.building && p.finished == p.generation);
    });
    return !p.stop && p.route == r && (p.success || p.live.bypass);
}
void Processor::render(void* context, const eq::io::AudioBlock& b) noexcept {
    if (context)
        static_cast<Processor*>(context)->impl_->render(b);
    else
        silence(b.output, b.outputFormat.rate ? b.outputFrames : b.frames,
                b.outputFormat.rate ? b.outputFormat : b.format);
}
QVariantMap Processor::telemetry() {
    auto& p = *impl_;
    std::lock_guard lock(p.mutex);
    p.collect();
    auto mode = p.mode.load();
    const auto now = std::chrono::steady_clock::now();
    auto renders = p.renders.load(std::memory_order_relaxed);
    if (renders != p.lastObservedRender) {
        p.lastActivity = now;
        p.lastObservedRender = renders;
    }
    double timeout =
        std::max(0.75, p.route.input.rate ? 4. * p.route.maxFrames / p.route.input.rate : 0.);
    if ((mode == Mode::Exact || mode == Mode::DspBypass || mode == Mode::Processing) &&
        (std::chrono::duration<double>(now - p.lastActivity).count() > timeout ||
         (mode == Mode::Exact && !p.live.bypass)))
        mode = Mode::Waiting;
    // JSON does not carry infinity; use the visible meter floor for a silent digital stream.
    auto db = p.peak.load();
    QVariantMap result{{"mode", QString::fromLatin1(label(mode))},
            {"bitPerfect", mode == Mode::Exact},
            {"peakDbfs", std::isfinite(db) ? db : -160.0},
            {"headroomDb", p.headroom.load()},
            {"clipped", p.clipped.load()},
            {"wouldClip", p.wouldClip.load()},
            {"matchDb",
             p.graph ? p.graph->engine.estimateMatchDb(p.live.match, p.live.offset) : p.match.load()},
            {"latencyFrames", p.latency.load()},
            {"spectrumDb",
             p.spectrum.levels(p.live.spectrumEnabled && !p.live.bypass && mode == Mode::Processing,
                               p.route.output.rate)},
            {"frames", qulonglong(p.frameCount.load())},
            {"inputRate", p.route.input.rate},
            {"outputRate", p.route.output.rate},
            {"toneLowDelay", p.route.input.rate != p.route.output.rate &&
                                 useShortToneFilter(p.active, studio::quality(p.active.value("upsampleTier").toString()))},
            {"exclusiveInput", p.sourceExclusive.load()},
            {"exclusiveOutput", p.sinkExclusive.load()},
            {"error", p.error},
            {"preparing", p.dirty || p.building}};
    result.insert(p.recorder.telemetry());
    return result;
}
