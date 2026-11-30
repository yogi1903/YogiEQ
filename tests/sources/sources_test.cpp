#include "eq/Library.hpp"
#include <QCoreApplication>
#include <QDateTime>
#include <QEventLoop>
#include <QTemporaryDir>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <cstring>
#include <QTimer>
#include <iostream>
using namespace eq::library;
#define CHECK(x)                                                                                           \
    do {                                                                                                   \
        if (!(x)) {                                                                                        \
            std::cerr << __LINE__ << ": " << #x << '\n';                                                   \
            return 1;                                                                                      \
        }                                                                                                  \
    } while (false)
static bool until(std::function<bool()> done) {
    QEventLoop loop;
    QTimer tick, limit;
    tick.setInterval(5);
    limit.setSingleShot(true);
    QObject::connect(&tick, &QTimer::timeout, &loop, [&] {
        if (done())
            loop.quit();
    });
    QObject::connect(&limit, &QTimer::timeout, &loop, &QEventLoop::quit);
    if (done())
        return true;
    tick.start();
    limit.start(3000);
    loop.exec();
    return done();
}
class FixtureReply final : public QNetworkReply {
  public:
    FixtureReply(const QNetworkRequest& req, QByteArray data, int status, bool offline, QObject* parent)
        : QNetworkReply(parent), bytes(std::move(data)) {
        setRequest(req);
        setUrl(req.url());
        setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
        setRawHeader("ETag", "data-1");
        open(QIODevice::ReadOnly);
        if (offline)
            setError(ConnectionRefusedError, "offline");
        QTimer::singleShot(0, this, [this] {
            if (!bytes.isEmpty())
                emit readyRead();
            setFinished(true);
            emit finished();
        });
    }
    void abort() override {}
    qint64 bytesAvailable() const override {
        return bytes.size() - offset + QIODevice::bytesAvailable();
    }

  protected:
    qint64 readData(char* out, qint64 max) override {
        auto n = std::min<qint64>(max, bytes.size() - offset);
        if (!n)
            return -1;
        std::memcpy(out, bytes.constData() + offset, size_t(n));
        offset += n;
        return n;
    }

  private:
    QByteArray bytes;
    qsizetype offset = 0;
};
class FixtureNetwork final : public QNetworkAccessManager {
  public:
    QStringList requests;
    bool conditional = false, offline = false;

  protected:
    QNetworkReply* createRequest(Operation, const QNetworkRequest& req, QIODevice*) override {
        auto path = req.url().path();
        requests << path;
        bool index = path.contains("phone_book");
        QByteArray data = index ? R"([{"name":"Example","phones":[{"name":"Fixture","file":"Pair"}]}])"
                          : path.contains(" L") ? "20 0\n1000 0\n20000 0\n"
                                                : "20 8\n1000 0\n20000 0\n";
        bool cached = index && req.hasRawHeader("If-None-Match");
        conditional |= cached;
        return new FixtureReply(req, offline || cached ? QByteArray() : data, cached ? 304 : 200, offline,
                                this);
    }
};
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    FixtureNetwork http;
    QString endpoint = "https://fixture.example/data/";
    QVariantMap s{{"type", "squig"}, {"name", "Fixture"}, {"url", endpoint},
                  {"enabled", true}, {"rig", "IEC 711"},  {"form", "in-ear"}};
    QVariantList results;
    QVariantMap measurement;
    {
        Library lib(tmp.path(), http);
        CHECK(!lib.registry().isEmpty());
        CHECK(lib.setRegistry({s}).isEmpty());
        QObject::connect(&lib, &Library::resultsChanged, &app, [&](auto list) { results = list; });
        QObject::connect(&lib, &Library::measurementReady, &app, [&](auto data) { measurement = data; });
        lib.search("F");
        lib.search("Fixture");
        CHECK(until([&] { return !results.empty(); }));
        CHECK(http.requests.size() == 1);
        CHECK(results.first().toMap()["model"] == "Example Fixture");
        lib.selectResult(results.first().toMap());
        CHECK(until([&] { return !measurement.empty(); }));
        CHECK(http.requests.size() == 3);
        CHECK(measurement["rawPoints"].toList().first().toMap()["db"].toDouble() == 4.);
        CHECK(!lib.pinMeasurement(measurement).isEmpty());
        measurement.clear();
        lib.selectResult(results.first().toMap());
        CHECK(!measurement.empty());
        CHECK(http.requests.size() == 3);
        results.clear();
        lib.search("Example");
        CHECK(until([&] { return !results.empty(); }));
        CHECK(http.requests.size() == 3);
    }
    {
        Library lib(tmp.path(), http);
        results.clear();
        QObject::connect(&lib, &Library::resultsChanged, &app, [&](auto list) { results = list; });
        lib.search("Example");
        CHECK(until([&] { return !results.empty(); }));
        CHECK(http.conditional);
    }
    http.offline = true;
    {
        Library lib(tmp.path(), http);
        results.clear();
        measurement.clear();
        QObject::connect(&lib, &Library::resultsChanged, &app, [&](auto list) { results = list; });
        QObject::connect(&lib, &Library::measurementReady, &app, [&](auto data) { measurement = data; });
        lib.search("Example");
        CHECK(until([&] { return !results.empty(); }));
        lib.selectResult(results.first().toMap());
        CHECK(!measurement.empty());
    }
    return 0;
}
