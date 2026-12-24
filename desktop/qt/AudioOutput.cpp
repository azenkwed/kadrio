#include "AudioOutput.h"

#include <QAudioSink>
#include <QMediaDevices>

#include <algorithm>

namespace {
class DeviceOutput final : public AudioOutput
{
public:
    DeviceOutput()
    {
        connect(&m_devices, &QMediaDevices::audioOutputsChanged, this, &AudioOutput::devicesChanged);
    }

    QList<Device> devices() const override
    {
        QList<Device> result;
        const auto defaultId = QMediaDevices::defaultAudioOutput().id();
        for (const auto &device : QMediaDevices::audioOutputs()) {
            result.append({device.id(), device.description(), device.id() == defaultId});
        }
        return result;
    }

    QAudioFormat configure(const QByteArray &id, double speed, bool surround) override
    {
        m_device = {};
        for (const auto &device : QMediaDevices::audioOutputs()) {
            if (device.id() == id) {
                m_device = device;
                break;
            }
        }
        if (m_device.isNull()) {
            return {};
        }
        QAudioFormat format;
        QList<int> channelCounts;
        if (surround) {
            if (m_device.maximumChannelCount() >= 8) {
                channelCounts.append(8);
            }
            if (m_device.maximumChannelCount() >= 6) {
                channelCounts.append(6);
            }
        }
        channelCounts.append(surround && m_device.preferredFormat().channelCount() >= 6
                             ? m_device.preferredFormat().channelCount() : 2);
        channelCounts.append(1);
        for (int rate : {m_device.preferredFormat().sampleRate(), 48000, 44100}) {
            const int mediaRate = qRound(rate / speed);
            if (mediaRate < 8000 || mediaRate > 384000) {
                continue;
            }
            format.setSampleRate(rate);
            for (int channels : channelCounts) {
                if (channels > m_device.maximumChannelCount() || channels < 1 || channels > 8) {
                    continue;
                }
                format.setChannelConfig(QAudioFormat::defaultChannelConfigForChannelCount(channels));
                for (auto sample : {QAudioFormat::Int16, QAudioFormat::Float}) {
                    format.setSampleFormat(sample);
                    if (m_device.isFormatSupported(format)) {
                        m_format = format;
                        return format;
                    }
                }
            }
        }
        return {};
    }

    qint64 write(const char *data, int bytes) override
    {
        if (!m_sink) {
            m_sink = std::make_unique<QAudioSink>(m_device, m_format);
            m_sink->setBufferSize(m_format.bytesForDuration(60000));
            m_sink->setVolume(m_volume);
            m_io = m_sink->start();
        }
        if (!m_io || failed()) {
            return -1;
        }
        const auto available = std::min<qsizetype>(bytes, m_sink->bytesFree());
        return available > 0 ? m_io->write(data, available) : 0;
    }

    qint64 processedUs() const override { return m_sink ? m_sink->processedUSecs() : 0; }
    bool drained() const override { return !m_sink || m_sink->state() == QAudio::IdleState; }
    bool failed() const override { return m_sink && m_sink->state() == QAudio::StoppedState; }

    void setPaused(bool paused) override
    {
        if (m_sink) {
            paused ? m_sink->suspend() : m_sink->resume();
        }
    }

    void setVolume(qreal volume) override
    {
        m_volume = volume;
        if (m_sink) {
            m_sink->setVolume(volume);
        }
    }

    void reset() override
    {
        if (m_sink) {
            m_io = nullptr;
            m_sink->reset();
            m_sink.reset();
        }
    }

private:
    QMediaDevices m_devices;
    QAudioDevice m_device;
    QAudioFormat m_format;
    std::unique_ptr<QAudioSink> m_sink;
    QIODevice *m_io = nullptr;
    qreal m_volume = 1;
};
} // namespace

std::unique_ptr<AudioOutput> makeAudioOutput()
{
    return std::make_unique<DeviceOutput>();
}
