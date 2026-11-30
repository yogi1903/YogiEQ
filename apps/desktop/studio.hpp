#pragma once
#include <eq/Library.hpp>
#include "config.hpp"
#include <QLocalServer>
#include <QLocalSocket>
#include <QProcess>
#include <QTimer>
#include <QPointer>
#include <QSet>
#include <QHash>
#include <optional>
#include <functional>
#include <QFutureWatcher>

class IrGraphCache;

class Studio final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap state READ state NOTIFY stateChanged)
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(QStringList presets READ presets NOTIFY presetsChanged)
    Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY searchChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
  public:
    explicit Studio(bool startHost = true, QObject* parent = nullptr);
    ~Studio() override;
    QVariantMap state() const;
    QVariantList devices() const {
        return deviceList;
    }
    QStringList presets() const {
        return library.presetNames();
    }
    QVariantList searchResults() const {
        return results;
    }
    QString status() const {
        return message;
    }
    bool hostConnected() const {
        return !telemetry.isEmpty();
    }
    void configureStartup(bool registered, bool tray, std::function<QString(bool)> change);
    void promptStartupDefault();
    void reportStatus(QString value) {
        note(std::move(value));
    }
    void setVolumeKeyStatus(const QString& status);
    QVariant value(const QString& key) const {
        return doc.value(key);
    }
    Q_INVOKABLE void command(QString action, QVariant value = {});
    Q_INVOKABLE QVariantList response(int count, int channel = 0) const;
    Q_INVOKABLE void search(QString query) {
        library.search(query);
    }
  signals:
    void stateChanged();
    void devicesChanged();
    void presetsChanged();
    void systemDefaultRequested();
    void searchChanged();
    void statusChanged();

  private:
    std::function<QString(bool)> changeLogin;
    eq::library::Library library;
    QVariantMap doc, reference, telemetry;
    QVariantList results, deviceList, targets;
    QList<QVariantMap> past, future;
    std::optional<QVariantMap> gesture;
    QString message, volumeKeyStatus;
    quint64 revision = 0, fitRequest = 0, impulseRequest = 0;
    QTimer sendTimer, saveTimer;
    QLocalServer server;
    QPointer<QLocalSocket> socket;
    QProcess host;
    QSet<QString> knownDevices;
    QHash<QString, QString> rememberedPresets;
    bool haveDevices = false, dirty = false;
    mutable QHash<int, QVariantList> responseCache;
    mutable IrGraphCache* irGraphCache = nullptr; // Owned through QObject parenting.
    QVariantMap autoPreview, preparedFit;
    QVariantMap historyState() const;
    QVariantMap portableState() const;
    QVariantMap target() const;
    QVariantMap engineState(const QVariantMap&) const;
    void restoreHistory(const QVariantMap&);
    void saveSession();
    void startAudioHost();
    void sendState();
    void readHost();
    void note(QString);
    void changed(bool save = true);
    void applyDoc(QVariantMap);
    void normalizeSelection();
    void sortBands();
    void normalizeOutputMode();
    void fit(QVariantMap, bool apply);
    void updateTargets();
};
