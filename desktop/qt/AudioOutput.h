#pragma once

#include <QAudioFormat>
#include <QObject>

#include <memory>

// All calls run on the controller thread. write() starts the device lazily,
// accepts at most the available space and returns -1 on device failure.
class AudioOutput : public QObject
{
    Q_OBJECT
public:
    struct Device {
        QByteArray id;
        QString name;
        bool isDefault;
    };
    virtual ~AudioOutput() = default;
    virtual QList<Device> devices() const = 0;
    virtual QAudioFormat configure(const QByteArray &id, double speed, bool surround) = 0;
    virtual qint64 write(const char *data, int bytes) = 0;
    virtual qint64 processedUs() const = 0;
    virtual bool drained() const = 0;
    virtual bool failed() const = 0;
    virtual void setPaused(bool paused) = 0;
    // Keep the sink within unity gain. Boost PCM before submission, even
    // while muted, so buffered samples are ready when the sink is unmuted.
    void setPlaybackVolume(qreal volume, bool muted)
    {
        m_boost = qMax(1.0, volume);
        setVolume(muted ? 0.0 : qMin(1.0, volume));
    }
    qreal boost() const { return m_boost; }
    virtual void reset() = 0;

signals:
    void devicesChanged();

private:
    virtual void setVolume(qreal volume) = 0;
    qreal m_boost = 1.0;
};

std::unique_ptr<AudioOutput> makeAudioOutput();
