#include "default_output.hpp"
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>

namespace {
constexpr auto virtualSink = "yogieq_input";
struct Reply { QByteArray output; QString error; };

Reply pactl(const QStringList& arguments) {
    const QString program = QStandardPaths::findExecutable(QStringLiteral("pactl"));
    if (program.isEmpty()) return {{},QStringLiteral("Install pulseaudio-utils to select the YogiEQ output in this session.")};
    QProcess process;
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert(QStringLiteral("LC_ALL"),QStringLiteral("C"));
    process.setProcessEnvironment(environment);
    process.start(program,arguments,QIODevice::ReadOnly);
    if (!process.waitForStarted(1000)) return {{},process.errorString()};
    if (!process.waitForFinished(1400)) {
        process.kill();
        process.waitForFinished(300);
        return {{},QStringLiteral("The desktop audio server timed out.")};
    }
    if (process.exitStatus()!=QProcess::NormalExit || process.exitCode()!=0) {
        auto error=QString::fromLocal8Bit(process.readAllStandardError()).trimmed().left(300);
        return {{},error.isEmpty()?QStringLiteral("The desktop audio server rejected the request."):error};
    }
    return {process.readAllStandardOutput(),{}};
}

DefaultRoute inspect(QString& error) {
    const auto sinks=pactl({QStringLiteral("list"),QStringLiteral("short"),QStringLiteral("sinks")});
    if (!sinks.error.isEmpty()) { error=sinks.error; return DefaultRoute::Unavailable; }
    bool present=false;
    for (const auto& line:sinks.output.split('\n')) {
        const auto fields=line.simplified().split(' ');
        if (fields.size()>=2 && fields[1]==virtualSink) { present=true; break; }
    }
    if (!present) {
        error=QStringLiteral("YogiEQ Virtual Output is unavailable in the current desktop audio session.");
        return DefaultRoute::Unavailable;
    }
    auto current=pactl({QStringLiteral("get-default-sink")});
    if (!current.error.isEmpty()) {
        const auto info=pactl({QStringLiteral("info")});
        if (!info.error.isEmpty()) { error=info.error; return DefaultRoute::Unavailable; }
        current.output.clear();
        for (const auto& line:info.output.split('\n')) {
            if (line.startsWith("Default Sink:")) { current.output=line.sliced(13); break; }
        }
    }
    if (current.output.trimmed().isEmpty()) {
        error=QStringLiteral("Could not identify the current default desktop audio output.");
        return DefaultRoute::Unavailable;
    }
    return current.output.trimmed()==virtualSink?DefaultRoute::AlreadyDefault:DefaultRoute::Available;
}
}

DefaultRoute queryVirtualDefault() {
    QString error;
    return inspect(error);
}

QString makeVirtualDefault() {
    QString error;
    if (inspect(error)!=DefaultRoute::Available) return error;
    auto change=pactl({QStringLiteral("set-default-sink"),QStringLiteral("yogieq_input")});
    if (!change.error.isEmpty()) return change.error;
    if (inspect(error)==DefaultRoute::AlreadyDefault) return {};
    return error.isEmpty()?QStringLiteral("The desktop audio server did not retain YogiEQ as the default output."):error;
}
