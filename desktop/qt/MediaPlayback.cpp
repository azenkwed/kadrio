#include "MediaPlayback.h"

#include <QAbstractVideoBuffer>
#include <QThreadPool>

#include <algorithm>

namespace {
// Qt keeps this reference for as long as a sink or a paused view needs it.
// The planes are CPU accessible, including downloaded hardware frames.
class VideoBuffer final : public QAbstractVideoBuffer
{
public:
    explicit VideoBuffer(kadrio_picture picture) : m_picture(picture) {}
    ~VideoBuffer() override { kadrio_picture_dispose(&m_picture); }

    QVideoFrameFormat format() const override
    {
        using Format = QVideoFrameFormat;
        const auto &planes = m_picture.video;
        const auto pixelFormat = planes.format == KADRIO_YUV420P ? Format::Format_YUV420P
            : planes.format == KADRIO_NV12 ? Format::Format_NV12 : Format::Format_P010;
        Format format(QSize(m_picture.width, m_picture.height), pixelFormat);
        format.setColorSpace(planes.bt709 ? Format::ColorSpace_BT709 : Format::ColorSpace_BT601);
        format.setColorRange(planes.full_range ? Format::ColorRange_Full : Format::ColorRange_Video);
        return format;
    }

    MapData map(QVideoFrame::MapMode mode) override
    {
        MapData data;
        if (mode == QVideoFrame::ReadOnly) {
            const auto &planes = m_picture.video;
            data.planeCount = planes.format == KADRIO_YUV420P ? 3 : 2;
            for (int i = 0; i < data.planeCount; ++i) {
                data.data[i] = const_cast<uchar *>(planes.data[i]);
                data.bytesPerLine[i] = planes.stride[i];
                data.dataSize[i] = planes.stride[i] * (i ? m_picture.height / 2 : m_picture.height);
            }
        }
        return data;
    }

private:
    kadrio_picture m_picture;
};

// A blocked video producer must never prevent audio from starting, even
// on a single-core machine. Leave the global pool free for file inspection.
class DecoderPool : public QThreadPool
{
public:
    DecoderPool() { setMaxThreadCount(std::max(2, maxThreadCount())); }
};

kadrio_pcm_format pcmFormat(const QAudioFormat &format)
{
    return format.sampleFormat() == QAudioFormat::Float ? KADRIO_PCM_F32 : KADRIO_PCM_S16;
}
} // namespace

MediaPlayback::MediaPlayback(AudioOutput &device, const QString &path, qint64 startUs,
                             bool video, int audioIndex, bool silent, const QByteArray &deviceId,
                             int delayMs, double speed, bool hardware, bool acceptYuv)
    : m_device(device), m_speed(speed), m_audio(audioIndex >= 0), m_silent(silent),
      m_hardware(hardware), m_acceptYuv(acceptYuv)
{
    if (m_audio) {
        if (silent) {
            m_format.setSampleFormat(QAudioFormat::Int16);
            m_format.setSampleRate(48000);
            m_format.setChannelCount(2);
        } else {
            m_format = device.configure(deviceId, speed);
            if (!m_format.isValid()) {
                return;
            }
            // The sink keeps its hardware rate. Resample to fewer frames per
            // media second for faster playback, and more for slower playback.
            const int hardwareRate = m_format.sampleRate();
            const int mediaRate = qRound(hardwareRate / speed);
            m_format.setSampleRate(mediaRate);
            m_speed = double(hardwareRate) / mediaRate;
        }
    }
    // Keep video and subtitles on media time. A negative audio origin lets
    // the PCM ring pad the start with silence, including after a seek.
    const qint64 delayUs = video && m_audio && !silent ? delayMs * 1000LL : 0;
    m_delayed = delayUs > 0;
    const qint64 audioStart = delayUs < 0 && startUs > INT64_MAX + delayUs
        ? INT64_MAX : startUs - delayUs;
    m_output.reset(kadrio_output_create_pcm(audioStart, m_format.sampleRate(), m_format.channelCount(),
                                            video, pcmFormat(m_format)), kadrio_output_destroy);
    if (!m_output) {
        return;
    }
    if (video) {
        decode(path, KADRIO_VIDEO, startUs);
    }
    if (m_audio) {
        decode(path, KADRIO_AUDIO, std::max<qint64>(0, audioStart), audioIndex);
    }
}

MediaPlayback::~MediaPlayback()
{
    if (m_output) {
        kadrio_output_cancel(m_output.get());
    }
    m_device.reset();
}

void MediaPlayback::decode(const QString &path, kadrio_track_kind kind, qint64 startUs, int index)
{
    const kadrio_stream_request request{kind, startUs, m_format.sampleRate(),
                                        m_format.channelCount(), kadrio_output_cancelled,
                                        index >= 0, index, pcmFormat(m_format),
                                        kind == KADRIO_VIDEO && m_hardware,
                                        kind == KADRIO_VIDEO && m_acceptYuv};
    static DecoderPool pool;
    pool.start([output = m_output, path, request] {
        if (kadrio_output_cancelled(output.get())) {
            return;
        }
        kadrio_error error{};
        const bool ok = kadrio_read_stream(path.toUtf8().constData(), &request, kadrio_output_push,
                                           output.get(), &error);
        kadrio_output_finish(output.get(), request.kind, ok ? nullptr : &error);
    });
}

qint64 MediaPlayback::submittedUs() const
{
    const qint64 frames = m_written / m_format.bytesPerFrame();
    return frames / m_format.sampleRate() * 1000000
        + (frames % m_format.sampleRate()) * 1000000 / m_format.sampleRate();
}

bool MediaPlayback::writeAudio(int bytes)
{
    while (bytes > 0) {
        const uint8_t *data = nullptr;
        const int count = std::min(bytes, kadrio_output_audio(m_output.get(), &data));
        const auto accepted = m_silent ? count
            : m_device.write(reinterpret_cast<const char *>(data), count);
        if (accepted < 0) {
            return false;
        }
        kadrio_output_consume(m_output.get(), int(accepted));
        m_written += accepted;
        if (accepted < count) {
            break;
        }
        bytes -= count;
    }
    return true;
}

MediaPlayback::Update MediaPlayback::tick(kadrio_session *session, qint64 elapsedUs)
{
    elapsedUs = qRound64(elapsedUs * m_speed);
    Update update;
    if (m_audio && !m_format.isValid()) {
        update.deviceFailed = true;
        return update;
    }
    if (!m_output) {
        update.error = QObject::tr("Could not allocate playback buffers.");
        return update;
    }
    const auto status = kadrio_output_snapshot(m_output.get());
    if (status.error.message[0]) {
        update.retrySoftware = status.video_error && m_hardware;
        update.error = QString::fromUtf8(status.error.message);
        return update;
    }
    if (!m_ready) {
        if ((!status.video_frames && !status.video_done)
            || (!status.audio_done && status.audio_bytes < m_format.bytesForDuration(40000))) {
            return update;
        }
        m_ready = true;
        elapsedUs = 0;
    }
    update.ready = true;
    update.hardware = status.hardware;
    const bool playing = kadrio_session_snapshot(session).state == KADRIO_PLAYING;
    if (playing && m_audio) {
        if (!m_silent && m_device.failed()) {
            update.deviceFailed = true;
            return update;
        }
        int bytes = status.audio_bytes;
        if (m_silent) {
            // Pace silent playback too. Discarding an entire ring per tick
            // would let the decoder race ahead through the whole file.
            const auto budget = std::clamp<qint64>(m_silentUs + elapsedUs + 40000 - submittedUs(),
                                                    0, 250000);
            bytes = std::min(bytes, m_format.bytesForDuration(budget));
        }
        if (!writeAudio(bytes)) {
            update.deviceFailed = true;
            return update;
        }
        const auto submitted = submittedUs();
        // Drain is observed on a later tick than the final write. Never
        // count queued samples or time spent waiting for a refill as played.
        const bool empty = status.audio_done && !status.audio_bytes;
        qint64 processed;
        if (m_silent) {
            m_silentUs = std::min(submitted, m_silentUs + elapsedUs);
            processed = m_silentUs;
        } else {
            processed = std::clamp<qint64>(qRound64(m_device.processedUs() * m_speed), 0, submitted);
        }
        const bool drained = empty && (m_silent ? processed >= submitted : m_device.drained());
        kadrio_session_sync(session, drained ? submitted : processed, 0);
        if (drained) {
            m_audio = false;
        }
    } else if (playing) {
        kadrio_session_sync(session, -1, elapsedUs);
    }

    const auto playback = kadrio_session_snapshot(session);
    const auto position = playback.position_us;
    kadrio_picture picture{};
    if (kadrio_output_video(m_output.get(), position, &picture)) {
        if (picture.video.format != KADRIO_RGBA) {
            update.picture = QVideoFrame(std::make_unique<VideoBuffer>(picture));
        } else {
            const QImage image(picture.rgba, picture.width, picture.height, picture.width * 4,
                               QImage::Format_RGBA8888, kadrio_picture_release, picture.rgba);
            update.picture = QVideoFrame(image);
        }
        update.picture.setStartTime(picture.start_us);
        m_videoEndUs = picture.start_us > INT64_MAX - picture.duration_us
            ? INT64_MAX : picture.start_us + picture.duration_us;
        update.picture.setEndTime(m_videoEndUs);
    }
    update.ended = playing && !m_audio && status.video_done && !status.video_frames
        && position >= m_videoEndUs;
    if (playing && m_delayed && playback.duration_us > 0 && position >= playback.duration_us) {
        update.ended = true;
    }
    return update;
}
