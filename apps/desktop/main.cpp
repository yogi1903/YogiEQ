#include "studio.hpp"
#include "VolumeKeys.hpp"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QTimer>
int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QCoreApplication::setOrganizationName("YogiEQ");
    QCoreApplication::setApplicationName("YogiEQ");
    QQuickStyle::setStyle("Basic");
    Studio studio;
    VolumeKeys keys;
    auto updateKeys = [&] {
        keys.setStep(studio.value("volumeStep").toDouble());
        keys.setEnabled(studio.value("volumeKeys").toBool());
    };
    QObject::connect(&studio, &Studio::stateChanged, &keys, updateKeys);
    QObject::connect(&keys, &VolumeKeys::statusChanged, &studio,
                     [&] { studio.setVolumeKeyStatus(keys.status()); });
    auto showLevel = [&] {
        keys.showLevel(studio.value("volumeDb").toDouble(), studio.value("mute").toBool());
    };
    QObject::connect(&keys, &VolumeKeys::adjustRequested, &studio, [&](double delta) {
        studio.command("set", QVariantMap{{"key", "volumeDb"},
                                          {"value", studio.value("volumeDb").toDouble() + delta}});
        showLevel();
    });
    QObject::connect(&keys, &VolumeKeys::muteRequested, &studio, [&] {
        studio.command("set", QVariantMap{{"key", "mute"}, {"value", !studio.value("mute").toBool()}});
        showLevel();
    });
    updateKeys();
    QQmlApplicationEngine ui;
    ui.rootContext()->setContextProperty("studio", &studio);
    ui.load(QUrl("qrc:/studio/Main.qml"));
    if (ui.rootObjects().isEmpty())
        return 1;
    if (app.arguments().contains("--smoke-test")) {
        auto checkHost = [&] {
            if (studio.hostConnected())
                QTimer::singleShot(200, &app, &QCoreApplication::quit);
        };
        QObject::connect(&studio, &Studio::stateChanged, &app, checkHost);
        checkHost();
        QTimer::singleShot(8000, &app, [] {
            qCritical("Audio host did not report its initial state");
            QCoreApplication::exit(3);
        });
    }
    return app.exec();
}
