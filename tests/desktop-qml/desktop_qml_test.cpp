#include "studio.hpp"

#include <QGuiApplication>
#include <QDataStream>
#include <QFile>
#include <QJsonDocument>
#include <QSignalSpy>
#include <cmath>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>

class DesktopGestures final : public QObject {
    Q_OBJECT

private slots:
    void graphEditsAndMomentaryCompare();
    void asynchronousStereoIrGraph();
};

void DesktopGestures::graphEditsAndMomentaryCompare()
{
    QTemporaryDir session;
    QVERIFY(session.isValid());
    qputenv("YOGIEQ_DATA_DIR", session.path().toUtf8());

    Studio studio(false);
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("studio", &studio);
    engine.load(QUrl::fromLocalFile(QStringLiteral(YOGIEQ_QML_PATH)));
    QCOMPARE(engine.rootObjects().size(), 1);
    auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().first());
    QVERIFY(window);
    QVERIFY(QTest::qWaitForWindowExposed(window));
    auto *graph = window->findChild<QQuickItem *>("responseGraph");
    auto *compare = window->findChild<QQuickItem *>("holdCompare");
    QVERIFY(graph);
    QVERIFY(compare);
    window->resize(1326, 900);
    auto *bandList = window->findChild<QQuickItem *>("rightBandList");
    QVERIFY(bandList);
    // Geometry measured from the 04:04 tutorial frame, in logical pixels.
    QTRY_VERIFY(std::abs(graph->mapToScene({0,0}).y() - 46) <= 5);
    QVERIFY(graph->mapToScene({0,0}).x() < 16);
    auto rightEdge = graph->mapToScene({graph->width(),0}).x();
    auto listStart = bandList->mapToScene({0,0}).x();
    QVERIFY(rightEdge > 1020 && rightEdge < 1048);
    QVERIFY(listStart >= rightEdge && listStart < 1064);
    QVERIFY(compare->mapToScene({0,0}).y() > 740);

    const auto bands = [&studio] { return studio.state().value("bands").toList(); };
    const QPoint node = graph->mapToScene({graph->width() * 0.62, graph->height() * 0.37}).toPoint();
    QTest::mouseDClick(window, Qt::LeftButton, Qt::NoModifier, node);
    QTRY_COMPARE(bands().size(), 1);
    const QVariantMap added = bands().first().toMap();
    QVERIFY(added.value("gain").toDouble() > 0);
    QVERIFY(added.value("frequency").toDouble() > 20);
    auto *editor = window->findChild<QQuickItem *>("floatingBandEditor");
    QVERIFY(editor);
    QTRY_VERIFY(editor->isVisible());
    const auto editorRect = editor->mapRectToScene(editor->boundingRect());
    QVERIFY(editorRect.width() >= 384 && editorRect.width() <= 404);
    QVERIFY(editorRect.top() >= 550 && editorRect.bottom() <= 715);


    const QPoint destination = node + QPoint(-57, -47);
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, node);
    QTest::mouseMove(window, node + QPoint(-6, -3));
    QTest::mouseMove(window, destination);
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, destination);
    const QVariantMap moved = bands().first().toMap();
    QVERIFY(moved.value("gain").toDouble() > added.value("gain").toDouble());
    QVERIFY(moved.value("frequency").toDouble() < added.value("frequency").toDouble());

    QTest::keySequence(window, QKeySequence::Undo);
    QTRY_COMPARE(bands().first().toMap(), added);
    QTest::keySequence(window, QKeySequence::Redo);
    QTRY_COMPARE(bands().first().toMap(), moved);

    const QPoint button = compare->mapToScene(compare->boundingRect().center()).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, button);
    QTRY_VERIFY(studio.state().value("compareHeld").toBool());
    QTest::mouseMove(window, button + QPoint(-70, -64));
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, button + QPoint(-70, -64));
    QTRY_VERIFY(!studio.state().value("compareHeld").toBool());
}

void DesktopGestures::asynchronousStereoIrGraph()
{
    QTemporaryDir session;
    QVERIFY(session.isValid());
    qputenv("YOGIEQ_DATA_DIR", session.path().toUtf8());

    // Stereo PCM with a single non-zero sample in each channel. Its exact
    // transfer is constant at 0.25 on the left and 0.5 on the right.
    const QString path = session.filePath("channel-gains.wav");
    QFile wav(path);
    QVERIFY(wav.open(QIODevice::WriteOnly));
    QDataStream out(&wav);
    out.setByteOrder(QDataStream::LittleEndian);
    out.writeRawData("RIFF", 4);
    out << quint32(40);
    out.writeRawData("WAVEfmt ", 8);
    out << quint32(16) << quint16(1) << quint16(2) << quint32(48000)
        << quint32(192000) << quint16(4) << quint16(16);
    out.writeRawData("data", 4);
    out << quint32(4) << qint16(8192) << qint16(16384);
    QCOMPARE(out.status(), QDataStream::Ok);
    wav.close();

    const QVariantList flat = {QVariantMap{{"frequency", 20}, {"db", 0}},
                               QVariantMap{{"frequency", 20000}, {"db", 0}}};
    QVariantMap saved{{"convolution", true}, {"irPath", path},
                      {"measurement", QVariantMap{{"points", flat}}}};
    QFile state(session.filePath("session.json"));
    QVERIFY(state.open(QIODevice::WriteOnly));
    const auto bytes = QJsonDocument::fromVariant(saved).toJson();
    QCOMPARE(state.write(bytes), bytes.size());
    state.close();

    Studio studio(false);
    QSignalSpy redraw(&studio, &Studio::stateChanged);
    QVERIFY(studio.response(64, 7).isEmpty());
    QVERIFY(studio.response(64, 0).isEmpty());
    QTRY_VERIFY(!redraw.isEmpty());

    const double left = 20 * std::log10(0.25);
    const double right = 20 * std::log10(0.5);
    const double combined = 10 * std::log10((0.25 * 0.25 + 0.5 * 0.5) / 2);
    auto verifyCurve = [&](int lane, double expected) {
        const auto values = studio.response(64, lane);
        QCOMPARE(values.size(), 64);
        for (auto value : values)
            QVERIFY(std::abs(value.toDouble() - expected) < 1e-7);
    };
    verifyCurve(0, left);
    verifyCurve(1, right);
    verifyCurve(3, combined);
    verifyCurve(7, combined);

    // Editing the graph reuses the existing transfer data for both channels.
    QVERIFY(QFile::rename(path, path + ".held"));
    studio.command("set", QVariantMap{{"key", "irSwap"}, {"value", true}});
    verifyCurve(0, right);
    verifyCurve(1, left);
    studio.command("set", QVariantMap{{"key", "editChannel"}, {"value", "Right"}});
    verifyCurve(3, left);
    QVERIFY(QFile::rename(path + ".held", path));

    // A completion arriving after unload must not restore the previous curve.
    redraw.clear();
    QVERIFY(studio.response(127, 7).isEmpty());
    studio.command("unloadIr");
    redraw.clear();
    QTRY_VERIFY(!redraw.isEmpty());
    QVERIFY(studio.response(127, 7).isEmpty());
}

QTEST_MAIN(DesktopGestures)
#include "desktop_qml_test.moc"
