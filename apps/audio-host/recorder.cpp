#include "recorder.hpp"
#include "capture_wav.hpp"
#include "pcm.hpp"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QUuid>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>
#include <thread>

namespace {
using eq::io::Format;
using namespace std::chrono_literals;
constexpr std::size_t capacity = 128, laneBytes = 16384;
static_assert(std::atomic<std::uint64_t>::is_always_lock_free && std::atomic<bool>::is_always_lock_free);

struct Slot {
    Format input, output;
    std::size_t inputFrames, outputFrames;
    std::array<std::byte, laneBytes> source, sink;
};
std::size_t stride(Format f) noexcept { return 2 * (f.bits / 8); }

struct Session {
    DiagnosticRecorder::Limits limits;
    QString base, folder;
    mutable std::mutex statusMutex;
    QString state = "Armed", status = "Waiting for audio";
    std::unique_ptr<Slot[]> ring;
    std::atomic<bool> accepting{true}, stopping{false};
    alignas(64) std::atomic<std::uint64_t> published{0};
    alignas(64) std::atomic<std::uint64_t> consumed{0};
    std::atomic<std::uint64_t> dropped{0}, bytes{0};
    // Only the audio thread uses these two fields.
    std::uint64_t first = 0;
    std::size_t pieces = 0;
    CaptureWav inputFile, outputFile;
    Format currentInput{}, currentOutput{};
    double duration = 0, segmentDuration = 0;
    unsigned segment = 0;
    std::thread worker;

    Session(QString directory, DiagnosticRecorder::Limits budget)
        : limits(budget), base(std::move(directory)), ring(std::make_unique<Slot[]>(capacity)),
          worker([this] { run(); }) {}

    void update(QString name, QString detail) {
        std::lock_guard lock(statusMutex);
        state = std::move(name);
        status = std::move(detail);
    }
    QVariantMap telemetry() const {
        std::lock_guard lock(statusMutex);
        return {{"recordingState", state}, {"recordingStatus", status},
                {"recordingActive", accepting.load()}, {"recordingSession", folder},
                {"recordingDroppedBlocks", qulonglong(dropped.load())}, {"recordingBytes", qulonglong(bytes.load())}};
    }
    bool reserve(const void* input, std::size_t inFrames, Format in, std::size_t outFrames, Format out) noexcept {
        if (!accepting.load(std::memory_order_acquire) || (!inFrames && !outFrames) ||
            !eq::io::supported(in) || !eq::io::supported(out))
            return false;
        const auto inWidth = stride(in), outWidth = stride(out);
        const auto perInput = laneBytes / inWidth, perOutput = laneBytes / outWidth;
        const auto chunks = [](std::size_t n, std::size_t per) { return n / per + (n % per != 0); };
        pieces = std::max(chunks(inFrames, perInput), chunks(outFrames, perOutput));
        first = published.load(std::memory_order_relaxed);
        if (pieces > capacity - (first - consumed.load(std::memory_order_acquire))) {
            dropped.fetch_add(1, std::memory_order_relaxed);
            accepting.store(false, std::memory_order_release);
            return false;
        }
        // Both lane sizes are now bounded by capacity * laneBytes. Divide each
        // block proportionally so a slot describes the same time in both clocks.
        for (std::size_t i = 0; i < pieces; ++i) {
            auto& slot = ring[(first + i) % capacity];
            const auto start = inFrames * i / pieces;
            slot.input = in;
            slot.output = out;
            slot.inputFrames = inFrames * (i + 1) / pieces - start;
            slot.outputFrames = outFrames * (i + 1) / pieces - outFrames * i / pieces;
            const auto size = slot.inputFrames * inWidth;
            if (input)
                std::memcpy(slot.source.data(), static_cast<const std::byte*>(input) + start * inWidth, size);
            else
                std::memset(slot.source.data(), 0, size);
        }
        return true;
    }
    void commit(const void* output) noexcept {
        auto p = static_cast<const std::byte*>(output);
        for (std::size_t i = 0; i < pieces; ++i) {
            auto& slot = ring[(first + i) % capacity];
            const auto size = slot.outputFrames * stride(slot.output);
            std::memcpy(slot.sink.data(), p, size);
            p += size;
        }
        published.store(first + pieces, std::memory_order_release);
    }
    bool closeFiles(QString& error) {
        QString inError, outError;
        const bool inOk = inputFile.close(inError), outOk = outputFile.close(outError);
        if (!inOk || !outOk) {
            error = !inOk ? inError : outError;
            return false;
        }
        return true;
    }
    bool nextFiles(const Slot& slot, QString& error) {
        if (!closeFiles(error))
            return false;
        const auto stem = QDir(folder).filePath(QString("segment-%1").arg(++segment, 4, 10, QLatin1Char('0')));
        const auto inputName = stem + "-input.wav";
        if (!inputFile.open(inputName, slot.input, error))
            return false;
        if (!outputFile.open(stem + "-output.wav", slot.output, error)) {
            QString unused;
            inputFile.close(unused);
            QFile::remove(inputName);
            return false;
        }
        currentInput = slot.input;
        currentOutput = slot.output;
        segmentDuration = 0;
        update("Recording", "Recording input and output locally");
        return true;
    }
    void run() {
        QString error, reason;
        const auto name = QDateTime::currentDateTimeUtc().toString("yyyyMMdd-HHmmss-zzz") + "-" +
                          QUuid::createUuid().toString(QUuid::WithoutBraces);
        QDir parent(base);
        const auto clean = QDir::fromNativeSeparators(base);
        if (!QDir::isAbsolutePath(clean) || clean.startsWith("//") || clean.startsWith(":") ||
            !parent.mkpath(".") || !parent.mkdir(name, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner)) {
            accepting.store(false);
            update("Error", "Cannot create a local recording directory");
            return;
        }
        {
            std::lock_guard lock(statusMutex);
            folder = parent.absoluteFilePath(name);
        }
        std::uint64_t next = 0, savedBytes = 0;
        while (error.isEmpty() && reason.isEmpty()) {
            if (next == published.load(std::memory_order_acquire)) {
                // Stopping is requested after the last producer has left. Read
                // published again to include any final in-flight commit.
                if ((stopping.load() || dropped.load()) && next == published.load(std::memory_order_acquire))
                    break;
                std::this_thread::sleep_for(2ms);
                continue;
            }
            const auto& slot = ring[next % capacity];
            const auto size = slot.inputFrames * stride(slot.input) + slot.outputFrames * stride(slot.output);
            const double seconds = std::max(double(slot.inputFrames) / slot.input.rate,
                                            double(slot.outputFrames) / slot.output.rate);
            if (size > limits.totalBytes - savedBytes || duration + seconds > limits.totalSeconds + 1e-9) {
                reason = "Recording stopped at its size or duration limit";
                break;
            }
            if (currentInput != slot.input || currentOutput != slot.output ||
                segmentDuration + seconds > limits.segmentSeconds + 1e-9) {
                // Bound directory entries and header overhead even when a source
                // rapidly alternates its format between single-frame callbacks.
                if (segment == 256) {
                    reason = "Recording stopped after 256 format segments";
                    break;
                }
                if (!nextFiles(slot, error))
                    break;
            }
            if (!inputFile.append(slot.source.data(), slot.inputFrames, error) ||
                !outputFile.append(slot.sink.data(), slot.outputFrames, error))
                break;
            savedBytes += size;
            bytes.store(savedBytes, std::memory_order_relaxed);
            duration += seconds;
            segmentDuration += seconds;
            consumed.store(++next, std::memory_order_release);
            if (savedBytes == limits.totalBytes || duration >= limits.totalSeconds)
                reason = "Recording stopped at its size or duration limit";
        }
        accepting.store(false);
        QString flushError;
        if (!closeFiles(flushError) && error.isEmpty())
            error = flushError;
        if (!error.isEmpty())
            update("Error", "Recording failed: " + error);
        else if (dropped.load())
            update("Stopped", "Recording stopped after a buffer overrun");
        else if (!reason.isEmpty())
            update("Stopped", reason);
        else
            update("Off", savedBytes ? "Local recording saved" : "Recording stopped without audio");
    }
};
} // namespace

struct DiagnosticRecorder::Impl {
    explicit Impl(Limits budget) : limits(budget) {}
    Limits limits;
    // configure and telemetry are serialized outside this class. The hazard
    // protects a session until the callback's input and output are both copied.
    std::unique_ptr<Session> owner;
    std::atomic<Session*> target{nullptr}, hazard{nullptr};
    QVariantMap last{{"recordingState", "Off"}, {"recordingStatus", "Off"}, {"recordingActive", false},
                     {"recordingSession", ""}, {"recordingBytes", 0}, {"recordingDroppedBlocks", 0}};
    void stop() {
        target.store(nullptr);
        if (!owner)
            return;
        while (hazard.load() == owner.get())
            std::this_thread::yield();
        owner->accepting.store(false);
        owner->stopping.store(true);
        owner->worker.join();
        last = owner->telemetry();
        owner.reset();
    }
};

DiagnosticRecorder::DiagnosticRecorder() : DiagnosticRecorder(Limits{}) {}
DiagnosticRecorder::DiagnosticRecorder(Limits limits) : impl_(std::make_unique<Impl>(limits)) {}
DiagnosticRecorder::~DiagnosticRecorder() { impl_->stop(); }

void DiagnosticRecorder::configure(bool enabled, const QString& directory) {
    auto& p = *impl_;
    if ((!enabled && !p.owner) || (enabled && p.owner && p.owner->base == directory))
        return;
    p.stop();
    if (enabled) {
        p.owner = std::make_unique<Session>(directory, p.limits);
        p.target.store(p.owner.get());
    }
}
QVariantMap DiagnosticRecorder::telemetry() const {
    return impl_->owner ? impl_->owner->telemetry() : impl_->last;
}
bool DiagnosticRecorder::begin(const void* source, std::size_t n, Format in, std::size_t m, Format out) noexcept {
    auto& p = *impl_;
    auto session = p.target.load();
    if (!session)
        return false;
    p.hazard.store(session);
    if (p.target.load() == session && session->reserve(source, n, in, m, out))
        return true;
    p.hazard.store(nullptr);
    return false;
}
void DiagnosticRecorder::finish(const void* output) noexcept {
    impl_->hazard.load()->commit(output);
    impl_->hazard.store(nullptr);
}
