#include "WebmConverter.h"
#include "media/reader.h"

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QScopeGuard>
#include <QtTest>
#include <cstdio>
#include <cstdlib>

namespace {
// Only the test executable may redirect profile checks to the staged package.
WebmConverter exportJob()
{
    const auto tool = qEnvironmentVariable("KADRIO_TEST_PACKAGE_ENCODER");
    if (tool.isEmpty())
        return WebmConverter();
    return WebmConverter(QFileInfo(tool).absoluteFilePath());
}

QVariantMap inspect(const QString &path)
{
    kadrio_media_info info{};
    if (!kadrio_read_file(path.toUtf8().constData(), &info, nullptr, nullptr, nullptr)) {
        return {};
    }
    return {{"path", path}, {"durationMs", qint64(info.duration_us / 1000)},
            {"identity", QString::fromLatin1(info.identity)},
            {"sizeBytes", qint64(info.size_bytes)}, {"modifiedSeconds", qint64(info.modified_seconds)}};
}

QUrl destination(const QTemporaryDir &folder, const QString &name = "movie.webm")
{
    return QUrl::fromLocalFile(folder.filePath(name));
}

void verifyDecoded(const QUrl &url, int videoFrames, bool audio)
{
    struct Counts { int frames = 0; qint64 samples = 0; } counts;
    const auto receive = [](const kadrio_frame *frame, void *data) {
        auto &result = *static_cast<Counts *>(data);
        if (frame->kind == KADRIO_VIDEO && frame->rgba)
            ++result.frames;
        if (frame->kind == KADRIO_AUDIO && frame->audio_planes)
            result.samples += frame->sample_count;
        return true;
    };
    kadrio_media_info info{};
    kadrio_error error{};
    QVERIFY2(kadrio_read_file(url.toLocalFile().toUtf8().constData(), &info, receive, &counts, &error),
             error.message);
    if (videoFrames < 0)
        QVERIFY(counts.frames > 1);
    else
        QCOMPARE(counts.frames, videoFrames);
    QCOMPARE(counts.samples > 0, audio);
}

int fakeEncoder(const QString &output)
{
    QFile file(output);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        return 2;
    }
    file.write("partial");
    file.close();
    std::printf("out_time_us=640");
    std::fflush(stdout);
    QThread::msleep(25);
    std::printf("000\nprogress=continue\n");
    std::fflush(stdout);
    const auto mode = qgetenv("KADRIO_TEST_ENCODER_MODE");
    if (mode == "cancel-job") {
        return std::getchar() == 'q' ? 0 : 1;
    }
    std::printf("out_time_us=1280000\nprogress=end\n");
    if (mode == "disk-full") {
        std::fprintf(stderr, "No space left on device\n");
        return 1;
    }
    return 0;
}
int interruptQueue(const QString &folder)
{
    // Exit without destructors once the test encoder has written a partial file.
    qputenv("KADRIO_TEST_ENCODER_MODE", "cancel-job");
    WebmConverter job(QCoreApplication::applicationFilePath(), QString());
    const auto source = inspect(QStringLiteral(FIXTURE_DIR "tracks.mp4"));
    const auto first = QUrl::fromLocalFile(QDir(folder).filePath("first.webm"));
    const auto second = QUrl::fromLocalFile(QDir(folder).filePath("second.mp3"));
    QObject::connect(&job, &WebmConverter::progressChanged, &job, [&] {
        if (job.progress() == 50 && job.pendingJobs().size() == 1)
            std::_Exit(42);
    });
    if (!job.enqueue(source, 0, 2, first).isEmpty()
        || !job.enqueueProfile(source, WebmConverter::Mp3Audio, -1, 1, -1, second).isEmpty())
        return 1;
    return QCoreApplication::exec();
}
} // namespace

class ConverterTest : public QObject
{
    Q_OBJECT

    const QString movie = QStringLiteral(FIXTURE_DIR "tracks.mp4");

private slots:
    void init()
    {
        const auto journal = QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
                                .filePath("pro-conversions.json");
        QFile::remove(journal);
    }

    void verifiesSelectedDurationAndLateAudio()
    {
        QTemporaryDir folder;
        auto job = exportJob();
        const auto source = inspect(QStringLiteral(FIXTURE_DIR "offset.mp4"));
        QVERIFY(job.enqueue(source, 0, -1, destination(folder, "silent.webm")).isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(job.state(), WebmConverter::Finished, 15000);
        QVERIFY(job.enqueue(source, 0, 1, destination(folder, "late.webm")).isEmpty());
        QVERIFY(job.busy());
        QTRY_COMPARE_WITH_TIMEOUT(job.state(), WebmConverter::Finished, 15000);
        QCOMPARE(job.completedJobs().size(), 2);
    }

    void videoProfilesPreservePictureAndDuration()
    {
        QTemporaryDir folder;
        const auto source = inspect(movie);
        const auto collect = [](const kadrio_frame *frame, void *data) {
            if (frame->kind != KADRIO_VIDEO || !frame->rgba)
                return true;
            QByteArray pixels;
            for (int row = 0; row < frame->height; ++row)
                pixels.append(reinterpret_cast<const char *>(frame->rgba + row * frame->stride),
                              frame->width * 4);
            static_cast<QList<QByteArray> *>(data)->append(pixels);
            return true;
        };
        QList<QByteArray> reference;
        kadrio_media_info input{};
        QVERIFY(kadrio_read_file(movie.toUtf8().constData(), &input, collect, &reference, nullptr));
        QCOMPARE(reference.size(), 32);
        auto job = exportJob();
        for (const auto profile : {WebmConverter::MP4, WebmConverter::WebM, WebmConverter::MkvCopy}) {
            const auto target = job.withExtension(destination(folder), profile);
            job.prepareProfile(source, profile);
            job.startProfile(profile, 0, 1, -1, target);
            QTRY_VERIFY_WITH_TIMEOUT(!job.busy(), 20000);
            QVERIFY2(job.state() == WebmConverter::Finished, qPrintable(job.message()));
            QList<QByteArray> frames;
            kadrio_media_info output{};
            QVERIFY(kadrio_read_file(target.toLocalFile().toUtf8().constData(), &output, collect,
                                     &frames, nullptr));
            QCOMPARE(output.tracks[0].width, input.tracks[0].width);
            QCOMPARE(output.tracks[0].height, input.tracks[0].height);
            QCOMPARE(frames.size(), reference.size());
            QVERIFY(qAbs(output.duration_us - input.duration_us) < 50000);
            for (int i = 0; i < frames.size(); ++i) {
                const auto &expected = reference.at(i);
                const auto &actual = frames.at(i);
                QCOMPARE(actual.size(), expected.size());
                if (profile == WebmConverter::MkvCopy) {
                    QVERIFY(actual == expected);
                    continue;
                }
                // Per-frame mean absolute RGB error on the 8-bit fixture, excluding alpha.
                qint64 difference = 0;
                for (int pixel = 0; pixel < actual.size(); pixel += 4)
                    for (int channel = 0; channel < 3; ++channel)
                        difference += qAbs(int(uchar(actual.at(pixel + channel)))
                                           - int(uchar(expected.at(pixel + channel))));
                const double mean = double(difference) / (actual.size() / 4 * 3);
                QVERIFY2(mean < 12.0, qPrintable(QString("Frame %1: mean RGB error %2").arg(i).arg(mean)));
            }
        }
    }

    void exportedTracksKeepLateAudioAndItsTail()
    {
        QTemporaryDir folder;
        const auto path = QStringLiteral(FIXTURE_DIR "offset.mp4");
        const auto source = inspect(path);
        struct Timeline { qint64 videoStart = -1, audioStart = -1, videoEnd = -1, audioEnd = -1; };
        const auto receive = [](const kadrio_frame *frame, void *data) {
            auto &time = *static_cast<Timeline *>(data);
            const bool video = frame->kind == KADRIO_VIDEO;
            auto &start = video ? time.videoStart : time.audioStart;
            auto &end = video ? time.videoEnd : time.audioEnd;
            if (start < 0)
                start = frame->start_us;
            end = frame->start_us + frame->duration_us;
            return true;
        };
        kadrio_media_info info{};
        Timeline original;
        QVERIFY(kadrio_read_file(path.toUtf8().constData(), &info, receive, &original, nullptr));
        QVERIFY(original.audioStart - original.videoStart > 8900000);
        QVERIFY(original.audioEnd - original.videoEnd > 1900000);
        auto job = exportJob();
        for (const auto profile : {WebmConverter::WebM, WebmConverter::MP4, WebmConverter::MkvCopy}) {
            const auto url = job.withExtension(destination(folder), profile);
            job.prepareProfile(source, profile);
            job.startProfile(profile, 0, 1, -1, url);
            QTRY_VERIFY_WITH_TIMEOUT(!job.busy(), 20000);
            QVERIFY2(job.state() == WebmConverter::Finished, qPrintable(job.message()));
            Timeline output;
            QVERIFY(kadrio_read_file(url.toLocalFile().toUtf8().constData(), &info, receive, &output, nullptr));
            QVERIFY(output.audioStart >= 0 && output.videoStart >= 0);
            // Allow codec priming and container rounding within 50 ms.
            QVERIFY(qAbs((output.audioStart - output.videoStart)
                         - (original.audioStart - original.videoStart)) < 50000);
            QVERIFY(qAbs((output.audioEnd - output.videoEnd)
                         - (original.audioEnd - original.videoEnd)) < 50000);
        }
    }

    void convertsOnlyTheSelectedTrack()
    {
        QTemporaryDir folder;
        const auto input = folder.filePath(QStringLiteral("-film ü 1.mp4"));
        QVERIFY(QFile::copy(movie, input));
        const auto target = destination(folder, QStringLiteral("-result ü 1.webm"));
        auto job = exportJob();
        job.prepare(inspect(input));
        job.start(0, 2, target);
        QVERIFY(job.busy());
        job.prepare({});
        QCOMPARE(job.source().value("path").toString(), input);
        QTRY_VERIFY_WITH_TIMEOUT(!job.busy(), 15000);
        QVERIFY2(job.state() == WebmConverter::Finished, qPrintable(job.message()));
        QCOMPARE(job.progress(), 100);
        kadrio_media_info result{};
        int frames = 0;
        const auto count = [](const kadrio_frame *frame, void *data) {
            if (frame->kind == KADRIO_VIDEO)
                ++*static_cast<int *>(data);
            return true;
        };
        QVERIFY(kadrio_read_file(target.toLocalFile().toUtf8().constData(), &result, count, &frames, nullptr));
        QCOMPARE(frames, 32);
        QCOMPARE(result.track_count, 2);
        QCOMPARE(QByteArray(result.tracks[0].codec), "vp9");
        QCOMPARE(QByteArray(result.tracks[1].codec), "opus");
        QCOMPARE(QByteArray(result.tracks[1].language), "deu");
        QCOMPARE(result.tracks[1].channels, 2);
        QCOMPARE(result.tracks[0].width, 128);
        QCOMPARE(result.tracks[0].height, 72);
        verifyDecoded(target, 32, true);
    }

    void exportsMemeClips()
    {
        QTemporaryDir folder;
        auto source = inspect(QStringLiteral(FIXTURE_DIR "angles.mp4"));
        QVariantMap clip{{"start", 250}, {"end", 1250}, {"x", 0.25}, {"y", 0.0},
                         {"w", 0.5}, {"h", 1.0}, {"width", 48}, {"height", 54}, {"quality", 1}};
        auto job = exportJob();
        for (bool gif : {true, false}) {
            const auto profile = gif ? WebmConverter::MemeGif : WebmConverter::MemeMp4;
            const auto url = destination(folder, gif ? "clip.gif" : "clip.mp4");
            source["clip"] = clip;
            job.prepareProfile(source, profile);
            job.startProfile(profile, 1, gif ? -1 : 2, -1, url);
            QTRY_VERIFY_WITH_TIMEOUT(!job.busy(), 20000);
            QVERIFY2(job.state() == WebmConverter::Finished, qPrintable(job.message()));
            verifyDecoded(url, gif ? 15 : -1, !gif);
        }
        // MP4 meme export must also honor the explicit no-audio choice.
        source["clip"] = clip;
        job.prepareProfile(source, WebmConverter::MemeMp4);
        const auto silent = destination(folder, "clip-silent.mp4");
        job.startProfile(WebmConverter::MemeMp4, 1, -1, -1, silent);
        QTRY_VERIFY_WITH_TIMEOUT(!job.busy(), 20000);
        QVERIFY2(job.state() == WebmConverter::Finished, qPrintable(job.message()));
        verifyDecoded(silent, -1, false);
        clip["end"] = 2293;
        source["clip"] = clip;
        QVERIFY(job.enqueueProfile(source, WebmConverter::MemeGif, 1, -1, -1,
                                   destination(folder, "fraction.gif")).isEmpty());
        QTRY_VERIFY_WITH_TIMEOUT(!job.busy(), 15000);
        QVERIFY2(job.state() == WebmConverter::Finished, qPrintable(job.message()));
        clip["end"] = 1249;
        source["clip"] = clip;
        job.prepareProfile(source, WebmConverter::MemeGif);
        job.startProfile(WebmConverter::MemeGif, 1, -1, -1, destination(folder, "short.gif"));
        QTRY_COMPARE(job.state(), WebmConverter::Failed);
    }

    void queuedClipKeepsRevisedSettings()
    {
        QTemporaryDir folder;
        const auto target = destination(folder, "pending.gif");
        auto source = inspect(QStringLiteral(FIXTURE_DIR "angles.mp4"));
        QVariantMap clip{{"start", 0}, {"end", 1000}, {"x", 0.0}, {"y", 0.0},
                         {"w", 1.0}, {"h", 1.0}, {"width", 96}, {"height", 54}};
        source["clip"] = clip;
        {
            auto job = exportJob();
            job.prepare(source);
            job.start(1, -1, QUrl());
            QCOMPARE(job.state(), WebmConverter::Failed);
            QVERIFY(job.enqueueProfile(source, WebmConverter::MemeGif, 1, -1, -1, target).isEmpty());
            clip["caption"] = "One more time!";
            clip["end"] = 2750;
            QVERIFY(job.reviseClip(target, clip, -1).isEmpty());
        }
        auto restored = exportJob();
        QCOMPARE(restored.pendingJobs().size(), 1);
        const auto edit = restored.pendingJobs().first().toMap()["clipSource"].toMap()["clip"].toMap();
        QCOMPARE(edit["caption"].toString(), "One more time!");
        QCOMPARE(edit["end"].toInt(), 2750);
    }

    void exportsHdrWebm()
    {
        for (auto name : {"smpte2084.webm", "arib-std-b67.webm"}) {
            QTemporaryDir folder;
            auto job = exportJob();
            const auto source = inspect(QStringLiteral(FIXTURE_DIR) + name);
            QVERIFY(!source.isEmpty());
            const auto target = destination(folder);
            QVERIFY(job.enqueue(source, 0, -1, target).isEmpty());
            QTRY_VERIFY_WITH_TIMEOUT(!job.busy(), 20000);
            QVERIFY2(job.state() == WebmConverter::Finished, qPrintable(job.message()));
            kadrio_media_info info{};
            int frames = 0;
            const auto receive = [](const kadrio_frame *frame, void *count) {
                if (frame->rgba && frame->rgba[3] == 255)
                    ++*static_cast<int *>(count);
                return true;
            };
            QVERIFY(kadrio_read_file(target.toLocalFile().toUtf8().constData(), &info, receive, &frames, nullptr));
            QCOMPARE(frames, 10);
            QCOMPARE(info.tracks[0].color_transfer, name[0] == 's' ? KADRIO_COLOR_TRANSFER_PQ : KADRIO_COLOR_TRANSFER_HLG);
        }
    }

    void exportsMp4MkvAndAudio()
    {
        QTemporaryDir folder;
        const auto source = inspect(movie);
        auto job = exportJob();

        const auto mp4 = destination(folder, "share.mp4");
        job.prepareProfile(source, WebmConverter::MP4);
        job.startProfile(WebmConverter::MP4, 0, 2, -1, mp4);
        QTRY_COMPARE_WITH_TIMEOUT(job.state(), WebmConverter::Finished, 20000);
        kadrio_media_info info{};
        verifyDecoded(mp4, 32, true);
        QVERIFY(kadrio_read_file(mp4.toLocalFile().toUtf8().constData(), &info, nullptr, nullptr, nullptr));
        QCOMPARE(info.track_count, 2);
        QCOMPARE(QByteArray(info.tracks[0].codec), "h264");
        QCOMPARE(QByteArray(info.tracks[1].codec), "aac");

        const auto mkv = destination(folder, "copy.mkv");
        job.prepareProfile(source, WebmConverter::MkvCopy);
        job.startProfile(WebmConverter::MkvCopy, 0, 2, -1, mkv);
        QTRY_COMPARE_WITH_TIMEOUT(job.state(), WebmConverter::Finished, 15000);
        verifyDecoded(mkv, 32, true);
        QVERIFY(kadrio_read_file(mkv.toLocalFile().toUtf8().constData(), &info, nullptr, nullptr, nullptr));
        QCOMPARE(info.track_count, 2);
        QCOMPARE(QByteArray(info.tracks[0].codec), "h264");
        QCOMPARE(QByteArray(info.tracks[1].codec), "aac");

        const auto mp3 = destination(folder, "audio.mp3");
        job.prepareProfile(source, WebmConverter::Mp3Audio);
        job.startProfile(WebmConverter::Mp3Audio, -1, 2, -1, mp3);
        QTRY_COMPARE_WITH_TIMEOUT(job.state(), WebmConverter::Finished, 15000);
        verifyDecoded(mp3, 0, true);
        QVERIFY(kadrio_read_file(mp3.toLocalFile().toUtf8().constData(), &info, nullptr, nullptr, nullptr));
        QCOMPARE(info.track_count, 1);
        QCOMPARE(QByteArray(info.tracks[0].codec), "mp3");
        QCOMPARE(info.audio_index, 0);
    }

    void exportsTextAndBitmapSubtitleTracks()
    {
        QTemporaryDir folder;
        const auto sourcePath = QStringLiteral(FIXTURE_DIR "export-subtitles.mkv");
        const auto source = inspect(sourcePath);
        QVERIFY(!source.isEmpty());
        auto job = exportJob();

        const auto srt = destination(folder, "captions.srt");
        job.prepareProfile(source, WebmConverter::SrtSubtitle);
        job.startProfile(WebmConverter::SrtSubtitle, -1, -1, 1, srt);
        QTRY_COMPARE_WITH_TIMEOUT(job.state(), WebmConverter::Finished, 15000);
        QFile text(srt.toLocalFile());
        QVERIFY(text.open(QIODevice::ReadOnly));
        const auto cues = text.readAll();
        QVERIFY(cues.contains("Hello"));
        QVERIFY(cues.contains(QStringLiteral("Zürich").toUtf8()));
        QVERIFY(cues.contains("Second cue"));
        QVERIFY(cues.contains("00:00:00,100 --> 00:00:00,500"));
        QVERIFY(cues.contains("00:00:00,700 --> 00:00:01,100"));

        const auto sup = destination(folder, "graphics.sup");
        job.prepareProfile(source, WebmConverter::SupSubtitle);
        job.startProfile(WebmConverter::SupSubtitle, -1, -1, 2, sup);
        QTRY_COMPARE_WITH_TIMEOUT(job.state(), WebmConverter::Finished, 15000);
        QList<qint64> displays;
        kadrio_subtitle_callbacks callbacks{};
        callbacks.text = [](int64_t, int64_t, const char *, int, bool, void *) { return true; };
        callbacks.bitmap = [](int64_t start, int64_t, const kadrio_subtitle_bitmap *rect, void *data) {
            auto &times = *static_cast<QList<qint64> *>(data);
            if (!rect)
                times.append(start);
            if (rect && rect->indices && rect->width == 120 && rect->height == 40
                && rect->x == 580 && rect->y == 600)
                times.append(start);
            return true;
        };
        QVERIFY(kadrio_read_subtitle_track(sup.toLocalFile().toUtf8().constData(), -1,
                                           &callbacks, nullptr, &displays, nullptr));
        // The remuxed fixture contains a display at 0 ms and a clear at 600 ms.
        QCOMPARE(displays, QList<qint64>({0, 0, 600000}));
    }

    void convertsSilentVideoAndPreservesConcurrentDestination()
    {
        QTemporaryDir folder;
        const auto output = destination(folder);
        const auto alternate = destination(folder, "alternate.webm");
        auto job = exportJob();
        job.prepare(inspect(QStringLiteral(FIXTURE_DIR "rotated-vfr.mp4")));
        connect(&job, &WebmConverter::changed, this, [&] {
            if (job.state() == WebmConverter::Verifying) {
                QFile other(output.toLocalFile());
                QVERIFY(other.open(QIODevice::WriteOnly | QIODevice::NewOnly));
                QCOMPARE(other.write("someone else's file"), 19);
            }
        });
        job.start(0, -1, output);
        QTRY_VERIFY_WITH_TIMEOUT(!job.busy(), 15000);
        QVERIFY2(job.state() == WebmConverter::AwaitingDestination, qPrintable(job.message()));
        QVERIFY(job.progress() < 100);
        job.saveAs(output);
        QCOMPARE(job.state(), WebmConverter::AwaitingDestination);
        QVERIFY(job.enqueue(inspect(movie), 0, 1, alternate).isEmpty());
        job.saveAs(alternate);
        QCOMPARE(job.state(), WebmConverter::AwaitingDestination);
        QVERIFY(!QFile::exists(alternate.toLocalFile()));
        job.removePending(0);
        job.saveAs(alternate);
        QTRY_COMPARE(job.state(), WebmConverter::Finished);
        QFile other(output.toLocalFile());
        QVERIFY(other.open(QIODevice::ReadOnly));
        QCOMPARE(other.readAll(), "someone else's file");
        kadrio_media_info result{};
        QVERIFY(kadrio_read_file(alternate.toLocalFile().toUtf8().constData(), &result, nullptr, nullptr, nullptr));
        QCOMPARE(result.track_count, 1);
        QCOMPARE(result.audio_index, -1);
    }

    void missingSourceFailsBeforeEncoding()
    {
        QTemporaryDir folder;
        const auto input = folder.filePath("missing.mp4");
        QVERIFY(QFile::copy(movie, input));
        auto job = exportJob();
        job.prepare(inspect(input));
        QVERIFY(QFile::remove(input));
        const auto target = destination(folder);
        job.start(0, 1, target);
        QTRY_COMPARE(job.state(), WebmConverter::Failed);
        QVERIFY(job.message().contains("Cannot read the source"));
        QVERIFY(!QFile::exists(target.toLocalFile()));
        QCOMPARE(job.progress(), 0);
    }

    void lostDestinationCanBeChangedWithoutReencoding()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto directory = folder.filePath("offline");
        const auto target = destination(folder, "offline/movie.webm");
        const auto alternate = destination(folder);
        auto job = exportJob();
        job.prepare(inspect(movie));
        job.start(0, 2, target);
        QCOMPARE(job.state(), WebmConverter::Failed);
        QVERIFY(QDir().mkdir(directory));
        connect(&job, &WebmConverter::changed, this, [&] {
            if (job.state() == WebmConverter::Saving && job.destination() == target)
                QVERIFY(QDir().rmdir(directory));
        });
        job.start(0, 2, target);
        QTRY_COMPARE_WITH_TIMEOUT(job.state(), WebmConverter::AwaitingDestination, 15000);
        QVERIFY(job.progress() < 100);
        QVERIFY(!QFile::exists(target.toLocalFile()));
        job.saveAs(alternate);
        QCOMPARE(job.state(), WebmConverter::Saving);
        QTRY_COMPARE(job.state(), WebmConverter::Finished);
        verifyDecoded(alternate, 32, true);
    }

    void rejectsExistingOutputAndChangedSource()
    {
        QTemporaryDir folder;
        const auto input = folder.filePath("local.mp4");
        QVERIFY(QFile::copy(movie, input));
        const auto output = destination(folder);
        QVERIFY(QFile::copy(movie, output.toLocalFile()));
        auto job = exportJob();
        job.prepare(inspect(input));
        job.start(0, 1, output);
        QCOMPARE(job.state(), WebmConverter::Failed);
        QCOMPARE(QFileInfo(output.toLocalFile()).size(), QFileInfo(movie).size());
        job.start(0, 0, destination(folder, "invalid.webm"));
        QTRY_COMPARE(job.state(), WebmConverter::Failed);
        QVERIFY(job.message().contains("audio"));
        QFile changed(input);
        QVERIFY(changed.open(QIODevice::Append));
        changed.write("changed");
        changed.close();
        job.start(0, 1, destination(folder, "fresh.webm"));
        QTRY_COMPARE(job.state(), WebmConverter::Failed);
        QVERIFY(job.message().contains("changed"));
        QVERIFY(!QFile::exists(folder.filePath("fresh.webm")));
    }

    void cancellationWinsAfterSuccessfulExit_data()
    {
        QTest::addColumn<int>("phase");
        QTest::newRow("verification") << int(WebmConverter::Verifying);
        QTest::newRow("transfer") << int(WebmConverter::Saving);
    }

    void cancellationWinsAfterSuccessfulExit()
    {
        QFETCH(int, phase);
        QTemporaryDir folder;
        const auto output = destination(folder);
        auto job = exportJob();
        job.prepare(inspect(movie));
        connect(&job, &WebmConverter::changed, this, [&] {
            if (job.state() == phase)
                job.cancel();
        });
        job.start(0, 1, output);
        QTRY_COMPARE_WITH_TIMEOUT(job.state(), WebmConverter::Cancelled, 15000);
        QVERIFY(!QFile::exists(output.toLocalFile()));
    }

    void incompleteJobsNeverPublish_data()
    {
        QTest::addColumn<QString>("mode");
        QTest::newRow("disk full") << "disk-full";
        QTest::newRow("bad output with successful exit") << "bad-output";
        QTest::newRow("cancel at 50 percent") << "cancel-job";
    }

    void incompleteJobsNeverPublish()
    {
        QFETCH(QString, mode);
        qputenv("KADRIO_TEST_ENCODER_MODE", mode.toUtf8());
        const auto resetMode = qScopeGuard([] { qunsetenv("KADRIO_TEST_ENCODER_MODE"); });
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto output = destination(folder);
        WebmConverter job(QCoreApplication::applicationFilePath(), QStringLiteral(":disabled:"));
        job.prepare(inspect(movie));
        job.start(0, 2, output);
        if (mode == "cancel-job") {
            QTRY_COMPARE(job.progress(), 50);
            QCOMPARE(job.elapsedMs(), 640);
            job.cancel();
            QTRY_COMPARE(job.state(), WebmConverter::Cancelled);
        } else {
            QTRY_COMPARE(job.state(), WebmConverter::Failed);
            QVERIFY(job.message().contains(mode == "disk-full" ? "No space" : "playback checks"));
        }
        QVERIFY(job.progress() < 100);
        QVERIFY(!QFile::exists(output.toLocalFile()));
        QTRY_VERIFY(QDir(folder.path()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty());
    }

    void retryKeepsPendingJobAndPublishesOnlyOnce_data()
    {
        QTest::addColumn<bool>("cancel");
        QTest::newRow("cancel during encoding") << true;
        QTest::newRow("correct invalid track") << false;
    }

    void retryKeepsPendingJobAndPublishesOnlyOnce()
    {
        QFETCH(bool, cancel);
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto first = destination(folder);
        const auto next = destination(folder, "next.webm");
        const auto source = inspect(movie);
        auto job = exportJob();
        job.prepare(source);
        const auto connection = connect(&job, &WebmConverter::changed, this, [&] {
            if (cancel && job.state() == WebmConverter::Encoding)
                job.cancel();
        });
        job.start(0, cancel ? 2 : 999, first);
        QVERIFY(job.enqueue(source, 0, -1, next).isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(job.state(), cancel ? WebmConverter::Cancelled : WebmConverter::Failed, 15000);
        disconnect(connection);
        QVERIFY(job.completedJobs().isEmpty());
        QCOMPARE(job.pendingJobs().size(), 1);
        QVERIFY(!QFile::exists(first.toLocalFile()));
        QVERIFY(!QFile::exists(next.toLocalFile()));
        job.start(0, 2, first);
        QCOMPARE(job.progress(), 0);
        QVERIFY(job.message().isEmpty());
        QTRY_COMPARE_WITH_TIMEOUT(job.completedJobs().size(), 2, 20000);
        QVERIFY(job.pendingJobs().isEmpty());
        QCOMPARE(job.completedJobs().first().toMap().value("destination").toUrl(), first);
        QCOMPARE(job.completedJobs().last().toMap().value("destination").toUrl(), next);
        verifyDecoded(first, 32, true);
        verifyDecoded(next, 32, false);
    }

    void pendingConversionsKeepSubmissionOrder()
    {
        QTemporaryDir folder;
        const auto first = destination(folder, "first.webm");
        const auto second = destination(folder, "second.webm");
        const auto third = destination(folder, "third.webm");
        const auto source = inspect(movie);
        auto job = exportJob();
        QVERIFY(job.enqueue(source, 0, 2, first).isEmpty());
        QVERIFY(job.enqueue(source, 0, -1, second).isEmpty());
        QVERIFY(job.enqueue(source, 0, 1, third).isEmpty());
        QVERIFY(!job.enqueue(source, 0, 1, second).isEmpty());
        QCOMPARE(job.pendingJobs().size(), 2);
        job.removePending(1);
        QTRY_COMPARE_WITH_TIMEOUT(job.completedJobs().size(), 2, 15000);
        QCOMPARE(job.completedJobs().at(0).toMap().value("destination").toUrl(), first);
        QCOMPARE(job.completedJobs().at(1).toMap().value("destination").toUrl(), second);
        QVERIFY(QFile::exists(first.toLocalFile()));
        QVERIFY(QFile::exists(second.toLocalFile()));
        QVERIFY(!QFile::exists(third.toLocalFile()));
        QVERIFY(job.pendingJobs().isEmpty());
    }

    void abruptExitRestartsInterruptedJobBeforeQueuedAudio()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        QProcess child;
        child.start(QCoreApplication::applicationFilePath(), {"--interrupt-queue", folder.path()});
        QVERIFY(child.waitForFinished(15000));
        QCOMPARE(child.exitCode(), 42);
        const auto first = destination(folder, "first.webm");
        const auto second = destination(folder, "second.mp3");
        QVERIFY(!QFile::exists(first.toLocalFile()));
        QVERIFY(!QFile::exists(second.toLocalFile()));
        QFile journal(QDir(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation))
                          .filePath("pro-conversions.json"));
        QVERIFY(journal.open(QIODevice::ReadOnly));
        const auto active = QJsonDocument::fromJson(journal.readAll()).object().value("active").toObject();
        journal.close();
        const auto temporary = active.value("temporaryPath").toString();
        QVERIFY(!temporary.isEmpty());
        QVERIFY(QFileInfo::exists(QDir(temporary).filePath("output.webm")));

        auto recovered = exportJob();
        QVERIFY(!QFileInfo::exists(temporary));
        QCOMPARE(recovered.pendingJobs().size(), 2);
        recovered.next();
        QTRY_COMPARE_WITH_TIMEOUT(recovered.completedJobs().size(), 2, 20000);
        QCOMPARE(recovered.completedJobs().at(0).toMap().value("destination").toUrl(), first);
        QCOMPARE(recovered.completedJobs().at(1).toMap().value("destination").toUrl(), second);
        verifyDecoded(first, 32, true);
        verifyDecoded(second, 0, true);
        auto reopened = exportJob();
        QVERIFY(reopened.pendingJobs().isEmpty());
        QCOMPARE(reopened.completedJobs().size(), 2);
    }

    void interruptedAndQueuedConversionsRecoverInOrder()
    {
        QTemporaryDir folder;
        const auto journal = folder.filePath("jobs.json");
        const auto source = inspect(movie);
        const auto first = destination(folder, "first.webm");
        const auto second = destination(folder, "second.mp3");
        {
            WebmConverter job(QCoreApplication::applicationFilePath(), journal);
            QVERIFY(job.enqueue(source, 0, 2, first).isEmpty());
            QVERIFY(job.enqueueProfile(source, WebmConverter::Mp3Audio, -1, 2, -1, second).isEmpty());
            QTRY_COMPARE_WITH_TIMEOUT(job.state(), WebmConverter::Failed, 15000);
            QCOMPARE(job.pendingJobs().size(), 1);
        }
        WebmConverter recovered(QCoreApplication::applicationFilePath(), journal);
        QCOMPARE(recovered.pendingJobs().size(), 2);
        QCOMPARE(recovered.pendingJobs().at(0).toMap().value("destination").toString(), first.toLocalFile());
        QCOMPARE(recovered.pendingJobs().at(1).toMap().value("destination").toString(), second.toLocalFile());
        QCOMPARE(recovered.pendingJobs().at(1).toMap().value("profile").toInt(), int(WebmConverter::Mp3Audio));
        recovered.removePending(0);
        WebmConverter recoveredAgain(QCoreApplication::applicationFilePath(), journal);
        QCOMPARE(recoveredAgain.pendingJobs().size(), 1);
        QCOMPARE(recoveredAgain.pendingJobs().at(0).toMap().value("destination").toString(), second.toLocalFile());
        QCOMPARE(recoveredAgain.pendingJobs().at(0).toMap().value("profile").toInt(), int(WebmConverter::Mp3Audio));
    }

    void recoveryRemovesOnlyRecordedOwnedTemporaryDirectory()
    {
        QTemporaryDir folder;
        const auto output = destination(folder, "recover.webm");
        const auto temporary = folder.filePath(".kadrio-recovery");
        QVERIFY(QDir().mkpath(temporary));
        QFile partial(temporary + "/output.webm");
        QVERIFY(partial.open(QIODevice::WriteOnly));
        partial.write("partial conversion");
        partial.close();
        const auto source = inspect(movie);
        const QJsonObject active{{"source", QJsonObject::fromVariantMap(source)},
                                 {"video", 0}, {"audio", 2},
                                 {"destination", output.toString()},
                                 {"temporaryPath", temporary}};
        QFile journal(folder.filePath("jobs.json"));
        QVERIFY(journal.open(QIODevice::WriteOnly));
        journal.write(QJsonDocument(QJsonObject{{"version", 1}, {"active", active}}).toJson());
        journal.close();

        WebmConverter recovered(QCoreApplication::applicationFilePath(), journal.fileName());
        QVERIFY(!QFileInfo::exists(temporary));
        QCOMPARE(recovered.pendingJobs().size(), 1);
        QCOMPARE(recovered.pendingJobs().at(0).toMap().value("destination").toString(), output.toLocalFile());
        QVERIFY(!QFile::exists(output.toLocalFile()));
    }

    void profileFoldersAndManualExtensions()
    {
        QTemporaryDir folder;
        WebmConverter job(QCoreApplication::applicationFilePath(), folder.filePath("jobs.json"));
        const auto input = folder.filePath("movie.mp4");
        const auto path = folder.path();
        QVERIFY(job.setProperty("folders", QVariantMap{{"gif", path}, {"clip", path + "/clips"},
            {"video", path + "/video"}, {"audio", path + "/audio"}, {"subtitle", path + "/subs"}}));
        QCOMPARE(job.clipDestination(input, 100, true).toLocalFile(), path + "/movie-meme-100ms.gif");
        QCOMPARE(job.clipDestination(input, 100, false).toLocalFile(), path + "/clips/movie-meme-100ms.mp4");
        QCOMPARE(job.suggestedDestination(input, WebmConverter::Mp3Audio).toLocalFile(), path + "/audio/movie-converted.mp3");
        QCOMPARE(job.suggestedDestination(input, WebmConverter::SrtSubtitle).toLocalFile(), path + "/subs/movie-converted.srt");
        const auto video = job.suggestedDestination(input, WebmConverter::MP4);
        QCOMPARE(video.toLocalFile(), path + "/video/movie-converted.mp4");
        QCOMPARE(job.withExtension(video, WebmConverter::WebM).toLocalFile(), path + "/video/movie-converted.webm");
    }

    void largeFolderBatchFinishesEveryVideoInOrder()
    {
        QTemporaryDir folder;
        QVERIFY(folder.isValid());
        const auto input = folder.filePath("season");
        QVERIFY(QDir().mkpath(input));
        constexpr int count = 50;
        const auto stem = [](int number) {
            return QStringLiteral("Episode-%1").arg(number, 2, 10, QLatin1Char('0'));
        };
        for (int i = count; i > 0; --i)
            QVERIFY(QFile::copy(movie, QDir(input).filePath(stem(i) + ".mp4")));

        auto job = exportJob();
        job.setProperty("folders", QVariantMap{{"video", folder.path()}});
        const auto batch = job.enqueueFolder(QUrl::fromLocalFile(input));
        QCOMPARE(batch.value("added").toInt(), count);
        QCOMPARE(batch.value("skipped").toInt(), 0);
        QCOMPARE(job.pendingJobs().size(), count - 1);
        QTRY_VERIFY_WITH_TIMEOUT(job.completedJobs().size() == count
                                 || job.state() == WebmConverter::Failed
                                 || job.state() == WebmConverter::AwaitingDestination, 90000);
        QVERIFY2(job.state() == WebmConverter::Finished, qPrintable(job.message()));
        QVERIFY(job.pendingJobs().isEmpty());
        const auto completed = job.completedJobs();
        QCOMPARE(completed.size(), count);
        for (int i = 0; i < count; ++i) {
            const auto output = completed.at(i).toMap().value("destination").toUrl();
            QCOMPARE(output, destination(folder, stem(i + 1) + "-converted.webm"));
            verifyDecoded(output, 32, true);
        }
    }

    void folderBatchQueuesPlayableVideos()
    {
        QTemporaryDir folder;
        const auto input = folder.filePath("inputs");
        QVERIFY(QDir().mkpath(input));
        QVERIFY(QFile::copy(movie, input + "/two.mkv"));
        QVERIFY(QFile::copy(movie, input + "/two.mp4"));
        QVERIFY(QFile::copy(movie, input + "/one.mp4"));
        QVERIFY(QFile::copy(QStringLiteral(FIXTURE_DIR "corrupt.mp4"), input + "/bad.mp4"));
        const auto journal = folder.filePath("jobs.json");
        WebmConverter job(QCoreApplication::applicationFilePath(), journal);
        job.setProperty("folders", QVariantMap{{"video", folder.path()}});
        QFile taken(folder.filePath("two-converted.webm"));
        QVERIFY(taken.open(QIODevice::WriteOnly));
        const auto result = job.enqueueFolder(QUrl::fromLocalFile(input));
        QCOMPARE(result.value("added").toInt(), 3);
        QCOMPARE(result.value("skipped").toInt(), 1);
        QTRY_COMPARE_WITH_TIMEOUT(job.state(), WebmConverter::Failed, 15000);
        job.setProperty("folders", QVariantMap());
        QCOMPARE(job.pendingJobs().size(), 2);
        QCOMPARE(job.pendingJobs().at(0).toMap().value("destination").toString(), folder.filePath("two-converted-2.webm"));
        QCOMPARE(job.pendingJobs().at(1).toMap().value("destination").toString(), folder.filePath("two-converted-3.webm"));
        WebmConverter recovered(QCoreApplication::applicationFilePath(), journal);
        QCOMPARE(recovered.pendingJobs().size(), 3);
    }

    void missingEncoderReportsRepair()
    {
        QTemporaryDir folder;
        WebmConverter job(folder.filePath("missing"), QStringLiteral(":disabled:"));
        job.prepare(inspect(movie));
        job.start(0, 1, destination(folder));
        QCOMPARE(job.state(), WebmConverter::Failed);
        QVERIFY(job.message().contains("Reinstall"));
    }
};

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("Kadrio Converter Tests");
    QStandardPaths::setTestModeEnabled(true);
    if (app.arguments().value(1) == "-hide_banner")
        return fakeEncoder(app.arguments().last());
    if (app.arguments().value(1) == "--interrupt-queue")
        return interruptQueue(app.arguments().value(2));
    ConverterTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_converter.moc"
