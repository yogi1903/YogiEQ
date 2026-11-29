#include "config.hpp"
#include "processor.hpp"
#include "recorder.hpp"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtEndian>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <new>
#include <cstdlib>
#include <thread>
#include <vector>

// Catch any accidental heap work on the diagnostic tap during a real render.
thread_local bool rendering = false;
void* operator new(std::size_t n) {
    if (rendering) std::abort();
    if (auto p = std::malloc(n ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept {
    if (rendering) std::abort();
    std::free(p);
}
void operator delete(void* p, std::size_t) noexcept { ::operator delete(p); }

namespace {
using eq::io::Format;
void require(bool valid, const char* detail) {
    if (!valid) {
        std::fprintf(stderr, "%s\n", detail);
        std::exit(1);
    }
}
QByteArray samples(QString path) {
    QFile file(path);
    require(file.open(QIODevice::ReadOnly), "diagnostic WAV exists");
    auto raw = file.readAll();
    for (qsizetype i = 12; i + 8 <= raw.size();) {
        const auto size = qFromLittleEndian<quint32>(raw.constData() + i + 4);
        require(i + 8 + size <= raw.size(), "complete RIFF chunk");
        if (raw.mid(i, 4) == "data")
            return raw.mid(i + 8, size);
        i += 8 + size + (size & 1);
    }
    require(false, "diagnostic WAV has data");
    return {};
}
void waitState(DiagnosticRecorder& recorder, const QString& wanted) {
    for (int i = 0; i < 1000; ++i) {
        if (recorder.telemetry().value("recordingState") == wanted)
            return;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    require(false, "recorder reached the expected state");
}
} // namespace

int main() {
    QTemporaryDir root;
    require(root.isValid(), "test directory");
    using namespace std::chrono_literals;
    const Format raw{48000, 32, 24, false}, floating{44100, 64, 64, true};
    Processor processor;
    auto state = studio::defaults();
    require(processor.telemetry()["recordingState"] == "Off", "starts disabled");
    state["bypass"] = true;
    state["recordingDirectory"] = root.path();
    processor.setState(state, {});
    require(Processor::prepare(&processor, raw, raw, 2048), "prepare in-place bypass");
    std::vector<quint32> buffer(4096);
    for (std::size_t i = 0; i < buffer.size(); ++i)
        buffer[i] = quint32(i * 0x7654321 + 0x3456789);
    const auto bytes = QByteArray(reinterpret_cast<const char*>(buffer.data()), buffer.size() * 4);
    eq::io::AudioBlock block{buffer.data(), buffer.data(), 2048, raw, raw, 2048, true, true};
    rendering = true;
    Processor::render(&processor, block);
    rendering = false;
    require(QDir(root.path()).isEmpty(), "directory alone never opts in");
    state["recordAudio"] = true;
    processor.setState(state, {});
    rendering = true;
    Processor::render(&processor, block);
    rendering = false;
    require(!std::memcmp(bytes.constData(), buffer.data(), bytes.size()), "capture leaves bypass untouched");

    state["bypass"] = false;
    state["volumeDb"] = -6.020599913279623;
    processor.setState(state, {});
    require(Processor::prepare(&processor, floating, floating, 2048), "change capture format");
    std::vector<double> doubles(4096, .25);
    const auto original = QByteArray(reinterpret_cast<const char*>(doubles.data()), doubles.size() * sizeof(double));
    block = {doubles.data(), doubles.data(), 2048, floating, floating, 2048, true, true};
    rendering = true;
    Processor::render(&processor, block);
    rendering = false;
    require(std::abs(doubles.back() - .125) < 1e-10, "in-place DSP changed audio");
    const auto processed = QByteArray(reinterpret_cast<const char*>(doubles.data()), doubles.size() * sizeof(double));
    state["recordAudio"] = false;
    processor.setState(state, {});
    auto status = processor.telemetry();
    require(status["recordingState"] == "Off" && !status["recordingActive"].toBool(), "capture finalized");
    QDir dir(status["recordingSession"].toString());
    require(dir.entryList({"*.wav"}, QDir::Files).size() == 4, "format changes rotate the file pair");
    require(samples(dir.filePath("segment-0001-input.wav")) == bytes &&
            samples(dir.filePath("segment-0001-output.wav")) == bytes, "bypass captured all literal native words");
    require(samples(dir.filePath("segment-0002-input.wav")) == original &&
            samples(dir.filePath("segment-0002-output.wav")) == processed, "in-place render keeps the unmodified original");

    DiagnosticRecorder bounded({1, 2, 1024 * 1024});
    const Format low{8000, 16, 16, false};
    std::array<std::byte, 4000> lane{};
    bounded.configure(true, root.path());
    for (int i = 0; i < 16; ++i) {
        require(bounded.begin(lane.data(), 1000, low, 1000, low), "reserve complete block");
        bounded.finish(lane.data());
    }
    waitState(bounded, "Stopped");
    const auto info = bounded.telemetry();
    const QDir segmented(info["recordingSession"].toString());
    require(segmented.entryList({"*.wav"}, QDir::Files).size() == 4 &&
            info["recordingBytes"].toULongLong() == 128000, "duration cap and 1-second segments");
    bounded.configure(true, root.path());
    require(!bounded.begin(lane.data(), 1000, low, 1000, low), "unrelated state updates do not rearm capture");
    bounded.configure(false, {});
    bounded.configure(true, root.path());
    require(!bounded.begin(lane.data(), 1u << 22, low, 1u << 22, low), "oversized callback drops without reading beyond buffers");
    waitState(bounded, "Stopped");
    require(bounded.telemetry()["recordingDroppedBlocks"].toUInt() == 1, "overrun surfaced");

    DiagnosticRecorder small({60, 300, 8000});
    small.configure(true, root.path());
    require(small.begin(nullptr, 1000, low, 1000, low), "null input records silence");
    small.finish(lane.data());
    waitState(small, "Stopped");
    require(small.telemetry()["recordingBytes"].toUInt() == 8000, "byte cap");
    small.configure(false, {});
    QFile file(root.filePath("blocked"));
    require(file.open(QIODevice::WriteOnly), "file blocks recording directory");
    file.close();
    small.configure(true, file.fileName());
    waitState(small, "Error");
    require(!small.telemetry()["recordingActive"].toBool(), "invalid destination disables capture");
}
