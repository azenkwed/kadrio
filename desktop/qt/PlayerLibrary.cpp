#include "PlayerLibrary.h"

void PlayerLibrary::load(const QString &path)
{
    m_settings = std::make_unique<QSettings>(path, QSettings::IniFormat);
    m_resumeEnabled = setting("resume", true).toBool();
    m_recentEnabled = setting("history", true).toBool();
    m_recent = setting("recent").toStringList();
    m_positions = setting("positions").toMap();
    m_lists = setting("playlists").toMap();
    emit preferencesChanged();
    emit recentFilesChanged();
    emit playlistsChanged();
}

QVariant PlayerLibrary::setting(const QString &key, const QVariant &fallback) const
{
    return m_settings ? m_settings->value(key, fallback) : fallback;
}

void PlayerLibrary::store(const QString &key, const QVariant &value)
{
    if (m_settings) {
        m_settings->setValue(key, value);
    }
}

void PlayerLibrary::setResumeEnabled(bool enabled)
{
    m_resumeEnabled = enabled;
    store("resume", enabled);
    if (!enabled) {
        m_positions.clear();
        store("positions", m_positions);
    }
    emit preferencesChanged();
}

void PlayerLibrary::setRecentEnabled(bool enabled)
{
    m_recentEnabled = enabled;
    store("history", enabled);
    if (!enabled) {
        m_recent.clear();
        store("recent", m_recent);
        emit recentFilesChanged();
    }
    emit preferencesChanged();
}

void PlayerLibrary::clearHistory()
{
    m_active.clear();
    m_recent.clear();
    m_positions.clear();
    store("recent", m_recent);
    store("positions", m_positions);
    emit recentFilesChanged();
}

void PlayerLibrary::opened(const QString &path)
{
    m_active = path;
    if (m_recentEnabled) {
        m_recent.removeAll(path);
        m_recent.prepend(path);
        if (m_recent.size() > 10) {
            m_recent.removeLast();
        }
        store("recent", m_recent);
        emit recentFilesChanged();
    }
}

qint64 PlayerLibrary::resumePosition(const QString &path, qint64 durationUs) const
{
    const auto entry = m_positions.value(path).toMap();
    const auto position = entry.value("position").toLongLong();
    return m_resumeEnabled && entry.value("duration").toLongLong() == durationUs
        && position > 0 && position < durationUs ? position : 0;
}

void PlayerLibrary::remember(qint64 positionUs, qint64 durationUs)
{
    if (!m_resumeEnabled || m_active.isEmpty()) {
        return;
    }
    if (positionUs > 0 && positionUs < durationUs) {
        m_positions.insert(m_active, QVariantMap{{"position", positionUs}, {"duration", durationUs}});
    } else if (!m_positions.remove(m_active)) {
        return;
    }
    store("positions", m_positions);
}

void PlayerLibrary::leave()
{
    m_active.clear();
}

bool PlayerLibrary::save(const QString &name, const QStringList &paths)
{
    const auto key = name.trimmed();
    if (key.isEmpty() || paths.isEmpty() || m_lists.contains(key)) {
        return false;
    }
    m_lists.insert(key, paths);
    store("playlists", m_lists);
    emit playlistsChanged();
    return true;
}

void PlayerLibrary::remove(const QString &name)
{
    if (m_lists.remove(name)) {
        store("playlists", m_lists);
        emit playlistsChanged();
    }
}
