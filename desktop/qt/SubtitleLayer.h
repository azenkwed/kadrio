#pragma once

#include "Subtitles.h"

#include <QPainter>
#include <QPointer>
#include <QQuickPaintedItem>

class SubtitleLayer : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(Subtitles *source READ source WRITE setSource NOTIFY sourceChanged REQUIRED)

public:
    using QQuickPaintedItem::QQuickPaintedItem;
    Subtitles *source() const { return m_source; }
    void setSource(Subtitles *source)
    {
        if (m_source) {
            disconnect(m_source, nullptr, this, nullptr);
        }
        m_source = source;
        if (source) {
            connect(source, &Subtitles::frameChanged, this, &SubtitleLayer::refresh);
            connect(source, &Subtitles::selectionChanged, this, &SubtitleLayer::refresh);
        }
        refresh();
        emit sourceChanged();
    }

    void paint(QPainter *painter) override
    {
        if (!m_frame.isNull()) {
            painter->drawImage(boundingRect(), m_frame);
        }
    }

signals:
    void sourceChanged();

protected:
    void geometryChange(const QRectF &geometry, const QRectF &old) override
    {
        QQuickPaintedItem::geometryChange(geometry, old);
        if (geometry.size() != old.size()) {
            refresh();
        }
    }

private:
    void refresh()
    {
        if (!m_source || !m_source->graphical() || !m_source->enabled()) {
            if (!m_frame.isNull()) {
                m_frame = {};
                update();
            }
        } else if (m_source->render(size().toSize(), m_frame)) {
            update();
        }
    }

    QPointer<Subtitles> m_source;
    QImage m_frame;
};
