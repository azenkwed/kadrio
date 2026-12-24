#pragma once

#include <QPainter>
#include <QQuickPaintedItem>
#include <QVideoFrame>
#include <QVideoSink>
#include <QtQml/qqmlregistration.h>

// VideoOutput needs a graphics API to render its textures. The Qt Quick
// software scene graph can paint the same image-backed frames directly.
class SoftwareVideo : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QVideoSink *videoSink READ videoSink CONSTANT)

public:
    explicit SoftwareVideo(QQuickItem *parent = nullptr) : QQuickPaintedItem(parent)
    {
        connect(&m_sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame &frame) {
            m_image = frame.toImage();
            update();
        });
    }

    QVideoSink *videoSink() { return &m_sink; }

    Q_INVOKABLE void mirror(QVideoSink *source)
    {
        QObject::disconnect(m_mirror);
        if (source) {
            m_mirror = connect(source, &QVideoSink::videoFrameChanged, &m_sink, &QVideoSink::setVideoFrame);
        }
        m_sink.setVideoFrame(source ? source->videoFrame() : QVideoFrame{});
    }

    void paint(QPainter *painter) override
    {
        if (m_image.isNull()) {
            return;
        }
        const QSizeF size = QSizeF(m_image.size()).scaled(boundingRect().size(), Qt::KeepAspectRatio);
        QRectF target(QPointF(), size);
        target.moveCenter(boundingRect().center());
        painter->setRenderHint(QPainter::SmoothPixmapTransform);
        painter->drawImage(target, m_image);
    }

private:
    QMetaObject::Connection m_mirror;
    QVideoSink m_sink;
    QImage m_image;
};
