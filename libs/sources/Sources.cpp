#include "eq/Library.hpp"
#include "Curve.hpp"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <functional>
#include <memory>

// Link the resource object even when eq_library is static.
static void initializeCurves() {
    static const bool registered = [] {
        Q_INIT_RESOURCE(eq_library_curves);
        return true;
    }();
    (void)registered;
}
namespace eq::library {
using namespace detail;
static QString hashOf(const QByteArray& bytes) {
    return QString::fromLatin1(QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex());
}
static QVariantList defaults() {
    return {QVariantMap{{"type", "autoeq"},
                        {"name", "AutoEq · oratory1990"},
                        {"enabled", true},
                        {"measurer", "oratory1990"}},
            QVariantMap{{"type", "squig"},
                        {"name", "Super* Review"},
                        {"enabled", true},
                        {"form", "in-ear"},
                        {"rig", "IEC 711"},
                        {"url", "https://squig.link/data/"}}};
}
static QString kind(QVariantMap s) {
    return s.value("type", s.value("kind")).toString().toLower();
}
static QUrl baseUrl(QString text) {
    if (!text.endsWith('/'))
        text += '/';
    return QUrl(text);
}
static QUrl child(const QUrl& b, const QString& file) {
    // Escaping each file component preserves model names containing URI punctuation.
    QByteArray p;
    for (const QString& part : file.split('/')) {
        if (!p.isEmpty())
            p += '/';
        p += QUrl::toPercentEncoding(part);
    }
    return b.resolved(QUrl::fromEncoded(p));
}
static bool web(const QUrl& u) {
    return u.isValid() && u.userInfo().isEmpty() && (!u.host().isEmpty()) &&
           (u.scheme() == "https" ||
            (u.scheme() == "http" && (u.host() == "127.0.0.1" || u.host() == "localhost")));
}
static QVariantMap item(const QVariantMap& source, QString model, QStringList urls, QString rig = {},
                        QString form = {}) {
    return {{"name", model},
            {"model", model},
            {"source", source["name"]},
            {"rig", rig.isEmpty() ? source.value("rig", "Unknown") : QVariant(rig)},
            {"form", form.isEmpty() ? source.value("form", "Unknown") : QVariant(form)},
            {"urls", urls}};
}
static QString itemId(const QVariantMap& m) {
    return hashOf(m.value("urls").toStringList().join('\n').toUtf8() + "\n" +
                  m.value("source").toString().toUtf8());
}
struct Library::Network {
    explicit Network(Library* lib, QNetworkAccessManager* transport)
        : owner(lib), http(transport ? *transport : localHttp) {
        timer.setSingleShot(true);
        timer.setInterval(275);
        QObject::connect(&timer, &QTimer::timeout, owner, [this] { run(); });
    }
    Library* owner;
    QTimer timer;
    QNetworkAccessManager localHttp;
    QNetworkAccessManager& http;
    QString text, token;
    quint64 searchVersion = 0, selection = 0;
    QVariantList result;
    QHash<QString, QVariantList> parsed;
    QHash<QString, qint64> expiry;
    QHash<QString, qint64> backoff;
    using Callback = std::function<void(QByteArray, QString)>;
    QHash<QString, QList<Callback>> pending;
    static constexpr qint64 ttl = 86400, maxBytes = 16 * 1024 * 1024;
    QString dir(const QString& s) const {
        return QDir(owner->root).filePath(s);
    }
    void get(const QUrl& url, bool metadata, Callback cb) {
        if (!web(url)) {
            cb({}, "Invalid source URL");
            return;
        }
        const QString key = url.toString(QUrl::FullyEncoded);
        QString manifest = dir("indexes/" + hashOf(key.toUtf8()));
        if (backoff.value(url.host()) > QDateTime::currentSecsSinceEpoch()) {
            auto cached = metadata ? read(manifest) : QByteArray();
            cb(cached, cached.isEmpty() ? QString("Source rate limit reached. Try again after the reset.")
                                        : QString());
            return;
        }
        if (pending.contains(key)) {
            pending[key].push_back(std::move(cb));
            return;
        }
        pending.insert(key, {std::move(cb)});
        QByteArray etag = metadata ? read(manifest + ".etag", 4096) : QByteArray();
        QNetworkRequest req(url);
        req.setTransferTimeout(15000);
        req.setHeader(QNetworkRequest::UserAgentHeader, "LocalDesktopEQ/1.0");
        if (!etag.isEmpty() && QFileInfo::exists(manifest))
            req.setRawHeader("If-None-Match", etag);
        if (!token.isEmpty() && url.host() == "api.github.com")
            req.setRawHeader("Authorization", "Bearer " + token.toUtf8());
        auto* reply = http.get(req);
        reply->setReadBufferSize(maxBytes + 1);
        auto buffer = std::make_shared<QByteArray>();
        auto overflow = std::make_shared<bool>(false);
        QObject::connect(reply, &QNetworkReply::readyRead, owner, [reply, buffer, overflow] {
            buffer->append(reply->readAll());
            if (buffer->size() > maxBytes) {
                *overflow = true;
                reply->abort();
            }
        });
        QObject::connect(
            reply, &QNetworkReply::finished, owner,
            [this, reply, buffer, overflow, metadata, key, manifest] {
                buffer->append(reply->readAll());
                QString error;
                auto status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
                bool limited =
                    status == 429 || (status == 403 && (reply->hasRawHeader("Retry-After") ||
                                                        reply->rawHeader("X-RateLimit-Remaining") == "0"));
                if (limited) {
                    qint64 reset = reply->rawHeader("X-RateLimit-Reset").toLongLong();
                    qint64 now = QDateTime::currentSecsSinceEpoch();
                    qint64 delay =
                        std::max<qint64>(reply->rawHeader("Retry-After").toLongLong(), reset - now);
                    backoff[reply->url().host()] =
                        now + std::clamp<qint64>(delay > 0 ? delay : 60, 1, 86400);
                }
                if (*overflow || buffer->size() > maxBytes) {
                    error = "Source response exceeds 16 MiB";
                    buffer->clear();
                } else if (metadata && status == 304) {
                    *buffer = read(manifest);
                    if (buffer->isEmpty())
                        error = "Empty cached index";
                } else if (reply->error() != QNetworkReply::NoError) {
                    error = (status ? QString::number(status) + ": " : QString()) + reply->errorString();
                    if (metadata) {
                        *buffer = read(manifest);
                        if (!buffer->isEmpty())
                            error.clear();
                    }
                } else if (metadata) {
                    QDir().mkpath(dir("indexes"));
                    if (write(manifest, *buffer).isEmpty())
                        write(manifest + ".etag", reply->rawHeader("ETag"));
                }
                reply->deleteLater();
                auto callbacks = pending.take(key);
                for (auto& done : callbacks)
                    done(*buffer, error);
            });
    }
    QUrl manifestUrl(const QVariantMap& s) const {
        QString type = kind(s);
        if (s.contains("indexUrl"))
            return QUrl(s["indexUrl"].toString());
        if (type == "autoeq")
            return QUrl("https://raw.githubusercontent.com/jaakkopasanen/AutoEq/master/measurements/" +
                        s.value("measurer", "oratory1990").toString() + "/name_index.tsv");
        if (type == "squig") {
            QString path = s.value("url", s.value("baseUrl")).toString();
            if (path.endsWith(".json"))
                return QUrl(path);
            auto b = baseUrl(path);
            return b.resolved(
                QUrl(b.path().endsWith("/data/") ? "phone_book.json" : "data/phone_book.json"));
        }
        QString repo = s["repo"].toString();
        return QUrl("https://api.github.com/repos/" + repo + "/git/trees/" +
                    s.value("tree", s.value("ref", "HEAD")).toString() + "?recursive=1");
    }
    QVariantList parseIndex(const QVariantMap& s, const QUrl& url, const QByteArray& bytes, QString& err) {
        QVariantList entries;
        QString type = kind(s);
        auto doc = QJsonDocument::fromJson(bytes);
        if (type == "squig") {
            if (!doc.isArray()) {
                err = "Invalid Squig.link phone book";
                return {};
            }
            auto base = s.contains("dataUrl") ? baseUrl(s["dataUrl"].toString()) : url.resolved(QUrl("."));
            for (auto brand : doc.array()) {
                auto group = brand.toObject();
                for (auto p : group["phones"].toArray()) {
                    QString name = p.isString() ? p.toString() : p.toObject()["name"].toString();
                    if (name.isEmpty())
                        continue;
                    QString full = group["name"].toString() + " " + name;
                    auto fileValue = p.toObject().value("file");
                    QStringList files = fileValue.toVariant().toStringList();
                    if (files.isEmpty())
                        files << (fileValue.isString() ? fileValue.toString() : full);
                    QStringList variants = p.toObject()["suffix"].toVariant().toStringList();
                    QStringList suffixes = s.value("channels", QStringList{"L", "R"}).toStringList();
                    for (int i = 0; i < files.size(); i++) {
                        QStringList urls;
                        for (const auto& side : suffixes)
                            urls << child(base,
                                          files[i] + (side.isEmpty() ? QString() : " " + side) + ".txt")
                                        .toString();
                        if (urls.isEmpty())
                            continue;
                        auto row = item(s, full, urls);
                        QString variant = variants.value(i);
                        if (variant.isEmpty() && i > 0)
                            variant = files[i];
                        row["variant"] = variant;
                        if (!variant.isEmpty())
                            row["name"] = full + " " + variant;
                        entries << row;
                    }
                }
            }
        } else if (type == "autoeq") {
            QStringList rows = QString::fromUtf8(bytes).split('\n');
            if (rows.empty() || !rows[0].contains("source_name")) {
                err = "Invalid AutoEq model index";
                return {};
            }
            for (auto& row : rows) {
                auto f = row.trimmed().split('\t');
                if (f.size() < 4 || f[2].isEmpty() ||
                    !QStringList{"in-ear", "over-ear", "earbud"}.contains(f[3]))
                    continue;
                QString path = "data/" + f[3] + "/" + f[2] + ".csv";
                entries << item(s, f[2], {child(url.resolved(QUrl(".")), path).toString()}, f.value(4),
                                f[3]);
            }
        } else if (doc.isObject() && doc.object().contains("tree")) {
            if (doc.object()["truncated"].toBool()) {
                err = "Index truncated. Set this source’s tree to a smaller subtree and configure its path "
                      "prefix.";
                return {};
            }
            QString ref = s.value("ref", "HEAD").toString(), prefix = s.value("prefix").toString();
            auto base = baseUrl("https://raw.githubusercontent.com/" + s["repo"].toString() + "/" + ref +
                                "/" + prefix);
            for (auto j : doc.object()["tree"].toArray()) {
                auto o = j.toObject();
                QString path = o["path"].toString();
                QString ext = QFileInfo(path).suffix().toLower();
                if (o["type"] != "blob" || (ext != "txt" && ext != "csv"))
                    continue;
                QString lower = path.toLower();
                if (lower.contains("graphiceq") || lower.contains("parametriceq") ||
                    lower.contains("fixedbandeq"))
                    continue;
                QString rig = lower.contains("5128")   ? "B&K 5128"
                              : lower.contains("gras") ? "GRAS"
                              : lower.contains("711")  ? "IEC 711"
                                                       : "";
                QString form = lower.contains("in-ear")     ? "in-ear"
                               : lower.contains("over-ear") ? "over-ear"
                                                            : "";
                entries << item(s, QFileInfo(path).completeBaseName(), {child(base, path).toString()}, rig,
                                form);
            }
        } else if (s.contains("indexUrl")) {
            static QRegularExpression link(R"(\[([^\]]+)\]\(([^)]+\.(?:csv|txt))\))",
                                           QRegularExpression::CaseInsensitiveOption);
            auto matches = link.globalMatch(QString::fromUtf8(bytes));
            while (matches.hasNext()) {
                auto m = matches.next();
                entries << item(s, m.captured(1), {url.resolved(QUrl(m.captured(2))).toString()});
            }
        } else
            err = "Invalid GitHub repository tree";
        return entries;
    }
    void publish(const QVariantList& entries) {
        QString needle = text.toCaseFolded().simplified();
        QSet<QString> seen;
        for (auto v : result)
            seen.insert(itemId(v.toMap()));
        for (const auto& v : entries) {
            auto m = v.toMap();
            QString searchable = (m["name"].toString() + " " + m["source"].toString() + " " +
                                  m["rig"].toString() + " " + m["form"].toString())
                                     .toCaseFolded();
            if (!searchable.contains(needle) &&
                !searchable.simplified().remove(' ').contains(QString(needle).remove(' ')))
                continue;
            const QString key = itemId(m);
            if (!seen.contains(key)) {
                result.push_back(m);
                seen.insert(key);
            }
            if (result.size() >= 300)
                break;
        }
        std::sort(result.begin(), result.end(), [](const QVariant& a, const QVariant& b) {
            auto x = a.toMap(), y = b.toMap();
            return QStringList{x["model"].toString(), x["source"].toString(), x["rig"].toString(),
                               x["form"].toString()} <
                   QStringList{y["model"].toString(), y["source"].toString(), y["rig"].toString(),
                               y["form"].toString()};
        });
        emit owner->resultsChanged(result);
    }
    void run() {
        quint64 version = searchVersion;
        result.clear();
        if (text.trimmed().isEmpty()) {
            emit owner->resultsChanged({});
            return;
        }
        QVariantList enabled;
        for (auto s : owner->registry())
            if (s.toMap().value("enabled", true).toBool())
                enabled << s;
        emit owner->resultsChanged({});
        for (auto v : enabled) {
            auto s = v.toMap();
            auto url = manifestUrl(s);
            QString cacheKey = hashOf(QJsonDocument(QJsonObject::fromVariantMap(s)).toJson());
            if (expiry.value(cacheKey) > QDateTime::currentSecsSinceEpoch()) {
                publish(parsed.value(cacheKey));
                continue;
            }
            get(url, true, [this, version, url, s, cacheKey](QByteArray payload, QString err) {
                QVariantList entries;
                if (err.isEmpty())
                    entries = parseIndex(s, url, payload, err);
                if (err.isEmpty()) {
                    parsed[cacheKey] = entries;
                    expiry[cacheKey] = QDateTime::currentSecsSinceEpoch() + ttl;
                }
                if (version != searchVersion)
                    return;
                if (!err.isEmpty()) {
                    emit owner->errorOccurred(s["name"].toString() + ": " + err);
                    return;
                }
                publish(entries);
            });
        }
    }
    void select(QVariantMap meta) {
        quint64 generation = ++selection;
        QString key = itemId(meta), path = dir("curves/" + key + ".json");
        auto cached = QJsonDocument::fromJson(read(path)).object().toVariantMap();
        if (!cached.value("points").toList().empty()) {
            QFile f(path);
            if (f.open(QIODevice::ReadWrite))
                f.setFileTime(QDateTime::currentDateTimeUtc(), QFileDevice::FileModificationTime);
            emit owner->measurementReady(cached);
            return;
        }
        QStringList urls = meta["urls"].toStringList();
        if (urls.isEmpty() || urls.size() > 32) {
            emit owner->errorOccurred("Invalid channel manifest");
            return;
        }
        struct Channels {
            QList<QVariantMap> data;
            int waiting;
            QString error;
            QStringList missing;
        };
        auto group =
            std::make_shared<Channels>(Channels{QList<QVariantMap>(urls.size()), int(urls.size()), {}, {}});
        for (int i = 0; i < urls.size(); i++) {
            get(QUrl(urls[i]), false,
                [this, meta, generation, path, group, i](QByteArray bytes, QString error) mutable {
                    if (generation != selection)
                        return;
                    if (error.isEmpty()) {
                        auto m = owner->parseMeasurement(bytes, meta);
                        if (m.contains("error"))
                            error = m["error"].toString();
                        else
                            group->data[i] = m;
                    }
                    if (error.startsWith("404:"))
                        group->missing << meta["urls"].toStringList().value(i);
                    else if (!error.isEmpty())
                        group->error = error;
                    if (--group->waiting > 0)
                        return;
                    if (!group->error.isEmpty()) {
                        emit owner->errorOccurred(group->error);
                        return;
                    }
                    group->data.removeAll(QVariantMap{});
                    if (group->data.isEmpty()) {
                        emit owner->errorOccurred("No measurement file was found for this model");
                        return;
                    }
                    auto m = group->data.front();
                    if (!group->missing.empty())
                        m["missingChannelFiles"] = group->missing;
                    Curve combined = curve(m["rawPoints"]);
                    QVector<Curve> all;
                    double low = combined.front().hz, hi = combined.back().hz;
                    for (auto ch : group->data) {
                        auto c = curve(ch["rawPoints"]);
                        low = std::max(low, c.front().hz);
                        hi = std::min(hi, c.back().hz);
                        all << std::move(c);
                    }
                    if (all.size() > 1) {
                        Curve merged;
                        for (auto p : combined)
                            if (p.hz >= low && p.hz <= hi) {
                                double sum = 0;
                                for (auto& c : all)
                                    sum += at(c, p.hz);
                                merged << Point{p.hz, sum / all.size()};
                            }
                        m["rawPoints"] = points(merged);
                        m = owner->prepareMeasurement(m);
                    }
                    if (m.contains("error")) {
                        emit owner->errorOccurred(m["error"].toString());
                        return;
                    }
                    QDir cache(dir("curves"));
                    cache.mkpath(".");
                    write(path,
                          QJsonDocument(QJsonObject::fromVariantMap(m)).toJson(QJsonDocument::Compact));
                    auto files = cache.entryList({"*.json"}, QDir::Files, QDir::Time);
                    for (int j = 75; j < files.size(); j++)
                        cache.remove(files[j]);
                    emit owner->measurementReady(m);
                });
        }
    }
};
Library::Library(QObject* parent)
    : Library(QStandardPaths::writableLocation(QStandardPaths::AppDataLocation), parent) {}
Library::Library(QString dataRoot, QObject* parent) : Library(std::move(dataRoot), parent, nullptr) {}
Library::Library(QString dataRoot, QNetworkAccessManager& transport, QObject* parent)
    : Library(std::move(dataRoot), parent, &transport) {}
Library::Library(QString dataRoot, QObject* parent, QNetworkAccessManager* transport)
    : QObject(parent), root(std::move(dataRoot)), network(std::make_unique<Network>(this, transport)) {
    initializeCurves();
    QDir().mkpath(root);
    QString p = QDir(root).filePath("sources.json");
    if (!QFileInfo::exists(p))
        setRegistry(defaults());
}
Library::~Library() = default;
QString Library::rootPath() const {
    return root;
}
QVariantList Library::registry() const {
    const auto doc = QJsonDocument::fromJson(read(QDir(root).filePath("sources.json")));
    return doc.isArray() ? doc.array().toVariantList() : QVariantList{};
}
QString Library::setRegistry(const QVariantList& sources) {
    for (const auto& entry : sources) {
        auto s = entry.toMap();
        QString type = kind(s);
        if (s["name"].toString().trimmed().isEmpty() ||
            !QStringList{"squig", "github", "autoeq"}.contains(type) || !web(network->manifestUrl(s)))
            return "Invalid measurement source";
        if (type == "github" &&
            !QRegularExpression(R"(^[\w.-]+/[\w.-]+$)").match(s["repo"].toString()).hasMatch())
            return "GitHub sources need an owner/repo value";
    }
    auto e = write(QDir(root).filePath("sources.json"),
                   QJsonDocument(QJsonArray::fromVariantList(sources)).toJson());
    if (e.isEmpty()) {
        ++network->searchVersion;
        network->parsed.clear();
        network->expiry.clear();
    }
    return e;
}
void Library::importTargetUrl(const QUrl& url, QVariantMap options) {
    network->get(url, false, [this, url, options](QByteArray bytes, QString err) mutable {
        if (!err.isEmpty()) {
            emit errorOccurred(err);
            return;
        }
        options["name"] = options.value("name", QFileInfo(url.path()).completeBaseName());
        options["source"] = url.toString();
        auto curve = parseMeasurement(bytes, options);
        if (curve.contains("error"))
            emit errorOccurred(curve["error"].toString());
        else
            emit targetReady(curve);
    });
}
void Library::setGitHubToken(QString token) {
    network->token = std::move(token);
}
void Library::search(const QString& text) {
    ++network->searchVersion;
    network->text = text;
    network->timer.start();
}
void Library::selectResult(const QVariantMap& result) {
    network->select(result);
}
} // namespace eq::library
