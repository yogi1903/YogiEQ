#pragma once
#include <eq/dsp.hpp>
#include <QVariant>
#include <QString>
namespace studio {
QVariantMap defaults();
QString localPath(QString url);
QString persistAsset(const QString& path, const QString& root);
QString storeKernel(const QVector<double>& taps, unsigned rate, const QString& root);
eq::Settings dspSettings(const QVariantMap& state);
eq::Quality quality(const QString& tier);
std::shared_ptr<const eq::Impulse> impulseAt(const QString& path, unsigned rate, bool extend);
QString typeName(QString type);
QVariantMap cleanBand(QVariantMap band);
} // namespace studio
