#include "MediaPlayback.h"

#include <QAbstractVideoBuffer>
#include <QApplicationStatic>
#include <QThreadPool>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <numbers>
#include <mutex>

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
        const auto colorSpace = planes.color_space == KADRIO_COLOR_SPACE_BT2020 ? Format::ColorSpace_BT2020
            : planes.color_space == KADRIO_COLOR_SPACE_BT709 ? Format::ColorSpace_BT709
            : Format::ColorSpace_BT601;
        format.setColorSpace(colorSpace);
        format.setColorRange(planes.full_range ? Format::ColorRange_Full : Format::ColorRange_Video);
        if (planes.color_transfer == KADRIO_COLOR_TRANSFER_PQ) {
            format.setColorTransfer(Format::ColorTransfer_ST2084);
        } else if (planes.color_transfer == KADRIO_COLOR_TRANSFER_HLG) {
            format.setColorTransfer(Format::ColorTransfer_STD_B67);
        } else if (planes.color_transfer == KADRIO_COLOR_TRANSFER_BT709
                   || planes.color_transfer == KADRIO_COLOR_TRANSFER_BT2020) {
            // Use Qt's closest SDR curve for BT.2020 while keeping its color space.
            format.setColorTransfer(Format::ColorTransfer_BT709);
        }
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

// A decoder can release the last reader while Qt is shutting down. Members
// are destroyed in reverse order, so all decoders join before cleanup drains.
struct PlaybackPools {
    QThreadPool cleanup;
    DecoderPool decoders;
};
Q_APPLICATION_STATIC(PlaybackPools, playbackPools)

kadrio_pcm_format pcmFormat(const QAudioFormat &format)
{
    return format.sampleFormat() == QAudioFormat::Float ? KADRIO_PCM_F32 : KADRIO_PCM_S16;
}
} // namespace

struct PlaybackReaders {
    struct Track {
        std::timed_mutex mutex;
        kadrio_seek_reader *reader = nullptr;
        ~Track() { kadrio_seek_reader_destroy(reader); }
    };
    Track video, audio;
};

MediaPlayback::MediaPlayback(AudioOutput &device, const QString &path, qint64 startUs,
                             int videoIndex, int audioIndex, bool silent, const QByteArray &deviceId,
                             int delayMs, double speed, bool hardware, bool acceptYuv,
                             int brightness, int contrast, int saturation, bool surround,
                             int bass, int mid, int treble, std::shared_ptr<PlaybackReaders> readers)
    : m_device(device), m_readers(std::move(readers)), m_speed(speed), m_audio(audioIndex >= 0), m_silent(silent),
      m_hardware(hardware), m_acceptYuv(acceptYuv), m_brightness(brightness),
      m_contrast(contrast), m_saturation(saturation), m_bass(bass), m_mid(mid), m_treble(treble)
{
    if (!m_readers && !path.startsWith("http:", Qt::CaseInsensitive)
        && !path.startsWith("https:", Qt::CaseInsensitive)) {
        // Closing a mounted file can block. Never do that on the GUI thread.
        // Capture the live pool now, without looking up Qt globals at teardown.
        m_readers.reset(new PlaybackReaders, [cleanup = &playbackPools->cleanup](PlaybackReaders *readers) {
            cleanup->start([readers] { delete readers; });
        });
    }
    const bool video = videoIndex >= 0;
    if (m_audio) {
        if (silent) {
            m_format.setSampleFormat(QAudioFormat::Int16);
            m_format.setSampleRate(48000);
            m_format.setChannelCount(2);
        } else {
            m_format = device.configure(deviceId, speed, surround);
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
        decode(path, KADRIO_VIDEO, startUs, videoIndex);
    }
    if (m_audio) {
        configureEqualizer();
        decode(path, KADRIO_AUDIO, std::max<qint64>(0, audioStart), audioIndex);
    }
}

MediaPlayback::Buffers MediaPlayback::buffers() const
{
    if (!m_output)
        return {};
    const auto status = kadrio_output_snapshot(m_output.get());
    return {status.video_frames, m_format.isValid()
        ? m_format.durationForBytes(status.audio_bytes) / 1000 : 0,
        status.skipped_frames, m_deliveredFps, m_readMBps};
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
                                        kind == KADRIO_VIDEO && m_acceptYuv, kadrio_output_count_read};
    playbackPools->decoders.start([output = m_output, path, request, readers = m_readers] {
        if (kadrio_output_cancelled(output.get())) {
            return;
        }
        kadrio_error error{};
        std::unique_lock<std::timed_mutex> lock;
        kadrio_seek_reader *reader = nullptr;
        if (readers) {
            auto &track = request.kind == KADRIO_VIDEO ? readers->video : readers->audio;
            lock = std::unique_lock(track.mutex, std::defer_lock);
            // Superseded jobs must free their pool slots even if a newer
            // generation acquired the reader first and is waiting for audio.
            while (!lock.try_lock_for(std::chrono::milliseconds(5))) {
                if (kadrio_output_cancelled(output.get()))
                    return;
            }
            if (kadrio_output_cancelled(output.get()))
                return;
            if (!track.reader)
                track.reader = kadrio_seek_reader_create(path.toUtf8().constData());
            reader = track.reader;
        }
        const bool ok = reader
            ? kadrio_seek_reader_read(reader, &request, kadrio_output_push, output.get(), &error)
            : kadrio_read_stream(path.toUtf8().constData(), &request, kadrio_output_push, output.get(), &error);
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
        if (m_pendingAudio.isEmpty()) {
            const uint8_t *data = nullptr;
            const int count = std::min(bytes, kadrio_output_audio(m_output.get(), &data));
            if (count <= 0) {
                break;
            }
            m_pendingAudio = QByteArray(reinterpret_cast<const char *>(data), count);
            m_pendingOffset = 0;
            if (!m_silent) {
                equalizeAudio(m_pendingAudio.data(), m_pendingAudio.size());
            }
        }
        const int pending = m_pendingAudio.size() - m_pendingOffset;
        const auto accepted = m_silent ? pending
            : m_device.write(m_pendingAudio.constData() + m_pendingOffset, pending);
        if (accepted < 0) {
            return false;
        }
        kadrio_output_consume(m_output.get(), int(accepted));
        m_written += accepted;
        m_pendingOffset += int(accepted);
        bytes -= int(accepted);
        if (m_pendingOffset == m_pendingAudio.size()) {
            m_pendingAudio.clear();
            m_pendingOffset = 0;
        }
        if (accepted < pending) {
            break;
        }
    }
    return true;
}

void MediaPlayback::configureEqualizer()
{
    const std::array<int, 3> gains{m_bass, m_mid, m_treble};
    const std::array<double, 3> frequencies{100.0, 1000.0, 8000.0};
    for (size_t band = 0; band < m_equalizer.size(); ++band) {
        auto &filter = m_equalizer[band];
        if (gains[band] == 0) {
            continue;
        }
        const double a = std::pow(10.0, gains[band] / 40.0);
        const double w = 2.0 * std::numbers::pi * frequencies[band] / m_format.sampleRate();
        const double alpha = std::sin(w) / (2.0 * 0.707);
        const double a0 = 1.0 + alpha / a;
        filter.b0 = (1.0 + alpha * a) / a0;
        filter.b1 = (-2.0 * std::cos(w)) / a0;
        filter.b2 = (1.0 - alpha * a) / a0;
        filter.a1 = (-2.0 * std::cos(w)) / a0;
        filter.a2 = (1.0 - alpha / a) / a0;
    }
}

void MediaPlayback::equalizeAudio(char *data, int bytes)
{
    const double boost = m_device.boost();
    if (m_bass == 0 && m_mid == 0 && m_treble == 0 && boost == 1.0) {
        return;
    }
    const int channels = m_format.channelCount();
    const int sampleBytes = m_format.bytesPerSample();
    const int samples = bytes / sampleBytes;
    const bool floating = m_format.sampleFormat() == QAudioFormat::Float;
    for (int i = 0; i < samples; ++i) {
        const int channel = i % channels;
        double value;
        if (floating) {
            float sample;
            std::memcpy(&sample, data + i * sampleBytes, sizeof(sample));
            value = sample;
        } else {
            int16_t sample;
            std::memcpy(&sample, data + i * sampleBytes, sizeof(sample));
            value = sample / 32768.0;
        }
        for (auto &filter : m_equalizer) {
            const double output = filter.b0 * value + filter.b1 * filter.x1[channel]
                + filter.b2 * filter.x2[channel] - filter.a1 * filter.y1[channel]
                - filter.a2 * filter.y2[channel];
            filter.x2[channel] = filter.x1[channel];
            filter.x1[channel] = value;
            filter.y2[channel] = filter.y1[channel];
            filter.y1[channel] = output;
            value = output;
        }
        value = std::clamp(value * boost, -1.0, 1.0);
        if (floating) {
            const float sample = float(value);
            std::memcpy(data + i * sampleBytes, &sample, sizeof(sample));
        } else {
            const int16_t sample = int16_t(std::min(32767L, std::lround(value * 32768.0)));
            std::memcpy(data + i * sampleBytes, &sample, sizeof(sample));
        }
    }
}

MediaPlayback::Update MediaPlayback::tick(kadrio_session *session, qint64 elapsedUs, bool preview)
{
    const qint64 wallUs = elapsedUs;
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
        if (!status.video_frames && !status.video_done && !m_previewDelivered)
            return update;
        if (!status.audio_done && status.audio_bytes < m_format.bytesForDuration(40000)) {
            // Show the exact destination as soon as video is available.
            // The clock remains anchored until audio has buffered too.
            if (preview && !m_previewDelivered && status.video_frames) {
                takePicture(kadrio_session_snapshot(session).position_us, update);
                m_previewDelivered = update.picture.isValid();
            }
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
        // After an underrun on a mounted drive, refill before feeding the
        // device again. Keep the final partial buffer and short files playable.
        if (m_readers && !m_silent && !status.audio_done && !status.audio_bytes
            && m_pendingAudio.isEmpty() && m_written && m_device.drained())
            m_refilling = true;
        if (m_refilling && (status.audio_done || status.audio_bytes >= m_format.bytesForDuration(150000)))
            m_refilling = false;
        int bytes = m_refilling ? 0 : status.audio_bytes;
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
    takePicture(position, update);
    if (playing) {
        m_sampleUs += wallUs;
        if (update.picture.isValid())
            ++m_delivered;
        if (m_sampleUs >= 1000000) {
            m_deliveredFps = m_delivered * 1000000.0 / m_sampleUs;
            m_readMBps = double(status.bytes_read - m_previousBytes) / m_sampleUs;
            m_previousBytes = status.bytes_read;
            m_sampleUs = 0;
            m_delivered = 0;
        }
    }
    // A queued future frame or a completed video track can legitimately
    // leave the last picture on screen while the audio continues.
    update.videoStarved = m_stall.observe(position, m_videoEndUs, playing && m_audio && !m_silent,
                                          status.video_done, status.video_frames, update.picture.isValid());
    update.ended = playing && !m_audio && status.video_done && !status.video_frames
        && position >= m_videoEndUs;
    if (playing && m_delayed && playback.duration_us > 0 && position >= playback.duration_us) {
        update.ended = true;
    }
    return update;
}

void MediaPlayback::takePicture(qint64 position, Update &update)
{
    kadrio_picture picture{};
    if (kadrio_output_video(m_output.get(), position, &picture)) {
        if (picture.video.format != KADRIO_RGBA) {
            update.picture = QVideoFrame(std::make_unique<VideoBuffer>(picture));
        } else {
            const QImage image(picture.rgba, picture.width, picture.height, picture.width * 4,
                               QImage::Format_RGBA8888, kadrio_picture_release, picture.rgba);
            if (m_brightness == 100 && m_contrast == 100 && m_saturation == 100) {
                update.picture = QVideoFrame(image);
            } else {
                QImage adjusted = image.convertToFormat(QImage::Format_ARGB32);
                const double contrast = m_contrast / 100.0;
                const double saturation = m_saturation / 100.0;
                const int brightness = m_brightness - 100;
                for (int y = 0; y < adjusted.height(); ++y) {
                    auto *row = reinterpret_cast<QRgb *>(adjusted.scanLine(y));
                    for (int x = 0; x < adjusted.width(); ++x) {
                        const int red = qRed(row[x]);
                        const int green = qGreen(row[x]);
                        const int blue = qBlue(row[x]);
                        const double gray = red * 0.2126 + green * 0.7152 + blue * 0.0722;
                        const auto channel = [contrast, saturation, brightness, gray](int value) {
                            const double adjusted = ((gray + (value - gray) * saturation) - 127.5)
                                    * contrast + 127.5 + brightness;
                            return qBound(0, qRound(adjusted), 255);
                        };
                        row[x] = qRgb(channel(red), channel(green), channel(blue));
                    }
                }
                update.picture = QVideoFrame(adjusted);
            }
        }
        update.picture.setStartTime(picture.start_us);
        m_videoEndUs = picture.start_us > INT64_MAX - picture.duration_us
            ? INT64_MAX : picture.start_us + picture.duration_us;
        update.picture.setEndTime(m_videoEndUs);
    }
}
