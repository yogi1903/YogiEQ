#include "config.hpp"
#include <QCoreApplication>
#include <QFile>
#include <QTemporaryDir>
#include <cmath>
#include <iostream>

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir dir;
    const QString archive = QStringLiteral(IR_TEST_DATA "/multirate.zip");
    try {
        auto a = studio::impulseAt(archive, 44100, false);
        auto b = studio::impulseAt(archive, 48000, false);
        if (a->sampleRate != 44100 || b->sampleRate != 48000 || a->left.front() != 0.25 ||
            b->left.front() != 0.5)
            return 1;
        auto up = studio::impulseAt(archive, 96000, true);
        if (up->sampleRate != 96000 || up->left.size() != 6)
            return 1;

        QString generated = studio::storeKernel({0, 0, 1, 0}, 48000, dir.path());
        auto impulse = studio::impulseAt(generated, 48000, false);
        if (impulse->alignmentDelayFrames != 2 || impulse->left.at(2) != 1)
            return 1;

        QFile corrupt(dir.filePath("truncated.zip"));
        if (!corrupt.open(QIODevice::WriteOnly) || corrupt.write("PK", 2) != 2)
            return 1;
        corrupt.close();
        try {
            studio::impulseAt(corrupt.fileName(), 48000, false);
        } catch (const std::exception&) {
            return 0;
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
    }
    return 1;
}
