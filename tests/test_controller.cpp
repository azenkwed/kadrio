#include "PlayerController.h"

#include <QTemporaryFile>
#include <QtTest>

class ControllerTest : public QObject
{
    Q_OBJECT

private slots:
    void pausedSeekAndReplay()
    {
        PlayerController player;
        player.playDemo();
        QVERIFY(player.playing());
        player.togglePlayback();
        player.seek(12000);
        QCOMPARE(player.positionMs(), 12000);
        QVERIFY(!player.playing());
        player.stop();
        QCOMPARE(player.currentIndex(), 0);
        QCOMPARE(player.positionMs(), 0);
        player.togglePlayback();
        QVERIFY(player.playing());
    }

    void rejectsRemoteUrlsAndDirectories()
    {
        PlayerController player;
        player.playDemo();
        player.openFiles({QUrl("https://example.org/a.mp4"), QUrl("file://remote/a.mkv"),
                          QUrl::fromLocalFile(QDir::tempPath())});
        QCOMPARE(player.playlist().size(), 1);
        QCOMPARE(player.currentIndex(), 0);
        QVERIFY(!player.error().isEmpty());
        player.dismissError();
        QVERIFY(player.error().isEmpty());
    }

    void opensLocalFilesAndAdvancesOnlyOnce()
    {
        QTemporaryFile first(QDir::tempPath() + "/test clip-XXXXXX.mp4");
        QTemporaryFile second;
        QVERIFY(first.open());
        QVERIFY(second.open());
        PlayerController player;
        player.openFiles({QUrl::fromLocalFile(first.fileName()),
                          QUrl::fromLocalFile(second.fileName())});
        QCOMPARE(player.playlist().size(), 2);
        QCOMPARE(player.currentIndex(), 0);
        QVERIFY(player.playing());
        player.seek(player.durationMs());
        QTRY_COMPARE(player.currentIndex(), 1);
        QVERIFY(player.playing());
        player.seek(player.durationMs());
        QTRY_VERIFY(!player.playing());
        QCOMPARE(player.currentIndex(), 1);
        QCOMPARE(player.positionMs(), player.durationMs());
        player.togglePlayback();
        QCOMPARE(player.positionMs(), 0);
        player.select(-1);
        QCOMPARE(player.currentIndex(), 1);
    }
};

QTEST_GUILESS_MAIN(ControllerTest)
#include "test_controller.moc"
