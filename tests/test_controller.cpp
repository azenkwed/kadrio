#include "PlayerController.h"
#include "ShortcutKeys.h"
#include "VideoStall.h"

#include <cmath>
#include <cstring>

#include <QTemporaryDir>
#include <QProcess>
#include <QThreadPool>
#include <QVideoFrame>
#include <QVideoSink>
#include <QtTest>

class FakeAudio final : public AudioOutput
{
public:
    QList<Device> outputs{{"speakers", "Speakers", true}, {"phones", "Headphones", false}};
    QByteArray activeId;
    QList<Device> devices() const override { return outputs; }
    QAudioFormat configure(const QByteArray &id, double, bool surround) override
    {
        activeId = id;
        if (id.isEmpty()) {
            return {};
        }
        QAudioFormat format;
        format.setSampleRate(rate);
        format.setChannelCount(surround ? channels : 2);
        format.setSampleFormat(sampleFormat);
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

    QAudioFormat::SampleFormat sampleFormat = QAudioFormat::Int16;
    QByteArray pcm;
    qint64 processed = 0;
    int writes = 0, resets = 0, limit = 8192;
    int rate = 48000, channels = 2;
    bool paused = false, empty = false, disconnected = false;
    qreal volume = 0;
};

class ControllerTest : public QObject
{
    Q_OBJECT

private slots:
    void videoStallRequiresContinuousAudioProgress()
    {
        VideoStall stall;
        QVERIFY(!stall.observe(1000000, 9000000, true, false, 0, false));
        QVERIFY(!stall.observe(5000000, 9000000, true, false, 0, false));
        QVERIFY(!stall.observe(10000000, 9000000, true, false, 0, false));
        QVERIFY(!stall.observe(10000000, 9000000, true, false, 0, false));
        QVERIFY(!stall.observe(13000000, 9000000, false, false, 0, false));
        QVERIFY(!stall.observe(14000000, 9000000, true, false, 0, false));
        QVERIFY(!stall.observe(17000000, 9000000, true, false, 1, false));
        QVERIFY(!stall.observe(18000000, 9000000, true, false, 0, false));
        QVERIFY(!stall.observe(21000000, 9000000, true, false, 0, true));
        QVERIFY(!stall.observe(22000000, 9000000, true, false, 0, false));
        QVERIFY(!stall.observe(24999999, 9000000, true, false, 0, false));
        QVERIFY(stall.observe(25000000, 9000000, true, false, 0, false));
        QVERIFY(!stall.observe(26000000, 9000000, true, true, 0, false));
    }

    void softwareOnlyCodecPlaysWithAccelerationEnabled()
    {
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        QVideoSink video;
        player.setVideoSink(&video);
        player.setHardwareDecoding(true);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "formats/software.mkv"))});
        QTRY_VERIFY(player.playing());
        QCOMPARE(player.videoDecoder(), "Software");
        player.togglePlayback();
        player.seek(535);
        QTRY_COMPARE(video.videoFrame().startTime(), 520000);
        const auto image = video.videoFrame().toImage();
        QCOMPARE(image.size(), QSize(1280, 720));
        QVERIFY(image.pixelColor(640, 360).blue() > 200);
        QVERIFY(player.hardwareDecoding());
    }

    void hdDecoderSwitchKeepsPositionAndOldFramesReadable()
    {
        QTemporaryDir directory;
        const auto settings = directory.filePath("player.ini");
        QVideoFrame retained;
        {
            PlayerController player(std::make_unique<FakeAudio>(), nullptr);
            player.loadSettings(settings);
            QVideoSink video;
            player.setVideoSink(&video);
            QVERIFY(player.hardwareDecoding());
            player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "hd.mp4"))});
            QTRY_VERIFY(player.playing());
            player.togglePlayback();
            player.seek(535);
            QTRY_COMPARE(video.videoFrame().startTime(), 520000);
            QVERIFY(!player.videoDecoder().isEmpty());
            retained = video.videoFrame();
            QCOMPARE(retained.size(), QSize(1280, 720));
            player.setHardwareDecoding(false);
            QTRY_VERIFY(player.canStep());
            QVERIFY(player.paused());
            QCOMPARE(player.positionMs(), 535);
            QCOMPARE(player.videoDecoder(), "Software");
            QCOMPARE(video.videoFrame().pixelFormat(), QVideoFrameFormat::Format_YUV420P);
            QCOMPARE(video.videoFrame().startTime(), 520000);
            QCOMPARE(video.videoFrame().endTime(), 560000);
            player.stop();
        }
        PlayerController restored(std::make_unique<FakeAudio>(), nullptr);
        restored.loadSettings(settings);
        QVERIFY(!restored.hardwareDecoding());
        QVERIFY(retained.map(QVideoFrame::ReadOnly));
        QVERIFY(retained.bytesPerLine(0) >= 1280);
        QVERIFY(retained.bits(0));
        retained.unmap();
        const auto image = retained.toImage();
        QVERIFY(!image.isNull());
        const auto color = image.pixelColor(640, 360);
        QVERIFY(color.red() > 200 && color.blue() < 60 && color.green() < 60);
    }

    void speedScalesAudioClockAndPausedChangesStaySilent()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        QVideoSink video;
        player.setVideoSink(&video);
        player.setSpeed(2.0);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"))});
        QTRY_VERIFY(player.playing());
        player.subtitles()->openFile(QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "captions.srt")));
        QTRY_VERIFY(player.subtitles()->enabled());
        QTRY_VERIFY(audio->pcm.size() >= 4800 * 4);
        audio->processed = 100000;
        QTRY_COMPARE(player.positionMs(), 200);
        // A 200 ms clock jump exceeds the bounded video queue. Wait for
        // the decoder to refill it and present the newest due picture.
        QTRY_COMPARE(video.videoFrame().startTime(), 200000);
        QVERIFY(!player.subtitles()->text().isEmpty());
        player.togglePlayback();
        const auto writes = audio->writes;
        player.setSpeed(0.5);
        QTRY_COMPARE(video.videoFrame().startTime(), 200000);
        QCOMPARE(audio->writes, writes);
        QCOMPARE(player.positionMs(), 200);
        player.togglePlayback();
        QTRY_VERIFY(audio->pcm.size() >= 9600 * 4);
        audio->processed = 200000;
        QTRY_COMPARE(player.positionMs(), 300);
        QTRY_COMPARE(video.videoFrame().startTime(), 280000);
        player.setSpeed(1);
        QTRY_COMPARE(video.videoFrame().startTime(), 280000);
        QCOMPARE(player.positionMs(), 300);
    }

    void speedChangesNumberOfOutputSamples()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        player.setSpeed(2);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tone.wav"))});
        QTRY_COMPARE(audio->pcm.size(), 6000 * 4);
        player.setSpeed(0.5);
        QTRY_COMPARE(audio->pcm.size(), 24000 * 4);
    }

    void frameStepsPausePlaybackAndRespectVariableTimestamps()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        QVideoSink video;
        player.setVideoSink(&video);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"))});
        QTRY_VERIFY(player.canStep());
        const auto writes = audio->writes;
        player.stepFrame(1);
        QTRY_COMPARE(video.videoFrame().startTime(), 40000);
        QVERIFY(player.paused());
        player.stepFrame(-1);
        QTRY_COMPARE(video.videoFrame().startTime(), 0);
        QCOMPARE(player.positionMs(), 0);
        QCOMPARE(audio->writes, writes);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "rotated-vfr.mp4"))});
        QTRY_VERIFY(player.playing());
        player.togglePlayback();
        player.seek(350);
        QTRY_VERIFY(player.canStep());
        player.stepFrame(1);
        QTRY_COMPARE(video.videoFrame().startTime(), 400000);
        player.stepFrame(-1);
        QTRY_COMPARE(video.videoFrame().startTime(), 100000);
        QCOMPARE(player.positionMs(), 100);
        QVERIFY(player.paused());
    }

    void repeatOneAndAllRestartAtBeginning()
    {
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        const auto clip = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"));
        player.openFiles({clip, clip});
        QTRY_VERIFY(player.playing());
        player.setRepeatMode(PlayerController::RepeatOne);
        player.seek(player.durationMs());
        QTRY_VERIFY(player.canStep());
        QCOMPARE(player.currentIndex(), 0);
        QCOMPARE(player.positionMs(), 0);
        QVERIFY(player.playing());
        player.next();
        QTRY_VERIFY(player.playing());
        QCOMPARE(player.currentIndex(), 1);
        player.setRepeatMode(PlayerController::RepeatAll);
        player.seek(player.durationMs());
        QTRY_VERIFY(player.playing());
        QCOMPARE(player.currentIndex(), 0);
        player.previous();
        QTRY_VERIFY(player.playing());
        QCOMPARE(player.currentIndex(), 1);
        player.setRepeatMode(PlayerController::RepeatOff);
        player.seek(player.durationMs());
        QVERIFY(player.ended());
    }

    void shuffleVisitsEachCopyAndRetracesPrevious()
    {
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        const auto clip = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"));
        const auto tone = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tone.wav"));
        player.enqueueFiles({clip, tone, clip, tone});
        player.setShuffle(true);
        QVERIFY(!player.hasPrevious());
        player.moveItem(0, 3);
        player.removeItem(1);
        player.enqueueFiles({clip});
        const auto order = player.playlist();
        QList<int> visited{player.currentIndex()};
        while (player.hasNext()) {
            player.next();
            QVERIFY(!visited.contains(player.currentIndex()));
            visited.append(player.currentIndex());
        }
        QCOMPARE(visited.size(), order.size());
        QCOMPARE(player.playlist(), order);
        player.previous();
        QCOMPARE(player.currentIndex(), visited[2]);
        player.next();
        QCOMPARE(player.currentIndex(), visited[3]);
        player.setRepeatMode(PlayerController::RepeatAll);
        player.next();
        QCOMPARE(player.currentIndex(), visited.first());
        player.setShuffle(false);
        QCOMPARE(player.playlist(), order);
    }

    void resumeAndAudioPreferencesSurviveRestart()
    {
        QTemporaryDir directory;
        const auto settings = directory.filePath("player.ini");
        const auto clip = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"));
        {
            PlayerController player(std::make_unique<FakeAudio>(), nullptr);
            player.loadSettings(settings);
            player.setVolume(1.75);
            player.setMuted(true);
            player.selectAudioDevice(2);
            player.setAudioDelayMs(-50);
            player.openFiles({clip});
            QTRY_VERIFY(player.playing());
            player.togglePlayback();
            player.seek(535);
        }
        {
            PlayerController player(std::make_unique<FakeAudio>(), nullptr);
            player.loadSettings(settings);
            QCOMPARE(player.volume(), 1.75);
            QVERIFY(player.muted());
            QCOMPARE(player.audioDeviceIndex(), 2);
            QCOMPARE(player.audioDelayMs(), -50);
            QCOMPARE(player.library()->recentFiles().size(), 1);
            player.openRecent(player.library()->recentFiles().first());
            QTRY_VERIFY(player.playing());
            QCOMPARE(player.positionMs(), 535);
            QCOMPARE(player.library()->recentFiles().size(), 1);
            player.stop();
        }
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.loadSettings(settings);
        player.openFiles({clip});
        QTRY_VERIFY(player.playing());
        QCOMPARE(player.positionMs(), 0);
    }

    void savedPlaylistsKeepOrderAndSurviveClearingHistory()
    {
        QTemporaryDir directory;
        const auto settings = directory.filePath("player.ini");
        const auto clip = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"));
        const auto tone = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tone.wav"));
        {
            PlayerController player(std::make_unique<FakeAudio>(), nullptr);
            player.loadSettings(settings);
            player.openFiles({clip, tone, clip});
            QTRY_VERIFY(player.playing());
            player.moveItem(1, 0);
            QVERIFY(player.savePlaylist("Mix"));
            QVERIFY(!player.savePlaylist(" Mix "));
            player.seek(500);
            player.library()->clearHistory();
        }
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.loadSettings(settings);
        QVERIFY(player.library()->recentFiles().isEmpty());
        player.addPlaylist("Mix");
        QCOMPARE(player.playlist(), QStringList({"tone.wav", "av.mp4", "av.mp4"}));
        QVERIFY(!player.playing());
        player.select(1);
        QTRY_VERIFY(player.playing());
        QCOMPARE(player.positionMs(), 0);
        player.library()->remove("Mix");
        QVERIFY(player.library()->names().isEmpty());
        QCOMPARE(player.playlist().size(), 3);
    }

    void interfaceLanguageFollowsSystemUnlessOverridden()
    {
        QCOMPARE(PlayerLibrary::resolveLanguage("system", "sv-SE"), "en");
        QCOMPARE(PlayerLibrary::resolveLanguage("system", "fr-CA"), "fr");
        QCOMPARE(PlayerLibrary::resolveLanguage("system", "de-AT"), "de");
        QCOMPARE(PlayerLibrary::resolveLanguage("system", "es-MX"), "es");
        QCOMPARE(PlayerLibrary::resolveLanguage("system", "pt_BR"), "pt");
        QCOMPARE(PlayerLibrary::resolveLanguage("system", "zh-Hans-CN"), "zh_CN");
        QCOMPARE(PlayerLibrary::resolveLanguage("system", "zh-Hant-HK"), "zh_HK");
        QCOMPARE(PlayerLibrary::resolveLanguage("system", "yue-Hant"), "zh_HK");
        QCOMPARE(PlayerLibrary::resolveLanguage("nl", "es-MX"), "nl");
        QCOMPARE(PlayerLibrary::resolveLanguage("en", "ja-JP"), "en");
    }

    void preferencesSurviveRestartAndRejectInvalidValues()
    {
        QTemporaryDir directory;
        const auto settings = directory.filePath("player.ini");
        const auto folder = directory.filePath("Exports 2026");
        {
            PlayerLibrary library;
            library.load(settings);
            QCOMPARE(library.options().value("language").toString(), "system");
            library.setOptions({{"language", "en"}, {"theme", "missing"}, {"clipSeconds", 7},
                                {"clipShape", 90}, {"audioMode", "custom"}, {"audioPath", "relative"},
                                {"gifMode", "custom"}, {"gifPath", folder}});
        }
        PlayerLibrary restored;
        restored.load(settings);
        const auto options = restored.options();
        QCOMPARE(restored.uiLanguage(), "en");
        QCOMPARE(options.value("language").toString(), "en");
        QCOMPARE(options.value("theme").toString(), "kadrio-dark");
        QCOMPARE(options.value("clipSeconds").toInt(), 7);
        QVERIFY(!options.contains("clipShape"));
        QVERIFY(!options.contains("audioMode"));
        QCOMPARE(options.value("gifMode").toString(), "custom");
        QCOMPARE(options.value("gifPath").toString(), folder);
        QCOMPARE(restored.fileUrl(folder, "movie.gif").toLocalFile(), folder + "/movie.gif");
    }

    void shortcutOverridesSurviveRestartAndRejectCollisions()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto path = folder.filePath("player.ini");
        const QVariantMap overrides{{"mute", "Space"}, {"play", "M"}, {"fullscreen", ""}};
        {
            PlayerLibrary library;
            library.load(path);
            library.setOptions({{"shortcuts", overrides}});
        }
        PlayerLibrary restored;
        restored.load(path);
        QCOMPARE(restored.options().value("shortcuts").toMap(), overrides);
        for (const QString &invalid : QStringList{"m", "Esc", "Tab", "Alt+Up", "Ctrl+K, Ctrl+C", "invalid"}) {
            restored.setOptions({{"shortcuts", QVariantMap{{"play", invalid}}}});
            QVERIFY(restored.options().value("shortcuts").toMap().isEmpty());
        }
        ShortcutKeys keys;
#ifdef Q_OS_MACOS
        QVERIFY(keys.capture(Qt::Key_Q, Qt::ControlModifier).isEmpty());
        const QVariantMap retained{{"mute", "Ctrl+K"}};
        QCOMPARE(ShortcutKeys::validated({{"play", "Ctrl+Q"}, {"mute", "Ctrl+K"}}), retained);
#endif
        QCOMPARE(keys.capture(Qt::Key_K, Qt::ControlModifier), "Ctrl+K");
        QVERIFY(keys.capture(Qt::Key_Down, Qt::AltModifier).isEmpty());
    }

    void interfaceScaleValidatesAndSurvivesRestart()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto settings = folder.filePath("player.ini");
        for (int scale : {74, 75, 100, 125, 200, 201}) {
            {
                PlayerLibrary library;
                library.load(settings);
                library.setOptions({{"interfaceScale", scale}});
            }
            PlayerLibrary restored;
            restored.load(settings);
            QCOMPARE(restored.options().value("interfaceScale", 100).toInt(),
                     scale < 75 || scale > 200 ? 100 : scale);
        }
    }

    void appearanceChoiceSurvivesRestart()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto settings = folder.filePath("player.ini");
        for (const QString &theme : QStringList{"kadrio-light", "system", "kadrio-dark",
                                                "midnight-black", "ocean-blue", "high-contrast"}) {
            {
                PlayerLibrary library;
                library.load(settings);
                library.setOptions({{"theme", theme}, {"language", "fr"}});
            }
            PlayerLibrary restored;
            restored.load(settings);
            QCOMPARE(restored.options().value("theme").toString(), theme);
            QCOMPARE(restored.uiLanguage(), "fr");
        }
    }

    void historyOptionsAreIndependent()
    {
        QTemporaryDir directory;
        const auto settings = directory.filePath("player.ini");
        {
            PlayerLibrary library;
            library.load(settings);
            for (int i = 0; i < 12; ++i) {
                library.opened(QString::number(i));
            }
            QCOMPARE(library.recentFiles().size(), 10);
            QCOMPARE(library.recentFiles().first(), "11");
            library.setRecentEnabled(false);
            library.opened("movie");
            library.remember(500, 1000);
            QVERIFY(library.recentFiles().isEmpty());
            QCOMPARE(library.resumePosition("movie", 1000), 500);
            QCOMPARE(library.resumePosition("movie", 2000), 0);
            library.setResumeEnabled(false);
        }
        PlayerLibrary library;
        library.load(settings);
        QVERIFY(!library.recentEnabled());
        QVERIFY(!library.resumeEnabled());
        library.setResumeEnabled(true);
        QCOMPARE(library.resumePosition("movie", 1000), 0);
    }

    void subtitleDelayUpdatesPausedCuesAndAppearancePersists()
    {
        QTemporaryDir directory;
        const auto path = directory.filePath("player.ini");
        {
            PlayerController player(std::make_unique<FakeAudio>(), nullptr);
            player.loadSettings(path);
            auto *subs = player.subtitles();
            subs->setMedia(QStringLiteral(FIXTURE_DIR "av.mp4"), {});
            subs->openFile(QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "captions.srt")));
            QTRY_VERIFY(subs->enabled());
            subs->update(200000);
            QVERIFY(!subs->text().isEmpty());
            subs->setDelayMs(101);
            QVERIFY(subs->text().isEmpty());
            subs->setDelayMs(100);
            QVERIFY(!subs->text().isEmpty());
            subs->setDelayMs(-300);
            QVERIFY(subs->text().isEmpty());
            subs->update(-1);
            QVERIFY(subs->text().isEmpty());
            subs->setSizePercent(150);
            subs->setStyle(2);
            subs->reset();
            QCOMPARE(subs->delayMs(), 0);
        }
        PlayerController restored(std::make_unique<FakeAudio>(), nullptr);
        restored.loadSettings(path);
        QCOMPARE(restored.subtitles()->sizePercent(), 150);
        QCOMPARE(restored.subtitles()->style(), 2);
    }

    void dvdAndDvbTracksRenderAndExpire()
    {
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "disc-subs.mkv"))});
        QTRY_VERIFY(player.playing());
        player.togglePlayback();
        auto *subs = player.subtitles();
        QCOMPARE(subs->tracks().size(), 2);
        for (int track : {1, 2}) {
            subs->select(track);
            QTRY_VERIFY(!subs->loading());
            QCOMPARE(subs->index(), track);
            QImage frame;
            subs->update(300000);
            QVERIFY(subs->render({320, 180}, frame));
            QVERIFY2(frame.pixelColor(160, 155).alpha() > 0, qPrintable(subs->name()));
            subs->update(800000);
            subs->render({320, 180}, frame);
            QCOMPARE(frame.pixelColor(160, 155).alpha(), 0);
        }
    }

    void renderedSubtitlesFollowTimingAnimationAndBackwardSeeks()
    {
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "graphics.mkv"))});
        QTRY_VERIFY(player.playing());
        player.togglePlayback();
        auto *subs = player.subtitles();
        QCOMPARE(subs->tracks().size(), 2);
        QSignalSpy errors(subs, &Subtitles::error);
        for (bool embedded : {false, true}) {
            if (embedded) {
                subs->select(1);
            } else {
                subs->openFile(QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "bar.sup")));
            }
            QTRY_VERIFY(!subs->loading());
            QCOMPARE(errors.count(), 0);
            QVERIFY(subs->graphical());
            QImage frame;
            const QSize size(320, 180);
            subs->update(300000);
            QVERIFY(subs->render(size, frame));
            QCOMPARE(frame.pixelColor(160, 155).alpha(), 255);
            QCOMPARE(frame.pixelColor(10, 10).alpha(), 0);
            subs->update(800000);
            QVERIFY(subs->render(size, frame));
            QCOMPARE(frame.pixelColor(160, 155).alpha(), 0);
            subs->update(300000);
            QVERIFY(subs->render(size, frame));
            QCOMPARE(frame.pixelColor(160, 155).alpha(), 255);
            if (embedded) {
                subs->select(2);
            } else {
                subs->openFile(QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "styled.ass")));
            }
            QTRY_VERIFY(!subs->loading());
            QCOMPARE(errors.count(), 0);
            QVERIFY(subs->graphical());
            subs->update(100000);
            QVERIFY(subs->render(size, frame));
            QCOMPARE(frame.pixelColor(25, 30), QColor(Qt::red));
            subs->update(900000);
            QVERIFY(subs->render(size, frame));
            QCOMPARE(frame.pixelColor(25, 30).alpha(), 0);
            QCOMPARE(frame.pixelColor(100, 30), QColor(Qt::red));
            subs->setEnabled(false);
            QVERIFY(subs->render(size, frame));
            QVERIFY(frame.isNull());
        }
    }

    void subtitleTimingAndReplacement()
    {
        Subtitles subtitles;
        subtitles.setMedia(QStringLiteral(FIXTURE_DIR "av.mp4"), {});
        subtitles.openFile(QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "captions.srt")));
        QTRY_VERIFY(!subtitles.loading());
        QVERIFY(subtitles.enabled());
        subtitles.update(99999);
        QVERIFY(subtitles.text().isEmpty());
        subtitles.update(100000);
        QCOMPARE(subtitles.text(), QString::fromUtf8("Hello\nZürich"));
        subtitles.update(500000);
        QVERIFY(subtitles.text().isEmpty());
        subtitles.update(900000);
        QCOMPARE(subtitles.text(), "Second cue");
        subtitles.setEnabled(false);
        QVERIFY(subtitles.text().isEmpty());
        subtitles.setEnabled(true);
        QCOMPARE(subtitles.text(), "Second cue");

        subtitles.openFile(QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "words.vtt")));
        QTRY_VERIFY(!subtitles.loading());
        subtitles.update(400000);
        QCOMPARE(subtitles.text(), "First\nSecond");
        subtitles.update(800000);
        QCOMPARE(subtitles.text(), "Second");
        subtitles.openFile(QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "dialogue.ass")));
        QTRY_VERIFY(!subtitles.loading());
        QCOMPARE(subtitles.text(), "One,\ntwo");
        QSignalSpy errors(&subtitles, &Subtitles::error);
        subtitles.openFile(QUrl("https://example.org/captions.srt"));
        QCOMPARE(errors.count(), 1);
        subtitles.openFile(QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "missing.srt")));
        QTRY_COMPARE(errors.count(), 2);
        QCOMPARE(subtitles.text(), "One,\ntwo");
        subtitles.openFile(QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "captions.srt")));
        subtitles.reset();
        QTest::qWait(100);
        QVERIFY(subtitles.text().isEmpty());
        QVERIFY(!subtitles.enabled());
    }

    void matchingSubtitlesFollowPausedSeeks()
    {
        QTemporaryDir directory;
        const QString path = directory.filePath("clip.1.mp4");
        QVERIFY(QFile::copy(QStringLiteral(FIXTURE_DIR "av.mp4"), path));
        QVERIFY(QFile::copy(QStringLiteral(FIXTURE_DIR "captions.srt"), directory.filePath("clip.1.srt")));
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.openFiles({QUrl::fromLocalFile(path)});
        QTRY_VERIFY(player.playing());
        auto *subtitles = player.subtitles();
        QTRY_VERIFY(subtitles->enabled());
        player.togglePlayback();
        player.seek(750);
        QTRY_COMPARE(subtitles->text(), "Second cue");
        player.seek(200);
        QTRY_COMPARE(subtitles->text(), QString::fromUtf8("Hello\nZürich"));
        QVERIFY(player.paused());
        player.stop();
        QVERIFY(subtitles->text().isEmpty());
        player.playDemo();
        QVERIFY(subtitles->name().isEmpty());
    }

    void embeddedSubtitles()
    {
        for (const auto &name : {"timed.mp4", "timed.mkv"}) {
            PlayerController player(std::make_unique<FakeAudio>(), nullptr);
            player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR) + name)});
            QTRY_VERIFY(player.playing());
            player.togglePlayback();
            player.seek(750);
            auto *subtitles = player.subtitles();
            QVERIFY(!subtitles->tracks().isEmpty());
            subtitles->select(1);
            QTRY_COMPARE(subtitles->text(), "Second cue");
            if (QString(name).endsWith("mkv")) {
                subtitles->select(2);
                QTRY_COMPARE(subtitles->text(), "One,\ntwo");
            }
            QVERIFY(player.paused());
            QCOMPARE(player.positionMs(), 750);
        }
    }

    void clearPlaylistDiscardsPendingFolderResults()
    {
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.playDemo();
        player.enqueueFolder(QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR)));
        QVERIFY(player.addingFolder());
        QVERIFY(QThreadPool::globalInstance()->waitForDone(5000));
        // The scan is complete but the queued result has not been delivered.
        player.clearPlaylist();
        QCoreApplication::processEvents();
        QVERIFY(!player.addingFolder());
        QVERIFY(!player.playing());
        QVERIFY(player.playlist().isEmpty());
        QCOMPARE(player.currentIndex(), -1);
        QVERIFY(player.error().isEmpty());
    }

    void cancellingFolderKeepsPlayableRowsAndRejectsLateResults()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        for (int i = 0; i < 95; ++i)
            QVERIFY(QFile::copy(QStringLiteral(FIXTURE_DIR "av.mp4"),
                                folder.filePath(QString::number(i) + ".mp4")));
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        const auto url = QUrl::fromLocalFile(folder.path());
        int kept = 0;
        const auto connection = connect(&player, &PlayerController::folderProgressChanged, [&] {
            if (!player.addingFolder() || !player.folderCount())
                return;
            kept = player.folderCount();
            QCOMPARE(player.playlistModel()->rowCount(), kept);
            player.select(0);
            player.cancelFolderScan();
        });
        player.enqueueFolder(url);
        QTRY_VERIFY(!player.addingFolder());
        disconnect(connection);
        QVERIFY(kept > 0 && kept <= 40);
        QTRY_VERIFY(player.playing());
        QCOMPARE(player.playlistCount(), kept);
        const auto movie = player.currentName();
        QSignalSpy inserts(player.playlistModel(), &QAbstractItemModel::rowsInserted);
        QSignalSpy resets(player.playlistModel(), &QAbstractItemModel::modelReset);
        player.enqueueFolder(url);
        QTRY_VERIFY(!player.addingFolder());
        QVERIFY(inserts.count() >= 3);
        QCOMPARE(resets.count(), 0);
        QCOMPARE(player.folderCount(), 95);
        QCOMPARE(player.playlistCount(), kept + 95);
        QCOMPARE(player.currentName(), movie);
        QVERIFY(player.playing());
    }

    void clearingDuringFolderImportDiscardsPendingBatches()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        for (int i = 0; i < 81; ++i) {
            QFile file(folder.filePath(QString::number(i) + ".mkv"));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.playDemo();
        connect(&player, &PlayerController::folderProgressChanged, [&] {
            if (player.addingFolder() && player.folderCount() > 0)
                player.clearPlaylist();
        });
        player.enqueueFolder(QUrl::fromLocalFile(folder.path()));
        QTRY_VERIFY(!player.addingFolder());
        QVERIFY(player.folderCount() > 0 && player.folderCount() <= 40);
        QCOMPARE(player.playlistModel()->rowCount(), 0);
        QCOMPARE(player.currentIndex(), -1);
        QVERIFY(!player.playing());
    }

    void largeFolderPreservesEditsMadeDuringImport()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        QVERIFY(QDir(folder.path()).mkdir("Movies"));
        for (int i = 0; i < 1000; ++i) {
            QFile file(folder.filePath(QStringLiteral("Movies/%1.mkv").arg(i)));
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.playDemo();
        QString moved;
        connect(&player, &PlayerController::folderProgressChanged, [&] {
            if (moved.isEmpty() && player.folderCount() >= 2) {
                moved = player.playlist().at(2);
                player.moveItem(2, 0);
                player.removeItem(2);
            }
        });
        player.enqueueFolder(QUrl::fromLocalFile(folder.path()));
        QTRY_VERIFY_WITH_TIMEOUT(!player.addingFolder(), 10000);
        QCOMPARE(player.folderCount(), 1000);
        QCOMPARE(player.playlistCount(), 1000);
        QCOMPARE(player.playlist().first(), moved);
        QCOMPARE(player.currentIndex(), 1);
        QVERIFY(player.playing());
    }

    void folderAddsNestedMediaInPathOrderWithoutInterruptingPlayback()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        QVERIFY(QDir(folder.path()).mkdir("Disc 2"));
        const QString clip = QStringLiteral(FIXTURE_DIR "av.mp4");
        QVERIFY(QFile::copy(clip, folder.filePath("Disc 2/clip.MP4")));
        QVERIFY(QFile::copy(clip, folder.filePath("notes.txt")));
        QVERIFY(QFile::copy(QStringLiteral(FIXTURE_DIR "tone.wav"), folder.filePath("a.wav")));

        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.playDemo();
        QSignalSpy changes(&player, &PlayerController::playlistChanged);
        player.enqueueFolder(QUrl::fromLocalFile(folder.path()));
        QTRY_VERIFY(!player.addingFolder());
        QVERIFY(changes.count() >= 1);
        QCOMPARE(player.playlist().mid(1), QStringList({"a.wav", "clip.MP4"}));
        QCOMPARE(player.currentIndex(), 0);
        QVERIFY(player.playing());
        player.select(2);
        QTRY_VERIFY(player.loaded());
        QCOMPARE(player.durationMs(), 1280);
    }

    void discFolderSkipsMenusAndPlaysTitlePartsInOrder()
    {
        QTemporaryDir folder;
        QVERIFY(QDir(folder.path()).mkdir("VIDEO_TS"));
        for (auto part : {"VTS_01_2.VOB", "VTS_01_0.VOB", "VTS_01_1.VOB"})
            QVERIFY(QFile::copy(QStringLiteral(FIXTURE_DIR "av.mp4"),
                                folder.filePath(QStringLiteral("VIDEO_TS/") + part)));
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.enqueueFolder(QUrl::fromLocalFile(folder.path()), true);
        QTRY_VERIFY(!player.addingFolder());
        QCOMPARE(player.playlist(), QStringList({"VTS_01_1.VOB", "VTS_01_2.VOB"}));
        QTRY_VERIFY(player.playing());
    }

    void folderSelectsFirstItemWithoutAutoplayAndReportsEmptyFolders()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        const auto url = QUrl::fromLocalFile(folder.path());
        player.enqueueFolder(url);
        QTRY_VERIFY(!player.addingFolder());
        QVERIFY(!player.error().isEmpty());
        QCOMPARE(player.folderError(), player.error());
        QVERIFY(player.playlist().isEmpty());
        QVERIFY(QFile::copy(QStringLiteral(FIXTURE_DIR "tone.wav"), folder.filePath("tone.wav")));
        player.enqueueFolder(url);
        QVERIFY(player.folderError().isEmpty());
        QTRY_VERIFY(!player.addingFolder());
        QVERIFY(player.error().isEmpty());
        QCOMPARE(player.currentIndex(), 0);
        QVERIFY(!player.playing());
        QVERIFY(!player.opening());
        player.enqueueFolder(QUrl("https://example.org/music"));
        QTRY_VERIFY(!player.addingFolder());
        QVERIFY(!player.error().isEmpty());
        QCOMPARE(player.playlist().size(), 1);
    }

    void playlistFiltersAndSortingPreserveThePlayingCopy()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        const auto clip = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"));
        const auto tone = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tone.wav"));
        player.enqueueFiles({tone, clip, clip});
        player.select(2);
        QTRY_VERIFY(player.playing());
        player.togglePlayback();
        const int resets = audio->resets;
        const auto original = player.playlist();
        player.filterPlaylist("MP4", "video");
        QCOMPARE(player.playlistModel()->rowCount(), 2);
        QCOMPARE(player.visiblePlaylistRow(2), 1);
        QCOMPARE(player.visiblePlaylistRow(0), -1);
        player.sortPlaylist(false);
        QCOMPARE(player.playlist(), original);
        player.filterPlaylist(".*", "");
        QCOMPARE(player.playlistModel()->rowCount(), 0);
        player.filterPlaylist("", "audio");
        player.enqueueFiles({tone});
        QCOMPARE(player.playlistModel()->rowCount(), 2);
        QCOMPARE(player.visiblePlaylistRow(3), 1);
        player.filterPlaylist("", "");
        player.sortPlaylist(false);
        QCOMPARE(player.playlist(), QStringList({"av.mp4", "av.mp4", "tone.wav", "tone.wav"}));
        QCOMPARE(player.currentIndex(), 1);
        player.sortPlaylist(true);
        QCOMPARE(player.currentIndex(), 3);
        QVERIFY(player.paused());
        QCOMPARE(audio->resets, resets);
    }

    void bookmarksPersistJumpAndDeleteForEachMovie()
    {
        QTemporaryDir directory;
        const auto settings = directory.filePath("player.ini");
        const auto clip = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "long-seek.mp4"));
        {
            PlayerController player(std::make_unique<FakeAudio>(), nullptr);
            player.loadSettings(settings);
            player.openFiles({clip});
            QTRY_VERIFY(player.playing());
            player.togglePlayback();
            player.seek(8000);
            QVERIFY(player.addBookmark());
            QVERIFY(!player.addBookmark());
            player.library()->clearHistory();
            player.seek(4000);
            QVERIFY(player.addBookmark("Scene"));
            QCOMPARE(player.library()->bookmarks().size(), 2);
            QCOMPARE(player.library()->bookmarks().first().toMap().value("name").toString(), "Scene");
            player.seek(9000);
            player.jumpToBookmark(0);
            QCOMPARE(player.positionMs(), 4000);
            QVERIFY(player.paused());
            player.removeBookmark(1);
            QCOMPARE(player.library()->bookmarks().size(), 1);
            player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"))});
            QTRY_VERIFY(player.playing());
            QVERIFY(player.library()->bookmarks().isEmpty());
        }
        PlayerController restored(std::make_unique<FakeAudio>(), nullptr);
        restored.loadSettings(settings);
        restored.openFiles({clip});
        QTRY_VERIFY(restored.playing());
        QCOMPARE(restored.library()->bookmarks().size(), 1);
        QCOMPARE(restored.library()->bookmarks().first().toMap().value("position").toLongLong(), 4000);
    }

    void queueEditsKeepThePlayingCopyAndFollowTheNewOrder()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        const auto clip = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"));
        const auto tone = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tone.wav"));
        player.openFiles({clip, clip});
        player.moveItem(0, 1);
        QTRY_VERIFY(player.playing());
        QCOMPARE(player.currentIndex(), 1);
        QTRY_VERIFY(audio->pcm.size() >= 48000);
        audio->processed = 200000;
        QTRY_COMPARE(player.positionMs(), 200);
        const int resets = audio->resets;
        player.enqueueFiles({tone});
        player.moveItem(0, 2);
        QCOMPARE(player.currentIndex(), 0);
        QCOMPARE(player.playlist(), QStringList({"av.mp4", "tone.wav", "av.mp4"}));
        player.removeItem(2);
        player.moveItem(-1, 0);
        player.removeItem(2);
        QCOMPARE(player.playlist().size(), 2);
        QCOMPARE(player.positionMs(), 200);
        QCOMPARE(audio->resets, resets);
        QVERIFY(player.playing());
        player.seek(player.durationMs());
        QTRY_VERIFY(player.playing());
        QCOMPARE(player.currentIndex(), 1);
        QCOMPARE(player.durationMs(), 250);
        player.removeItem(0);
        QCOMPARE(player.currentIndex(), 0);
        QVERIFY(player.playing());
        player.removeItem(0);
        QCOMPARE(player.currentIndex(), -1);
        QCOMPARE(player.durationMs(), 0);
        QVERIFY(!player.loaded());
        QVERIFY(!player.playing());
        QVERIFY(player.fileDetails().isEmpty());
        QVERIFY(audio->pcm.isEmpty());
    }

    void removalCancelsAnOpenAndRespectsPause()
    {
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        const auto bad = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "corrupt.mp4"));
        const auto tone = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tone.wav"));
        player.enqueueFiles({bad, tone, bad});
        QCOMPARE(player.currentIndex(), 0);
        QVERIFY(!player.opening());
        player.togglePlayback();
        QVERIFY(player.opening());
        player.removeItem(0);
        QTRY_VERIFY(player.playing());
        QCOMPARE(player.durationMs(), 250);
        QVERIFY(player.error().isEmpty());
        player.togglePlayback();
        player.removeItem(0);
        QCOMPARE(player.currentIndex(), 0);
        QVERIFY(!player.playing());
        QVERIFY(!player.opening());
        QVERIFY(!player.loaded());
        player.togglePlayback();
        QVERIFY(player.opening());
        player.removeItem(0);
        QTest::qWait(100);
        QCOMPARE(player.currentIndex(), -1);
        QVERIFY(player.error().isEmpty());
        QVERIFY(!player.opening());
    }

    void fileDetailsFollowConfirmedTrackSelection()
    {
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        const auto file = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tracks.mp4"));
        player.openFiles({file});
        QVERIFY(player.fileDetails().isEmpty());
        QTRY_VERIFY(player.playing());
        const auto info = player.fileDetails();
        QCOMPARE(info.value("name").toString(), "tracks.mp4");
        QCOMPARE(info.value("path").toString(), file.toLocalFile());
        QCOMPARE(info.value("durationMs").toLongLong(), 1280);
        QVERIFY(!info.value("size").toString().isEmpty());
        QVERIFY(info.value("format").toString().contains("MP4"));
        const auto tracks = info.value("tracks").toList();
        QCOMPARE(tracks.size(), 3);
        QVERIFY(tracks.at(0).toMap().value("title").toString().contains("H264"));
        QVERIFY(tracks.at(0).toMap().value("description").toString().contains("128 × 72"));
        QVERIFY(tracks.at(1).toMap().value("selected").toBool());
        QVERIFY(tracks.at(2).toMap().value("description").toString().contains("DEU"));
        player.selectAudio(2);
        QTRY_COMPARE(player.audioIndex(), 2);
        player.stop();
        const auto updated = player.fileDetails().value("tracks").toList();
        QVERIFY(!updated.at(1).toMap().value("selected").toBool());
        QVERIFY(updated.at(2).toMap().value("selected").toBool());
        player.playDemo();
        QVERIFY(player.fileDetails().isEmpty());
    }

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

    void longSeeksLandOnTheRequestedFrame()
    {
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        QVideoSink video;
        player.setVideoSink(&video);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "long-seek.mp4"))});
        QTRY_VERIFY(player.playing());
        QCOMPARE(player.durationMs(), 7200000);
        player.togglePlayback();
        for (const qint64 target : {6712535, 120050, 7199870, 0, 5400321}) {
            player.seek(target);
            QCOMPARE(player.positionMs(), target);
            QVERIFY(player.seeking());
            QTRY_VERIFY(!player.seeking());
            QVERIFY(player.paused());
            QCOMPARE(video.videoFrame().startTime(), target / 1000 * 1000000);
        }
        player.togglePlayback();
        player.seek(3500000);
        player.seek(6900123);
        QTRY_VERIFY(!player.seeking());
        QVERIFY(player.playing());
        QCOMPARE(video.videoFrame().startTime(), 6900000000LL);
        player.seek(4500000);
        player.stop();
        QVERIFY(!player.seeking());
        QVERIFY(!video.videoFrame().isValid());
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

    void pausedSeekUsesDisplayGeometryAndVariableTimestamps()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        QVideoSink video;
        player.setVideoSink(&video);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "rotated-vfr.mp4"))});
        QTRY_VERIFY(player.playing());
        player.togglePlayback();
        player.seek(350);
        QTRY_COMPARE(video.videoFrame().startTime(), 100000);
        QCOMPARE(video.videoFrame().endTime(), 400000);
        const auto image = video.videoFrame().toImage();
        QCOMPARE(image.size(), QSize(64, 128));
        QVERIFY(image.pixelColor(32, 16).red() < 30);
        QVERIFY(image.pixelColor(32, 112).red() > 200);
        player.seek(400);
        QTRY_COMPARE(video.videoFrame().startTime(), 400000);
        QVERIFY(player.paused());
        player.togglePlayback();
        QTRY_VERIFY(player.ended());
        QCOMPARE(audio->writes, 0);
    }

    void switchesVideoWithoutMovingTheClock()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        QVideoSink video;
        player.setVideoSink(&video);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "angles.mp4"))});
        QTRY_VERIFY(player.playing());
        QCOMPARE(player.videoIndex(), 1);
        QCOMPARE(player.videoTracks().size(), 2);
        QCOMPARE(video.videoFrame().size(), QSize(96, 54));
        player.togglePlayback();
        player.seek(535);
        const int writes = audio->writes;
        player.selectVideo(0);
        QTRY_COMPARE(player.videoIndex(), 0);
        QCOMPARE(video.videoFrame().size(), QSize(64, 48));
        QCOMPARE(video.videoFrame().startTime(), 520000);
        QCOMPARE(player.positionMs(), 535);
        QCOMPARE(player.audioIndex(), 2);
        QVERIFY(player.paused());
        QCOMPARE(audio->writes, writes);
        player.togglePlayback();
        player.selectVideo(1);
        QTRY_COMPARE(player.videoIndex(), 1);
        QCOMPARE(video.videoFrame().size(), QSize(96, 54));
        QVERIFY(player.playing());
        player.stop();
        player.selectVideo(2);
        QCOMPARE(player.videoIndex(), 1);
        player.selectVideo(0);
        QCOMPARE(player.videoIndex(), 0);
        QVERIFY(!player.playing());
        player.togglePlayback();
        QTRY_COMPARE(video.videoFrame().size(), QSize(64, 48));
    }

    void audioLoopRestartsAtBoundaryAndStopsOnOutsideSeek()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "formats/tone.flac"))});
        QTRY_VERIFY(player.playing());
        player.togglePlayback();
        player.seek(100);
        player.setLoopStart();
        player.seek(300);
        player.setLoopEnd();
        QTRY_VERIFY(!player.seeking());
        QCOMPARE(player.positionMs(), 100);
        const int resets = audio->resets;
        player.togglePlayback();
        QTRY_VERIFY(audio->pcm.size() >= 38400);
        audio->processed = 150000;
        QTRY_COMPARE(player.positionMs(), 250);
        QCOMPARE(audio->resets, resets);
        audio->processed = 200000;
        QTRY_COMPARE(player.positionMs(), 100);
        QVERIFY(audio->resets > resets);
        QVERIFY(player.playing());
        player.seek(50);
        QCOMPARE(player.loopEndMs(), -1);
        player.setLoopStart();
        player.stop();
        QCOMPARE(player.loopStartMs(), -1);
    }

    void automaticForcedCaptionsRespectSidecarsAndFullLanguageChoice()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto path = folder.filePath("film.mkv");
        QVERIFY(QFile::copy(QStringLiteral(FIXTURE_DIR "forced.mkv"), path));
        const auto movie = QUrl::fromLocalFile(path);
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.library()->setOptions({{"language", "en"}});
        player.openFiles({movie});
        QTRY_COMPARE(player.subtitles()->index(), 1);
        QVERIFY(player.subtitles()->tracks().first().toMap().value("forced").toBool());
        QVERIFY(player.subtitles()->enabled());
        player.library()->setOptions({{"subtitleLanguage", "en"}});
        player.openFiles({movie});
        QTRY_COMPARE(player.subtitles()->index(), 2);
        player.library()->setOptions({{"language", "de"}});
        player.openFiles({movie});
        QTRY_VERIFY(player.loaded() && !player.subtitles()->loading());
        QVERIFY(!player.subtitles()->enabled());
        QVERIFY(QFile::copy(QStringLiteral(FIXTURE_DIR "captions.srt"), folder.filePath("film.srt")));
        player.library()->setOptions({{"language", "en"}});
        player.openFiles({movie});
        QTRY_VERIFY(player.subtitles()->enabled());
        QCOMPARE(player.subtitles()->index(), -1);
    }

    void preferredTrackLanguagesSurviveRestartAndFallBack()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const auto settings = directory.filePath("player.ini");
        {
            PlayerController player(std::make_unique<FakeAudio>(), nullptr);
            player.loadSettings(settings);
            player.library()->setOptions({{"audioLanguage", "de"}, {"subtitleLanguage", "en"}});
        }
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.loadSettings(settings);
        const auto tracks = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tracks.mp4"));
        const auto movie = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "timed.mkv"));
        player.openFiles({tracks});
        QTRY_COMPARE(player.audioIndex(), 2);
        player.selectAudio(1);
        QTRY_COMPARE(player.audioIndex(), 1);
        player.openFiles({movie});
        QTRY_VERIFY(player.subtitles()->enabled());
        QCOMPARE(player.subtitles()->index(), 1);
        player.library()->setOptions({{"audioLanguage", "fr"}, {"subtitleLanguage", "fr"}});
        player.openFiles({tracks});
        QTRY_COMPARE(player.audioIndex(), 1);
        player.openFiles({movie});
        QTRY_VERIFY(player.loaded() && !player.subtitles()->loading());
        QVERIFY(!player.subtitles()->enabled());
    }

    void switchesAudioAtTheCurrentPosition()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        QVideoSink video;
        player.setVideoSink(&video);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tracks.mp4"))});
        QTRY_VERIFY(player.playing());
        QCOMPARE(player.audioTracks().size(), 2);
        QCOMPARE(player.audioIndex(), 1);
        QVERIFY(player.details().contains("ENG"));
        player.togglePlayback();
        player.seek(535);
        const auto writes = audio->writes;
        player.selectAudio(2);
        QTRY_COMPARE(player.audioIndex(), 2);
        QVERIFY(player.details().contains("DEU"));
        QCOMPARE(player.positionMs(), 535);
        QCOMPARE(video.videoFrame().startTime(), 520000);
        QVERIFY(player.paused());
        QCOMPARE(audio->writes, writes);
        player.togglePlayback();
        QTRY_VERIFY(audio->pcm.size() >= 48000);
        QCOMPARE(audio->pcm.count(char(0)), audio->pcm.size());
        audio->processed = 200000;
        QTRY_COMPARE(player.positionMs(), 735);
        player.selectAudio(0); // Video and out-of-range indices are ignored.
        player.selectAudio(100);
        QCOMPARE(player.audioIndex(), 2);
        player.selectAudio(1);
        QTRY_COMPARE(player.audioIndex(), 1);
        QVERIFY(player.playing());
        QCOMPARE(player.positionMs(), 735);
        QTRY_VERIFY(audio->pcm.count(char(0)) < audio->pcm.size());
        player.stop();
        player.selectAudio(2);
        QCOMPARE(player.audioIndex(), 2);
        QVERIFY(!player.playing());
        player.playDemo();
        QVERIFY(player.audioTracks().isEmpty());
        QCOMPARE(player.audioIndex(), -1);
    }

    void singleEpisodeQueuesOnlyUnambiguousSuccessors()
    {
        QTemporaryDir directory;
        QVERIFY(directory.isValid());
        const QString first = "Show.S01E09.Pilot.mp4";
        for (const QString &name : QStringList{first, "Show.s01e10.Next.mp4", "Show.1x11.mp4",
                                              "Other.S01E10.mp4", "Show.S02E10.mp4",
                                              "Show.S01E10.wav", "Show.S01E12.a.mp4",
                                              "Show.S01E12.b.mp4", "Show.S01E13.mp4",
                                              "Show.S01E15.mp4", "Show.S01E16.mp4"})
            QVERIFY(QFile::copy(QStringLiteral(FIXTURE_DIR "av.mp4"), directory.filePath(name)));

        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        const auto start = QUrl::fromLocalFile(directory.filePath(first));
        player.openFiles({start});
        QTRY_VERIFY(player.playing());
        QCOMPARE(player.playlistCount(), 1);
        player.clearPlaylist();
        player.library()->setOptions({{"autoEpisodes", true}});
        player.openFiles({start});
        QTRY_COMPARE(player.playlistCount(), 3);
        QCOMPARE(player.playlist(), QStringList({first, "Show.s01e10.Next.mp4", "Show.1x11.mp4"}));
        QTimer device;
        connect(&device, &QTimer::timeout, &player, [audio] {
            audio->processed = audio->pcm.size() * 1000000LL / (48000 * 4);
            audio->empty = !audio->pcm.isEmpty();
        });
        device.start(8);
        QTRY_COMPARE(player.currentIndex(), 1);
        QTRY_COMPARE(player.currentIndex(), 2);
        QTRY_VERIFY(player.ended());

        player.clearPlaylist();
        player.openFiles({QUrl::fromLocalFile(directory.filePath("Show.S01E13.mp4"))});
        QTRY_VERIFY(player.ended());
        QCOMPARE(player.playlistCount(), 1);
    }

    void fullSeasonPlaysInOrderWithoutRestarting()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        QVideoSink video;
        player.setVideoSink(&video);
        const QList<QUrl> episodes(24, QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4")));
        QList<int> started;
        QList<int> finished;
        connect(&video, &QVideoSink::videoFrameChanged, &player, [&](const QVideoFrame &frame) {
            if (!frame.isValid())
                return;
            if (frame.startTime() == 0)
                started.append(player.currentIndex());
            if (frame.endTime() == 1280000)
                finished.append(player.currentIndex());
        });

        // Consume only submitted stereo PCM. Each device reset restarts this clock.
        QTimer device;
        connect(&device, &QTimer::timeout, &player, [audio] {
            audio->processed = audio->pcm.size() * 1000000LL / (48000 * 4);
            audio->empty = !audio->pcm.isEmpty();
        });
        device.start(8);
        player.openFiles(episodes);
        for (int i = 0; i < episodes.size(); ++i) {
            QTRY_VERIFY(finished.size() > i || !player.error().isEmpty());
            QVERIFY2(player.error().isEmpty(), qPrintable(player.error()));
            QCOMPARE(finished.at(i), i);
        }
        QTRY_VERIFY(player.ended());
        QCOMPARE(player.currentIndex(), episodes.size() - 1);
        QCOMPARE(started.size(), episodes.size());
        QCOMPARE(finished, started);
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

    void pinnedOutputWaitsForReconnectAtSamePosition()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        QCOMPARE(player.audioDeviceIndex(), 0);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"))});
        QTRY_VERIFY(player.playing());
        QCOMPARE(audio->activeId, "speakers");
        QTRY_VERIFY(audio->pcm.size() >= 150 * 48 * 4);
        audio->processed = 150000;
        QTRY_COMPARE(player.positionMs(), 150);
        player.selectAudioDevice(2);
        QCOMPARE(audio->activeId, "phones");
        QTRY_VERIFY(!audio->pcm.isEmpty());
        const auto phones = audio->outputs.takeLast();
        emit audio->devicesChanged();
        QTRY_VERIFY(player.audioUnavailable());
        QVERIFY(player.paused());
        QCOMPARE(player.positionMs(), 150);
        QVERIFY(player.audioDevices().last().contains("Headphones"));
        audio->outputs.prepend(phones);
        emit audio->devicesChanged();
        QTRY_VERIFY(player.playing());
        QTRY_VERIFY(!audio->pcm.isEmpty());
        QCOMPARE(player.audioDeviceIndex(), 1);
        QCOMPARE(audio->activeId, "phones");
        QCOMPARE(player.positionMs(), 150);
        QVERIFY(player.error().isEmpty());
    }

    void defaultOutputChangesAndReconnectsWhilePaused()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tone.wav"))});
        QTRY_VERIFY(player.playing());
        player.togglePlayback();
        const int writes = audio->writes;
        audio->outputs[0].isDefault = false;
        audio->outputs[1].isDefault = true;
        emit audio->devicesChanged();
        QTRY_COMPARE(audio->activeId, "phones");
        audio->outputs.clear();
        emit audio->devicesChanged();
        QTRY_VERIFY(player.audioUnavailable());
        audio->outputs.append({"usb", "USB", true});
        emit audio->devicesChanged();
        QTRY_VERIFY(!player.audioUnavailable());
        QCOMPARE(audio->activeId, "usb");
        QVERIFY(player.paused());
        QCOMPARE(audio->writes, writes);
        player.togglePlayback();
        QTRY_VERIFY(audio->writes > writes);
    }

    void audioDelayShiftsSamplesWithoutMovingVideo()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        QVideoSink video;
        player.setVideoSink(&video);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"))});
        constexpr int bytes = 100 * 48 * 4;
        QTRY_VERIFY(audio->pcm.size() >= bytes * 2);
        const auto original = audio->pcm.left(bytes);
        // Compare identical AAC preroll paths. Seeking can change rounding
        // by a sample level relative to a continuous decode.
        player.seek(100);
        QTRY_VERIFY(audio->pcm.size() >= bytes);
        const auto advanced = audio->pcm.left(bytes);
        QVERIFY(advanced != original);
        player.seek(0);
        player.setAudioDelayMs(100);
        QTRY_VERIFY(audio->pcm.size() >= bytes * 2);
        QCOMPARE(audio->pcm.left(bytes), QByteArray(bytes, 0));
        QCOMPARE(audio->pcm.mid(bytes, bytes), original);
        QCOMPARE(video.videoFrame().startTime(), 0);
        player.togglePlayback();
        player.seek(50);
        QTRY_COMPARE(video.videoFrame().startTime(), 40000);
        QVERIFY(audio->pcm.isEmpty());
        player.togglePlayback();
        QTRY_VERIFY(audio->pcm.size() >= bytes);
        QCOMPARE(audio->pcm.left(bytes / 2), QByteArray(bytes / 2, 0));
        player.seek(0);
        player.setAudioDelayMs(-100);
        QTRY_VERIFY(audio->pcm.size() >= bytes);
        QCOMPARE(audio->pcm.left(bytes), advanced);
        QCOMPARE(video.videoFrame().startTime(), 0);
        player.setAudioDelayMs(0);
        QTRY_VERIFY(audio->pcm.size() >= bytes);
        QCOMPARE(audio->pcm.left(bytes), original);
        player.setAudioDelayMs(-6000);
        QCOMPARE(player.audioDelayMs(), -5000);
        QTRY_VERIFY(video.videoFrame().isValid());
        QVERIFY(audio->pcm.isEmpty());
        QVERIFY(player.playing());
    }

    void draggingPreviewKeepsPictureAndFinishesAtNewestFrame()
    {
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        QVideoSink video;
        player.setVideoSink(&video);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"))});
        QTRY_VERIFY(player.canStep());
        const auto initial = video.videoFrame().startTime();
        QList<qint64> pictures;
        connect(&video, &QVideoSink::videoFrameChanged, this, [&](const QVideoFrame &frame) {
            pictures.append(frame.isValid() ? frame.startTime() : -1);
        });
        player.previewFrame(535);
        player.previewFrame(100);
        player.previewFrame(919);
        QVERIFY(player.paused());
        QCOMPARE(video.videoFrame().startTime(), initial);
        QTRY_COMPARE(video.videoFrame().startTime(), 880000);
        QCOMPARE(pictures, QList<qint64>({520000, 880000}));
        QCOMPARE(player.positionMs(), 919);
        player.previewFrame(100);
        player.previewFrame(200);
        player.stop();
        QVERIFY(!video.videoFrame().isValid());
        QCOMPARE(player.positionMs(), 0);
    }

    void previewCanStartSilentlyFromMediaChanged()
    {
        auto *audio = new FakeAudio;
        audio->outputs.clear();
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        QVideoSink video;
        player.setVideoSink(&video);
        int retries = 0;
        connect(&player, &PlayerController::mediaChanged, &player, [&] {
            if (player.audioUnavailable()) {
                ++retries;
                player.playSilently();
            }
        });
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "angles.mp4"))});
        QTRY_COMPARE(retries, 1);
        QTRY_VERIFY(video.videoFrame().isValid());
        QCOMPARE(video.videoFrame().size(), QSize(96, 54));
        QVERIFY(!player.audioUnavailable());
        QCOMPARE(audio->writes, 0);
    }

    void doubleVolumeAmplifiesSamplesWithoutRaisingSinkAboveUnity()
    {
        for (auto format : {QAudioFormat::Int16, QAudioFormat::Float}) {
            auto *audio = new FakeAudio;
            audio->sampleFormat = format;
            PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
            const auto tone = QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tone.wav"));
            player.setVolume(1);
            player.openFiles({tone});
            QTRY_VERIFY(audio->pcm.size() >= 8192);
            const auto original = audio->pcm.left(8192);
            player.setVolume(3);
            QCOMPARE(player.volume(), 2.0);
            QCOMPARE(audio->volume, 1.0);
            player.setMuted(true);
            QCOMPARE(audio->volume, 0.0);
            player.setMuted(false);
            QCOMPARE(audio->volume, 1.0);
            player.openFiles({tone});
            QTRY_VERIFY(audio->pcm.size() >= original.size());
            QVERIFY(original != audio->pcm.left(original.size()));
            for (int i = 0; i < original.size();) {
                if (format == QAudioFormat::Float) {
                    float input, output;
                    std::memcpy(&input, original.constData() + i, sizeof(input));
                    std::memcpy(&output, audio->pcm.constData() + i, sizeof(output));
                    QCOMPARE(output, std::clamp(input * 2, -1.f, 1.f));
                    i += sizeof(input);
                } else {
                    qint16 input, output;
                    std::memcpy(&input, original.constData() + i, sizeof(input));
                    std::memcpy(&output, audio->pcm.constData() + i, sizeof(output));
                    QCOMPARE(int(output), std::clamp(input * 2, -32768, 32767));
                    i += sizeof(input);
                }
            }
        }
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
        audio->outputs[0].isDefault = false;
        audio->outputs[1].isDefault = true;
        emit audio->devicesChanged();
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

    void surroundOutputAndStereoDownmix()
    {
        for (int channels : {6, 8}) {
            auto *audio = new FakeAudio;
            audio->rate = channels == 6 ? 48000 : 44100;
            audio->channels = channels;
            PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
            player.setSurroundEnabled(true);
            const auto path = QStringLiteral(FIXTURE_DIR "formats/tone.")
                + (channels == 6 ? "ac3" : "flac");
            player.openFiles({QUrl::fromLocalFile(path)});
            // AC-3 pads this fixture to 32 blocks of 1536 samples. Wait for
            // the complete output before restarting with a stereo sink.
            const int frames = channels == 6 ? 32 * 1536 : 44100;
            QTRY_COMPARE(audio->pcm.size(), frames * channels * 2);
            QVERIFY(audio->pcm.count(char(0)) < audio->pcm.size());
            player.setSurroundEnabled(false);
            QTRY_COMPARE(audio->pcm.size(), frames * 2 * 2);
            QVERIFY(audio->pcm.count(char(0)) < audio->pcm.size());
        }
    }

    void localFormats_data()
    {
        QTest::addColumn<QString>("file");
        QTest::addColumn<bool>("picture");
        for (const auto &ext : {"avi", "flv", "mpg", "nut", "ogv", "ts", "webm", "wmv"}) {
            QTest::newRow(ext) << QString("picture.%1").arg(ext) << true;
        }
        for (const auto &ext : {"aac", "ac3", "aiff", "caf", "eac3", "flac", "m4a",
                                "mp3", "ogg", "opus", "wma", "wv"}) {
            QTest::newRow(ext) << QString("tone.%1").arg(ext) << false;
        }
    }

    void localFormats()
    {
        QFETCH(QString, file);
        QFETCH(bool, picture);
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        QVideoSink video;
        player.setVideoSink(&video);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "formats/") + file)});
        QTRY_VERIFY(!player.opening());
        QVERIFY2(player.playing(), qPrintable(player.error()));
        QCOMPARE(player.hasVideo(), picture);
        player.togglePlayback();
        player.seek(300);
        QCOMPARE(player.positionMs(), 300);
        if (picture) {
            QTRY_VERIFY(video.videoFrame().isValid());
            QCOMPARE(video.videoFrame().size(), QSize(96, 64));
        }
        player.togglePlayback();
        if (!picture) {
            QTRY_VERIFY(audio->pcm.size() > 4096);
            QVERIFY(audio->pcm.count(char(0)) < audio->pcm.size());
            audio->processed = 1500000;
            audio->empty = true;
        }
        QTRY_VERIFY(player.ended() || !player.error().isEmpty());
        QVERIFY2(player.ended(), qPrintable(player.error()));
    }

    void invalidInputsCanBeReplaced()
    {
        QTemporaryDir directory;
        QFile source(QStringLiteral(FIXTURE_DIR "tone.wav"));
        QVERIFY(source.open(QIODevice::ReadOnly));
        QByteArray wav = source.readAll();
        const auto format = wav.indexOf("fmt ");
        QVERIFY(format >= 0);
        wav.replace(format + 8, 2, QByteArray::fromHex("fefe"));
        QFile unknown(directory.filePath("unknown.wav"));
        QVERIFY(unknown.open(QIODevice::WriteOnly));
        QCOMPARE(unknown.write(wav), wav.size());
        unknown.close();
        QFile truncated(directory.filePath("partial.mp4"));
        QVERIFY(truncated.open(QIODevice::WriteOnly));
        QFile movie(QStringLiteral(FIXTURE_DIR "av.mp4"));
        QVERIFY(movie.open(QIODevice::ReadOnly));
        QCOMPARE(truncated.write(movie.read(32)), 32);
        truncated.close();

        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        for (const auto &path : {unknown.fileName(), truncated.fileName(),
                                 QStringLiteral(FIXTURE_DIR "external.ffconcat")}) {
            player.openFiles({QUrl::fromLocalFile(path)});
            QTRY_VERIFY(!player.opening());
            QVERIFY(player.error().contains(QFileInfo(path).fileName()));
            if (path == unknown.fileName()) {
                QVERIFY2(player.error().contains("decoder"), qPrintable(player.error()));
            }
            player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"))});
            QTRY_VERIFY(player.playing());
            QVERIFY(player.error().isEmpty());
        }
    }

    void bufferedFileReopensAfterBackwardSeek()
    {
        QTemporaryDir folder;
        const auto path = folder.filePath("buffered.mp4");
        QVERIFY(QFile::copy(QStringLiteral(FIXTURE_DIR "long-seek.mp4"), path));
        QVERIFY(QFile::resize(path, 2 * 1024 * 1024));
        QVideoSink sink;
        PlayerController player(std::make_unique<FakeAudio>(), nullptr);
        player.setVideoSink(&sink);
        player.openFiles({QUrl::fromLocalFile(path)});
        QTRY_VERIFY(player.loaded());
        player.togglePlayback();
        for (auto target : {9000, 1000, 0}) {
            player.seek(target);
            QTRY_VERIFY(!player.seeking());
            QVERIFY2(player.error().isEmpty(), qPrintable(player.error()));
            const auto frame = sink.videoFrame();
            QVERIFY(frame.isValid());
            QVERIFY(frame.startTime() <= target * 1000 && frame.endTime() > target * 1000);
        }
        QCOMPARE(player.bufferProgress(), -1);
    }

    void rapidSeeksAcrossCodecChangesDiscardOldOutput()
    {
        auto *audio = new FakeAudio;
        QVideoSink video;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        player.setVideoSink(&video);
        const QList<QSize> sizes{QSize(128, 72), QSize(96, 64)};
        bool staleFrame = false;
        connect(&video, &QVideoSink::videoFrameChanged, &player, [&](const QVideoFrame &frame) {
            if (frame.isValid() && frame.size() != sizes.value(player.currentIndex()))
                staleFrame = true;
        });
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4")),
                          QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "seek-hevc.mkv"))});
        for (int pass = 0; pass < 8; ++pass) {
            QTRY_VERIFY(player.playing() && video.videoFrame().isValid());
            QCOMPARE(player.currentIndex(), pass % 2);
            QCOMPARE(video.videoFrame().size(), sizes.at(pass % 2));
            player.togglePlayback();
            const int writes = audio->writes;
            player.seek(1100);
            player.seek(80);
            player.seek(735);
            QTRY_VERIFY(!player.seeking());
            QCOMPARE(video.videoFrame().startTime(), 720000);
            QCOMPARE(audio->writes, writes);
            QVERIFY(player.paused());
            player.togglePlayback();
            QTRY_VERIFY(!audio->pcm.isEmpty());
            player.seek(240);
            player.select(1 - pass % 2);
            QVERIFY(audio->pcm.isEmpty());
            QVERIFY(!video.videoFrame().isValid());
        }
        QTRY_VERIFY(player.playing() && video.videoFrame().isValid());
        QVERIFY(!staleFrame);
    }

    void switchDuringFrameDeliveryDiscardsOldOutput()
    {
        auto *audio = new FakeAudio;
        QVideoSink sink;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        player.setVideoSink(&sink);
        player.setHardwareDecoding(false);
        bool switched = false;
        bool stale = false;
        connect(&sink, &QVideoSink::videoFrameChanged, &player, [&](const QVideoFrame &frame) {
            if (switched || !frame.isValid())
                return;
            switched = true;
            player.select(1);
            stale = !audio->pcm.isEmpty() || sink.videoFrame().isValid();
        });
        connect(&player, &PlayerController::mediaChanged, &player, [&] {
            if (switched && player.currentIndex() == 1 && player.loaded() && player.audioIndex() < 0)
                stale = true;
        });
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4")),
                          QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "tone.wav")),
                          QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "corrupt.mp4"))});
        QTRY_VERIFY(switched && player.loaded() && player.audioIndex() >= 0);
        QVERIFY(!stale);
        QVERIFY(!player.hasVideo());
        QVERIFY(!sink.videoFrame().isValid());
        player.select(2);
        QTRY_VERIFY(player.failed());
        for (int i = 0; i < 20; ++i)
            player.select(i % 3);
        player.select(0);
        QTRY_VERIFY(player.loaded() && sink.videoFrame().isValid());
        QVERIFY(player.error().isEmpty());
        player.seek(200);
        player.select(1);
        QTRY_VERIFY(player.loaded());
        QVERIFY(!sink.videoFrame().isValid());
        QVERIFY(!player.hasVideo());
        QVERIFY(player.videoDecoder().isEmpty());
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

    void floatOutputPreservesSamplesAndClockAfterSeek()
    {
        auto *audio = new FakeAudio;
        audio->sampleFormat = QAudioFormat::Float;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "av.mp4"))});
        QTRY_VERIFY(player.playing());
        player.togglePlayback();
        player.seek(535);
        QVERIFY(audio->pcm.isEmpty());
        player.togglePlayback();
        QTRY_COMPARE(audio->pcm.size(), 35760 * 2 * qsizetype(sizeof(float)));
        float peak = 0;
        for (qsizetype i = 0; i < audio->pcm.size(); i += sizeof(float)) {
            float sample;
            std::memcpy(&sample, audio->pcm.constData() + i, sizeof(sample));
            QVERIFY(std::isfinite(sample));
            peak = std::max(peak, std::abs(sample));
        }
        QVERIFY(peak > 0.01f && peak < 1.f);
        audio->processed = 200000;
        QTRY_COMPARE(player.positionMs(), 735);
        QVERIFY(!player.audioUnavailable());
    }

    void audioTimestampGapPreservesSync()
    {
        auto *audio = new FakeAudio;
        PlayerController player(std::unique_ptr<AudioOutput>(audio), nullptr);
        player.openFiles({QUrl::fromLocalFile(QStringLiteral(FIXTURE_DIR "gap.mkv"))});
        constexpr int bytesPerMs = 48 * 4;
        QTRY_COMPARE(audio->pcm.size(), 500 * bytesPerMs);
        // Stay clear of filter delay at both edges of the 200–300 ms gap.
        QCOMPARE(audio->pcm.mid(205 * bytesPerMs, 90 * bytesPerMs),
                 QByteArray(90 * bytesPerMs, 0));
        QVERIFY(audio->pcm.mid(310 * bytesPerMs).count(char(0)) < 190 * bytesPerMs);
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

    void processExitsCleanlyWithReplayInFlight()
    {
        // The replay starts fresh decoder jobs just before the controller dies.
        // Check the process exit, including teardown after Qt Test prints PASS.
        for (int attempt = 0; attempt < 3; ++attempt) {
            QProcess child;
            child.setProcessChannelMode(QProcess::MergedChannels);
            child.start(QCoreApplication::applicationFilePath(), {"opensLocalFilesAndAdvancesOnlyOnce"});
            QVERIFY2(child.waitForFinished(20000), qPrintable(child.errorString()));
            const auto output = child.readAll();
            QVERIFY2(child.exitStatus() == QProcess::NormalExit && child.exitCode() == 0, output.constData());
        }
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
