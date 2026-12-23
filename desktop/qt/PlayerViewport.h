#pragma once

#include <QMouseEvent>
#include <QPointer>
#include <QQuickItem>
#include <QQuickWindow>
#include <QtQml/qqmlregistration.h>

#include <optional>

class PlayerViewport : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

public:
    using QQuickItem::QQuickItem;

signals:
    void mouseMoved();

protected:
    void itemChange(ItemChange change, const ItemChangeData &data) override
    {
        QQuickItem::itemChange(change, data);
        if (change == ItemSceneChange) {
            if (m_window) {
                m_window->removeEventFilter(this);
            }
            m_window = data.window;
            m_lastPosition.reset();
            if (m_window) {
                m_window->installEventFilter(this);
            }
        }
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        // Fullscreen layout changes can generate hover updates without a
        // mouse move. Observe moves before dispatch to sliders and buttons.
        if (watched == m_window && event->type() == QEvent::MouseMove) {
            const auto *mouse = static_cast<QMouseEvent *>(event);
            const auto position = mouse->globalPosition();
            if (m_lastPosition != position) {
                m_lastPosition = position;
                if (contains(mapFromScene(mouse->position()))) {
                    emit mouseMoved();
                }
            }
        }
        return false;
    }

private:
    QPointer<QQuickWindow> m_window;
    std::optional<QPointF> m_lastPosition;
};
