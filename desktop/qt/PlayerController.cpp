#include "PlayerController.h"

#include <QFileInfo>

#include <algorithm>

PlayerController::PlayerController(QObject *parent) : QObject(parent)
{
    if (!m_session) {
        qFatal("Could not allocate playback session");
    }
    m_timer.setInterval(100);
    connect(&m_timer, &QTimer::timeout, this, &PlayerController::tick);
}

void PlayerController::openFiles(const QList<QUrl> &urls)
{
    dismissError();
    const int first = m_playlist.size();
    for (const QUrl &url : urls) {
        const QFileInfo file(url.toLocalFile());
        if (!url.isLocalFile() || !url.host().isEmpty() || file.isRelative()
            || !file.isFile() || !file.isReadable()) {
            m_error = url.fileName().isEmpty()
                ? tr("Choose a readable local file.")
                : tr("Cannot open %1. Choose a readable local file.").arg(url.fileName());
            continue;
        }
        // The preview only displays names. No file contents enter the fake session.
        m_playlist.append(file.fileName());
    }
    if (!m_error.isEmpty()) {
        emit errorChanged();
    }
    if (m_playlist.size() > first) {
        emit playlistChanged();
        select(first);
    }
}

void PlayerController::playDemo()
{
    dismissError();
    m_playlist.append(tr("Alpine dusk"));
    emit playlistChanged();
    select(m_playlist.size() - 1);
}

void PlayerController::select(int index)
{
    if (index < 0 || index >= m_playlist.size()) {
        return;
    }
    m_currentIndex = index;
    kadrio_session_open_demo(m_session.get(), 90'000'000);
    m_clock.start();
    emit currentIndexChanged();
    publish();
}

void PlayerController::togglePlayback()
{
    if (m_currentIndex < 0) {
        playDemo();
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
