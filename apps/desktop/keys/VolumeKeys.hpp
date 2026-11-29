#pragma once

#include <QObject>
#include <QString>
#include <memory>

class VolumeKeys final : public QObject {
    Q_OBJECT
public:
    explicit VolumeKeys(QObject* parent = nullptr);
    ~VolumeKeys() override;

    void setEnabled(bool enabled);
    void setStep(double decibels);
    void showLevel(double decibels, bool muted);
    bool active() const;
    QString status() const;

signals:
    void adjustRequested(double decibels);
    void muteRequested();
    void statusChanged();

private:
    struct State;
    std::unique_ptr<State> state;
};
