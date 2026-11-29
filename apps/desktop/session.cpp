#include "session.hpp"
#include "studio.hpp"
#include "default_output.hpp"
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QSystemTrayIcon>
#include <QWindow>
#include <QtConcurrent>

namespace {
#ifdef _WIN32
const auto runKey =
    QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run");
bool registeredAtLogin() {
    return QSettings(runKey, QSettings::NativeFormat).contains("YogiEQ");
}
QString registerAtLogin(bool enable) {
    QSettings settings(runKey, QSettings::NativeFormat);
    if (enable) {
        auto executable = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
        settings.setValue("YogiEQ", QStringLiteral("\"%1\" --autostart").arg(executable));
    } else {
        settings.remove("YogiEQ");
    }
    settings.sync();
    return settings.status() == QSettings::NoError
               ? QString()
               : QStringLiteral("Could not change the current user's login entry.");
}
#else
QString loginFile() {
    return QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation))
        .filePath("autostart/app.yogieq.desktop");
}
bool registeredAtLogin() {
    return QFile::exists(loginFile());
}
QString registerAtLogin(bool enable) {
    const auto filename = loginFile();
    if (!enable) {
        if (!QFile::exists(filename) || QFile::remove(filename))
            return {};
        return QStringLiteral("Could not remove the YogiEQ login entry.");
    }
    if (!QDir().mkpath(QFileInfo(filename).absolutePath()))
        return QStringLiteral("Could not create the autostart directory.");
    QString command = QCoreApplication::applicationFilePath();
    if (command.contains('\n') || command.contains('\r'))
        return QStringLiteral("The executable path cannot be used in a desktop entry.");
    command.replace("\\", "\\\\")
        .replace("\"", "\\\"")
        .replace("$", "\\$")
        .replace("`", "\\`")
        .replace("%", "%%");
    command.replace("\\", "\\\\"); // Desktop-entry unescaping precedes Exec argument parsing.
    const auto content =
        QStringLiteral(
            "[Desktop Entry]\nType=Application\nName=YogiEQ\nExec=\"%1\" --autostart\nTerminal=false\n")
            .arg(command)
            .toUtf8();
    QSaveFile file(filename);
    if (!file.open(QIODevice::WriteOnly) || file.write(content) != content.size() || !file.commit())
        return file.errorString();
    return {};
}
#endif

QIcon trayIcon() {
    QPixmap pixmap(64, 64);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setBrush(QColor("#111720"));
    painter.setPen(Qt::NoPen);
    painter.drawRoundedRect(1, 1, 62, 62, 13, 13);
    QPainterPath wave;
    wave.moveTo(6, 34);
    wave.cubicTo(13, 12, 22, 54, 30, 34);
    wave.cubicTo(33, 26, 34, 14, 38, 14);
    wave.cubicTo(43, 14, 44, 52, 48, 43);
    wave.cubicTo(52, 30, 56, 28, 59, 34);
    painter.setPen(QPen(QColor("#dfb645"), 4.5, Qt::SolidLine, Qt::RoundCap));
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(wave);
    return QIcon(pixmap);
}
} // namespace

void setupDesktopSession(Studio& studio, QWindow& window, bool launchedAtLogin) {
    const bool hasTray = QSystemTrayIcon::isSystemTrayAvailable();
    studio.configureStartup(registeredAtLogin(), hasTray, &registerAtLogin);
    if (hasTray) {
        auto* tray = new QSystemTrayIcon(trayIcon(), &window);
        tray->setToolTip("YogiEQ");
        auto* menu = new QMenu;
        QObject::connect(tray, &QObject::destroyed, menu, &QObject::deleteLater);
        auto open = [&window] {
            window.show();
            window.raise();
            window.requestActivate();
        };
        menu->addAction("Open YogiEQ", &window, open);
        menu->addAction("Quit YogiEQ", qApp, &QCoreApplication::quit);
        tray->setContextMenu(menu);
        QObject::connect(tray, &QSystemTrayIcon::activated, &window, [open](auto reason) {
            if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick)
                open();
        });
        auto update = [&studio, tray, &window] {
            bool useTray = studio.value("startInTray").toBool() && studio.value("startAtLogin").toBool();
            if (!useTray && tray->isVisible() && !window.isVisible())
                window.show();
            tray->setVisible(useTray);
        };
        QObject::connect(&studio, &Studio::stateChanged, tray, update);
        update();
        if (launchedAtLogin && tray->isVisible())
            window.hide();
    }

    auto setDefault = [&studio] {
        auto* worker = new QFutureWatcher<QString>(&studio);
        QObject::connect(worker, &QFutureWatcher<QString>::finished, &studio, [&studio, worker] {
            const QString error = worker->result();
            studio.reportStatus(error.isEmpty() ? "YogiEQ is the default playback device" : error);
            worker->deleteLater();
        });
        worker->setFuture(QtConcurrent::run([] { return makeVirtualDefault(); }));
    };
    QObject::connect(&studio, &Studio::systemDefaultRequested, &studio, setDefault);
    const auto policy = studio.value("startupDevicePolicy").toString();
    if (policy == "Never" || QCoreApplication::arguments().contains("--smoke-test"))
        return;
    auto* worker = new QFutureWatcher<DefaultRoute>(&studio);
    QObject::connect(worker, &QFutureWatcher<DefaultRoute>::finished, &studio,
                     [worker, policy, &studio, &window, setDefault] {
                         const auto result = worker->result();
                         worker->deleteLater();
                         if (result != DefaultRoute::Available)
                             return;
                         if (policy == "Always, without asking")
                             setDefault();
                         else if (policy == "Ask each time") {
                             window.show();
                             studio.promptStartupDefault();
                         }
                     });
    worker->setFuture(QtConcurrent::run([] { return queryVirtualDefault(); }));
}
