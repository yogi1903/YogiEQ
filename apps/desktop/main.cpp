#include "studio.hpp"
#include "VolumeKeys.hpp"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QTimer>
int main(int argc,char** argv){
    QGuiApplication app(argc,argv);
    QCoreApplication::setOrganizationName("YogiEQ");QCoreApplication::setApplicationName("YogiEQ");
    QQuickStyle::setStyle("Basic");
    Studio studio;
    VolumeKeys keys;
    auto updateKeys=[&] {
        keys.setStep(studio.value("volumeStep").toDouble());
        keys.setEnabled(studio.value("volumeKeys").toBool());
    };
    QObject::connect(&studio,&Studio::stateChanged,&keys,updateKeys);
    QObject::connect(&keys,&VolumeKeys::statusChanged,&studio,[&]{studio.setVolumeKeyStatus(keys.status());});
    auto showLevel=[&]{keys.showLevel(studio.value("volumeDb").toDouble(),studio.value("mute").toBool());};
    QObject::connect(&keys,&VolumeKeys::adjustRequested,&studio,[&](double delta){
        studio.command("set",QVariantMap{{"key","volumeDb"},{"value",studio.value("volumeDb").toDouble()+delta}});
        showLevel();
    });
    QObject::connect(&keys,&VolumeKeys::muteRequested,&studio,[&]{
        studio.command("set",QVariantMap{{"key","mute"},{"value",!studio.value("mute").toBool()}});
        showLevel();
    });
    updateKeys();
    QQmlApplicationEngine ui;
    ui.rootContext()->setContextProperty("studio",&studio);
    ui.load(QUrl("qrc:/studio/Main.qml"));
    if(ui.rootObjects().isEmpty())return 1;
    if(app.arguments().contains("--smoke-test"))QTimer::singleShot(900,&app,&QCoreApplication::quit);
    return app.exec();
}

