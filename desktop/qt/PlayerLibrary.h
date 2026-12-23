#pragma once

#include <QSettings>
#include <QtQml/qqmlregistration.h>
#include <memory>

class PlayerLibrary : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(bool resumeEnabled READ resumeEnabled WRITE setResumeEnabled NOTIFY preferencesChanged)
    Q_PROPERTY(bool recentEnabled READ recentEnabled WRITE setRecentEnabled NOTIFY preferencesChanged)
    Q_PROPERTY(QStringList recentFiles READ recentFiles NOTIFY recentFilesChanged)
    Q_PROPERTY(QStringList names READ names NOTIFY playlistsChanged)

public:
    void load(const QString &path);
    bool resumeEnabled() const { return m_resumeEnabled; }
    bool recentEnabled() const { return m_recentEnabled; }
    void setResumeEnabled(bool enabled);
    void setRecentEnabled(bool enabled);
    QStringList recentFiles() const { return m_recent; }
    QStringList names() const { return m_lists.keys(); }
    QStringList files(const QString &name) const { return m_lists.value(name).toStringList(); }
    bool save(const QString &name, const QStringList &paths);
    Q_INVOKABLE void remove(const QString &name);
    Q_INVOKABLE void clearHistory();

    void opened(const QString &path);
    qint64 resumePosition(const QString &path, qint64 durationUs) const;
    void remember(qint64 positionUs, qint64 durationUs);
    void leave();
    QVariant setting(const QString &key, const QVariant &fallback = {}) const;
    void store(const QString &key, const QVariant &value);

signals:
    void preferencesChanged();
    void recentFilesChanged();
    void playlistsChanged();

private:
    std::unique_ptr<QSettings> m_settings;
    QStringList m_recent;
    QVariantMap m_positions;
    QVariantMap m_lists;
    QString m_active;
    bool m_resumeEnabled = true;
    bool m_recentEnabled = true;
};
