#include "WebmConverter.h"
#include "media/reader.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QSet>
#include <QtConcurrentRun>

#include <algorithm>
#include <cstring>
#include <filesystem>

namespace {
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

bool validDestination(const QUrl &url)
{
    const QFileInfo target(url.toLocalFile());
    return url.isLocalFile() && url.host().isEmpty() && target.isAbsolute()
        && target.suffix().compare("webm", Qt::CaseInsensitive) == 0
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
        || parent != destination.dir().canonicalPath()
        || !temporary.fileName().startsWith(".kadrio-")) {
        return;
    }
    QDir(temporaryPath).removeRecursively();
}

QString checkSource(const QVariantMap &source, int video, int audio, qint64 &durationUs)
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
    if (video < 0 || video >= info.track_count || info.tracks[video].kind != KADRIO_VIDEO
        || !info.tracks[video].decoder_available || info.tracks[video].attached_picture
        || audio < -1 || audio >= info.track_count
        || (audio >= 0 && (info.tracks[audio].kind != KADRIO_AUDIO || !info.tracks[audio].decoder_available))) {
        return WebmConverter::tr("Choose a valid video and an available audio track or no audio.");
    }
    const auto &track = info.tracks[video];
    if (track.hdr || track.width <= 0 || track.height <= 0
        || qint64(track.width) * track.height > KADRIO_MAX_PIXELS) {
        return WebmConverter::tr("This profile requires SDR video up to 8192 × 4320 pixels.");
    }
    // An omitted track can extend the container beyond the selected media.
    durationUs = track.end_us;
    if (audio >= 0) {
        const auto audioEnd = info.tracks[audio].end_us;
        durationUs = durationUs > 0 && audioEnd > 0 ? std::max<qint64>(durationUs, audioEnd) : 0;
    }
    if (durationUs <= 0) {
        durationUs = info.track_count == (audio >= 0 ? 2 : 1) ? info.duration_us : 0;
    }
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

bool verifyWebm(const std::shared_ptr<QTemporaryDir> &directory, bool audio, qint64 durationUs)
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
} // namespace

WebmConverter::WebmConverter(QObject *parent)
    : WebmConverter(bundledTool(), QString(), parent)
{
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
    m_process.disconnect(this);
    if (m_process.state() != QProcess::NotRunning) {
        m_process.kill();
        m_process.waitForFinished();
    }
}

bool WebmConverter::busy() const
{
    return m_state == Checking || m_state == Encoding || m_state == Verifying || m_state == Cancelling;
}

QVariantList WebmConverter::pendingJobs() const
{
    QVariantList jobs;
    for (const auto &job : m_pending) {
        jobs.append(QVariantMap{{"name", job.source.value("name")},
                                {"destination", job.destination.toLocalFile()}});
    }
    return jobs;
}

QString WebmConverter::enqueue(const QVariantMap &source, int video, int audio, const QUrl &destination)
{
    if (source.isEmpty() || video < 0 || !validDestination(destination)) {
        return tr("Choose a video and an unused local .webm filename.");
    }
    const auto target = destinationKey(destination);
    if (((busy() || m_state == AwaitingDestination) && destinationKey(m_destination) == target)
        || std::any_of(m_pending.cbegin(), m_pending.cend(),
                       [&](const Job &job) { return destinationKey(job.destination) == target; })) {
        return tr("That filename is already reserved by a conversion.");
    }
    m_pending.append({source, video, audio, destination});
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
    while (iterator.hasNext()) {
        const QFileInfo file(iterator.next());
        if (!formats.contains(file.suffix().toCaseFolded()))
            continue;

        kadrio_media_info info{};
        const auto inputPath = file.absoluteFilePath();
        const auto encodedPath = inputPath.toUtf8();
        if (!kadrio_read_file(encodedPath.constData(), &info, nullptr, nullptr, nullptr)
            || info.video_index < 0 || info.video_index >= info.track_count) {
            ++skipped;
            continue;
        }
        const auto &videoTrack = info.tracks[info.video_index];
        if (videoTrack.kind != KADRIO_VIDEO || !videoTrack.decoder_available
            || videoTrack.attached_picture || videoTrack.hdr || videoTrack.width <= 0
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
        const auto output = QUrl::fromLocalFile(file.dir().filePath(file.completeBaseName() + "-converted.webm"));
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
    prepare(job.source);
    start(job.video, job.audio, job.destination);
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
        job.destination = QUrl(object.value("destination").toString());
        job.temporaryPath = object.value("temporaryPath").toString();
        return !job.source.isEmpty() && job.destination.isLocalFile() && job.video >= 0;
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

void WebmConverter::prepare(const QVariantMap &source)
{
    if (busy() || m_state == AwaitingDestination) {
        return;
    }
    m_source = source;
    const QFileInfo file(source.value("path").toString());
    m_destination = source.isEmpty() ? QUrl() : QUrl::fromLocalFile(
        file.dir().filePath(file.completeBaseName() + "-converted.webm"));
    m_progress = 0;
    m_elapsedUs = 0;
    emit sourceChanged();
    emit progressChanged();
    setState(Idle);
}

void WebmConverter::start(int video, int audio, const QUrl &destination)
{
    if (busy() || m_state == AwaitingDestination || m_source.isEmpty()) {
        return;
    }
    m_destination = destination;
    m_video = video;
    m_audio = audio;
    m_durationUs = m_source.value("durationMs").toLongLong() * 1000;
    m_elapsedUs = m_progress = 0;
    m_recordUs = -1;
    m_lines.clear();
    m_diagnostics.clear();
    emit progressChanged();
    if (!validDestination(destination)) {
        setState(Failed, tr("Choose a new .webm filename in an existing local folder."));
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
    m_active = {m_source, video, audio, destination};
    m_hasActive = true;
    saveJournal();
    setState(Checking);
    using Check = QPair<QString, qint64>;
    auto *watcher = new QFutureWatcher<Check>(this);
    connect(watcher, &QFutureWatcher<Check>::finished, this, [this, watcher] {
        watcher->deleteLater();
        if (m_state == Cancelling) {
            m_hasActive = false;
            saveJournal();
            setState(Cancelled);
        } else if (!watcher->result().first.isEmpty()) {
            setState(Failed, watcher->result().first);
        } else {
            m_durationUs = watcher->result().second;
            launch();
        }
    });
    watcher->setFuture(QtConcurrent::run([source = m_source, video, audio] {
        Check result;
        result.first = checkSource(source, video, audio, result.second);
        return result;
    }));
}

void WebmConverter::launch()
{
    const auto folder = QFileInfo(m_destination.toLocalFile()).dir();
    m_directory = std::make_shared<QTemporaryDir>(folder.filePath(".kadrio-XXXXXX"));
    if (!m_directory->isValid()) {
        setState(Failed, tr("Cannot create a temporary file. %1").arg(m_directory->errorString()));
        return;
    }
    m_active.temporaryPath = m_directory->path();
    saveJournal();
    // WebM profile v1. Keep input protocols and stream selection explicit.
    QStringList args{"-hide_banner", "-loglevel", "error", "-xerror", "-n", "-nostats",
                     "-progress", "pipe:1", "-protocol_whitelist", "file",
                     "-format_whitelist", "mov,mp4,m4a,3gp,3g2,mj2,matroska,webm",
                     "-i", m_source.value("path").toString(), "-map", QString("0:%1").arg(m_video)};
    if (m_audio >= 0) {
        args << "-map" << QString("0:%1").arg(m_audio)
             << "-c:a" << "libopus" << "-ac" << "2" << "-b:a" << "128k";
    }
    args << "-map_chapters" << "-1" << "-c:v" << "libvpx-vp9" << "-crf" << "32"
         << "-b:v" << "0" << "-threads:v" << "2" << "-pix_fmt" << "yuv420p"
         << "-fps_mode" << "passthrough" << "-f" << "webm" << m_directory->filePath("output.webm");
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
                setState(Failed, tr("The output failed its WebM playback checks."));
            } else {
                publish();
            }
        });
        watcher->setFuture(QtConcurrent::run(verifyWebm, m_directory, m_audio >= 0, m_durationUs));
    }
}

void WebmConverter::publish()
{
    // One filesystem operation creates the destination or fails if it exists.
    // Removing the private directory afterwards unlinks only the temporary name.
    std::error_code error;
    std::filesystem::create_hard_link(QFileInfo(m_directory->filePath("output.webm")).filesystemFilePath(),
                                      QFileInfo(m_destination.toLocalFile()).filesystemFilePath(), error);
    if (error) {
        setState(AwaitingDestination, tr("Could not save here. Choose a new name on the same drive or discard the verified file."));
        return;
    }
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
    if (!validDestination(destination)) {
        setState(AwaitingDestination, tr("Choose an unused .webm filename on the same drive."));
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
    setState(Cancelling);
    if (m_process.state() != QProcess::NotRunning) {
        m_process.write("q\n");
        m_timeout.start(3000);
    }
}
