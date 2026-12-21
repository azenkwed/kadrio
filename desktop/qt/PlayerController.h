#pragma once

#include "media/session.h"

#include <QElapsedTimer>
#include <QImage>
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
    Q_PROPERTY(bool opening READ opening NOTIFY previewChanged)
    Q_PROPERTY(bool hasPoster READ hasPoster NOTIFY previewChanged)
    Q_PROPERTY(QImage poster READ poster NOTIFY previewChanged)
    Q_PROPERTY(QString details READ details NOTIFY previewChanged)

public:
    explicit PlayerController(QObject *parent = nullptr);

    QStringList playlist() const;
    int currentIndex() const { return m_currentIndex; }
    bool playing() const { return m_playback.state == KADRIO_PLAYING; }
    qint64 positionMs() const { return m_playback.position_us / 1000; }
    qint64 durationMs() const { return m_playback.duration_us / 1000; }
    QString error() const { return m_error; }
    bool opening() const { return m_opening; }
    bool hasPoster() const { return !m_poster.isNull(); }
    QImage poster() const { return m_poster; }
    QString details() const { return m_details; }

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
    void previewChanged();
    void errorChanged();

private:
    void tick();
    void publish();
    void startTimeline(qint64 durationUs);

    std::unique_ptr<kadrio_session, decltype(&kadrio_session_destroy)> m_session{
        kadrio_session_create(), kadrio_session_destroy};
    kadrio_snapshot m_playback{};
    QElapsedTimer m_clock;
    QTimer m_timer;
    struct PlaylistItem {
        QString name;
        QString path; // Empty for the built-in demo.
    };
    QList<PlaylistItem> m_playlist;
    int m_currentIndex = -1;
    quint64 m_request = 0;
    bool m_opening = false;
    QImage m_poster;
    QString m_details;
    QString m_error;
};
