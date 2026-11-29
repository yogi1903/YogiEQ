#include "studio.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QDebug>
#include <cmath>
#define CHECK(c)                                                                                         \
    do {                                                                                                 \
        if (!(c)) {                                                                                      \
            qCritical() << "failed at line" << __LINE__ << #c;                                           \
            return 1;                                                                                    \
        }                                                                                                \
    } while (false)
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    qputenv("YOGIEQ_DATA_DIR", tmp.path().toUtf8());
    Studio s(false);
    CHECK(s.state().value("target") == "None");
    CHECK(s.response(64,6).isEmpty());
    auto bands = [&] { return s.state().value("bands").toList(); };
    auto set = [&](QString key, QVariant value) {
        s.command("set", QVariantMap{{"key", key}, {"value", value}});
    };
    s.command("addBand", QVariantMap{{"frequency", 200}, {"gain", 2}});
    CHECK(bands().size() == 1);
    s.command("beginGesture");
    for (int i = 0; i < 4; ++i)
        s.command("band", QVariantMap{{"index", 0}, {"gain", 6 + i}});
    s.command("endGesture");
    s.command("undo");
    CHECK(bands()[0].toMap()["gain"].toDouble() == 2);
    s.command("redo");
    CHECK(bands()[0].toMap()["gain"].toDouble() == 9);
    set("locked", true);
    s.command("reset");
    CHECK(bands().size() == 1);
    set("volumeDb", -21);
    CHECK(s.state()["volumeDb"] == -21);
    set("locked", false);
    set("editChannel", "Right");
    s.command("tonePeak");
    CHECK(bands().size() == 2);
    CHECK(bands().last().toMap()["channel"] == "Right" || bands().last().toMap()["channel"] == "Both");
    s.command("savePreset", "Example");
    CHECK(s.presets().contains("Example"));
    s.command("reset");
    s.command("loadPreset", "Example");
    CHECK(bands().size() == 2);
    CHECK(s.response(100, 0).size() == 100);
    CHECK(s.response(100, 2).isEmpty());
    set("toneFrequency", 250.);
    s.command("undo");
    CHECK(s.state()["toneFrequency"].toDouble() == 1000.);
    s.command("redo");
    CHECK(s.state()["toneFrequency"].toDouble() == 250.);
    set("volumeDb", -42.);
    s.command("undo");
    CHECK(s.state()["volumeDb"].toDouble() == -21.);
    return 0;
}
