#include "TimelinePreview.h"
#include "media/reader.h"

#include <QtConcurrentRun>

namespace {
struct PreviewRead {
    std::shared_ptr<std::atomic_bool> cancelled;
    QVideoFrame frame;
};

QVideoFrame decodePreview(const QString &path, int track, qint64 positionMs,
                          std::shared_ptr<std::atomic_bool> cancelled)
{
    PreviewRead read{cancelled, {}};
    kadrio_stream_request request{};
    request.kind = KADRIO_VIDEO;
    request.start_us = positionMs * 1000;
    request.select_stream = true;
    request.stream_index = track;
    request.cancelled = [](void *user) {
        return static_cast<PreviewRead *>(user)->cancelled->load();
    };
    auto capture = [](const kadrio_frame *frame, void *user) {
        auto &read = *static_cast<PreviewRead *>(user);
        if (!frame->rgba || read.cancelled->load())
            return false;
        const QImage source(frame->rgba, frame->width, frame->height, frame->stride,
                            QImage::Format_RGBA8888);
        QSize bounds(360, 204);
        if (frame->rotation == 90 || frame->rotation == 270)
            bounds.transpose();
        auto image = source.scaled(bounds, Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (frame->rotation)
            image = image.transformed(QTransform().rotate(frame->rotation));
        // The decoder owns the original pixels even if scaling was a no-op.
        read.frame = QVideoFrame(image.convertToFormat(QImage::Format_RGB32));
        read.frame.setStartTime(frame->start_us);
        return false;
    };
    kadrio_read_stream(path.toUtf8().constData(), &request, capture, &read, nullptr);
    return read.frame;
}
}

TimelinePreview::TimelinePreview(QQuickItem *parent) : SoftwareVideo(parent)
{
    m_delay.setSingleShot(true);
    m_delay.setInterval(90);
    connect(&m_delay, &QTimer::timeout, this, &TimelinePreview::startDecode);
    connect(&m_watcher, &QFutureWatcher<QVideoFrame>::finished, this, [this] {
        const bool obsolete = m_cancel->load();
        m_cancel.reset();
        if (obsolete) {
            if (!m_delay.isActive())
                startDecode();
            return;
        }
        const auto frame = m_watcher.result();
        if (frame.isValid()) {
            videoSink()->setVideoFrame(frame);
            m_frameTimeMs = qMax<qint64>(0, frame.startTime() / 1000);
            emit frameChanged();
        }
    });
}

TimelinePreview::~TimelinePreview()
{
    if (m_cancel)
        m_cancel->store(true);
}

void TimelinePreview::request(const QString &path, int track, qint64 positionMs)
{
    m_delay.stop();
    if (m_cancel)
        m_cancel->store(true);
    m_path = path;
    m_track = track;
    m_target = positionMs;
    if (m_frameTimeMs >= 0) {
        m_frameTimeMs = -1;
        videoSink()->setVideoFrame({});
        emit frameChanged();
    }
    if (m_target >= 0 && !m_path.isEmpty() && m_track >= 0)
        m_delay.start();
}

void TimelinePreview::startDecode()
{
    if (m_cancel || m_target < 0 || m_path.isEmpty() || m_track < 0)
        return;
    m_cancel = std::make_shared<std::atomic_bool>(false);
    m_watcher.setFuture(QtConcurrent::run(decodePreview, m_path, m_track, m_target, m_cancel));
}
