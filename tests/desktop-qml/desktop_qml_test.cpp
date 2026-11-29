#include "studio.hpp"

#include <QGuiApplication>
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

    const auto bands = [&studio] { return studio.state().value("bands").toList(); };
    const QPoint node = graph->mapToScene({graph->width() * 0.62, graph->height() * 0.37}).toPoint();
    QTest::mouseDClick(window, Qt::LeftButton, Qt::NoModifier, node);
    QTRY_COMPARE(bands().size(), 1);
    const QVariantMap added = bands().first().toMap();
    QVERIFY(added.value("gain").toDouble() > 0);
    QVERIFY(added.value("frequency").toDouble() > 20);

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

QTEST_MAIN(DesktopGestures)
#include "desktop_qml_test.moc"
