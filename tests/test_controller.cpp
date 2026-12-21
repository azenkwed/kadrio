#include "PlayerController.h"

#include <QTemporaryDir>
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

    void corruptMediaCanBeReplaced()
    {
        PlayerController player;
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "corrupt.mp4"))});
        QTRY_VERIFY(!player.opening());
        QVERIFY(player.error().contains("corrupt.mp4"));
        QVERIFY(!player.playing());
        QVERIFY(!player.hasPoster());
        player.playDemo();
        QVERIFY(player.playing());
        QVERIFY(player.error().isEmpty());
    }

    void audioOnlyMediaHasNoPoster()
    {
        PlayerController player;
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tone.wav"))});
        QTRY_VERIFY(!player.opening());
        QVERIFY2(player.error().isEmpty(), qPrintable(player.error()));
        QCOMPARE(player.durationMs(), 250);
        QVERIFY(player.details().contains("8000 Hz"));
        QVERIFY(!player.hasPoster());
    }

    void playlistCannotOpenAnotherFile()
    {
        PlayerController player;
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "external.ffconcat"))});
        QTRY_VERIFY(!player.opening());
        QVERIFY(!player.error().isEmpty());
        QVERIFY(!player.hasPoster());
    }

    void latePreviewCannotReplaceNewSelection()
    {
        PlayerController player;
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"))});
        QVERIFY(player.opening());
        player.playDemo();
        QTRY_VERIFY(player.positionMs() > 0);
        QCOMPARE(player.currentIndex(), 1);
        QCOMPARE(player.durationMs(), 90000);
        QVERIFY(!player.hasPoster());
    }

    void opensLocalFilesAndAdvancesOnlyOnce()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString copy = directory.filePath(QStringLiteral("-test clip ü.mp4"));
        const QString source = QStringLiteral(FIXTURE_DIR "av.mp4");
        QVERIFY(QFile::copy(source, copy));
        PlayerController player;
        player.openFiles({QUrl::fromLocalFile(copy), QUrl::fromLocalFile(source)});
        QTRY_VERIFY(!player.opening());
        QVERIFY2(player.error().isEmpty(), qPrintable(player.error()));
        QCOMPARE(player.poster().size(), QSize(128, 72));
        QCOMPARE(player.durationMs(), 1280);
        QVERIFY(player.details().contains("H264"));
        QVERIFY(player.details().contains("AAC"));
        QCOMPARE(player.playlist().size(), 2);
        QCOMPARE(player.currentIndex(), 0);
        QVERIFY(player.playing());
        player.seek(player.durationMs());
        QTRY_COMPARE(player.currentIndex(), 1);
        QTRY_VERIFY(player.playing());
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
