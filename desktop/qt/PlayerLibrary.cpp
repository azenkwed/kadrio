#include "PlayerLibrary.h"
#include "ShortcutKeys.h"
#include <QCoreApplication>
#include <algorithm>
#include <QDir>
#include <QFile>
#include <QFutureWatcher>
#include <QLocale>
#include <QQmlEngine>
#include <QStandardPaths>
#include <QUuid>
#include <QtConcurrentRun>

namespace {
const QStringList languageCodes{"system", "en", "es", "zh_CN", "zh_HK", "ja", "pt", "it", "ru", "nl", "de", "fr"};

// Each edition embeds its own vocabulary. Shared labels use the same translation
// in QML and in the controller that reports the corresponding state.
class InterfaceTranslator final : public QTranslator
{
public:
    explicit InterfaceTranslator(const QString &language)
    {
        for (const auto &name : {"player.tsv", "convert.tsv"}) {
            QFile file(QStringLiteral(":/qt/qml/Kadrio/i18n/") + name);
            if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
                continue;
            const auto header = file.readLine().trimmed().split('\t');
            const auto column = header.indexOf(language.toUtf8());
            if (column < 0)
                continue;
            while (!file.atEnd()) {
                auto line = file.readLine();
                if (line.endsWith('\n'))
                    line.chop(1);
                const auto fields = line.replace("\\n", "\n").split('\t');
                if (fields.size() == header.size() && !fields.at(column).isEmpty())
                    m_labels.insert(fields.first(), QString::fromUtf8(fields.at(column)));
            }
        }
    }

    bool isEmpty() const override { return m_labels.isEmpty(); }
    QString translate(const char *, const char *source, const char *, int) const override
    {
        return m_labels.value(source);
    }

private:
    QHash<QByteArray, QString> m_labels;
};
}

QStringList PlayerLibrary::languages() const
{
    auto codes = languageCodes;
    std::sort(codes.begin() + 1, codes.end(), [this](const QString &a, const QString &b) {
        return languageName(a).compare(languageName(b), Qt::CaseInsensitive) < 0;
    });
    return codes;
}

QVariantList PlayerLibrary::trackLanguages() const
{
    QMap<QString, QString> codes;
    for (int i = QLocale::C + 1; i <= QLocale::LastLanguage; ++i) {
        const auto language = static_cast<QLocale::Language>(i);
        const auto code = QLocale::languageToCode(language);
        if (!code.isEmpty())
            codes.insert(QLocale::languageToString(language), code);
    }
    QVariantList choices;
    for (auto it = codes.cbegin(); it != codes.cend(); ++it)
        choices.append(QVariantMap{{"name", it.key()}, {"code", it.value()}});
    return choices;
}

QString PlayerLibrary::languageName(const QString &code) const
{
    if (code == "system")
        return tr("System default");
    if (code == "en")
        return QStringLiteral("English (International)");
    if (code == "es")
        return QStringLiteral("Español");
    if (code == "zh_CN")
        return QStringLiteral("普通话（简体中文）");
    if (code == "zh_HK")
        return QStringLiteral("廣東話（繁體中文）");
    auto name = QLocale(code).nativeLanguageName();
    if (!name.isEmpty())
        name[0] = name[0].toUpper();
    return name;
}

QString PlayerLibrary::resolveLanguage(const QString &choice, const QString &systemTag)
{
    if (choice != "system")
        return languageCodes.contains(choice) ? choice : QStringLiteral("en");
    const auto parts = systemTag.toLower().replace('_', '-').split('-');
    const auto base = parts.first();
    if (base == "yue" || (base == "zh" && (parts.contains("hk") || parts.contains("mo")
                                           || parts.contains("yue"))))
        return "zh_HK";
    if (base == "zh" || base == "cmn")
        return "zh_CN";
    return languageCodes.contains(base) && base != "system" ? base : QStringLiteral("en");
}

QString PlayerLibrary::uiLanguage() const
{
    const auto system = QLocale::system();
    return resolveLanguage(m_options.value("language", "system").toString(),
                           system.uiLanguages().value(0, system.name()));
}

void PlayerLibrary::applyLanguage(QObject *root)
{
    const auto language = uiLanguage();
    if (language == m_appliedLanguage)
        return;
    m_appliedLanguage = language;
    if (m_translator) {
        QCoreApplication::removeTranslator(m_translator.get());
        m_translator.reset();
    }
    if (language != "en") {
        m_translator = std::make_unique<InterfaceTranslator>(language);
        QCoreApplication::installTranslator(m_translator.get());
    }
    if (auto *engine = qmlEngine(root))
        engine->retranslate();
}

void PlayerLibrary::setOptions(const QVariantMap &options)
{
    m_options = options;
    if (!languageCodes.contains(m_options.value("language").toString()))
        m_options["language"] = "system";
    const auto theme = m_options.value("theme").toString();
    static const QStringList themes{"kadrio-dark", "kadrio-light", "system",
                                    "midnight-black", "ocean-blue", "high-contrast"};
    if (!themes.contains(theme))
        m_options["theme"] = "kadrio-dark";
    auto validate = [this](const QString &key, int low, int high) {
        bool ok = false;
        const auto value = m_options.value(key).toInt(&ok);
        if (!ok || value < low || value > high)
            m_options.remove(key);
        else
            m_options[key] = value;
    };
    if (m_options.contains("shortcuts"))
        m_options["shortcuts"] = ShortcutKeys::validated(m_options.value("shortcuts").toMap());
    validate("section", 0, 5);
    validate("interfaceScale", 75, 200);
    validate("clipSeconds", 2, 10);
    validate("clipQuality", 0, 2);
    validate("clipFormat", 0, 1);
    validate("clipShape", 0, 4);
    for (const auto &key : m_options.keys()) {
        if (!key.endsWith("Mode"))
            continue;
        const auto mode = m_options.value(key).toString();
        const auto path = m_options.value(key.chopped(4) + "Path").toString();
        if (mode != "source" && !(mode == "custom" && QDir::isAbsolutePath(QDir::fromNativeSeparators(path))))
            m_options.remove(key);
    }
    store("preferences", m_options);
    emit optionsChanged();
}

QString PlayerLibrary::picturesFolder() const
{
    return QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
}

QString PlayerLibrary::sourceFolder(const QString &path) const
{
    const auto local = QDir::fromNativeSeparators(path);
    return QDir::isAbsolutePath(local) ? QFileInfo(local).absolutePath() : QString();
}

QUrl PlayerLibrary::fileUrl(const QString &folder, const QString &name) const
{
    const auto local = QDir::fromNativeSeparators(folder);
    if (!QDir::isAbsolutePath(local))
        return {};
    return QUrl::fromLocalFile(name.isEmpty() ? local : QDir(local).filePath(name));
}

QString PlayerLibrary::localPath(const QUrl &url) const
{
    return QDir::toNativeSeparators(url.toLocalFile());
}

void PlayerLibrary::checkLocation(const QUrl &url, const QJSValue &callback,
                                  const QString &filename, const QStringList &reserved)
{
    // A disconnected mapped drive can block even a simple directory lookup.
    auto *watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [watcher, callback] {
        watcher->deleteLater();
        const auto result = watcher->result();
        callback.call({QJSValue(!result.isEmpty()), QJSValue(result)});
    });
    watcher->setFuture(QtConcurrent::run([url, filename, reserved] {
        const QFileInfo folder(url.toLocalFile());
        if (!url.isLocalFile() || !folder.isDir() || !folder.isWritable())
            return QString();
        if (filename.isEmpty())
            return folder.filePath();
        const QFileInfo original(filename);
        const QDir dir(folder.filePath());
        for (int n = 1; ; ++n) {
            const auto name = n == 1 ? filename : original.completeBaseName() + "-" + QString::number(n)
                + "." + original.suffix();
            const QFileInfo file(dir.filePath(name));
            if (!file.exists() && !file.isSymLink() && !reserved.contains(file.filePath(), Qt::CaseInsensitive))
                return name;
        }
    }));
}

void PlayerLibrary::load(const QString &path)
{
    m_settings = std::make_unique<QSettings>(path, QSettings::IniFormat);
    setOptions(setting("preferences").toMap());
    m_resumeEnabled = setting("resume", true).toBool();
    m_recentEnabled = setting("history", true).toBool();
    m_recent = setting("recent").toStringList();
    m_positions = setting("positions").toMap();
    m_lists = setting("playlists").toMap();
    m_bookmarks = setting("bookmarks").toMap();
    emit preferencesChanged();
    emit recentFilesChanged();
    emit playlistsChanged();
    emit bookmarksChanged();
}

QVariantList PlayerLibrary::bookmarks() const
{
    return m_bookmarks.value(m_bookmarkPath).toList();
}

bool PlayerLibrary::addBookmark(qint64 positionMs, const QString &name)
{
    if (m_bookmarkPath.isEmpty() || positionMs < 0)
        return false;
    auto rows = bookmarks();
    int index = 0;
    for (const auto &row : rows) {
        const auto time = row.toMap().value("position").toLongLong();
        if (time == positionMs)
            return false;
        if (time > positionMs)
            break;
        ++index;
    }
    const auto trimmed = name.trimmed();
    rows.insert(index, QVariantMap{{"id", QUuid::createUuid().toString(QUuid::Id128)},
                            {"name", trimmed}, {"position", positionMs}});
    m_bookmarks.insert(m_bookmarkPath, rows);
    store("bookmarks", m_bookmarks);
    emit bookmarksChanged();
    return true;
}

void PlayerLibrary::renameBookmark(const QString &id, const QString &name)
{
    auto rows = bookmarks();
    for (auto &row : rows) {
        auto item = row.toMap();
        if (item.value("id").toString() != id)
            continue;
        item.insert("name", name.trimmed());
        row = item;
        m_bookmarks.insert(m_bookmarkPath, rows);
        store("bookmarks", m_bookmarks);
        emit bookmarksChanged();
        return;
    }
}

void PlayerLibrary::removeBookmark(int index)
{
    auto rows = bookmarks();
    if (index < 0 || index >= rows.size())
        return;
    rows.removeAt(index);
    if (rows.isEmpty())
        m_bookmarks.remove(m_bookmarkPath);
    else
        m_bookmarks.insert(m_bookmarkPath, rows);
    store("bookmarks", m_bookmarks);
    emit bookmarksChanged();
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
    // Clearing playback history must not detach explicit bookmarks.
    m_bookmarkPath = QDir::isAbsolutePath(path) ? path : QString();
    emit bookmarksChanged();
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
    m_bookmarkPath.clear();
    emit bookmarksChanged();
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
