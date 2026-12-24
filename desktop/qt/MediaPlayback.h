#pragma once

#include "AudioOutput.h"
#include "media/output.h"
#include "media/session.h"

#include <QVideoFrame>

// One instance per timeline generation. Only the queues are shared with
// workers. No worker holds a pointer to a controller, device or QML object.
class MediaPlayback
{
public:
    MediaPlayback(AudioOutput &device, const QString &path, qint64 startUs,
                  bool video, int audioIndex, bool silent, const QByteArray &deviceId, int delayMs,
                  double speed, bool hardware, bool acceptYuv);
    ~MediaPlayback();

    struct Update {
        QVideoFrame picture;
        QString error;
        bool deviceFailed = false;
        bool retrySoftware = false;
        const char *hardware = nullptr;
        bool ready = false;
        bool ended = false;
    };

    Update tick(kadrio_session *session, qint64 elapsedUs);

private:
    void decode(const QString &path, kadrio_track_kind kind, qint64 startUs, int index = -1);
    bool writeAudio(int bytes);
    qint64 submittedUs() const;

    AudioOutput &m_device;
    std::shared_ptr<kadrio_output> m_output;
    QAudioFormat m_format;
    double m_speed;
    qint64 m_written = 0;
    qint64 m_videoEndUs = 0;
    qint64 m_silentUs = 0;
    bool m_audio;
    bool m_silent;
    bool m_ready = false;
    bool m_delayed = false;
    bool m_hardware;
    bool m_acceptYuv;
};
