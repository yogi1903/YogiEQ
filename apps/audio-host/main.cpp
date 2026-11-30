#include "device.hpp"
#include "processor.hpp"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalSocket>
#include <QTimer>
#include <algorithm>
#include <cstdio>

using namespace eq::io;
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    auto args = app.arguments();
    if (args.size() != 3 || args[1] != "--socket") {
        std::fputs("Usage: yogieq-host --socket <desktop session>\n", stderr);
        return 2;
    }
    Processor processor;
    auto backend = makeBackend();
    QLocalSocket socket;
    RouteConfig route{};
    bool started = false;
    QString error;
    auto send = [&](QVariantMap m) {
        if (socket.state() == QLocalSocket::ConnectedState)
            socket.write(QJsonDocument::fromVariant(m).toJson(QJsonDocument::Compact) + '\n');
    };
    auto report = [&] {
        QVariantMap msg = processor.telemetry();
        QVariantList devices;
        try {
            for (const auto& d : backend->devices())
                devices.append(QVariantMap{{"id", QString::fromStdString(d.id)},
                                           {"name", QString::fromStdString(d.name)}});
            msg["routeStatus"] = error.isEmpty() ? QString::fromStdString(backend->status()) : error;
        } catch (const std::exception& e) {
            msg["routeStatus"] = QString::fromUtf8(e.what());
        }
        msg["devices"] = devices;
        msg["kind"] = "telemetry";
        send(msg);
    };
    QObject::connect(&socket, &QLocalSocket::readyRead, &app, [&] {
        while (socket.canReadLine()) {
            auto line = socket.readLine();
            auto object = QJsonDocument::fromJson(line).object();
            if (object.value("kind") != "state")
                continue;
            auto s = object.value("active").toObject().toVariantMap();
            try {
                processor.setState(s, object.value("reference").toObject().toVariantMap());
                RouteConfig next;
                next.device = s.value("device").toString().toStdString();
                next.shared = s.value("shared").toBool();
                next.strictBypass = s.value("bypass").toBool();
                next.toneActive = s.value("tone").toBool() && !next.strictBypass;
                next.bits = s.value("bits").toInt();
                next.latencyMs = s.value("latencyMs", 30).toInt();
                next.holdSeconds = s.value("holdSeconds").toInt();
                next.maxRate = s.value("upsampleTier", "Off") != "Off" && !next.strictBypass
                                   ? s.value("upsampleRate", 768000).toUInt()
                                   : 0;
                next.prepare = &Processor::prepare;
                next.preferredPeriodMs = s.value("period").toInt();
                if (!started || next.device != route.device || next.shared != route.shared ||
                    next.maxRate != route.maxRate || next.preferredPeriodMs != route.preferredPeriodMs ||
                    next.bits != route.bits || next.latencyMs != route.latencyMs ||
                    next.holdSeconds != route.holdSeconds || next.toneActive != route.toneActive ||
                    next.strictBypass != route.strictBypass) {
                    backend->stop();
                    started = false;
                    route = next;
                    error.clear();
                    if (!route.device.empty()) {
                        backend->start(route, &Processor::render, &processor);
                        started = true;
                    }
                }
            } catch (const std::exception& e) {
                error = QString::fromUtf8(e.what());
            }
        }
    });
    QObject::connect(&socket, &QLocalSocket::connected, &app, report);
    QObject::connect(&socket, &QLocalSocket::disconnected, &app, &QCoreApplication::quit);
    QObject::connect(&socket, &QLocalSocket::errorOccurred, &app, [&](auto) {
        if (socket.state() == QLocalSocket::UnconnectedState)
            app.quit();
    });
    QTimer timer;
    timer.setInterval(250);
    QObject::connect(&timer, &QTimer::timeout, &app, report);
    timer.start();
    socket.connectToServer(args[2]);
    int result = app.exec();
    backend->stop();
    return result;
}
