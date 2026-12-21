#include "PlayerController.h"
#include "media/reader.h"

#include <QFileInfo>
#include <QFutureWatcher>
#include <QtConcurrentRun>

#include <algorithm>

namespace {
struct Preview {
    kadrio_media_info info{};
    QImage image;
    QString error;
};

bool capturePoster(const kadrio_frame *frame, void *user)
{
    auto &preview = *static_cast<Preview *>(user);
    if (frame->kind == KADRIO_VIDEO) {
        preview.image = QImage(frame->rgba, frame->width, frame->height, frame->stride,
                               QImage::Format_RGBA8888).copy();
        return false;
    }
    // For audio-only media, one decoded block is enough to confirm the preview.
    return preview.info.video_index >= 0;
}

Preview readPreview(const QString &path)
{
    Preview preview;
    kadrio_error error{};
    if (!kadrio_read_file(path.toUtf8().constData(), &preview.info, capturePoster, &preview, &error)) {
        preview.error = QString::fromUtf8(error.message);
    }
    return preview;
}

QString describeTracks(const kadrio_media_info &info)
{
    QStringList details;
    if (info.video_index >= 0) {
        const auto &video = info.tracks[info.video_index];
        details << QStringLiteral("%1 × %2 · %3").arg(video.width).arg(video.height)
                       .arg(QString::fromUtf8(video.codec).toUpper());
    }
    if (info.audio_index >= 0) {
        const auto &audio = info.tracks[info.audio_index];
        details << QStringLiteral("%1 · %2 Hz").arg(QString::fromUtf8(audio.codec).toUpper())
                       .arg(audio.sample_rate);
        const QString language = QString::fromUtf8(audio.language);
        if (!language.isEmpty() && language != QStringLiteral("und")) {
            details << language.toUpper();
        }
    }
    return details.join(QStringLiteral(" · "));
}
} // namespace

PlayerController::PlayerController(QObject *parent) : QObject(parent)
{
    if (!m_session) {
        qFatal("Could not allocate playback session");
    }
    m_timer.setInterval(100);
    connect(&m_timer, &QTimer::timeout, this, &PlayerController::tick);
}

QStringList PlayerController::playlist() const
{
    QStringList names;
    names.reserve(m_playlist.size());
    for (const auto &entry : m_playlist) {
        names.append(entry.name);
    }
    return names;
}

void PlayerController::openFiles(const QList<QUrl> &urls)
{
    dismissError();
    const int first = m_playlist.size();
    QString invalid;
    for (const QUrl &url : urls) {
        const QFileInfo file(url.toLocalFile());
        if (!url.isLocalFile() || !url.host().isEmpty() || file.isRelative()
            || !file.isFile() || !file.isReadable()) {
            invalid = url.fileName().isEmpty()
                ? tr("Choose a readable local file.")
                : tr("Cannot open %1. Choose a readable local file.").arg(url.fileName());
            continue;
        }
        m_playlist.append({file.fileName(), file.absoluteFilePath()});
    }
    if (m_playlist.size() > first) {
        emit playlistChanged();
        select(first);
    }
    if (!invalid.isEmpty()) {
        m_error = invalid;
        emit errorChanged();
    }
}

void PlayerController::playDemo()
{
    m_playlist.append({tr("Alpine dusk"), {}});
    emit playlistChanged();
    select(m_playlist.size() - 1);
}

void PlayerController::select(int index)
{
    if (index < 0 || index >= m_playlist.size()) {
        return;
    }
    dismissError();
    const quint64 request = ++m_request;
    const auto item = m_playlist.at(index);
    m_currentIndex = index;
    m_poster = {};
    m_details.clear();
    m_opening = !item.path.isEmpty();
    kadrio_session_close(m_session.get());
    publish();
    emit currentIndexChanged();
    emit previewChanged();
    if (!m_opening) {
        startTimeline(90'000'000);
        return;
    }

    // Only the active selection may update the window. The worker owns its
    // path and image, and never accesses the controller or QML objects.
    auto *watcher = new QFutureWatcher<Preview>(this);
    connect(watcher, &QFutureWatcher<Preview>::finished, this, [this, watcher, request, item] {
        watcher->deleteLater();
        if (request != m_request) {
            return;
        }
        const Preview preview = watcher->result();
        m_opening = false;
        if (!preview.error.isEmpty()) {
            m_error = tr("Could not open %1. %2").arg(item.name, preview.error);
            emit errorChanged();
        } else {
            m_poster = preview.image;
            m_details = describeTracks(preview.info);
            if (preview.info.duration_us > 0) {
                startTimeline(preview.info.duration_us);
            }
        }
        emit previewChanged();
    });
    watcher->setFuture(QtConcurrent::run(readPreview, item.path));
}

void PlayerController::startTimeline(qint64 durationUs)
{
    kadrio_session_open_demo(m_session.get(), durationUs);
    m_clock.start();
    publish();
}

void PlayerController::togglePlayback()
{
    if (m_opening) {
        return;
    }
    if (m_currentIndex < 0) {
        playDemo();
        return;
    }
    if (m_playback.duration_us == 0) {
        select(m_currentIndex);
        return;
    }
    if (playing()) {
        kadrio_session_pause(m_session.get());
    } else {
        kadrio_session_play(m_session.get());
        m_clock.start();
    }
    publish();
}

void PlayerController::stop()
{
    ++m_request;
    m_opening = false;
    emit previewChanged();
    kadrio_session_stop(m_session.get());
    publish();
}

void PlayerController::seek(qint64 positionMs)
{
    const auto target = std::clamp<qint64>(positionMs, 0, durationMs());
    kadrio_session_seek(m_session.get(), target * 1000);
    m_clock.start();
    publish();
}

void PlayerController::tick()
{
    kadrio_session_advance(m_session.get(), m_clock.restart() * 1000);
    if (kadrio_session_snapshot(m_session.get()).state == KADRIO_ENDED
        && m_currentIndex + 1 < m_playlist.size()) {
        select(m_currentIndex + 1);
        return;
    }
    publish();
}

void PlayerController::publish()
{
    m_playback = kadrio_session_snapshot(m_session.get());
    if (!playing()) {
        m_timer.stop();
    } else if (!m_timer.isActive()) {
        m_timer.start();
    }
    emit playbackChanged();
}

void PlayerController::dismissError()
{
    if (!m_error.isEmpty()) {
        m_error.clear();
        emit errorChanged();
    }
}
