#pragma once

#include <QPainter>
#include <QQuickPaintedItem>
#include <QtQml/qqmlregistration.h>

// Displays a single decoded still. Continuous video will use a video sink.
class PosterFrame : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QImage image READ image WRITE setImage NOTIFY imageChanged)

public:
    using QQuickPaintedItem::QQuickPaintedItem;

    QImage image() const { return m_image; }
    void setImage(const QImage &image)
    {
        m_image = image;
        update();
        emit imageChanged();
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

signals:
    void imageChanged();

private:
    QImage m_image;
};
