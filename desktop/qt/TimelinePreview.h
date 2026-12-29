#pragma once

#include "SoftwareVideo.h"

#include <QFutureWatcher>
#include <QTimer>
#include <atomic>
#include <memory>

class TimelinePreview : public SoftwareVideo
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qint64 frameTimeMs READ frameTimeMs NOTIFY frameChanged)

public:
    explicit TimelinePreview(QQuickItem *parent = nullptr);
    ~TimelinePreview() override;
    Q_INVOKABLE void request(const QString &path, int track, qint64 positionMs);
    qint64 frameTimeMs() const { return m_frameTimeMs; }

signals:
    void frameChanged();

private:
    void startDecode();
    QTimer m_delay;
    QFutureWatcher<QVideoFrame> m_watcher;
    std::shared_ptr<std::atomic_bool> m_cancel;
    QString m_path;
    int m_track = -1;
    qint64 m_target = -1;
    qint64 m_frameTimeMs = -1;
};
