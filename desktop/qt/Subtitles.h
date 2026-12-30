#pragma once

#include <QObject>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <memory>

class SubtitleRenderer;
class QImage;

struct SubtitleCue {
    qint64 start, end;
    QString text;
};

class Subtitles : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QVariantList tracks READ tracks NOTIFY tracksChanged)
    Q_PROPERTY(QString text READ text NOTIFY textChanged)
    Q_PROPERTY(QString name READ name NOTIFY selectionChanged)
    Q_PROPERTY(int index READ index NOTIFY selectionChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY selectionChanged)
    Q_PROPERTY(bool loading READ loading NOTIFY selectionChanged)
    Q_PROPERTY(bool graphical READ graphical NOTIFY selectionChanged)
    Q_PROPERTY(int delayMs READ delayMs WRITE setDelayMs NOTIFY delayChanged)
    Q_PROPERTY(int sizePercent READ sizePercent WRITE setSizePercent NOTIFY appearanceChanged)
    Q_PROPERTY(int style READ style WRITE setStyle NOTIFY appearanceChanged)

public:
    ~Subtitles() override;
    void reset();
    void setMedia(const QString &path, const QVariantList &tracks, int preferredIndex = -1, int fallback = -1);
    void update(qint64 positionUs);
    QVariantList tracks() const { return m_tracks; }
    QString text() const { return m_text; }
    QString name() const { return m_name; }
    int index() const { return m_index; }
    bool enabled() const { return m_enabled; }
    bool loading() const { return bool(m_cancel); }
    bool graphical() const { return bool(m_renderer); }
    int delayMs() const { return m_delayMs; }
    int sizePercent() const { return m_sizePercent; }
    int style() const { return m_style; }
    void setDelayMs(int delay);
    void setSizePercent(int percent);
    void setStyle(int style);
    bool render(QSize size, QImage &frame);
    void setEnabled(bool enabled);
    Q_INVOKABLE void openFile(const QUrl &url);
    Q_INVOKABLE void select(int index);

signals:
    void frameChanged();
    void delayChanged();
    void appearanceChanged();
    void tracksChanged();
    void selectionChanged();
    void textChanged();
    void error(const QString &reason);

private:
    void load(const QString &path, int index, const QString &name, int fallback = -1);
    void cancel();
    QString m_path, m_text, m_name;
    QVariantList m_tracks;
    QList<SubtitleCue> m_cues;
    std::shared_ptr<SubtitleRenderer> m_renderer;
    int m_delayMs = 0;
    int m_sizePercent = 100;
    int m_style = 0;
    qint64 m_displayTime = -1;
    std::shared_ptr<std::atomic_bool> m_cancel;
    int m_index = -1;
    bool m_enabled = false;
    qint64 m_position = -1;
    qint64 m_nextChange = -1;
    qint64 m_maxDuration = 0;
};
