#include "eq/Library.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <iostream>
using namespace eq::library;
#define CHECK(x)                                                                                           \
    do {                                                                                                   \
        if (!(x)) {                                                                                        \
            std::cerr << __LINE__ << ": " << #x << '\n';                                                   \
            return 1;                                                                                      \
        }                                                                                                  \
    } while (false)
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    Library lib(tmp.path());
    QString file = tmp.filePath("fixture.txt");
    QFile text(file);
    CHECK(text.open(QIODevice::WriteOnly));
    text.write("Preamp: -3.5 dB\nChannel: L\nFilter 1: ON PK Fc 86 Hz Gain -2.5 dB Q 1.2\nChannel: "
               "ALL\nFilter 2: OFF HP Fc 40 Hz Q 0.7071\n");
    text.close();
    auto state = lib.importPreset(file);
    CHECK(!state.contains("error"));
    CHECK(state["bands"].toList().size() == 2);
    CHECK(state["trim"].toDouble() == -3.5);
    CHECK(state["bands"].toList().first().toMap()["channel"] == "Left");
    auto output = tmp.filePath("out.txt");
    CHECK(lib.exportPreset(output, state).isEmpty());
    CHECK(lib.importPreset(output)["bands"] == state["bands"]);
    CHECK(lib.savePreset("Bass / L", state).isEmpty());
    CHECK(lib.presetNames().contains("Bass / L"));
    CHECK(lib.loadPreset("Bass / L")["bands"] == state["bands"]);
    auto peace = tmp.filePath("out.peace");
    CHECK(lib.exportPreset(peace, state).isEmpty());
    auto peaceful = lib.importPreset(peace);
    CHECK(peaceful["bands"].toList().size() == 2);
    CHECK(peaceful["trimDb"].toDouble() == -3.5);
    QFile impulse(tmp.filePath("original.wav"));
    CHECK(impulse.open(QIODevice::WriteOnly));
    impulse.write("reference sample");
    impulse.close();
    state["irPath"] = impulse.fileName();
    state["measurement"] = lib.parseMeasurement("20 5\n1000 0\n20000 0\n");
    CHECK(lib.savePreset("IR", state).isEmpty());
    auto portable = tmp.filePath("mobile.json");
    CHECK(lib.exportPreset(portable, state).isEmpty());
    CHECK(impulse.remove());
    auto replay = lib.loadPreset("IR");
    CHECK(!replay.contains("error"));
    CHECK(QFile::exists(replay["irPath"].toString()));
    CHECK(QFile::exists(lib.importPreset(portable)["irPath"].toString()));
    CHECK(lib.deletePreset("IR").isEmpty());
    CHECK(!lib.presetNames().contains("IR"));
    return 0;
}
