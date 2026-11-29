#include "eq/Library.hpp"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <cmath>
#include <iostream>
using namespace eq::library;
#define CHECK(x)                                                                                           \
    do {                                                                                                   \
        if (!(x)) {                                                                                        \
            std::cerr << __LINE__ << ": " << #x << '\n';                                                   \
            return 1;                                                                                      \
        }                                                                                                  \
    } while (false)
int main(int argc, char** argv) {
    QCoreApplication application(argc, argv);
    QTemporaryDir tmp;
    Library library(tmp.path());
    auto measured = library.parseMeasurement(
        "frequency,error,raw,smoothed\n20,90,8,7\n100,90,8,7\n500,90,0,0\n1000,90,0,0\n20000,90,0,0\n");
    CHECK(!measured.contains("error"));
    CHECK(measured["rawPoints"].toList()[0].toMap()["db"] == 8);
    CHECK(measured["smoothingKnown"].toBool() == false);
    CHECK(library.parseMeasurement("frequency,error\n100,3\n1000,2\n").contains("error"));
    CHECK(library.parseMeasurement("* note\n20 85 0\n1000 80 0\n20000 78 0\n")["points"].toList().size() >
          100);
    auto targets = library.availableTargets();
    CHECK(targets.size() >= 3);
    auto bands = library.fitParametric(measured, {}, {{"maxBands", 4}});
    CHECK(!bands.empty());
    auto ir = library.fitConvolution(measured, {}, 48000);
    CHECK(ir.size() >= 1024);
    for (double v : ir)
        CHECK(std::isfinite(v));
    return 0;
}
