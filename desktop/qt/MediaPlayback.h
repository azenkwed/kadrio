#pragma once

#include "AudioOutput.h"
#include "VideoStall.h"
#include "media/output.h"
#include "media/session.h"

#include <QVideoFrame>
#include <QByteArray>

#include <array>

struct PlaybackReaders;

// One instance per timeline generation. Only queues and input readers are shared with
// workers. No worker holds a pointer to a controller, device or QML object.
class MediaPlayback
{
public:
    MediaPlayback(AudioOutput &device, const QString &path, qint64 startUs,
                  int videoIndex, int audioIndex, bool silent, const QByteArray &deviceId, int delayMs,
                  double speed, bool hardware, bool acceptYuv,
                  int brightness, int contrast, int saturation, bool surround,
                  int bass, int mid, int treble, std::shared_ptr<PlaybackReaders> readers);
    ~MediaPlayback();

    struct Buffers {
        int videoFrames = 0;
        qint64 audioMs = 0;
        qint64 skipped = 0;
        double deliveredFps = -1;
        double readMBps = -1;
    };
    Buffers buffers() const;
    bool refilling() const { return m_refilling; }

    struct Update {
        QVideoFrame picture;
        QString error;
        bool deviceFailed = false;
        bool retrySoftware = false;
        bool videoStarved = false;
        const char *hardware = nullptr;
        bool ready = false;
        bool ended = false;
    };

    Update tick(kadrio_session *session, qint64 elapsedUs, bool preview);
    std::shared_ptr<PlaybackReaders> readers() const { return m_readers; }

private:
    void takePicture(qint64 position, Update &update);
    void decode(const QString &path, kadrio_track_kind kind, qint64 startUs, int index = -1);
    bool writeAudio(int bytes);
    void equalizeAudio(char *data, int bytes);
    void configureEqualizer();
    qint64 submittedUs() const;

    struct Biquad {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        std::array<double, 8> x1{}, x2{}, y1{}, y2{};
    };

    AudioOutput &m_device;
    std::shared_ptr<PlaybackReaders> m_readers;
    std::shared_ptr<kadrio_output> m_output;
    QAudioFormat m_format;
    double m_speed;
    qint64 m_written = 0;
    qint64 m_sampleUs = 0;
    qint64 m_previousBytes = 0;
    int m_delivered = 0;
    double m_deliveredFps = -1;
    double m_readMBps = -1;
    qint64 m_videoEndUs = 0;
    VideoStall m_stall;
    qint64 m_silentUs = 0;
    bool m_audio;
    bool m_silent;
    bool m_ready = false;
    bool m_refilling = false;
    bool m_previewDelivered = false;
    bool m_delayed = false;
    bool m_hardware;
    bool m_acceptYuv;
    int m_brightness;
    int m_contrast;
    int m_saturation;
    int m_bass;
    int m_mid;
    int m_treble;
    std::array<Biquad, 3> m_equalizer{};
    QByteArray m_pendingAudio;
    int m_pendingOffset = 0;
};
