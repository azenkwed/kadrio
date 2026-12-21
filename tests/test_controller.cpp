#include "PlayerController.h"

#include <QTemporaryDir>
#include <QVideoFrame>
#include <QVideoSink>
#include <QtTest>

class FakeAudio final : public AudioOutput
{
public:
    QAudioFormat configure() override
    {
        QAudioFormat format;
        format.setSampleRate(48000);
        format.setChannelCount(2);
        format.setSampleFormat(QAudioFormat::Int16);
        return format;
    }

    qint64 write(const char *data, int bytes) override
    {
        ++writes;
        const int count = std::min(bytes, limit);
        pcm.append(data, count);
        return count;
    }

    qint64 processedUs() const override { return processed; }
    bool drained() const override { return empty; }
    bool failed() const override { return disconnected; }
    void setPaused(bool value) override { paused = value; }
    void setVolume(qreal value) override { volume = value; }
    void reset() override
    {
        ++resets;
        pcm.clear();
        processed = 0;
        paused = empty = false;
    }

    QByteArray pcm;
    qint64 processed = 0;
    int writes = 0, resets = 0, limit = 8192;
    bool paused = false, empty = false, disconnected = false;
    qreal volume = 0;
};

class ControllerTest : public QObject
{
    Q_OBJECT

private slots:
    void pausedSeekAndReplay()
    {
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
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

    void pausedSeekStaysSilentAndNewestFrameWins()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        QVideoSink video;
        player.setVideoSink(&video);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"))});
        QTRY_VERIFY(player.playing());
        QCOMPARE(video.videoFrame().startTime(), 0);
        QTRY_VERIFY(audio->pcm.size() >= 175 * 48 * 4);
        audio->processed = 175000;
        QTRY_COMPARE(video.videoFrame().startTime(), 160000);
        QCOMPARE(player.positionMs(), 175);
        QTest::qWait(125);
        QCOMPARE(player.positionMs(), 175);

        player.togglePlayback();
        QVERIFY(audio->paused);
        const auto writes = audio->writes;
        player.seek(920);
        player.seek(100);
        player.seek(535);
        QVERIFY(audio->pcm.isEmpty());
        QTRY_COMPARE(video.videoFrame().startTime(), 520000);
        QCOMPARE(video.videoFrame().endTime(), 560000);
        QTest::qWait(125);
        QCOMPARE(audio->writes, writes);
        QCOMPARE(player.positionMs(), 535);
        QCOMPARE(video.videoFrame().startTime(), 520000);
        QVERIFY(!player.playing());

        player.togglePlayback();
        QTRY_COMPARE(audio->pcm.size(), 35760 * 4);
        QVERIFY(!audio->paused);
        audio->processed = 200000;
        QTRY_COMPARE(video.videoFrame().startTime(), 720000);
        QCOMPARE(player.positionMs(), 735);
        player.stop();
        QCOMPARE(player.positionMs(), 0);
        QVERIFY(audio->pcm.isEmpty());
        QVERIFY(!video.videoFrame().isValid());
        player.togglePlayback();
        QTRY_VERIFY(video.videoFrame().isValid());
        QCOMPARE(video.videoFrame().startTime(), 0);
    }

    void waitsForDeviceDrainAndAdvancesOnce()
    {
        auto *audio = new FakeAudio;
        audio->limit = 1101; // Partial writes cross both sample and ring boundaries.
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tone.wav")),
                          QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"))});
        QTRY_COMPARE(audio->pcm.size(), 12000 * 4);
        audio->processed = 250000;
        QTRY_COMPARE(player.positionMs(), 250);
        QCOMPARE(player.currentIndex(), 0);
        QVERIFY(player.playing());
        audio->empty = true;
        QTRY_COMPARE(player.currentIndex(), 1);
        QTRY_VERIFY(player.playing());
        QCOMPARE(player.positionMs(), 0);
        QVERIFY(!audio->empty);
    }

    void deviceFailureOffersSilentPlayback()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        player.setVolume(0.35);
        QCOMPARE(audio->volume, 0.35);
        player.setMuted(true);
        QCOMPARE(audio->volume, 0.);
        player.setVolume(0.4);
        QCOMPARE(audio->volume, 0.);
        player.setMuted(false);
        QCOMPARE(audio->volume, 0.4);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tone.wav"))});
        QTRY_VERIFY(player.playing());
        audio->disconnected = true;
        QTRY_VERIFY(player.audioUnavailable());
        QVERIFY(!player.playing());
        const auto writes = audio->writes;
        player.playSilently();
        QVERIFY(player.playing());
        QTRY_VERIFY(!player.playing());
        QCOMPARE(audio->writes, writes);
        QVERIFY(player.error().isEmpty());
        QCOMPARE(player.positionMs(), 250);
    }

    void stopDuringDecodeDiscardsPendingOutput()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        QVideoSink video;
        player.setVideoSink(&video);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"))});
        QTRY_VERIFY(player.playing());
        player.togglePlayback();
        for (int i = 0; i < 100; ++i) {
            player.seek(i * 10);
        }
        player.stop();
        const int writes = audio->writes;
        QTest::qWait(150);
        QCOMPARE(audio->writes, writes);
        QCOMPARE(player.positionMs(), 0);
        QVERIFY(!video.videoFrame().isValid());
        QVERIFY(!player.playing());
        QVERIFY(player.error().isEmpty());
    }

    void rejectsRemoteUrlsAndDirectories()
    {
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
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
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "corrupt.mp4"))});
        QTRY_VERIFY(!player.opening());
        QVERIFY(player.error().contains("corrupt.mp4"));
        QVERIFY(!player.playing());
        QVERIFY(!player.hasVideo());
        player.playDemo();
        QVERIFY(player.playing());
        QVERIFY(player.error().isEmpty());
    }

    void audioOnlyMediaHasNoVideo()
    {
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tone.wav"))});
        QTRY_VERIFY(!player.opening());
        QVERIFY2(player.error().isEmpty(), qPrintable(player.error()));
        QCOMPARE(player.durationMs(), 250);
        QVERIFY(player.details().contains("8000 Hz"));
        QVERIFY(!player.hasVideo());
    }

    void playlistCannotOpenAnotherFile()
    {
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "external.ffconcat"))});
        QTRY_VERIFY(!player.opening());
        QVERIFY(!player.error().isEmpty());
        QVERIFY(!player.hasVideo());
    }

    void lateInspectionCannotReplaceNewSelection()
    {
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"))});
        QVERIFY(player.opening());
        player.playDemo();
        QTRY_VERIFY(player.positionMs() > 0);
        QCOMPARE(player.currentIndex(), 1);
        QCOMPARE(player.durationMs(), 90000);
        QVERIFY(!player.hasVideo());
    }

    void opensLocalFilesAndAdvancesOnlyOnce()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString copy = directory.filePath(QStringLiteral("-test clip ü.mp4"));
        const QString source = QStringLiteral(FIXTURE_DIR "av.mp4");
        QVERIFY(QFile::copy(source, copy));
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        QVideoSink video;
        player.setVideoSink(&video);
        player.openFiles({QUrl::fromLocalFile(copy), QUrl::fromLocalFile(source)});
        QTRY_VERIFY(!player.opening());
        QVERIFY2(player.error().isEmpty(), qPrintable(player.error()));
        QCOMPARE(video.videoFrame().size(), QSize(128, 72));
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
