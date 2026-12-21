#pragma once

#include "media/session.h"

#include <QElapsedTimer>
#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <memory>

class PlayerController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QStringList playlist READ playlist NOTIFY playlistChanged)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY currentIndexChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playbackChanged)
    Q_PROPERTY(qint64 positionMs READ positionMs NOTIFY playbackChanged)
    Q_PROPERTY(qint64 durationMs READ durationMs NOTIFY playbackChanged)
    Q_PROPERTY(QString error READ error NOTIFY errorChanged)

public:
    explicit PlayerController(QObject *parent = nullptr);

    QStringList playlist() const { return m_playlist; }
    int currentIndex() const { return m_currentIndex; }
    bool playing() const { return m_playback.state == KADRIO_PLAYING; }
    qint64 positionMs() const { return m_playback.position_us / 1000; }
    qint64 durationMs() const { return m_playback.duration_us / 1000; }
    QString error() const { return m_error; }

    Q_INVOKABLE void openFiles(const QList<QUrl> &urls);
    Q_INVOKABLE void playDemo();
    Q_INVOKABLE void select(int index);
    Q_INVOKABLE void togglePlayback();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void seek(qint64 positionMs);
    Q_INVOKABLE void dismissError();

signals:
    void playlistChanged();
    void currentIndexChanged();
    void playbackChanged();
    void errorChanged();

private:
    void tick();
    void publish();

    std::unique_ptr<kadrio_session, decltype(&kadrio_session_destroy)> m_session{
        kadrio_session_create(), kadrio_session_destroy};
    kadrio_snapshot m_playback{};
    QElapsedTimer m_clock;
    QTimer m_timer;
    QStringList m_playlist;
    int m_currentIndex = -1;
    QString m_error;
};
