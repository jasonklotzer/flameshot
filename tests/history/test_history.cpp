// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "history/capturehistory.h"
#include "history/capturesource.h"

#include <QtTest>

#include <thread>
#include <vector>

namespace {
const QDateTime NOON(QDate(2026, 12, 23), QTime(12, 0));

void writeFile(const QString& path, const QByteArray& content = "x")
{
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(content);
}

CaptureRecord record(const QString& path, const QDateTime& when = NOON)
{
    CaptureRecord r;
    r.path = path;
    r.when = when;
    return r;
}

QStringList names(const QList<CaptureRecord>& records)
{
    QStringList result;
    for (const auto& r : records) {
        result << QFileInfo(r.path).fileName();
    }
    return result;
}
}

class TestHistory : public QObject
{
    Q_OBJECT

private:
    QScopedPointer<QTemporaryDir> m_dir;
    QString logDir() const { return m_dir->filePath("log"); }
    QString logFile() const { return logDir() + "/captures.jsonl"; }
    CaptureHistory history(const QStringList& folders = {}) const
    {
        return CaptureHistory(logDir(), folders);
    }

private slots:
    void init() { m_dir.reset(new QTemporaryDir()); }

    void addAndReadNewestFirst()
    {
        CaptureRecord video = record("/c/new.mp4", NOON.addSecs(60));
        video.size = QSize(800, 600);
        video.durationMs = 42000;
        video.app = "Firefox";
        video.title = "Invoice 1042";
        QVERIFY(history().add(video));
        QVERIFY(history().add(record("/c/old.png")));

        const auto records = history().records();
        QCOMPARE(names(records), QStringList({ "new.mp4", "old.png" }));
        QCOMPARE(records[0].path, video.path);
        QCOMPARE(records[0].when, video.when);
        QCOMPARE(records[0].size, video.size);
        QCOMPARE(records[0].durationMs, video.durationMs);
        QCOMPARE(records[0].app, video.app);
        QCOMPARE(records[0].title, video.title);
        QVERIFY(records[0].isVideo());
        QVERIFY(!records[1].isVideo());
        QCOMPARE(records[1].durationMs, -1);
        QVERIFY(!records[1].size.isValid());
    }

    void importsFoldersOnce()
    {
        const QString shots = m_dir->filePath("shots");
        QVERIFY(QDir().mkpath(shots + "/nested"));
        writeFile(shots + "/a.png");
        writeFile(shots + "/b.webm");
        writeFile(shots + "/notes.txt");
        writeFile(shots + "/nested/c.png");
        // A folder may be missing, or be listed twice
        auto h = history({ shots, shots, m_dir->filePath("missing"), "" });

        // Adding before the history was ever read still imports
        writeFile(shots + "/new.png");
        QVERIFY(h.add(record(shots + "/new.png")));
        auto found = names(h.records());
        found.sort();
        QCOMPARE(found, QStringList({ "a.png", "b.webm", "new.png" }));

        writeFile(shots + "/later.png");
        QCOMPARE(h.records().size(), 3);
        QVERIFY(h.clear());
        QVERIFY(h.records().isEmpty());
    }

    void importUsesModificationTime()
    {
        const QString path = m_dir->filePath("a.png");
        writeFile(path);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadWrite));
        QVERIFY(file.setFileTime(NOON, QFileDevice::FileModificationTime));
        file.close();
        QCOMPARE(history({ m_dir->path() }).records().value(0).when, NOON);
    }

    void samePathKeepsNewest()
    {
        auto first = record("/c/a.png");
        first.title = "first";
        auto second = record("/c/a.png", NOON.addSecs(5));
        second.title = "second";
        QVERIFY(history().add(first));
        QVERIFY(history().add(second));
        QCOMPARE(history().records().size(), 1);
        QCOMPARE(history().records()[0].title, QString("second"));
    }

    void skipsCorruptLines()
    {
        QVERIFY(history().add(record("/c/a.png")));
        QFile file(logFile());
        QVERIFY(file.open(QIODevice::Append));
        file.write("{\"path\":\n[]\n\n{}\n{\"path\":\"/c/cut"); // no newline
        file.close();
        QVERIFY(history().add(record("/c/b.png", NOON.addSecs(1))));
        QCOMPARE(names(history().records()), QStringList({ "b.png", "a.png" }));
    }

    void unusualTitles()
    {
        auto r = record("/c/ü \n.png");
        r.title = QString::fromUtf8("a\n\"b\" 日本語");
        QVERIFY(history().add(r));
        QCOMPARE(history().records().value(0).path, r.path);
        QCOMPARE(history().records().value(0).title, r.title);
        QVERIFY(r.matches(QString::fromUtf8("日本"), NOON.date()));
    }

    void concurrentAdds()
    {
        std::vector<std::thread> threads;
        for (int t = 0; t < 4; ++t) {
            threads.emplace_back([this, t]() {
                for (int i = 0; i < 50; ++i) {
                    history().add(
                      record(QStringLiteral("/c/%1-%2.png").arg(t).arg(i)));
                }
            });
        }
        for (auto& thread : threads) {
            thread.join();
        }
        QCOMPARE(history().records().size(), 200);
    }

    void removeKeepsFile()
    {
        const QString path = m_dir->filePath("a.png");
        writeFile(path);
        QVERIFY(history().add(record(path)));
        QVERIFY(history().add(record("/c/b.png")));
        QVERIFY(history().remove({ path }));
        QCOMPARE(names(history().records()), QStringList({ "b.png" }));
        QVERIFY(QFileInfo::exists(path));
    }

    void clearKeepsFiles()
    {
        const QString path = m_dir->filePath("a.mp4");
        writeFile(path);
        QVERIFY(history().add(record(path)));
        const QString poster = history().posterPath(path);
        QVERIFY(QDir().mkpath(QFileInfo(poster).path()));
        writeFile(poster);
        QVERIFY(history().clear());
        QVERIFY(history().records().isEmpty());
        QVERIFY(QFileInfo::exists(path));
        QVERIFY(!QFileInfo::exists(poster));
    }

    void removeDeletesPoster()
    {
        QVERIFY(history().add(record("/c/a.mp4")));
        const QString poster = history().posterPath("/c/a.mp4");
        QVERIFY(QDir().mkpath(QFileInfo(poster).path()));
        writeFile(poster);
        QVERIFY(history().remove({ "/c/a.mp4" }));
        QVERIFY(!QFileInfo::exists(poster));
    }

    void filePermissions()
    {
#ifndef Q_OS_UNIX
        QSKIP("Unix permissions");
#endif
        const auto others = QFileDevice::ReadGroup | QFileDevice::WriteGroup |
                            QFileDevice::ReadOther | QFileDevice::WriteOther;
        QVERIFY(history().add(record("/c/a.png")));
        QVERIFY(!(QFile::permissions(logFile()) & others));
        QVERIFY(!(QFile::permissions(logDir()) & others));
        QVERIFY(history().add(record("/c/b.png")));
        QVERIFY(history().remove({ "/c/b.png" }));
        QVERIFY(!(QFile::permissions(logFile()) & others));
    }

    void failsWithoutFolder()
    {
        writeFile(m_dir->filePath("log")); // a file where the folder should be
        QVERIFY(!history().add(record("/c/a.png")));
        QVERIFY(history().records().isEmpty());
    }

    void matches_data()
    {
        QTest::addColumn<QString>("query");
        QTest::addColumn<QDate>("today");
        QTest::addColumn<bool>("expected");
        const QDate day = NOON.date();
        QTest::newRow("empty") << "" << day << true;
        QTest::newRow("spaces") << "  " << day << true;
        QTest::newRow("month and day") << "dec 23" << day << true;
        QTest::newRow("full month") << "December" << day << true;
        QTest::newRow("other month") << "nov 23" << day << false;
        QTest::newRow("iso date") << "2026-12-23" << day << true;
        QTest::newRow("today") << "today" << day << true;
        QTest::newRow("not today") << "today" << day.addDays(1) << false;
        QTest::newRow("yesterday") << "yesterday" << day.addDays(1) << true;
        QTest::newRow("type") << "video" << day << true;
        QTest::newRow("other type") << "image" << day << false;
        QTest::newRow("file name") << "clip" << day << true;
        QTest::newRow("folder is not searched") << "secret" << day << false;
        QTest::newRow("app and title") << "FIREFOX invoice" << day << true;
        QTest::newRow("one word missing") << "firefox pizza" << day << false;
    }
    void matches()
    {
        QFETCH(QString, query);
        QFETCH(QDate, today);
        auto r = record("/secret/clip.mp4");
        r.app = "Firefox";
        r.title = "Invoice 1042";
        QTEST(r.matches(query, today), "expected");
    }

    void pickSource_data()
    {
        QTest::addColumn<QList<SourceWindow>>("windows");
        QTest::addColumn<QRect>("region");
        QTest::addColumn<QString>("expected");
        const QRect screen(0, 0, 1000, 800);
        const QRect left(0, 0, 500, 800);
        const QRect right(500, 0, 500, 800);
        const QList<SourceWindow> sideBySide{ { left, "a", "A" },
                                              { right, "b", "B" } };
        QTest::newRow("no windows") << QList<SourceWindow>() << screen << "";
        QTest::newRow("outside")
          << sideBySide << QRect(2000, 0, 100, 100) << "";
        QTest::newRow("largest part wins")
          << sideBySide << QRect(400, 0, 300, 100) << "b";
        QTest::newRow("topmost wins a tie")
          << sideBySide << QRect(400, 0, 200, 100) << "a";
        QTest::newRow("hidden window loses")
          << QList<SourceWindow>{ { screen, "top", "" },
                                  { screen, "hidden", "" } }
          << screen << "top";
        QTest::newRow("only the visible part counts")
          << QList<SourceWindow>{ { QRect(0, 0, 600, 800), "top", "" },
                                  { screen, "below", "" } }
          << screen << "top";
    }
    void pickSource()
    {
        QFETCH(QList<SourceWindow>, windows);
        QFETCH(QRect, region);
        QTEST(CaptureSources::pick(windows, region).app, "expected");
    }
};

QTEST_GUILESS_MAIN(TestHistory)
#include "test_history.moc"
