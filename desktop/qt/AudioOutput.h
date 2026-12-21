#pragma once

#include <QAudioFormat>

#include <memory>

// All calls run on the controller thread. write() starts the device lazily,
// accepts at most the available space and returns -1 on device failure.
class AudioOutput
{
public:
    virtual ~AudioOutput() = default;
    virtual QAudioFormat configure() = 0;
    virtual qint64 write(const char *data, int bytes) = 0;
    virtual qint64 processedUs() const = 0;
    virtual bool drained() const = 0;
    virtual bool failed() const = 0;
    virtual void setPaused(bool paused) = 0;
    virtual void setVolume(qreal volume) = 0;
    virtual void reset() = 0;
};

std::unique_ptr<AudioOutput> makeAudioOutput();
