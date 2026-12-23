// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "recording/annotationhistory.h"
#include "recording/recordinggeometry.h"

#include <QtTest>

using namespace RecordingGeometry;

class TestRecording : public QObject
{
    Q_OBJECT

private slots:
    void physicalRect_data()
    {
        QTest::addColumn<QPoint>("origin");
        QTest::addColumn<qreal>("scale");
        QTest::addColumn<QRect>("local");
        QTest::addColumn<QRect>("expected");
        QTest::newRow("plain") << QPoint(0, 0) << 1.0 << QRect(10, 20, 300, 200)
                               << QRect(10, 20, 300, 200);
        QTest::newRow("second screen")
          << QPoint(1920, 100) << 1.0 << QRect(10, 20, 300, 200)
          << QRect(1930, 120, 300, 200);
        QTest::newRow("scaled second screen")
          << QPoint(1920, 0) << 2.0 << QRect(10, 20, 300, 200)
          << QRect(1940, 40, 600, 400);
        QTest::newRow("fractional edges")
          << QPoint(0, 0) << 1.5 << QRect(1, 1, 3, 3) << QRect(2, 2, 4, 4);
    }
    void physicalRect()
    {
        QFETCH(QPoint, origin);
        QFETCH(qreal, scale);
        QFETCH(QRect, local);
        QTEST(toPhysical(origin, scale, local), "expected");
    }

    void toolbar_data()
    {
        QTest::addColumn<QRect>("region");
        QTest::addColumn<bool>("visible");
        QTest::addColumn<bool>("vertical");
        QTest::addColumn<QPoint>("position");
        QTest::newRow("below")
          << QRect(300, 200, 400, 300) << true << false << QPoint(200, 510);
        QTest::newRow("above")
          << QRect(300, 200, 400, 590) << true << false << QPoint(200, 150);
        QTest::newRow("clamped to the left edge")
          << QRect(0, 200, 100, 300) << true << false << QPoint(0, 510);
        QTest::newRow("clamped to the right edge")
          << QRect(900, 200, 100, 300) << true << false << QPoint(400, 510);
        QTest::newRow("right")
          << QRect(0, 0, 700, 800) << true << true << QPoint(710, 100);
        QTest::newRow("left")
          << QRect(300, 0, 700, 800) << true << true << QPoint(250, 100);
        QTest::newRow("whole screen")
          << QRect(0, 0, 1000, 800) << false << false << QPoint();
    }
    void toolbar()
    {
        QFETCH(QRect, region);
        const QSize horizontal(600, 40);
        const QSize vertical(40, 600);
        const auto p = placeToolbar(
          region, QRect(0, 0, 1000, 800), horizontal, vertical, 10);
        QTEST(p.visible, "visible");
        QTEST(p.vertical, "vertical");
        QTEST(p.position, "position");
        if (p.visible) {
            QVERIFY(!region.intersects(
              QRect(p.position, p.vertical ? vertical : horizontal)));
        }
    }

    void history()
    {
        AnnotationHistory<int> h({ 1 });
        QVERIFY(!h.canUndo());
        h.add(2);
        h.add(3);
        QCOMPARE(h.items(), QList<int>({ 1, 2, 3 }));
        h.undo();
        QCOMPARE(h.items(), QList<int>({ 1, 2 }));
        h.redo();
        QCOMPARE(h.items(), QList<int>({ 1, 2, 3 }));
        h.clear();
        QVERIFY(h.items().isEmpty());
        h.undo();
        QCOMPARE(h.items(), QList<int>({ 1, 2, 3 }));
        h.undo();
        h.add(4); // drops what could be redone
        QVERIFY(!h.canRedo());
        QCOMPARE(h.items(), QList<int>({ 1, 2, 4 }));
        h.reset();
        QCOMPARE(h.items(), QList<int>({ 1 }));
        QVERIFY(!h.canUndo());
    }
};

QTEST_GUILESS_MAIN(TestRecording)
#include "test_recording.moc"
