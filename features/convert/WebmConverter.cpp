#include "WebmConverter.h"
#include "media/reader.h"

#include <QCoreApplication>
#include <QBuffer>
#include <QDesktopServices>
#include <QPainter>
#include <QPainterPath>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSet>
#include <QTextLayout>
#include <QtConcurrentRun>

#include <algorithm>
#include <cstring>
#include <QScopeGuard>
#include <QUuid>
#include <system_error>
#ifdef Q_OS_WIN
#include <qt_windows.h>
#else
#include <stdio.h>
#include <cerrno>
#include <fcntl.h>
#endif

namespace {
bool isClip(WebmConverter::Profile profile)
{
    return profile == WebmConverter::MemeGif || profile == WebmConverter::MemeMp4;
}

bool validClip(const QVariantMap &clip, qint64 limitMs, bool gif, int audio)
{
    const qint64 start = clip.value("start").toLongLong();
    const qint64 end = clip.value("end").toLongLong();
    const int width = clip.value("width").toInt();
    const int height = clip.value("height").toInt();
    const double x = clip.value("x").toDouble(), y = clip.value("y").toDouble();
    const double w = clip.value("w").toDouble(), h = clip.value("h").toDouble();
    const int quality = clip.value("quality").toInt();
    return start >= 0 && end <= limitMs && end - start >= 1000
        && (end - start <= 10000 || (!gif && clip.value("longer").toBool()))
        && (!gif || audio == -1) && width >= 2 && height >= 2 && width <= 1280 && height <= 1280
        && (gif || (!(width % 2) && !(height % 2)))
        && x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= 1.000001 && y + h <= 1.000001
        && quality >= 0 && quality <= 2;
}

QByteArray renderCaption(const QVariantMap &clip)
{
    const auto text = clip.value("caption").toString().trimmed();
    const int w = clip.value("width").toInt(), h = clip.value("height").toInt();
    if (text.isEmpty() || w < 2 || h < 2 || w > 1280 || h > 1280)
        return {};
    QImage layer(w, h, QImage::Format_ARGB32_Premultiplied);
    layer.fill(Qt::transparent);
    QPainter painter(&layer);
    painter.setRenderHint(QPainter::Antialiasing);
    QFont font(clip.value("font").toString());
    font.setBold(true);
    font.setPixelSize(std::max(2, std::min(w, h) * qBound(5, clip.value("size").toInt(), 25) / 100));
    const double stroke = font.pixelSize() * clip.value("stroke").toDouble() / 100;
    const double margin = h * qBound(3, clip.value("margin").toInt(), 25) / 100.0;
    const double lineWidth = w * .88 - stroke;
    if (lineWidth <= 0 || text.size() > 180)
        return {};

    QTextLayout layout(text, font);
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    layout.setTextOption(option);
    layout.beginLayout();
    QPainterPath letters;
    double y = 0;
    for (;;) {
        auto line = layout.createLine();
        if (!line.isValid())
            break;
        line.setLineWidth(lineWidth);
        QPainterPath row;
        row.addText(0, y + line.ascent(), font, text.mid(line.textStart(), line.textLength()).trimmed());
        row.translate(-row.boundingRect().center().x(), 0);
        letters.addPath(row);
        y += line.height() + stroke;
    }
    layout.endLayout();
    const auto bounds = letters.boundingRect();
    if (bounds.isEmpty() || bounds.width() + stroke > w || bounds.height() + stroke + margin > h)
        return {};
    painter.translate(w / 2.0, clip.value("top").toBool()
                      ? margin + stroke / 2 - bounds.top() : h - margin - stroke / 2 - bounds.bottom());
    painter.strokePath(letters, QPen(QColor(clip.value("outline").toString()),
                       stroke,
                       Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.fillPath(letters, QColor(clip.value("color").toString()));
    painter.end();
    QBuffer buffer;
    buffer.open(QIODevice::WriteOnly);
    layer.save(&buffer, "PNG");
    return buffer.data();
}

QString bundledTool()
{
#ifdef Q_OS_WIN
    return QCoreApplication::applicationDirPath() + "/kadrio-ffmpeg.exe";
#else
    return QCoreApplication::applicationDirPath() + "/kadrio-ffmpeg";
#endif
}

QString destinationKey(const QUrl &url)
{
    const QFileInfo file(url.toLocalFile());
    auto key = file.dir().canonicalPath() + '/' + file.fileName();
#ifdef Q_OS_WIN
    key = key.toCaseFolded();
#endif
    return key;
}

QString extensionForProfile(WebmConverter::Profile profile)
{
    switch (profile) {
    case WebmConverter::WebM: return "webm";
    case WebmConverter::MP4: return "mp4";
    case WebmConverter::MkvCopy: return "mkv";
    case WebmConverter::Mp3Audio: return "mp3";
    case WebmConverter::SrtSubtitle: return "srt";
    case WebmConverter::SupSubtitle: return "sup";
    case WebmConverter::MemeMp4: return "mp4";
    case WebmConverter::MemeGif: return "gif";
    }
    return {};
}

QString nameForProfile(WebmConverter::Profile profile)
{
    switch (profile) {
    case WebmConverter::WebM: return WebmConverter::tr("WebM");
    case WebmConverter::MP4: return WebmConverter::tr("MP4");
    case WebmConverter::MkvCopy: return WebmConverter::tr("MKV stream copy");
    case WebmConverter::Mp3Audio: return WebmConverter::tr("MP3 audio");
    case WebmConverter::SrtSubtitle: return WebmConverter::tr("SRT subtitles");
    case WebmConverter::SupSubtitle: return WebmConverter::tr("SUP subtitles");
    case WebmConverter::MemeMp4: return WebmConverter::tr("MP4 clip");
    case WebmConverter::MemeGif: return WebmConverter::tr("Animated GIF");
    }
    return {};
}

bool validDestination(const QUrl &url, WebmConverter::Profile profile)
{
    const QFileInfo target(url.toLocalFile());
    return url.isLocalFile() && url.host().isEmpty() && target.isAbsolute()
        && target.suffix().compare(extensionForProfile(profile), Qt::CaseInsensitive) == 0
        && target.dir().exists() && !target.exists() && !target.isSymLink();
}

void removeOwnedTemporaryDirectory(const QString &temporaryPath, const QUrl &destinationUrl)
{
    if (temporaryPath.isEmpty())
        return;
    const QFileInfo temporary(temporaryPath);
    const QFileInfo destination(destinationUrl.toLocalFile());
    const auto parent = temporary.dir().canonicalPath();
    if (!temporary.isDir() || temporary.isSymLink() || parent.isEmpty()
        || (parent != QDir::temp().canonicalPath() && parent != destination.dir().canonicalPath())
        || !temporary.fileName().startsWith(".kadrio-")) {
        return;
    }
    QDir(temporaryPath).removeRecursively();
}

QString checkSource(const QVariantMap &source, WebmConverter::Profile profile, int video, int audio,
                    int subtitle, qint64 &durationUs, int &transfer)
{
    const auto path = source.value("path").toString();
    kadrio_media_info info{};
    kadrio_error error{};
    if (!QFileInfo(path).isAbsolute()
        || !kadrio_read_file(path.toUtf8().constData(), &info, nullptr, nullptr, &error)) {
        return WebmConverter::tr("Cannot read the source file. %1").arg(QString::fromUtf8(error.message));
    }
    if (QString::fromLatin1(info.identity) != source.value("identity").toString()
        || info.size_bytes != source.value("sizeBytes").toLongLong()
        || info.modified_seconds != source.value("modifiedSeconds").toLongLong()) {
        return WebmConverter::tr("The file has changed. Open it again before converting.");
    }
    const bool videoProfile = profile == WebmConverter::WebM || profile == WebmConverter::MP4
        || profile == WebmConverter::MkvCopy || isClip(profile);
    if (videoProfile) {
        if (video < 0 || video >= info.track_count || info.tracks[video].kind != KADRIO_VIDEO
            || info.tracks[video].attached_picture
            || (profile != WebmConverter::MkvCopy && !info.tracks[video].decoder_available)
            || audio < -1 || audio >= info.track_count
            || (audio >= 0 && (info.tracks[audio].kind != KADRIO_AUDIO
                || (profile != WebmConverter::MkvCopy && !info.tracks[audio].decoder_available)))) {
            return WebmConverter::tr("Choose a valid video and an available audio track or no audio.");
        }
        const auto &track = info.tracks[video];
        if (profile != WebmConverter::MkvCopy && ((profile == WebmConverter::MP4 && track.hdr) || track.width <= 0 || track.height <= 0
            || qint64(track.width) * track.height > KADRIO_MAX_PIXELS)) {
            return WebmConverter::tr("Choose WebM or MKV for HDR. Video must fit within 8192 × 4320 pixels.");
        }
        if (isClip(profile)) {
            const auto clip = source.value("clip").toMap();
            const auto end = track.end_us > 0 ? track.end_us : info.duration_us;
            if (track.hdr || !validClip(clip, end / 1000, profile == WebmConverter::MemeGif, audio))
                return WebmConverter::tr("Choose a valid crop and time range on an SDR video.");
            durationUs = (clip.value("end").toLongLong() - clip.value("start").toLongLong()) * 1000;
            return {};
        }
        if (track.hdr)
            transfer = track.color_transfer;
        durationUs = track.end_us;
        if (audio >= 0) {
            const auto audioEnd = info.tracks[audio].end_us;
            durationUs = durationUs > 0 && audioEnd > 0 ? std::max<qint64>(durationUs, audioEnd) : 0;
        }
    } else if (profile == WebmConverter::Mp3Audio) {
        if (audio < 0 || audio >= info.track_count || info.tracks[audio].kind != KADRIO_AUDIO
            || !info.tracks[audio].decoder_available) {
            return WebmConverter::tr("Choose an available audio track to extract.");
        }
        durationUs = info.tracks[audio].end_us;
    } else {
        const bool wantsText = profile == WebmConverter::SrtSubtitle;
        if (subtitle < 0 || subtitle >= info.track_count || info.tracks[subtitle].kind != KADRIO_SUBTITLE
            || (wantsText && !info.tracks[subtitle].text_subtitle)
            || (!wantsText && !info.tracks[subtitle].bitmap_subtitle)) {
            return wantsText ? WebmConverter::tr("Choose a text subtitle track to export.")
                             : WebmConverter::tr("Choose a bitmap subtitle track to export.");
        }
        durationUs = info.tracks[subtitle].end_us;
    }
    if (durationUs <= 0)
        durationUs = info.duration_us;
    return {};
}

bool hasSample(const QByteArray &path, kadrio_track_kind kind)
{
    // Each reader skips unrelated packets without decoding them. A delayed
    // audio track can start thousands of video frames into a valid movie.
    kadrio_stream_request request{kind, 0, 48000, 2};
    bool found = false;
    auto sample = [](const kadrio_frame *frame, void *user) {
        *static_cast<bool *>(user) = frame->kind == KADRIO_VIDEO
            ? frame->rgba != nullptr : frame->sample_count > 0;
        return false;
    };
    return kadrio_read_stream(path.constData(), &request, sample, &found, nullptr) && found;
}

bool verifyWebm(const std::shared_ptr<QTemporaryDir> &directory, bool audio, qint64 durationUs, int transfer)
{
    const auto path = directory->filePath("output.webm");
    // The inspector uses the same demuxer for Matroska and WebM.
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly) || !file.read(4096).contains("\x42\x82\x84webm")) {
        return false;
    }
    file.close();
    kadrio_media_info info{};
    const auto encoded = path.toUtf8();
    if (!kadrio_read_file(encoded.constData(), &info, nullptr, nullptr, nullptr)
        || (transfer && info.tracks[0].color_transfer != transfer)
        || info.track_count != (audio ? 2 : 1)
        || info.video_index != 0 || std::strcmp(info.tracks[0].codec, "vp9")
        || (audio && (info.audio_index != 1 || std::strcmp(info.tracks[1].codec, "opus")
                      || info.tracks[1].channels != 2))) {
        return false;
    }
    if (!hasSample(encoded, KADRIO_VIDEO) || (audio && !hasSample(encoded, KADRIO_AUDIO))) {
        return false;
    }
    return durationUs <= 0 || (info.duration_us > 0
        && std::abs(info.duration_us - durationUs) <= std::max<qint64>(250000, durationUs / 100));
}

bool verifyExport(WebmConverter::Profile profile, const std::shared_ptr<QTemporaryDir> &directory,
                  const QVariantMap &source, int video, int audio, int subtitle, qint64 durationUs)
{
    const auto path = directory->filePath("output." + extensionForProfile(profile));
    const auto encoded = path.toUtf8();
    if (isClip(profile)) {
        const auto clip = source.value("clip").toMap();
        const bool gif = profile == WebmConverter::MemeGif;
        kadrio_media_info info{};
        int frames = 0;
        auto count = [](const kadrio_frame *frame, void *data) {
            if (frame->kind == KADRIO_VIDEO)
                ++*static_cast<int *>(data);
            return true;
        };
        if (!kadrio_read_file(encoded.constData(), &info, count, &frames, nullptr)
            || frames < 2 || info.video_index != 0 || info.track_count != (audio >= 0 ? 2 : 1)
            || std::strcmp(info.tracks[0].codec, gif ? "gif" : "h264")
            || info.tracks[0].width != clip.value("width").toInt()
            || info.tracks[0].height != clip.value("height").toInt()
            || std::abs(info.duration_us - durationUs) > (gif ? 10000 : 100000))
            return false;
        if (gif) {
            if (frames != (durationUs * 15 + 500000) / 1000000) return false;
            QFile output(path);
            return output.open(QIODevice::ReadOnly)
                && output.read(2048).contains(QByteArray::fromHex("4e45545343415045322e3003010000"));
        }
        return audio < 0 || (info.audio_index == 1 && !std::strcmp(info.tracks[1].codec, "aac"));
    }
    if (profile == WebmConverter::WebM)
        return verifyWebm(directory, audio >= 0, durationUs, source.value("exportTransfer").toInt());

    if (profile == WebmConverter::SrtSubtitle) {
        bool found = false;
        const auto cue = [](int64_t, int64_t, const char *text, int length, bool, void *user) {
            if (length > 0 && text && !std::all_of(text, text + length, [](char c) { return c == '\0'; }))
                *static_cast<bool *>(user) = true;
            return true;
        };
        return QFileInfo(path).size() > 0
            && kadrio_read_subtitles(encoded.constData(), -1, cue, nullptr, &found, nullptr) && found;
    }
    if (profile == WebmConverter::SupSubtitle) {
        bool found = false;
        const auto text = [](int64_t, int64_t, const char *, int, bool, void *) { return true; };
        const auto bitmap = [](int64_t, int64_t, const kadrio_subtitle_bitmap *rect, void *user) {
            if (rect && rect->indices && rect->width > 0 && rect->height > 0)
                *static_cast<bool *>(user) = true;
            return true;
        };
        const kadrio_subtitle_callbacks callbacks{text, nullptr, nullptr, bitmap};
        return QFileInfo(path).size() > 0
            && kadrio_read_subtitle_track(encoded.constData(), -1, &callbacks, nullptr, &found, nullptr)
            && found;
    }

    kadrio_media_info output{};
    if (!kadrio_read_file(encoded.constData(), &output, nullptr, nullptr, nullptr))
        return false;
    if (profile == WebmConverter::Mp3Audio) {
        return output.track_count == 1 && output.audio_index == 0
            && !std::strcmp(output.tracks[0].codec, "mp3") && hasSample(encoded, KADRIO_AUDIO)
            && (durationUs <= 0 || (output.duration_us > 0
                && std::abs(output.duration_us - durationUs) <= std::max<qint64>(500000, durationUs / 100)));
    }

    const int expectedTracks = 1 + (audio >= 0 ? 1 : 0);
    if (output.track_count != expectedTracks || output.video_index != 0
        || output.tracks[0].kind != KADRIO_VIDEO) {
        return false;
    }
    if (profile == WebmConverter::MP4 && std::strcmp(output.tracks[0].codec, "h264"))
        return false;
    if (profile == WebmConverter::MkvCopy) {
        kadrio_media_info original{};
        const auto sourcePath = source.value("path").toString().toUtf8();
        if (!kadrio_read_file(sourcePath.constData(), &original, nullptr, nullptr, nullptr)
            || video < 0 || video >= original.track_count
            || (original.tracks[video].hdr && output.tracks[0].color_transfer != original.tracks[video].color_transfer)
            || std::strcmp(output.tracks[0].codec, original.tracks[video].codec)) {
            return false;
        }
    }
    if (profile != WebmConverter::MkvCopy && !hasSample(encoded, KADRIO_VIDEO))
        return false;
    if (audio >= 0) {
        if (output.audio_index != 1 || output.tracks[1].kind != KADRIO_AUDIO)
            return false;
        if (profile == WebmConverter::MP4 && std::strcmp(output.tracks[1].codec, "aac"))
            return false;
        if (profile == WebmConverter::MkvCopy) {
            kadrio_media_info original{};
            const auto sourcePath = source.value("path").toString().toUtf8();
            if (!kadrio_read_file(sourcePath.constData(), &original, nullptr, nullptr, nullptr)
                || std::strcmp(output.tracks[1].codec, original.tracks[audio].codec)) {
                return false;
            }
        }
        if (profile != WebmConverter::MkvCopy && !hasSample(encoded, KADRIO_AUDIO))
            return false;
    }
    Q_UNUSED(subtitle)
    return durationUs <= 0 || (output.duration_us > 0
        && std::abs(output.duration_us - durationUs) <= std::max<qint64>(500000, durationUs / 100));
}
} // namespace

WebmConverter::WebmConverter(QObject *parent)
    : WebmConverter(bundledTool(), QString(), parent)
{
    discoverCapabilities();
}

bool WebmConverter::profileAvailable(Profile profile) const
{
    switch (profile) {
    case WebM: return m_webmAvailable;
    case MemeMp4:
    case MP4: return !m_h264Encoder.isEmpty() && m_aacAvailable;
    case MkvCopy: return m_mkvAvailable;
    case Mp3Audio: return m_mp3Available;
    case SrtSubtitle: return m_srtAvailable;
    case SupSubtitle: return m_supAvailable;
    case MemeGif: return m_gifAvailable;
    }
    return false;
}

void WebmConverter::discoverCapabilities()
{
    const auto query = [this](const QStringList &arguments) {
        QProcess process;
        process.start(m_tool, arguments);
        if (!process.waitForStarted(1000))
            return QByteArray{};
        if (!process.waitForFinished(3000)) {
            process.kill();
            process.waitForFinished();
        }
        return process.readAllStandardOutput() + process.readAllStandardError();
    };
    const auto encoders = query({"-hide_banner", "-encoders"});
    const auto muxers = query({"-hide_banner", "-muxers"});
    const auto has = [](const QByteArray &list, const QByteArray &name) {
        return list.contains(name + ' ');
    };
    if (has(encoders, "libx264"))
        m_h264Encoder = "libx264";
    else if (has(encoders, "libopenh264"))
        m_h264Encoder = "libopenh264";
    m_webmAvailable = has(encoders, "libvpx-vp9") && has(encoders, "libopus")
        && has(muxers, "webm");
    m_mkvAvailable = has(muxers, "matroska");
    m_aacAvailable = has(encoders, "aac") && has(muxers, "mp4");
    m_mp3Available = has(encoders, "libmp3lame") && has(muxers, "mp3");
    m_srtAvailable = has(encoders, "srt") && has(muxers, "srt");
    m_supAvailable = has(muxers, "sup");
    const auto filters = query({"-hide_banner", "-filters"});
    m_gifAvailable = has(encoders, "gif") && has(muxers, "gif")
        && has(filters, "palettegen") && has(filters, "paletteuse");
    emit changed();
}

WebmConverter::WebmConverter(const QString &tool, QObject *parent)
    : WebmConverter(tool, QStringLiteral(":disabled:"), parent)
{
}

WebmConverter::WebmConverter(const QString &tool, const QString &journalPath, QObject *parent)
    : QObject(parent), m_tool(tool), m_journalPath(journalPath)
{
    if (m_journalPath == QStringLiteral(":disabled:")) {
        m_journalPath.clear();
    } else if (m_journalPath.isEmpty()) {
        const auto dataPath = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
        if (!dataPath.isEmpty())
            m_journalPath = QDir(dataPath).filePath("pro-conversions.json");
    }
    loadJournal();
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, &m_process, &QProcess::kill);
    connect(&m_process, &QProcess::readyReadStandardOutput, this, &WebmConverter::readProgress);
    connect(&m_process, &QProcess::readyReadStandardError, this, &WebmConverter::readDiagnostics);
    connect(&m_process, &QProcess::finished, this, &WebmConverter::processFinished);
    connect(&m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            m_timeout.stop();
            if (m_state == Cancelling) {
                m_hasActive = false;
                saveJournal();
                setState(Cancelled);
            } else {
                setState(Failed, tr("Could not start the bundled encoder. Reinstall Kadrio Pro."));
            }
        }
    });
}

WebmConverter::~WebmConverter()
{
    if (m_cancelSave)
        m_cancelSave->store(true);
    m_process.disconnect(this);
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished();
    }
}

bool WebmConverter::busy() const
{
    return m_state == Checking || m_state == Encoding || m_state == Verifying
        || m_state == Saving || m_state == Cancelling;
}

QVariantList WebmConverter::pendingJobs() const
{
    QVariantList jobs;
    for (const auto &job : m_pending) {
        jobs.append(QVariantMap{{"name", job.source.value("name")},
                                {"destination", job.destination.toLocalFile()},
                                {"profileName", nameForProfile(job.profile)},
                                {"clipSource", isClip(job.profile) ? job.source : QVariantMap{}},
                                {"audioIndex", job.audio},
                                {"profile", int(job.profile)}});
    }
    return jobs;
}

QString WebmConverter::enqueue(const QVariantMap &source, int video, int audio, const QUrl &destination)
{
    return enqueueProfile(source, WebM, video, audio, -1, destination);
}

QString WebmConverter::enqueueProfile(const QVariantMap &source, Profile profile, int video, int audio,
                                      int subtitle, const QUrl &destination)
{
    if (!profileAvailable(profile))
        return tr("This export profile is not available in the bundled FFmpeg.");
    const bool videoProfile = profile == WebM || profile == MP4 || profile == MkvCopy || isClip(profile);
    if (source.isEmpty() || (videoProfile && video < 0) || !validDestination(destination, profile)) {
        return tr("Choose valid tracks and an unused local .%1 filename.").arg(extensionForProfile(profile));
    }
    const auto target = destinationKey(destination);
    if (((busy() || m_state == AwaitingDestination) && destinationKey(m_destination) == target)
        || std::any_of(m_pending.cbegin(), m_pending.cend(),
                       [&](const Job &job) { return destinationKey(job.destination) == target; })) {
        return tr("That filename is already reserved by a conversion.");
    }
    if (isClip(profile) && !validClip(source.value("clip").toMap(),
                                      source.value("durationMs").toLongLong(), profile == MemeGif, audio))
        return tr("Check the clip duration and crop.");
    m_pending.append({source, video, audio, subtitle, profile, destination});
    saveJournal();
    emit changed();
    if (m_state == Idle || m_state == Finished) {
        next();
    }
    return {};
}

QVariantMap WebmConverter::enqueueFolder(const QUrl &folderUrl)
{
    const QFileInfo root(folderUrl.toLocalFile());
    if (!folderUrl.isLocalFile() || !folderUrl.host().isEmpty() || !root.isDir())
        return {{"added", 0}, {"skipped", 0}, {"error", tr("Choose an existing local folder.")}};

    int added = 0;
    int skipped = 0;
    const QSet<QString> formats{"mp4", "mkv", "mov", "m4v", "webm", "3gp"};
    QDirIterator iterator(root.absoluteFilePath(), QDir::Files | QDir::Readable | QDir::NoSymLinks,
                          QDirIterator::Subdirectories);
    QStringList paths;
    while (iterator.hasNext()) {
        const QFileInfo file(iterator.next());
        if (formats.contains(file.suffix().toCaseFolded()))
            paths.append(file.absoluteFilePath());
    }
    // Filesystem enumeration order varies across machines and after recovery.
    std::sort(paths.begin(), paths.end(), [](const QString &a, const QString &b) {
        const int order = a.compare(b, Qt::CaseInsensitive);
        return order == 0 ? a < b : order < 0;
    });
    for (const auto &inputPath : paths) {
        const QFileInfo file(inputPath);
        kadrio_media_info info{};
        const auto encodedPath = inputPath.toUtf8();
        if (!kadrio_read_file(encodedPath.constData(), &info, nullptr, nullptr, nullptr)
            || info.video_index < 0 || info.video_index >= info.track_count) {
            ++skipped;
            continue;
        }
        const auto &videoTrack = info.tracks[info.video_index];
        if (videoTrack.kind != KADRIO_VIDEO || !videoTrack.decoder_available
            || videoTrack.attached_picture || videoTrack.width <= 0
            || videoTrack.height <= 0 || qint64(videoTrack.width) * videoTrack.height > KADRIO_MAX_PIXELS) {
            ++skipped;
            continue;
        }
        int audio = info.audio_index;
        if (audio < 0 || audio >= info.track_count || info.tracks[audio].kind != KADRIO_AUDIO
            || !info.tracks[audio].decoder_available) {
            audio = -1;
        }
        const QVariantMap source{{"path", inputPath}, {"name", file.fileName()},
                                 {"durationMs", qint64(info.duration_us / 1000)},
                                 {"identity", QString::fromLatin1(info.identity)},
                                 {"sizeBytes", qint64(info.size_bytes)},
                                 {"modifiedSeconds", qint64(info.modified_seconds)}};
        const auto output = outputPath(inputPath, WebM, "-converted", true);
        const QFileInfo directory(QFileInfo(output.toLocalFile()).absolutePath());
        if (!directory.isDir() || !directory.isWritable())
            return {{"added", added}, {"skipped", skipped},
                    {"error", tr("Cannot write to %1. Already queued %2 videos.").arg(directory.filePath()).arg(added)}};
        if (enqueue(source, info.video_index, audio, output).isEmpty())
            ++added;
        else
            ++skipped;
    }
    return {{"added", added}, {"skipped", skipped}};
}

void WebmConverter::removePending(int index)
{
    if (index >= 0 && index < m_pending.size()) {
        m_pending.removeAt(index);
        saveJournal();
        emit changed();
    }
}

void WebmConverter::next()
{
    if (busy() || m_state == AwaitingDestination || m_pending.isEmpty()) {
        return;
    }
    const auto job = m_pending.takeFirst();
    if (m_state == Failed || m_state == Cancelled)
        m_hasActive = false;
    m_active = job;
    m_hasActive = true;
    saveJournal();
    prepareProfile(job.source, job.profile);
    startProfile(job.profile, job.video, job.audio, job.subtitle, job.destination);
}

void WebmConverter::loadJournal()
{
    if (m_journalPath.isEmpty())
        return;
    QFile file(m_journalPath);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const auto document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject() || document.object().value("version").toInt() != 1)
        return;

    const auto readJob = [](const QJsonValue &value, Job &job) {
        if (!value.isObject())
            return false;
        const auto object = value.toObject();
        job.source = object.value("source").toObject().toVariantMap();
        job.video = object.value("video").toInt(-1);
        job.audio = object.value("audio").toInt(-1);
        job.subtitle = object.value("subtitle").toInt(-1);
        job.profile = Profile(object.value("profile").toInt(WebM));
        job.destination = QUrl(object.value("destination").toString());
        job.temporaryPath = object.value("temporaryPath").toString();
        const bool videoProfile = job.profile == WebM || job.profile == MP4 || job.profile == MkvCopy || isClip(job.profile);
        const bool validSelection = videoProfile ? job.video >= 0
            : job.profile == Mp3Audio ? job.audio >= 0 : job.subtitle >= 0;
        return job.profile >= WebM && job.profile <= MemeMp4 && !job.source.isEmpty()
            && job.destination.isLocalFile() && validSelection;
    };
    const auto object = document.object();
    if (object.value("active").isObject()) {
        Job recovered;
        if (readJob(object.value("active"), recovered)) {
            removeOwnedTemporaryDirectory(recovered.temporaryPath, recovered.destination);
            recovered.temporaryPath.clear();
            m_pending.prepend(recovered);
        }
    }
    const auto pending = object.value("pending").toArray();
    for (const auto &value : pending) {
        Job job;
        if (readJob(value, job))
            m_pending.append(job);
    }
    for (const auto &value : object.value("completed").toArray()) {
        if (value.isObject())
            m_completed.append(value.toObject().toVariantMap());
    }
    // Rewrite the journal without the stale active marker. It is now a queued
    // job and will be source-checked again if the user resumes it.
    saveJournal();
}

void WebmConverter::saveJournal() const
{
    if (m_journalPath.isEmpty())
        return;
    const auto encodeJob = [](const Job &job) {
        return QJsonObject{{"source", QJsonObject::fromVariantMap(job.source)},
                           {"video", job.video}, {"audio", job.audio},
                           {"subtitle", job.subtitle}, {"profile", int(job.profile)},
                           {"destination", job.destination.toString(QUrl::FullyEncoded)},
                           {"temporaryPath", job.temporaryPath}};
    };
    QJsonArray pending;
    for (const auto &job : m_pending)
        pending.append(encodeJob(job));
    QJsonArray completed;
    for (const auto &job : m_completed)
        completed.append(QJsonObject::fromVariantMap(job.toMap()));
    QJsonObject root{{"version", 1}, {"pending", pending}, {"completed", completed}};
    if (m_hasActive)
        root.insert("active", encodeJob(m_active));
    const QFileInfo target(m_journalPath);
    QDir().mkpath(target.absolutePath());
    QSaveFile file(m_journalPath);
    if (file.open(QIODevice::WriteOnly)) {
        file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        file.commit();
    }
}

void WebmConverter::setState(State state, const QString &message)
{
    m_state = state;
    m_message = message;
    if (!busy() && state != AwaitingDestination) {
        m_directory.reset();
        if (m_hasActive && !m_active.temporaryPath.isEmpty()) {
            m_active.temporaryPath.clear();
            saveJournal();
        }
    }
    emit changed();
}

QUrl WebmConverter::clipDestination(const QString &path, qint64 start, bool gif) const
{
    return outputPath(path, gif ? MemeGif : MemeMp4, QString("-meme-%1ms").arg(start));
}

QUrl WebmConverter::suggestedDestination(const QString &path, Profile profile) const
{
    return outputPath(path, profile, "-converted");
}

QUrl WebmConverter::withExtension(const QUrl &file, Profile profile) const
{
    const QFileInfo info(file.toLocalFile());
    return QUrl::fromLocalFile(info.dir().filePath(info.completeBaseName() + "." + extensionForProfile(profile)));
}

QUrl WebmConverter::outputPath(const QString &path, Profile profile, const QString &suffix, bool batch) const
{
    const auto category = profile == MemeGif ? "gif" : profile == MemeMp4 ? "clip"
        : profile == Mp3Audio ? "audio" : (profile == SrtSubtitle || profile == SupSubtitle) ? "subtitle" : "video";
    const auto folder = QDir::fromNativeSeparators(m_folders.value(category).toString());
    const QFileInfo file(path);
    const auto dir = QDir::isAbsolutePath(folder) ? QDir(folder) : file.dir();
    const auto stem = file.completeBaseName() + suffix;
    for (int n = 1; ; ++n) {
        const auto name = stem + (n == 1 ? QString() : "-" + QString::number(n)) + "." + extensionForProfile(profile);
        const QFileInfo target(dir.filePath(name));
        // Interactive dialogs probe for collisions asynchronously, including on mapped drives.
        if (!batch)
            return QUrl::fromLocalFile(target.filePath());
        if (target.exists() || target.isSymLink())
            continue;
        const auto url = QUrl::fromLocalFile(target.filePath());
        const auto key = destinationKey(url);
        if ((busy() || m_state == AwaitingDestination) && destinationKey(m_destination) == key)
            continue;
        if (std::none_of(m_pending.cbegin(), m_pending.cend(),
                         [&](const Job &job) { return destinationKey(job.destination) == key; }))
            return url;
    }
}

QString WebmConverter::captionImage(const QVariantMap &clip) const
{
    const auto png = renderCaption(clip);
    return png.isEmpty() ? QString() : "data:image/png;base64," + QString::fromLatin1(png.toBase64());
}

QString WebmConverter::reviseClip(const QUrl &destination, const QVariantMap &clip, int audio)
{
    for (auto &job : m_pending) {
        if (job.destination != destination || !isClip(job.profile))
            continue;
        if (!validClip(clip, job.source.value("durationMs").toLongLong(), job.profile == MemeGif, audio))
            return tr("Check the clip duration and crop.");
        job.source.insert("clip", clip);
        job.audio = audio;
        saveJournal();
        emit changed();
        return {};
    }
    return tr("This job has left the queue. Open a new clip to make another copy.");
}

void WebmConverter::retryClip()
{
    if (isClip(m_profile) && (m_state == Failed || m_state == Cancelled))
        startProfile(m_profile, m_video, m_audio, -1, m_destination);
}

void WebmConverter::revealResult() const
{
    if (m_state == Finished)
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(m_destination.toLocalFile()).absolutePath()));
}

void WebmConverter::prepare(const QVariantMap &source)
{
    prepareProfile(source, WebM);
}

void WebmConverter::prepareProfile(const QVariantMap &source, Profile profile)
{
    if (busy() || m_state == AwaitingDestination) {
        return;
    }
    m_source = source;
    m_profile = profile;
    m_destination = source.isEmpty() ? QUrl() : suggestedDestination(source.value("path").toString(), profile);
    m_progress = 0;
    m_elapsedUs = 0;
    emit sourceChanged();
    emit progressChanged();
    setState(Idle);
}

void WebmConverter::start(int video, int audio, const QUrl &destination)
{
    startProfile(WebM, video, audio, -1, destination);
}

void WebmConverter::startProfile(Profile profile, int video, int audio, int subtitle,
                                 const QUrl &destination)
{
    if (busy() || m_state == AwaitingDestination || m_source.isEmpty()) {
        return;
    }
    m_destination = destination;
    m_profile = profile;
    m_video = video;
    m_audio = audio;
    m_subtitle = subtitle;
    m_durationUs = m_source.value("durationMs").toLongLong() * 1000;
    m_elapsedUs = m_progress = 0;
    m_recordUs = -1;
    m_lines.clear();
    m_diagnostics.clear();
    emit progressChanged();
    if (!validDestination(destination, profile)) {
        setState(Failed, tr("Choose a new .%1 filename in an existing local folder.")
                 .arg(extensionForProfile(profile)));
        return;
    }
    const auto target = destinationKey(destination);
    if (std::any_of(m_pending.cbegin(), m_pending.cend(),
                    [&](const Job &job) { return destinationKey(job.destination) == target; })) {
        setState(Failed, tr("That filename is already reserved by a conversion."));
        return;
    }
    if (!QFileInfo(m_tool).isAbsolute() || !QFileInfo(m_tool).isExecutable()) {
        setState(Failed, tr("The bundled encoder is missing. Reinstall Kadrio Pro."));
        return;
    }
    if (!profileAvailable(profile)) {
        setState(Failed, tr("This export profile is not available in the bundled FFmpeg."));
        return;
    }
    m_active = {m_source, video, audio, subtitle, profile, destination, {}};
    m_hasActive = true;
    saveJournal();
    setState(Checking);
    struct Check { QString error; qint64 duration = 0; int transfer = 0; };
    auto *watcher = new QFutureWatcher<Check>(this);
    connect(watcher, &QFutureWatcher<Check>::finished, this, [this, watcher] {
        watcher->deleteLater();
        if (m_state == Cancelling) {
            m_hasActive = false;
            saveJournal();
            setState(Cancelled);
        } else if (!watcher->result().error.isEmpty()) {
            setState(Failed, watcher->result().error);
        } else {
            m_durationUs = watcher->result().duration;
            m_source.insert("exportTransfer", watcher->result().transfer);
            launch();
        }
    });
    watcher->setFuture(QtConcurrent::run([source = m_source, profile, video, audio, subtitle] {
        Check result;
        result.error = checkSource(source, profile, video, audio, subtitle, result.duration, result.transfer);
        return result;
    }));
}

void WebmConverter::launch()
{
    m_directory = std::make_shared<QTemporaryDir>(QDir::temp().filePath(".kadrio-XXXXXX"));
    if (!m_directory->isValid()) {
        setState(Failed, tr("Cannot create a temporary file. %1").arg(m_directory->errorString()));
        return;
    }
    m_active.temporaryPath = m_directory->path();
    saveJournal();
    QStringList args{"-hide_banner", "-loglevel", "error", "-xerror", "-n", "-nostats",
                     "-progress", "pipe:1", "-protocol_whitelist", "file",
                     "-format_whitelist", "mov,mp4,m4a,3gp,3g2,mj2,matroska,webm,avi,mpegts,mpeg,flv,asf,nut,ogg,gif,srt,ass,ssa,webvtt,sup",
                     "-i", m_source.value("path").toString()};
    const auto output = m_directory->filePath("output." + extensionForProfile(m_profile));
    if (isClip(m_profile)) {
        const auto clip = m_source.value("clip").toMap();
        const int quality = clip.value("quality").toInt();
        const bool gif = m_profile == MemeGif;
        const int fps = gif ? 15 : 30;
        const QString duration = QString::number(m_durationUs / 1000000.0, 'f', 3);
        const auto start = clip.value("start").toLongLong();
        const auto preroll = std::min<qint64>(start, 2000);
        const auto offset = QString::number(preroll / 1000.0, 'f', 3);
        const int input = args.indexOf("-i");
        args.insert(input, "-ss");
        args.insert(input + 1, QString::number((start - preroll) / 1000.0, 'f', 3));
        auto fraction = [&](const char *key) { return QString::number(clip.value(key).toDouble(), 'f', 9); };
        QString graph = QString("[0:%1]settb=AVTB,setpts=PTS-" + offset + "/TB,trim=end=%2,fps=%3:start_time=0:round=up,"
                                "crop=iw*%4:ih*%5:iw*%6:ih*%7:exact=1,"
                                "scale=%8:%9:flags=lanczos,setsar=1")
            .arg(m_video).arg(duration).arg(fps).arg(fraction("w"), fraction("h"), fraction("x"), fraction("y"))
            .arg(clip.value("width").toInt()).arg(clip.value("height").toInt());
        if (!clip.value("caption").toString().trimmed().isEmpty()) {
            const auto image = renderCaption(clip);
            if (image.isEmpty()) {
                setState(Failed, tr("Caption does not fit. Shorten the text or reduce the font size."));
                return;
            }
            QFile file(m_directory->filePath("caption.png"));
            if (!file.open(QIODevice::WriteOnly) || file.write(image) != image.size()) {
                setState(Failed, tr("Could not save the caption layer."));
                return;
            }
            file.close();
            args << "-i" << file.fileName();
            graph += "[base];[base][1:v]overlay=0:0:format=auto";
        }
        // Use the last GIF delay to absorb fractional frames. A delay below
        // two centiseconds is often interpreted as 100 ms by GIF players.
        const auto frames = (m_durationUs * fps + 500000) / 1000000;
        if (gif) {
            graph += QString(",tpad=stop_mode=clone:stop=2,trim=end_frame=%1").arg(frames);
            graph += QString(",split[a][b];[a]palettegen=max_colors=%1[p];[b][p]paletteuse=dither=%2")
                .arg(quality == 0 ? 64 : quality == 1 ? 128 : 256)
                .arg(quality == 0 ? "bayer" : "sierra2_4a");
        }
        args << "-filter_complex" << graph + "[out]" << "-map" << "[out]"
             << "-map_metadata" << "-1" << "-map_chapters" << "-1" << "-t" << duration;
        if (gif) {
            const auto delay = (m_durationUs + 5000) / 10000 - ((frames - 1) * 100 + fps / 2) / fps;
            args << "-an" << "-c:v" << "gif" << "-loop" << "0" << "-final_delay"
                 << QString::number(std::max<qint64>(1, delay)) << "-f" << "gif";
        } else {
            if (m_audio >= 0)
                args << "-map" << QString("0:%1").arg(m_audio)
                     << "-af" << "atrim=start=" + offset + ",asetpts=PTS-" + offset + "/TB"
                     << "-c:a" << "aac" << "-ac" << "2" << "-b:a" << "128k";
            args << "-c:v" << m_h264Encoder << "-pix_fmt" << "yuv420p"
                 << "-b:v" << QString::number(600 << quality) + "k"
                 << "-movflags" << "+faststart" << "-f" << "mp4";
        }
    } else if (m_profile == WebM) {
        args << "-map" << QString("0:%1").arg(m_video);
        if (m_audio >= 0)
            args << "-map" << QString("0:%1").arg(m_audio)
                 << "-c:a" << "libopus" << "-ac" << "2" << "-b:a" << "128k";
        args << "-map_chapters" << "-1" << "-c:v" << "libvpx-vp9" << "-crf" << "32"
             << "-b:v" << "0" << "-threads:v" << "2";
        const int transfer = m_source.value("exportTransfer").toInt();
        if (transfer) {
            args << "-profile:v" << "2" << "-pix_fmt" << "yuv420p10le"
                 << "-color_trc" << (transfer == KADRIO_COLOR_TRANSFER_PQ ? "smpte2084" : "arib-std-b67");
        } else {
            args << "-pix_fmt" << "yuv420p";
        }
        args << "-fps_mode" << "passthrough" << "-f" << "webm";
    } else if (m_profile == MP4) {
        args << "-map" << QString("0:%1").arg(m_video);
        if (m_audio >= 0)
            args << "-map" << QString("0:%1").arg(m_audio)
                 << "-c:a" << "aac" << "-ac" << "2" << "-b:a" << "160k";
        const auto info = m_source.value("tracks").toList();
        qint64 pixels = 1920LL * 1080;
        for (const auto &entry : info) {
            const auto track = entry.toMap();
            if (track.value("index").toInt() == m_video) {
                const auto dimensions = track.value("dimensions").toString().split('x');
                if (dimensions.size() == 2)
                    pixels = dimensions[0].toLongLong() * dimensions[1].toLongLong();
            }
        }
        const auto videoBitrate = qBound<qint64>(qint64(1500000), pixels * 5, qint64(20000000));
        args << "-map_chapters" << "-1" << "-c:v" << m_h264Encoder;
        if (m_h264Encoder == "libx264")
            args << "-crf" << "23" << "-preset" << "medium";
        else
            args << "-b:v" << QString::number(videoBitrate) << "-maxrate" << QString::number(videoBitrate)
                 << "-bufsize" << QString::number(videoBitrate * 2);
        args << "-pix_fmt" << "yuv420p" << "-fps_mode" << "passthrough"
             << "-movflags" << "+faststart" << "-f" << "mp4";
    } else if (m_profile == MkvCopy) {
        args << "-map" << QString("0:%1").arg(m_video);
        if (m_audio >= 0)
            args << "-map" << QString("0:%1").arg(m_audio);
        args << "-map_chapters" << "-1" << "-c" << "copy" << "-f" << "matroska";
    } else if (m_profile == Mp3Audio) {
        args << "-map" << QString("0:%1").arg(m_audio) << "-vn" << "-c:a" << "libmp3lame"
             << "-ac" << "2" << "-b:a" << "192k" << "-f" << "mp3";
    } else {
        args << "-map" << QString("0:%1").arg(m_subtitle) << "-vn" << "-an";
        if (m_profile == SrtSubtitle)
            args << "-c:s" << "srt" << "-f" << "srt";
        else
            args << "-c:s" << "copy" << "-f" << "sup";
    }
    args << output;
    m_process.start(m_tool, args);
    if (m_state == Checking) {
        setState(Encoding);
    }
}

void WebmConverter::readProgress()
{
    m_lines += m_process.readAllStandardOutput();
    qsizetype end;
    while ((end = m_lines.indexOf('\n')) >= 0) {
        const auto line = m_lines.left(end).trimmed();
        m_lines.remove(0, end + 1);
        if (line.startsWith("out_time_us=")) {
            bool valid;
            const auto time = line.mid(12).toLongLong(&valid);
            m_recordUs = valid ? time : -1;
        } else if (line.startsWith("progress=")) {
            if (m_recordUs > m_elapsedUs) {
                m_elapsedUs = m_recordUs;
                if (m_durationUs > 0) {
                    m_progress = int(std::min(99.0, 100.0 * m_elapsedUs / m_durationUs));
                }
                emit progressChanged();
            }
            m_recordUs = -1;
        }
    }
    if (m_lines.size() > 4096) {
        m_lines.clear();
    }
}

void WebmConverter::readDiagnostics()
{
    m_diagnostics = (m_diagnostics + m_process.readAllStandardError()).right(4096);
}

void WebmConverter::processFinished(int code, QProcess::ExitStatus status)
{
    m_timeout.stop();
    readProgress();
    readDiagnostics();
    if (m_state == Cancelling) {
        m_hasActive = false;
        saveJournal();
        setState(Cancelled);
    } else if (status != QProcess::NormalExit || code != 0) {
        setState(Failed, tr("Encoding failed. %1").arg(QString::fromUtf8(m_diagnostics).trimmed()));
    } else {
        setState(Verifying);
        auto *watcher = new QFutureWatcher<bool>(this);
        connect(watcher, &QFutureWatcher<bool>::finished, this, [this, watcher] {
            watcher->deleteLater();
            if (m_state == Cancelling) {
                m_hasActive = false;
                saveJournal();
                setState(Cancelled);
            } else if (!watcher->result()) {
                setState(Failed, tr("The output failed its playback checks."));
            } else {
                publish();
            }
        });
        watcher->setFuture(QtConcurrent::run(verifyExport, m_profile, m_directory, m_source,
                                            m_video, m_audio, m_subtitle, m_durationUs));
    }
}

void WebmConverter::publish()
{
    const auto cancel = m_cancelSave = std::make_shared<std::atomic_bool>(false);
    const auto target = m_destination.toLocalFile();
    const auto name = "output." + extensionForProfile(m_profile);
    auto watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher] {
        const auto error = watcher->result();
        watcher->deleteLater();
        m_cancelSave.reset();
        if (error.isEmpty()) {
            saved();
        } else if (m_state == Cancelling) {
            m_hasActive = false;
            saveJournal();
            setState(Cancelled);
        } else {
            setState(AwaitingDestination, tr("Could not save the export. %1 Choose Save as to retry.").arg(error));
        }
    });
    setState(Saving);
    watcher->setFuture(QtConcurrent::run([directory = m_directory, name, target, cancel]() -> QString {
        QFile input(directory->filePath(name));
        if (cancel->load())
            return tr("Cancelled");
        if (!input.open(QIODevice::ReadOnly))
            return input.errorString();
        // The verified file now has a known size. Still handle short writes and
        // flush failures because available space can change during the copy.
        const QStorageInfo storage(QFileInfo(target).dir());
        if (storage.isValid() && storage.isReady() && storage.bytesAvailable() >= 0
            && storage.bytesAvailable() < input.size())
            return tr("Not enough free space in the destination folder.");
        const auto staging = QFileInfo(target).dir().filePath(
            ".kadrio-" + QUuid::createUuid().toString(QUuid::WithoutBraces) + ".part");
        QFile output(staging);
        if (!output.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            return output.errorString();
        auto cleanup = qScopeGuard([&] { output.remove(); });
        QByteArray buffer(1024 * 1024, Qt::Uninitialized);
        while (!cancel->load()) {
            const auto count = input.read(buffer.data(), buffer.size());
            if (count < 0)
                return input.errorString();
            if (!count)
                break;
            if (output.write(buffer.constData(), count) != count)
                return output.errorString();
        }
        if (!output.flush())
            return output.errorString();
        output.close();
        if (cancel->load())
            return tr("Cancelled");
        if (output.error() != QFileDevice::NoError)
            return output.errorString();
        // Commit on the destination filesystem without replacing a racing writer.
#ifdef Q_OS_WIN
        if (!MoveFileExW(qUtf16Printable(QDir::toNativeSeparators(staging)),
                         qUtf16Printable(QDir::toNativeSeparators(target)), 0))
            return QString::fromStdString(std::system_category().message(GetLastError()));
#elif defined(Q_OS_MACOS)
        if (renamex_np(QFile::encodeName(staging), QFile::encodeName(target), RENAME_EXCL))
            return QString::fromStdString(std::system_category().message(errno));
#else
        if (renameat2(AT_FDCWD, QFile::encodeName(staging), AT_FDCWD, QFile::encodeName(target), RENAME_NOREPLACE))
            return QString::fromStdString(std::system_category().message(errno));
#endif
        cleanup.dismiss();
        return {};
    }));
}

void WebmConverter::saved()
{
    m_progress = 100;
    emit progressChanged();
    m_completed.append(QVariantMap{{"name", QFileInfo(m_destination.toLocalFile()).fileName()},
                                   {"destination", m_destination}});
    m_hasActive = false;
    saveJournal();
    setState(Finished);
    QTimer::singleShot(0, this, [this] {
        if (m_state == Finished) {
            next();
        }
    });
}

void WebmConverter::saveAs(const QUrl &destination)
{
    if (m_state != AwaitingDestination) {
        return;
    }
    if (!validDestination(destination, m_profile)) {
        setState(AwaitingDestination, tr("Choose an unused .%1 filename.")
                 .arg(extensionForProfile(m_profile)));
        return;
    }
    const auto target = destinationKey(destination);
    if (std::any_of(m_pending.cbegin(), m_pending.cend(),
                    [&](const Job &job) { return destinationKey(job.destination) == target; })) {
        setState(AwaitingDestination, tr("That filename is already reserved by a conversion."));
        return;
    }
    m_destination = destination;
    if (m_hasActive) {
        m_active.destination = destination;
        saveJournal();
    }
    publish();
}

void WebmConverter::discard()
{
    if (m_state == AwaitingDestination) {
        m_hasActive = false;
        saveJournal();
        setState(Cancelled);
    }
}

void WebmConverter::cancel()
{
    if (!busy() || m_state == Cancelling) {
        return;
    }
    if (m_cancelSave)
        m_cancelSave->store(true);
    setState(Cancelling);
    if (m_process.state() != QProcess::NotRunning) {
        m_process.write("q\n");
        m_timeout.start(3000);
    }
}
