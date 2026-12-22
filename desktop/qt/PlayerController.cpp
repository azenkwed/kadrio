#include "PlayerController.h"
#include "MediaPlayback.h"

#include <QFileInfo>
#include <QFutureWatcher>
#include <QtConcurrentRun>

#include <algorithm>

namespace {
struct Inspection {
    kadrio_media_info info{};
    QString error;
};

Inspection inspect(const QString &path)
{
    Inspection result;
    kadrio_error error{};
    if (!kadrio_read_file(path.toUtf8().constData(), &result.info, nullptr, nullptr, &error)) {
        result.error = QString::fromUtf8(error.message);
    }
    return result;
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

PlayerController::PlayerController(QObject *parent)
    : PlayerController(makeAudioOutput(), parent)
{
}

PlayerController::PlayerController(std::unique_ptr<AudioOutput> audio, QObject *parent)
    : QObject(parent), m_audio(std::move(audio))
{
    if (!m_session) {
        qFatal("Could not allocate playback session");
    }
    m_audio->setVolume(m_volume);
    m_timer.setTimerType(Qt::PreciseTimer);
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

PlayerController::~PlayerController() = default;

void PlayerController::setVideoSink(QVideoSink *sink)
{
    if (m_videoSink != sink) {
        m_videoSink = sink;
        emit videoSinkChanged();
    }
}

void PlayerController::setVolume(qreal volume)
{
    volume = std::clamp(volume, 0.0, 1.0);
    if (volume != m_volume) {
        m_volume = volume;
        m_audio->setVolume(m_muted ? 0 : m_volume);
        emit volumeChanged();
    }
}

void PlayerController::setMuted(bool muted)
{
    if (muted != m_muted) {
        m_muted = muted;
        m_audio->setVolume(m_muted ? 0 : m_volume);
        emit mutedChanged();
    }
}

void PlayerController::clearOutput()
{
    m_streams.reset();
    m_waitingForFrame = false;
    m_timer.stop();
    if (m_videoSink) {
        m_videoSink->setVideoFrame({});
    }
}

void PlayerController::select(int index)
{
    if (index < 0 || index >= m_playlist.size()) {
        return;
    }
    dismissError();
    const quint64 request = ++m_request;
    const auto item = m_playlist.at(index);
    clearOutput();
    m_currentIndex = index;
    m_details.clear();
    m_info = {};
    m_info.audio_index = m_pendingAudio = -1;
    m_hasVideo = m_audioUnavailable = m_silent = false;
    m_opening = !item.path.isEmpty();
    m_loaded = !m_opening;
    kadrio_session_close(m_session.get());
    if (!m_opening) {
        kadrio_session_open_demo(m_session.get(), 90'000'000);
        m_clock.start();
    }
    emit currentIndexChanged();
    emit mediaChanged();
    publish();
    if (!m_opening) {
        return;
    }

    auto *watcher = new QFutureWatcher<Inspection>(this);
    connect(watcher, &QFutureWatcher<Inspection>::finished, this, [this, watcher, request] {
        watcher->deleteLater();
        if (request != m_request) {
            return;
        }
        const auto result = watcher->result();
        if (!result.error.isEmpty()) {
            fail(result.error);
            return;
        }
        m_info = result.info;
        m_details = describeTracks(m_info);
        m_hasVideo = result.info.video_index >= 0;
        kadrio_session_open_media(m_session.get(), result.info.duration_us);
        startStreams();
    });
    watcher->setFuture(QtConcurrent::run(inspect, item.path));
}

QVariantList PlayerController::audioTracks() const
{
    QVariantList tracks;
    if (!m_loaded) {
        return tracks;
    }
    for (int i = 0; i < m_info.track_count; ++i) {
        const auto &track = m_info.tracks[i];
        if (track.kind != KADRIO_AUDIO) {
            continue;
        }
        QString language = QString::fromUtf8(track.language);
        if (language.isEmpty() || language == QStringLiteral("und")) {
            language = tr("Unknown language");
        } else {
            language = language.toUpper();
        }
        auto label = tr("%1. %2 · %3 · %4 Hz").arg(tracks.size() + 1).arg(language)
                         .arg(QString::fromUtf8(track.codec).toUpper()).arg(track.sample_rate);
        if (!track.decoder_available) {
            label += tr(" (decoder unavailable)");
        } else if (track.is_default) {
            label += tr(" (default)");
        }
        tracks.append(QVariantMap{{"streamIndex", i}, {"label", label},
                                  {"available", track.decoder_available}});
    }
    return tracks;
}

void PlayerController::selectAudio(int streamIndex)
{
    if (!m_loaded || streamIndex < 0 || streamIndex >= m_info.track_count
        || m_info.tracks[streamIndex].kind != KADRIO_AUDIO
        || !m_info.tracks[streamIndex].decoder_available
        || streamIndex == (m_pendingAudio >= 0 ? m_pendingAudio : audioIndex())) {
        return;
    }
    if (!m_streams) {
        // Stopped, ended or waiting for the user to choose an audio device.
        m_info.audio_index = streamIndex;
        m_details = describeTracks(m_info);
        emit mediaChanged();
        return;
    }
    dismissError();
    m_pendingAudio = streamIndex == audioIndex() ? -1 : streamIndex;
    startStreams();
}

void PlayerController::startStreams()
{
    clearOutput();
    kadrio_session_reanchor(m_session.get());
    const auto position = kadrio_session_snapshot(m_session.get()).position_us;
    const int audio = m_pendingAudio >= 0 ? m_pendingAudio : m_info.audio_index;
    m_streams = std::make_unique<MediaPlayback>(*m_audio, m_playlist[m_currentIndex].path,
                                                position, m_hasVideo, audio, m_silent);
    m_waitingForFrame = true;
    m_clock.start();
    publish();
}

void PlayerController::fail(const QString &reason)
{
    clearOutput();
    kadrio_session_close(m_session.get());
    m_pendingAudio = -1;
    m_loaded = m_opening = m_hasVideo = false;
    m_details.clear();
    m_error = tr("Could not play %1. %2").arg(m_playlist[m_currentIndex].name, reason);
    emit errorChanged();
    emit mediaChanged();
    publish();
}

void PlayerController::playSilently()
{
    if (m_audioUnavailable) {
        m_silent = true;
        togglePlayback();
    }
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
    if (!m_loaded) {
        select(m_currentIndex);
        return;
    }
    if (playing()) {
        m_audio->setPaused(true);
        kadrio_session_pause(m_session.get());
    } else {
        const bool atEnd = m_playback.duration_us && m_playback.position_us >= m_playback.duration_us;
        kadrio_session_play(m_session.get());
        if (m_audioUnavailable) {
            m_audioUnavailable = false;
            dismissError();
            emit mediaChanged();
        }
        if (!m_playlist[m_currentIndex].path.isEmpty() && (!m_streams || atEnd)) {
            startStreams();
            return;
        }
        m_audio->setPaused(false);
        m_clock.start();
    }
    publish();
}

void PlayerController::stop()
{
    ++m_request;
    m_pendingAudio = -1;
    clearOutput();
    if (m_opening) {
        kadrio_session_close(m_session.get());
        m_hasVideo = false;
        m_details.clear();
    }
    if (m_audioUnavailable) {
        dismissError();
    }
    m_opening = false;
    m_audioUnavailable = false;
    kadrio_session_stop(m_session.get());
    emit mediaChanged();
    publish();
}

void PlayerController::seek(qint64 positionMs)
{
    if (!m_loaded || durationMs() <= 0) {
        return;
    }
    const auto target = std::clamp<qint64>(positionMs, 0, durationMs());
    const auto targetUs = target == durationMs() ? m_playback.duration_us : target * 1000;
    kadrio_session_seek(m_session.get(), targetUs);
    if (m_playlist[m_currentIndex].path.isEmpty() || m_audioUnavailable) {
        m_clock.start();
        publish();
    } else if (playing() && target == durationMs()) {
        m_pendingAudio = -1;
        clearOutput();
        kadrio_session_end(m_session.get());
        publish();
    } else {
        startStreams();
    }
}

void PlayerController::tick()
{
    const qint64 elapsedUs = m_clock.nsecsElapsed() / 1000;
    m_clock.restart();
    if (!m_streams) {
        kadrio_session_advance(m_session.get(), elapsedUs);
    } else {
        const auto update = m_streams->tick(m_session.get(), elapsedUs);
        if (!update.error.isEmpty()) {
            if (m_pendingAudio >= 0) {
                m_pendingAudio = -1;
                m_error = tr("Could not switch audio tracks. %1").arg(update.error);
                emit errorChanged();
                startStreams();
                return;
            }
            fail(update.error);
            return;
        }
        if (update.deviceFailed) {
            m_pendingAudio = -1;
            clearOutput();
            kadrio_session_pause(m_session.get());
            m_opening = false;
            m_loaded = m_audioUnavailable = true;
            m_error = tr("Audio output unavailable. Press Play to retry or play without audio.");
            emit errorChanged();
            emit mediaChanged();
            publish();
            return;
        }
        if (!update.ready) {
            return;
        }
        if (update.picture.isValid() && m_videoSink) {
            m_videoSink->setVideoFrame(update.picture);
        }
        if (update.ended) {
            m_streams.reset();
            kadrio_session_end(m_session.get());
        }
        if (m_waitingForFrame) {
            if (m_pendingAudio >= 0) {
                m_info.audio_index = m_pendingAudio;
                m_pendingAudio = -1;
                m_details = describeTracks(m_info);
            }
            m_waitingForFrame = m_opening = false;
            m_loaded = true;
            emit mediaChanged();
        } else if (!update.ended && kadrio_session_snapshot(m_session.get()).position_us
                       - m_playback.position_us < 100000) {
            return;
        }
    }
    publish();
}

void PlayerController::publish()
{
    m_playback = kadrio_session_snapshot(m_session.get());
    if (m_playback.state == KADRIO_ENDED && m_currentIndex + 1 < m_playlist.size()) {
        select(m_currentIndex + 1);
        return;
    }
    if (playing() || m_waitingForFrame) {
        const int interval = m_streams ? 8 : 100;
        if (!m_timer.isActive() || m_timer.interval() != interval) {
            m_timer.start(interval);
        }
    } else {
        m_timer.stop();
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
