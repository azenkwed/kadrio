#pragma once

#include <QSettings>
#include <QTranslator>
#include <QUrl>
#include <QJSValue>
#include <QtQml/qqmlregistration.h>
#include <memory>

class PlayerLibrary : public QObject
{
    Q_OBJECT
    QML_ANONYMOUS
    Q_PROPERTY(QVariantMap options READ options WRITE setOptions NOTIFY optionsChanged)
    Q_PROPERTY(QStringList languages READ languages CONSTANT)
    Q_PROPERTY(QVariantList trackLanguages READ trackLanguages CONSTANT)
    Q_PROPERTY(QString uiLanguage READ uiLanguage NOTIFY optionsChanged)
    Q_PROPERTY(QString picturesFolder READ picturesFolder CONSTANT)
    Q_PROPERTY(bool resumeEnabled READ resumeEnabled WRITE setResumeEnabled NOTIFY preferencesChanged)
    Q_PROPERTY(bool recentEnabled READ recentEnabled WRITE setRecentEnabled NOTIFY preferencesChanged)
    Q_PROPERTY(QStringList recentFiles READ recentFiles NOTIFY recentFilesChanged)
    Q_PROPERTY(QStringList names READ names NOTIFY playlistsChanged)
    Q_PROPERTY(QVariantList bookmarks READ bookmarks NOTIFY bookmarksChanged)

public:
    QVariantMap options() const { return m_options; }
    void setOptions(const QVariantMap &options);
    QStringList languages() const;
    QVariantList trackLanguages() const;
    QString uiLanguage() const;
    static QString resolveLanguage(const QString &choice, const QString &systemTag);
    Q_INVOKABLE void applyLanguage(QObject *root);
    QString picturesFolder() const;
    Q_INVOKABLE QString languageName(const QString &code) const;
    Q_INVOKABLE QString sourceFolder(const QString &path) const;
    Q_INVOKABLE QUrl fileUrl(const QString &folder, const QString &name = {}) const;
    Q_INVOKABLE QString localPath(const QUrl &url) const;
    Q_INVOKABLE void checkLocation(const QUrl &url, const QJSValue &callback,
                                   const QString &filename = {}, const QStringList &reserved = {});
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
    QVariantList bookmarks() const;
    bool addBookmark(qint64 positionMs, const QString &name);
    Q_INVOKABLE void renameBookmark(const QString &id, const QString &name);
    void removeBookmark(int index);

    void opened(const QString &path);
    qint64 resumePosition(const QString &path, qint64 durationUs) const;
    void remember(qint64 positionUs, qint64 durationUs);
    void leave();
    QVariant setting(const QString &key, const QVariant &fallback = {}) const;
    void store(const QString &key, const QVariant &value);

signals:
    void optionsChanged();
    void preferencesChanged();
    void recentFilesChanged();
    void playlistsChanged();
    void bookmarksChanged();

private:
    std::unique_ptr<QTranslator> m_translator;
    QString m_appliedLanguage;
    QVariantMap m_options;
    std::unique_ptr<QSettings> m_settings;
    QStringList m_recent;
    QVariantMap m_positions;
    QVariantMap m_lists;
    QVariantMap m_bookmarks;
    QString m_bookmarkPath;
    QString m_active;
    bool m_resumeEnabled = true;
    bool m_recentEnabled = true;
};
