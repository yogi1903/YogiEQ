#include "studio.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QStandardPaths>
#include <QDebug>
#include <QFile>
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
    CHECK(s.response(64, 6).isEmpty());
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
    s.command("reset");
    s.command("addBand", QVariantMap{{"frequency", 1000.}});
    s.command("addBand", QVariantMap{{"frequency", 10000.}});
    const auto id = bands().last().toMap()["id"];
    s.command("band", QVariantMap{{"index", 1}, {"frequency", 158.}});
    CHECK(bands().last().toMap()["id"] == id && s.value("selected").toInt() == 1);
    set("sortDescending", true);
    set("sortDescending", false);
    CHECK(bands().first().toMap()["id"] == id && s.value("selected").toInt() == 0);
    bool loginRegistered = false;
    s.configureStartup(false, true, [&](bool enable) {
        if (!enable)
            return QStringLiteral("Simulated login settings error");
        loginRegistered = true;
        return QString();
    });
    set("startAtLogin", true);
    CHECK(loginRegistered && s.value("startAtLogin").toBool());
    set("startAtLogin", false);
    CHECK(s.value("startAtLogin").toBool());
    int defaultRequests = 0;
    QObject::connect(&s, &Studio::systemDefaultRequested, [&] { ++defaultRequests; });
    s.promptStartupDefault();
    s.command("declineStartupDefault");
    s.command("acceptStartupDefault");
    CHECK(defaultRequests == 0);
    s.promptStartupDefault();
    s.command("acceptStartupDefault");
    s.command("acceptStartupDefault");
    CHECK(defaultRequests == 1);
    {
        Studio active(false);
        active.command("set", QVariantMap{{"key", "recordAudio"}, {"value", true}});
        CHECK(active.value("recordAudio").toBool());
    }
    {
        Studio restarted(false);
        CHECK(!restarted.value("recordAudio").toBool());
    }
#ifdef Q_OS_LINUX
    s.command("configureDevice", QVariantMap{{"device", "default"}, {"shared", false}, {"bits", 24}});
    CHECK(s.value("device") == "default");
    CHECK(s.value("shared").toBool());
    CHECK(s.value("bits").toInt() == 0);
    s.command("configureDevice", QVariantMap{{"device", "hw:CARD=Example,DEV=0"}});
    CHECK(!s.value("shared").toBool());
    {
        QFile legacy(tmp.filePath("session.json"));
        CHECK(legacy.open(QIODevice::WriteOnly | QIODevice::Truncate));
        CHECK(legacy.write(R"({"device":"default","shared":false,"bits":24})") > 0);
        legacy.close();
        Studio upgraded(false);
        CHECK(upgraded.value("shared").toBool());
        CHECK(upgraded.value("bits").toInt() == 0);
    }
#endif
    return 0;
}
