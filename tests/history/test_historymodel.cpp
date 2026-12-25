// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Flameshot Contributors

#include "history/historymodel.h"

#include <QtTest>

class TestHistoryModel : public QObject
{
    Q_OBJECT

private:
    QScopedPointer<QTemporaryDir> m_dir;

    CaptureHistory history() const
    {
        return CaptureHistory(m_dir->filePath("log"), {});
    }
    // Add a capture with a file
    CaptureRecord add(const QString& name,
                      const QDateTime& when,
                      const QString& title = {})
    {
        CaptureRecord record;
        record.path = m_dir->filePath(name);
        record.when = when;
        record.title = title;
        QImage image(400, 200, QImage::Format_RGB32);
        image.fill(Qt::red);
        image.save(record.path, "PNG");
        history().add(record);
        return record;
    }
    static void load(HistoryModel& model)
    {
        QSignalSpy reloaded(&model, &HistoryModel::reloaded);
        model.reload();
        QVERIFY(reloaded.wait(10000));
        QVERIFY(reloaded[0][0].toBool());
    }
    static QStringList names(const QAbstractItemModel& model)
    {
        QStringList result;
        for (int i = 0; i < model.rowCount(); ++i) {
            result << model.index(i, 0).data().toString();
        }
        return result;
    }

private slots:
    void initTestCase() { QLocale::setDefault(QLocale::c()); }
    void init() { m_dir.reset(new QTemporaryDir()); }

    void newestFirstWithoutMissingFiles()
    {
        const auto now = QDateTime::currentDateTime();
        add("old.png", now.addDays(-1));
        add("new.png", now);
        QFile::remove(add("gone.png", now).path);
        HistoryModel model(history());
        load(model);
        QCOMPARE(names(model), QStringList({ "new.png", "old.png" }));

        add("newer.png", now.addSecs(1));
        load(model);
        QCOMPARE(names(model).value(0), QString("newer.png"));
    }

    void keepsCapturesIfReadingFails()
    {
        add("a.png", QDateTime::currentDateTime());
        HistoryModel model(history());
        load(model);
        QVERIFY(QDir(m_dir->filePath("log")).removeRecursively());
        QFile notAFolder(m_dir->filePath("log"));
        QVERIFY(notAFolder.open(QIODevice::WriteOnly));
        QSignalSpy reloaded(&model, &HistoryModel::reloaded);
        model.reload();
        QVERIFY(reloaded.wait(10000));
        QVERIFY(!reloaded[0][0].toBool());
        QCOMPARE(names(model), QStringList({ "a.png" }));
    }

    void mayBeDeletedWhileLoading()
    {
        add("a.png", QDateTime::currentDateTime());
        {
            HistoryModel model(history());
            load(model);
            model.index(0).data(Qt::DecorationRole);
            model.reload();
        }
        QTest::qWait(200);
    }

    void queryAndTypeCombine()
    {
        const auto now = QDateTime::currentDateTime();
        add("a.png", now, "Invoice");
        add("b.mp4", now.addSecs(-1), "Invoice");
        add("c.mp4", now.addSecs(-2), "Terminal");
        HistoryModel model(history());
        load(model);
        HistoryFilter filter(&model);
        QCOMPARE(filter.rowCount(), 3);
        filter.setQuery("invoice");
        QCOMPARE(names(filter), QStringList({ "a.png", "b.mp4" }));
        filter.setType(HistoryFilter::Videos);
        QCOMPARE(names(filter), QStringList({ "b.mp4" }));
        filter.setQuery("");
        QCOMPARE(names(filter), QStringList({ "b.mp4", "c.mp4" }));
        filter.setType(HistoryFilter::Images);
        QCOMPARE(names(filter), QStringList({ "a.png" }));
    }

    void texts()
    {
        CaptureRecord record =
          add("v.mp4", QDateTime(QDate::currentDate(), QTime(19, 4)));
        record.size = QSize(800, 600);
        record.durationMs = 3725000;
        record.app = "Firefox";
        record.title = "two\nlines";
        QFile file(record.path);
        QVERIFY(file.resize(2048));
        history().add(record);
        record = add("old.png", QDateTime(QDate(2020, 1, 2), QTime(3, 4)));
        HistoryModel model(history());
        load(model);
        const auto video = model.index(0);
        QCOMPARE(video.data(HistoryModel::SourceRole).toString(),
                 QString("Firefox: two lines"));
        const QString details =
          video.data(HistoryModel::DetailsRole).toString();
        QVERIFY2(details.startsWith("Today 19:04"), qPrintable(details));
        QVERIFY2(details.contains(QString::fromUtf8("800×600")),
                 qPrintable(details));
        QVERIFY2(details.contains("2.0"), qPrintable(details));
        QCOMPARE(video.data(HistoryModel::DurationRole).toString(),
                 QString("1:02:05"));
        const auto old = model.index(1);
        QVERIFY(old.data(HistoryModel::SourceRole).toString().isEmpty());
        QVERIFY(old.data(HistoryModel::DurationRole).toString().isEmpty());
        QVERIFY(old.data(HistoryModel::DetailsRole)
                  .toString()
                  .startsWith("Jan 2, 2020 03:04"));
    }

    void thumbnailAndSizeOfImage()
    {
        add("a.png", QDateTime::currentDateTime());
        HistoryModel model(history());
        load(model);
        const auto index = model.index(0);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        QVERIFY(index.data(Qt::DecorationRole).value<QImage>().isNull());
        QVERIFY(changed.wait(5000));
        const auto image = index.data(Qt::DecorationRole).value<QImage>();
        QVERIFY(!image.isNull());
        QVERIFY(image.width() < 400);
        QCOMPARE(image.width(), 2 * image.height());
        QVERIFY(index.data(HistoryModel::DetailsRole)
                  .toString()
                  .contains(QString::fromUtf8("400×200")));
    }

    void thumbnailOfVideo()
    {
        const auto video = add("a.mp4", QDateTime::currentDateTime());
        const QString poster = history().posterPath(video.path);
        QVERIFY(QDir().mkpath(QFileInfo(poster).path()));
        QImage image(64, 32, QImage::Format_RGB32);
        image.fill(Qt::blue);
        QVERIFY(image.save(poster));
        HistoryModel model(history());
        load(model);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        model.index(0).data(Qt::DecorationRole);
        QVERIFY(changed.wait(5000));
        const auto result =
          model.index(0).data(Qt::DecorationRole).value<QImage>();
        QCOMPARE(result.pixelColor(5, 5), QColor(Qt::blue));
    }

    void unreadableImageIsTriedOnce()
    {
        const auto record = add("a.png", QDateTime::currentDateTime());
        QVERIFY(QFile(record.path).resize(20));
        HistoryModel model(history());
        load(model);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        model.index(0).data(Qt::DecorationRole);
        QVERIFY(changed.wait(5000));
        model.index(0).data(Qt::DecorationRole);
        QVERIFY(!changed.wait(300));
    }

    void filtersManyRecordsQuickly()
    {
        const auto now = QDateTime::currentDateTime();
        const QString path = add("0.png", now).path;
        QByteArray log;
        for (int i = 1; i < 10000; ++i) {
            const QString copy = m_dir->filePath(QString("%1.png").arg(i));
            QFile(copy).open(QIODevice::WriteOnly);
            log += QString(R"({"path":"%1","time":%2,"title":"window %3"})")
                     .arg(copy)
                     .arg(now.addSecs(-i).toMSecsSinceEpoch())
                     .arg(i)
                     .toUtf8() +
                   '\n';
        }
        QFile file(history().logPath());
        QVERIFY(file.open(QIODevice::Append));
        file.write(log);
        file.close();
        HistoryModel model(history());
        load(model);
        HistoryFilter filter(&model);
        QCOMPARE(filter.rowCount(), 10000);
        QElapsedTimer timer;
        timer.start();
        filter.setQuery("window 9999");
        const auto elapsed = timer.elapsed();
        QCOMPARE(filter.rowCount(), 1);
        QVERIFY2(elapsed < 200, qPrintable(QString::number(elapsed)));
    }
};

QTEST_GUILESS_MAIN(TestHistoryModel)
#include "test_historymodel.moc"
