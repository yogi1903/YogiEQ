#pragma once
#include <QObject>
#include <QStringList>
#include <QVariant>
#include <QVector>
#include <QUrl>
#include <memory>

class QNetworkAccessManager;

namespace eq::library {

class Library final : public QObject {
    Q_OBJECT
  public:
    explicit Library(QObject* parent = nullptr);
    explicit Library(QString dataRoot, QObject* parent = nullptr);
    Library(QString dataRoot, QNetworkAccessManager& transport, QObject* parent = nullptr);
    ~Library() override;

    QVariantMap parseMeasurement(const QByteArray& bytes, QVariantMap options = {}) const;
    QVariantMap importMeasurement(const QString& path, QVariantMap options = {}) const;
    QVariantMap prepareMeasurement(QVariantMap measurement, QVariantMap options = {}) const;
    QVariantList availableTargets() const;
    QVariantList fitParametric(const QVariantMap& measurement, const QVariantMap& target,
                               QVariantMap options = {}) const;
    QVector<double> fitConvolution(const QVariantMap& measurement, const QVariantMap& target,
                                   double sampleRate, QVariantMap options = {}) const;
    QStringList presetNames() const;
    QString deletePreset(const QString& name) const;
    QString exportApo(const QVariantMap& state) const;
    QString savePreset(const QString& name, QVariantMap state) const;
    QVariantMap loadPreset(const QString& name) const;
    QVariantMap importPreset(const QString& path) const;
    QString exportPreset(const QString& path, const QVariantMap& state) const;
    QString pinMeasurement(const QVariantMap& measurement) const;
    QString rootPath() const;
    QVariantList registry() const;
    QString setRegistry(const QVariantList& sources);
    void setGitHubToken(QString token);
  public slots:
    void search(const QString& text);
    void selectResult(const QVariantMap& result);
    void importTargetUrl(const QUrl& url, QVariantMap options = {});
  signals:
    void resultsChanged(QVariantList results);
    void measurementReady(QVariantMap measurement);
    void targetReady(QVariantMap target);
    void errorOccurred(QString message);

  private:
    struct Network;
    friend struct Network;
    Library(QString dataRoot, QObject* parent, QNetworkAccessManager* transport);
    QString root;
    std::unique_ptr<Network> network;
};

} // namespace eq::library
