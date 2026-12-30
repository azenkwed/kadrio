#include "PlayerController.h"
#include "MediaPlayback.h"

#include <QDir>
#include <QRegularExpression>
#include <QDirListing>
#include <QFile>
#include <QFileInfo>
#include <QImageWriter>
#include <QFutureWatcher>
#include <QLocale>
#include <QRandomGenerator>
#include <QtConcurrentRun>

#include <algorithm>
#include <mutex>

struct PlayerController::FolderScan {
    std::atomic_bool cancelled{false};
    std::mutex mutex;
    QStringList pending;
    // Only the controller thread touches the fields below.
    bool finished = false;
    bool disc = false;
    QStringList sorted;
    int first = -1;
    bool edited = false;
};

QVariant PlayerController::PlaylistRows::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size())
        return {};
    const auto &item = m_items.at(index.row());
    switch (role) {
    case Qt::DisplayRole: return item.name;
    case QueueRow: return index.row();
    case Summary: return item.summary;
    case Inspected: return item.inspected || item.path.isEmpty();
    default: return {};
    }
}

void PlayerController::PlaylistRows::sync()
{
    const int size = int(m_items.size());
    if (size > m_count) {
        beginInsertRows({}, m_count, size - 1);
        m_count = size;
        endInsertRows();
    } else if (size == m_count && size) {
        emit dataChanged(index(0), index(size - 1));
    } else {
        beginResetModel();
        m_count = size;
        endResetModel();
    }
}

namespace {
struct Inspection {
    kadrio_media_info info{};
    QVariantList chapters;
    QString error;
};

Inspection inspect(const QString &path, std::shared_ptr<std::atomic_bool> flag)
{
    Inspection result;
    if (flag->load())
        return result;
    kadrio_error error{};
    struct Context {
        std::atomic_bool &cancelled;
        QVariantList &chapters;
    } context{*flag, result.chapters};
    auto cancelled = [](void *user) { return static_cast<Context *>(user)->cancelled.load(); };
    auto chapter = [](int64_t start, const char *title, void *user) {
        auto &chapters = static_cast<Context *>(user)->chapters;
        if (chapters.size() < 512)
            chapters.append(QVariantMap{{"position", qint64(start / 1000)},
                                        {"title", QString::fromUtf8(title).simplified().left(160)}});
    };
    if (!kadrio_inspect_chapters(path.toUtf8().constData(), &result.info, chapter,
                                 cancelled, &context, &error)) {
        result.error = QString::fromUtf8(error.message);
    }
    return result;
}

bool selectable(const kadrio_track &track)
{
    return track.decoder_available && !track.attached_picture
        && (track.kind != KADRIO_VIDEO || (track.width > 0 && track.height > 0
            && int64_t(track.width) * track.height <= KADRIO_MAX_PIXELS));
}

int preferredTrack(const kadrio_media_info &info, kadrio_track_kind kind, const QString &code)
{
    const auto language = QLocale::codeToLanguage(code);
    int match = -1;
    if (language != QLocale::AnyLanguage && language != QLocale::C) {
        for (int i = 0; i < info.track_count; ++i) {
            const auto &track = info.tracks[i];
            if (track.kind != kind || !selectable(track))
                continue;
            if (kind == KADRIO_SUBTITLE && !track.text_subtitle && !track.bitmap_subtitle)
                continue;
            const auto tag = QString::fromUtf8(track.language).toLower().replace('_', '-');
            if (QLocale::codeToLanguage(tag.section('-', 0, 0)) != language)
                continue;
            // Prefer full dialogue over forced-only captions in the requested language.
            if (match < 0 || (kind == KADRIO_SUBTITLE && info.tracks[match].forced && !track.forced)
                || ((kind != KADRIO_SUBTITLE || info.tracks[match].forced == track.forced)
                    && track.is_default && !info.tracks[match].is_default))
                match = i;
        }
    }
    return match;
}

QString describeTracks(const kadrio_media_info &info)
{
    QStringList details;
    if (info.video_index >= 0) {
        const auto &video = info.tracks[info.video_index];
        details << QStringLiteral("%1 × %2 · %3").arg(video.width).arg(video.height)
                       .arg(QString::fromUtf8(video.codec).toUpper());
    }
    if (info.audio_index >= 0) {
        const auto &audio = info.tracks[info.audio_index];
        details << QStringLiteral("%1 · %2 Hz").arg(QString::fromUtf8(audio.codec).toUpper())
                       .arg(audio.sample_rate);
        const QString language = QString::fromUtf8(audio.language);
        if (!language.isEmpty() && language != QStringLiteral("und")) {
            details << language.toUpper();
        }
    }
    return details.join(QStringLiteral(" · "));
}

QUrl storedMediaUrl(const QString &path)
{
    const QUrl url(path, QUrl::StrictMode);
    if (url.scheme().compare(QStringLiteral("http"), Qt::CaseInsensitive) == 0
        || url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) == 0) {
        return url;
    }
    return QUrl::fromLocalFile(path);
}
} // namespace

PlayerController::PlayerController(QObject *parent)
    : PlayerController(makeAudioOutput(), parent)
{
}

PlayerController::PlayerController(std::unique_ptr<AudioOutput> audio, QObject *parent)
    : QObject(parent), m_audio(std::move(audio))
{
    if (!m_session) {
        qFatal("Could not allocate playback session");
    }
    m_audio->setPlaybackVolume(m_volume, m_muted);
    m_visibleRows.setSourceModel(&m_rows);
    connect(this, &PlayerController::playlistChanged, &m_rows, &PlaylistRows::sync);
    m_folderTimer.setInterval(30);
    connect(&m_folderTimer, &QTimer::timeout, this, &PlayerController::drainFolder);
    connect(this, &PlayerController::currentIndexChanged, this, &PlayerController::navigationChanged);
    connect(this, &PlayerController::playlistChanged, this, &PlayerController::navigationChanged);
    m_devices = m_audio->devices();
    connect(m_audio.get(), &AudioOutput::devicesChanged, this,
            &PlayerController::refreshAudioDevices, Qt::QueuedConnection);
    connect(&m_subtitles, &Subtitles::error, this, [this](const QString &reason) {
        if (!m_audioUnavailable) {
            m_error = reason;
            emit errorChanged();
        }
    });
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &PlayerController::tick);
}

void PlayerController::loadSettings(const QString &path)
{
    m_library.load(path);
    setHardwareDecoding(m_library.setting("hardwareDecoding", true).toBool());
    m_subtitles.setSizePercent(m_library.setting("subtitleSize", 100).toInt());
    m_subtitles.setStyle(m_library.setting("subtitleStyle", 0).toInt());
    connect(&m_subtitles, &Subtitles::appearanceChanged, this, [this] {
        m_library.store("subtitleSize", m_subtitles.sizePercent());
        m_library.store("subtitleStyle", m_subtitles.style());
    });
    setVolume(m_library.setting("volume", m_volume).toDouble());
    setMuted(m_library.setting("muted", false).toBool());
    setAudioDelayMs(m_library.setting("delay", 0).toInt());
    m_brightness = std::clamp(m_library.setting("brightness", 100).toInt(), 0, 200);
    m_contrast = std::clamp(m_library.setting("contrast", 100).toInt(), 0, 200);
    m_saturation = std::clamp(m_library.setting("saturation", 100).toInt(), 0, 200);
    m_surroundEnabled = m_library.setting("surroundEnabled", false).toBool();
    m_equalizerBass = std::clamp(m_library.setting("equalizerBass", 0).toInt(), -12, 12);
    m_equalizerMid = std::clamp(m_library.setting("equalizerMid", 0).toInt(), -12, 12);
    m_equalizerTreble = std::clamp(m_library.setting("equalizerTreble", 0).toInt(), -12, 12);
    m_selectedDevice = m_library.setting("device").toByteArray();
    m_selectedName = m_library.setting("deviceName").toString();
    emit audioDevicesChanged();
    connect(this, &PlayerController::volumeChanged, this, [this] {
        m_library.store("volume", m_volume);
    });
    connect(this, &PlayerController::mutedChanged, this, [this] {
        m_library.store("muted", m_muted);
    });
    connect(this, &PlayerController::pictureControlsChanged, this, [this] {
        m_library.store("brightness", m_brightness);
        m_library.store("contrast", m_contrast);
        m_library.store("saturation", m_saturation);
    });
    connect(this, &PlayerController::surroundEnabledChanged, this, [this] {
        m_library.store("surroundEnabled", m_surroundEnabled);
    });
    connect(this, &PlayerController::equalizerChanged, this, [this] {
        m_library.store("equalizerBass", m_equalizerBass);
        m_library.store("equalizerMid", m_equalizerMid);
        m_library.store("equalizerTreble", m_equalizerTreble);
    });
    connect(this, &PlayerController::audioDelayChanged, this, [this] {
        m_library.store("delay", m_audioDelayMs);
    });
    auto *checkpoint = new QTimer(this);
    connect(checkpoint, &QTimer::timeout, this, [this] {
        if (playing()) {
            rememberPosition();
        }
    });
    checkpoint->start(10000);
}

void PlayerController::rememberPosition()
{
    const auto state = kadrio_session_snapshot(m_session.get());
    m_library.remember(state.state == KADRIO_ENDED ? 0 : state.position_us, state.duration_us);
}

bool PlayerController::canSavePlaylist() const
{
    return std::any_of(m_playlist.cbegin(), m_playlist.cend(),
                       [](const auto &entry) { return !entry.path.isEmpty(); });
}

bool PlayerController::savePlaylist(const QString &name)
{
    QStringList paths;
    for (const auto &entry : m_playlist) {
        if (!entry.path.isEmpty()) {
            paths.append(entry.path);
        }
    }
    return m_library.save(name, paths);
}

void PlayerController::addPlaylist(const QString &name)
{
    dismissError();
    QList<QUrl> urls;
    for (const auto &path : m_library.files(name)) {
        urls.append(storedMediaUrl(path));
    }
    appendFiles(urls, false, Sources::Saved);
}

void PlayerController::openRecent(const QString &path)
{
    if (m_library.recentFiles().contains(path)) {
        appendFiles({storedMediaUrl(path)}, true, Sources::Saved);
    }
}

QStringList PlayerController::playlist() const
{
    QStringList names;
    names.reserve(m_playlist.size());
    for (const auto &entry : m_playlist) {
        names.append(entry.name);
    }
    return names;
}

int PlayerController::currentIndex() const
{
    const auto current = std::find_if(m_playlist.cbegin(), m_playlist.cend(),
                                      [this](const auto &item) { return item.id == m_currentId; });
    return current == m_playlist.cend() ? -1 : int(current - m_playlist.cbegin());
}

void PlayerController::setSpeed(double speed)
{
    if (!qIsFinite(speed) || speed < 0.5 || speed > 2.0 || speed == m_speed) {
        return;
    }
    m_speed = speed;
    if (m_streams) {
        startStreams();
    } else if (playing()) {
        m_clock.restart();
    }
    emit speedChanged();
}

void PlayerController::setRepeatMode(RepeatMode mode)
{
    if (mode != m_repeat && mode >= RepeatOff && mode <= RepeatAll) {
        m_repeat = mode;
        emit navigationChanged();
    }
}

void PlayerController::setShuffle(bool enabled)
{
    if (enabled == m_shuffle) {
        return;
    }
    m_shuffle = enabled;
    m_order.clear();
    if (enabled) {
        for (const auto &item : m_playlist) {
            m_order.append(item.id);
        }
        shuffleFrom(m_currentId);
    }
    emit navigationChanged();
}

void PlayerController::shuffleFrom(quint64 firstId)
{
    const auto current = m_order.indexOf(firstId);
    if (current > 0) {
        m_order.swapItemsAt(0, current);
    }
    if (m_order.size() > 1) {
        std::shuffle(m_order.begin() + 1, m_order.end(), *QRandomGenerator::global());
    }
}

int PlayerController::adjacentIndex(int direction) const
{
    const int count = m_playlist.size();
    const int index = m_shuffle ? int(m_order.indexOf(m_currentId)) : currentIndex();
    if (index < 0 || count < 2) {
        return -1;
    }
    int target = index + direction;
    if (target < 0 || target >= count) {
        if (m_repeat != RepeatAll) {
            return -1;
        }
        target = target < 0 ? count - 1 : 0;
    }
    if (!m_shuffle) {
        return target;
    }
    const auto id = m_order[target];
    for (int i = 0; i < count; ++i) {
        if (m_playlist[i].id == id) {
            return i;
        }
    }
    return -1;
}

void PlayerController::filterPlaylist(const QString &query, const QString &kind)
{
    // Classify by extension so filtering a large folder never starts a media probe.
    QString suffix;
    if (kind == "audio")
        suffix = QStringLiteral(R"(\.(mka|m4a|mp3|wav|flac|ogg|oga|opus|aac|wma|aiff?|caf|wv|ac3|eac3)$)");
    else if (kind == "video")
        suffix = QStringLiteral(R"(\.(mp4|m4v|mov|mkv|webm|3gp|3g2|avi|ts|mts|m2ts|mpg|mpeg|asf|wmv|ogv|flv|nut|gif|vob)$)");
    const auto text = QRegularExpression::escape(query.trimmed());
    // The search may overlap the extension itself (e.g. "mp4").
    const auto pattern = text.isEmpty() ? suffix : suffix.isEmpty() ? text
        : QStringLiteral("^(?=.*%1).*%2").arg(text, suffix);
    m_visibleRows.setFilterRegularExpression(QRegularExpression(pattern,
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::DotMatchesEverythingOption));
}

int PlayerController::visiblePlaylistRow(int row) const
{
    return m_visibleRows.mapFromSource(m_rows.index(row)).row();
}

void PlayerController::sortPlaylist(bool descending)
{
    if (m_playlist.size() < 2 || m_folderScan || !m_visibleRows.filterRegularExpression().pattern().isEmpty())
        return;
    const int previous = currentIndex();
    std::stable_sort(m_playlist.begin(), m_playlist.end(), [descending](const auto &a, const auto &b) {
        const int order = a.name.compare(b.name, Qt::CaseInsensitive);
        return descending ? order > 0 : order < 0;
    });
    emit playlistChanged();
    if (previous != currentIndex())
        emit currentIndexChanged();
}

void PlayerController::moveItem(int from, int to)
{
    if (from < 0 || from >= m_playlist.size() || to < 0 || to >= m_playlist.size() || from == to) {
        return;
    }
    const int previous = currentIndex();
    if (m_folderScan)
        m_folderScan->edited = true;
    m_playlist.move(from, to);
    emit playlistChanged();
    if (previous != currentIndex()) {
        emit currentIndexChanged();
    }
}

void PlayerController::removeItem(int index)
{
    if (index < 0 || index >= m_playlist.size()) {
        return;
    }
    const int previous = currentIndex();
    int successor = index;
    if (m_shuffle) {
        if (index == previous) {
            successor = adjacentIndex(1);
            if (successor > index) {
                --successor;
            }
        }
        m_order.removeOne(m_playlist[index].id);
    }
    if (m_folderScan)
        m_folderScan->edited = true;
    m_playlist.removeAt(index);
    if (index == previous) {
        // Continue only if there is a successor and playback was in progress.
        const bool available = successor >= 0 && successor < m_playlist.size();
        const bool advance = available && (playing() || m_opening);
        setCurrentItem(available ? successor : std::min(index, int(m_playlist.size()) - 1), advance);
    } else if (index < previous) {
        emit currentIndexChanged();
    }
    emit playlistChanged();
}

void PlayerController::clearPlaylist()
{
    if (m_playlist.isEmpty() && !m_folderScan) {
        return;
    }
    cancelFolderScan();
    if (m_rowInspection) {
        *m_rowInspection = true;
        m_rowInspection.reset();
    }
    if (m_inspection) {
        *m_inspection = true;
        m_inspection.reset();
    }
    m_playlist.clear();
    m_order.clear();
    setCurrentItem(-1, false);
    emit playlistChanged();
    emit navigationChanged();
}

static QList<QUrl> followingEpisodes(const QString &path)
{
    const QFileInfo current(path);
    const QStringList video{"mp4", "m4v", "mov", "mkv", "webm", "avi", "ts", "m2ts",
                            "mpg", "mpeg", "wmv", "ogv", "flv", "3gp", "3g2", "mts", "asf", "nut"};
    if (!video.contains(current.suffix(), Qt::CaseInsensitive) || current.isSymLink())
        return {};

    // Require a series name and a season. A year or resolution alone is not an episode.
    const QRegularExpression pattern(
        R"(^(.+?)[ ._-]+(?:s(\d{1,3})e|(\d{1,3})x)(\d{1,4})(?:$|[ ._-]))",
        QRegularExpression::CaseInsensitiveOption);
    const auto first = pattern.match(current.completeBaseName());
    if (!first.hasMatch())
        return {};
    const auto season = [](const QRegularExpressionMatch &match) {
        return (match.captured(2) + match.captured(3)).toInt();
    };
    const int episode = first.captured(4).toInt();
    QHash<int, QUrl> matches;
    for (const auto &entry : QDirListing(current.absolutePath())) {
        if (!video.contains(entry.suffix(), Qt::CaseInsensitive))
            continue;
        const auto candidate = pattern.match(entry.completeBaseName());
        if (!candidate.hasMatch() || season(candidate) != season(first)
            || candidate.captured(1).compare(first.captured(1), Qt::CaseInsensitive) != 0)
            continue;
        const int number = candidate.captured(4).toInt();
        if (number <= episode || entry.isSymLink() || !entry.isFile() || !entry.isReadable())
            continue;
        // Two versions of an episode need a manual choice.
        matches.insert(number, matches.contains(number) ? QUrl{} : QUrl::fromLocalFile(entry.filePath()));
    }
    QList<QUrl> result;
    for (int number = episode + 1; !matches.value(number).isEmpty(); ++number)
        result.append(matches.value(number));
    return result;
}

void PlayerController::openFiles(const QList<QUrl> &urls)
{
    const bool discover = urls.size() == 1 && m_playlist.isEmpty() && !addingFolder()
        && !m_shuffle && m_library.options().value("autoEpisodes").toBool();
    appendFiles(urls, true, Sources::LocalFiles);
    if (!discover || m_playlist.size() != 1 || m_playlist.first().path.startsWith("//"))
        return;

    auto *watcher = new QFutureWatcher<QList<QUrl>>(this);
    connect(watcher, &QFutureWatcher<QList<QUrl>>::finished, this, [this, watcher, id = m_currentId] {
        watcher->deleteLater();
        if (m_currentId != id || m_playlist.size() != 1 || addingFolder() || m_shuffle
            || !m_library.options().value("autoEpisodes").toBool())
            return;
        enqueueFiles(watcher->result());
    });
    watcher->setFuture(QtConcurrent::run(followingEpisodes, m_playlist.first().path));
}

void PlayerController::openNetworkUrl(const QString &value)
{
    appendFiles({QUrl(value.trimmed(), QUrl::StrictMode)}, true, Sources::Network);
}

void PlayerController::enqueueFiles(const QList<QUrl> &urls)
{
    appendFiles(urls, false, Sources::LocalFiles);
}

void PlayerController::requestPlaylistDetails(int row)
{
    // Keep at most one speculative read in flight, especially on mounted drives.
    if (m_rowInspection || m_opening || m_seeking || row < 0 || row >= playlistCount())
        return;
    auto &item = m_playlist[row];
    if (item.inspected || item.path.isEmpty())
        return;
    if (!storedMediaUrl(item.path).isLocalFile()) {
        item.inspected = true;
        emit m_rows.dataChanged(m_rows.index(row), m_rows.index(row), {PlaylistRows::Inspected});
        return;
    }
    const auto flag = std::make_shared<std::atomic_bool>(false);
    m_rowInspection = flag;
    auto *watcher = new QFutureWatcher<Inspection>(this);
    connect(watcher, &QFutureWatcher<Inspection>::finished, this, [this, watcher, flag, id = item.id] {
        watcher->deleteLater();
        if (flag != m_rowInspection)
            return;
        m_rowInspection.reset();
        const auto it = std::find_if(m_playlist.begin(), m_playlist.end(),
                                     [id](const auto &entry) { return entry.id == id; });
        if (it == m_playlist.end())
            return;
        it->inspected = true;
        const auto result = watcher->result();
        if (result.error.isEmpty()) {
            it->summary = describeTracks(result.info);
            if (result.info.duration_us > 0) {
                const auto seconds = result.info.duration_us / 1000000;
                const auto time = QStringLiteral("%1:%2:%3").arg(seconds / 3600)
                    .arg(seconds / 60 % 60, 2, 10, QLatin1Char('0'))
                    .arg(seconds % 60, 2, 10, QLatin1Char('0'));
                it->summary.prepend(time + QStringLiteral(" · "));
            }
        }
        const auto index = m_rows.index(int(it - m_playlist.begin()));
        emit m_rows.dataChanged(index, index, {PlaylistRows::Summary, PlaylistRows::Inspected});
    });
    watcher->setFuture(QtConcurrent::run(inspect, item.path, flag));
}

void PlayerController::cancelFolderScan()
{
    if (!m_folderScan)
        return;
    m_folderScan->cancelled = true;
    m_folderScan.reset();
    m_folderTimer.stop();
    emit addingFolderChanged();
}

void PlayerController::drainFolder()
{
    const auto scan = m_folderScan;
    if (!scan)
        return;
    QStringList batch;
    bool empty;
    {
        std::lock_guard lock(scan->mutex);
        const int limit = scan->disc ? int(scan->pending.size()) : 40;
        while (!scan->pending.isEmpty() && batch.size() < limit)
            batch.append(scan->pending.takeFirst());
        empty = scan->pending.isEmpty();
    }
    // Drain backlogs on successive event-loop turns without waiting 30 ms per batch.
    m_folderTimer.setInterval(empty ? 30 : 1);
    if (!batch.isEmpty()) {
        const int first = playlistCount();
        if (scan->first < 0)
            scan->first = first;
        if (first != scan->first + m_folderCount)
            scan->edited = true;
        for (const auto &path : batch)
            m_playlist.append({m_nextId++, QFileInfo(path).fileName(), path});
        m_folderCount += int(batch.size());
        finishAppend(first, scan->disc);
        if (scan != m_folderScan)
            return;
        emit folderProgressChanged();
    }
    if (!scan->finished || !empty || scan != m_folderScan)
        return;

    m_folderTimer.stop();
    if (!m_folderCount) {
        m_folderError = scan->disc
            ? tr("Choose an unencrypted DVD or Blu-ray folder containing VIDEO_TS or BDMV/STREAM.")
            : tr("No readable media files found. Choose a folder with supported audio or video files.");
        m_error = m_folderError;
        emit errorChanged();
        emit folderProgressChanged();
    } else if (!scan->edited && !scan->sorted.isEmpty()) {
        // Restore path order after a multi-batch import. Keep manual edits
        // and the identity of any movie the user started during the scan.
        const int previous = currentIndex();
        const auto previousId = m_currentId;
        QHash<QString, PlaylistItem> items;
        items.reserve(m_folderCount);
        for (int i = 0; i < m_folderCount; ++i) {
            const auto &item = m_playlist.at(scan->first + i);
            items.insert(item.path, item);
        }
        for (int i = 0; i < m_folderCount; ++i)
            m_playlist[scan->first + i] = items.value(scan->sorted.at(i));
        if (scan->first == 0 && !m_opening && !m_loaded && !m_failed && previous == 0) {
            m_currentId = m_playlist.first().id;
            if (m_shuffle && previousId != m_currentId)
                shuffleFrom(m_currentId);
        }
        emit playlistChanged();
        if (previous != currentIndex() || previousId != m_currentId)
            emit currentIndexChanged();
    }
    if (scan == m_folderScan) {
        m_folderScan.reset();
        emit addingFolderChanged();
    }
}

void PlayerController::enqueueFolder(const QUrl &folder, bool disc)
{
    if (addingFolder()) {
        return;
    }
    dismissError();
    m_folderScan = std::make_shared<FolderScan>();
    const auto scan = m_folderScan;
    scan->disc = disc;
    m_folderCount = 0;
    m_folderError.clear();
    m_folderTimer.start();
    emit folderProgressChanged();
    emit addingFolderChanged();
    auto *watcher = new QFutureWatcher<QStringList>(this);
    connect(watcher, &QFutureWatcher<QStringList>::finished, this, [this, watcher, scan] {
        watcher->deleteLater();
        if (scan != m_folderScan)
            return;
        if (!m_folderCount)
            scan->pending = watcher->result();
        else
            scan->sorted = watcher->result();
        scan->finished = true;
        drainFolder();
    });
    watcher->setFuture(QtConcurrent::run([folder, disc, scan] {
        QStringList paths;
        const QString root = folder.toLocalFile();
        if (!folder.isLocalFile() || !folder.host().isEmpty() || !QFileInfo(root).isAbsolute()
            || root.startsWith("//") || !QFileInfo(root).isDir()) {
            return paths;
        }
        if (disc) {
            // Queue DVD title parts in disc order, skipping menu VOBs.
            const QDir base(root);
            const QRegularExpression title("^VTS_[0-9]{2}_[1-9]\\.VOB$",
                                           QRegularExpression::CaseInsensitiveOption);
            for (const auto &subdir : {"VIDEO_TS", "BDMV/STREAM", "STREAM", "."}) {
                const QDir dir(base.filePath(subdir));
                if (QFileInfo(dir.absolutePath()).isSymLink()
                    || (QString::fromLatin1(subdir) == "BDMV/STREAM" && QFileInfo(base.filePath("BDMV")).isSymLink()))
                    continue;
                for (const auto &file : dir.entryInfoList(QDir::Files | QDir::Readable | QDir::NoSymLinks,
                                                         QDir::Name | QDir::IgnoreCase)) {
                    if (scan->cancelled)
                        return QStringList{};
                    if (title.match(file.fileName()).hasMatch()
                        || file.suffix().compare("m2ts", Qt::CaseInsensitive) == 0)
                        paths.append(file.absoluteFilePath());
                }
                if (!paths.isEmpty())
                    break;
            }
            return paths;
        }
        const QStringList extensions{
            "mp4", "m4v", "mov", "mkv", "mka", "webm", "m4a", "3gp", "3g2", "avi",
            "ts", "mts", "m2ts", "mpg", "mpeg", "mp3", "wav", "flac", "ogg", "oga",
            "opus", "aac", "asf", "wmv", "wma", "ogv", "flv", "aiff", "aif", "caf",
            "wv", "ac3", "eac3", "nut", "gif"};
        for (const auto &entry : QDirListing(root, QDirListing::IteratorFlag::Recursive)) {
            if (scan->cancelled) {
                return QStringList{};
            }
            if (extensions.contains(entry.suffix(), Qt::CaseInsensitive)
                && !entry.isSymLink() && entry.isFile() && entry.isReadable()) {
                const auto path = entry.filePath();
                paths.append(path);
                std::lock_guard lock(scan->mutex);
                scan->pending.append(path);
            }
        }
        std::sort(paths.begin(), paths.end(), [](const QString &a, const QString &b) {
            const int order = a.compare(b, Qt::CaseInsensitive);
            return order == 0 ? a < b : order < 0;
        });
        return paths;
    }));
}

void PlayerController::appendFiles(const QList<QUrl> &urls, bool play, Sources sources)
{
    if (play) {
        dismissError();
    }
    const int first = m_playlist.size();
    QString invalid;
    for (const QUrl &url : urls) {
        const auto scheme = url.scheme().toLower();
        if (sources != Sources::LocalFiles && (scheme == "http" || scheme == "https") && url.isValid()
            && !url.host().isEmpty() && url.userInfo().isEmpty()) {
            const QString streamUrl = url.toString(QUrl::FullyEncoded);
            const QString name = url.fileName().isEmpty() ? url.host() : url.fileName();
            m_playlist.append({m_nextId++, name, streamUrl});
            continue;
        }
        if (sources == Sources::Network) {
            invalid = tr("Enter an HTTP or HTTPS media URL without embedded credentials.");
            continue;
        }
        const QFileInfo file(url.toLocalFile());
        if (!url.isLocalFile() || !url.host().isEmpty() || file.isRelative()
            || !file.isFile() || !file.isReadable()) {
            invalid = url.fileName().isEmpty()
                ? tr("Choose a readable local file.")
                : tr("Cannot open %1. For HTTP or HTTPS, use Open network stream.").arg(url.fileName());
            continue;
        }
        m_playlist.append({m_nextId++, file.fileName(), file.absoluteFilePath()});
    }
    finishAppend(first, play);
    if (!invalid.isEmpty()) {
        m_error = invalid;
        emit errorChanged();
    }
}

void PlayerController::finishAppend(int first, bool play)
{
    if (m_playlist.size() > first) {
        if (m_shuffle) {
            for (int i = first; i < m_playlist.size(); ++i) {
                m_order.append(m_playlist[i].id);
            }
            if (play || first == 0) {
                shuffleFrom(m_playlist[first].id);
            } else {
                const auto offset = m_order.indexOf(m_currentId) + 1;
                std::shuffle(m_order.begin() + offset, m_order.end(), *QRandomGenerator::global());
            }
        }
        emit playlistChanged();
        if (play || first == 0) {
            setCurrentItem(first, play);
        }
    }
}

void PlayerController::playDemo()
{
    m_playlist.append({m_nextId++, tr("Alpine dusk"), {}});
    finishAppend(m_playlist.size() - 1, true);
}

PlayerController::~PlayerController()
{
    rememberPosition();
    if (m_rowInspection)
        *m_rowInspection = true;
    if (m_folderScan) {
        m_folderScan->cancelled = true;
    }
    if (m_inspection) {
        *m_inspection = true;
    }
}

void PlayerController::setHardwareDecoding(bool enabled)
{
    if (enabled == m_hardwareDecoding) {
        return;
    }
    m_hardwareDecoding = enabled;
    m_hardwareFailed = false;
    m_library.store("hardwareDecoding", enabled);
    emit hardwareDecodingChanged();
    if (m_hasVideo && m_streams) {
        startStreams();
    }
}

void PlayerController::setVideoSink(QVideoSink *sink)
{
    if (m_videoSink != sink) {
        if (m_videoSink)
            m_videoSink->setVideoFrame({});
        m_videoSink = sink;
        emit videoSinkChanged();
    }
}

bool PlayerController::saveScreenshot(const QString &path) const
{
    if (!m_videoSink || path.isEmpty()) {
        return false;
    }
    const QVideoFrame frame = m_videoSink->videoFrame();
    if (!frame.isValid()) {
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::NewOnly))
        return false;
    QImageWriter writer(&file, "png");
    if (writer.write(frame.toImage()) && file.flush())
        return true;
    file.remove();
    return false;
}

void PlayerController::setVolume(qreal volume)
{
    volume = std::clamp(volume, 0.0, 2.0);
    if (volume != m_volume) {
        m_volume = volume;
        m_audio->setPlaybackVolume(m_volume, m_muted);
        emit volumeChanged();
    }
}

void PlayerController::setMuted(bool muted)
{
    if (muted != m_muted) {
        m_muted = muted;
        m_audio->setPlaybackVolume(m_volume, m_muted);
        emit mutedChanged();
    }
}

void PlayerController::setBrightness(int value)
{
    value = std::clamp(value, 0, 200);
    if (m_brightness != value) {
        m_brightness = value;
        emit pictureControlsChanged();
        if (m_loaded && m_hasVideo && !m_audioUnavailable) {
            startStreams();
        }
    }
}

void PlayerController::setContrast(int value)
{
    value = std::clamp(value, 0, 200);
    if (m_contrast != value) {
        m_contrast = value;
        emit pictureControlsChanged();
        if (m_loaded && m_hasVideo && !m_audioUnavailable) {
            startStreams();
        }
    }
}

void PlayerController::setSaturation(int value)
{
    value = std::clamp(value, 0, 200);
    if (m_saturation != value) {
        m_saturation = value;
        emit pictureControlsChanged();
        if (m_loaded && m_hasVideo && !m_audioUnavailable) {
            startStreams();
        }
    }
}

void PlayerController::setSurroundEnabled(bool enabled)
{
    if (m_surroundEnabled != enabled) {
        m_surroundEnabled = enabled;
        emit surroundEnabledChanged();
        if (m_loaded && !m_audioUnavailable && currentIndex() >= 0
            && !m_playlist[currentIndex()].path.isEmpty()) {
            startStreams();
        }
    }
}

void PlayerController::setEqualizerBass(int value)
{
    value = std::clamp(value, -12, 12);
    if (m_equalizerBass != value) {
        m_equalizerBass = value;
        emit equalizerChanged();
        if (m_loaded && !m_audioUnavailable && currentIndex() >= 0
            && !m_playlist[currentIndex()].path.isEmpty()) {
            startStreams();
        }
    }
}

void PlayerController::setEqualizerMid(int value)
{
    value = std::clamp(value, -12, 12);
    if (m_equalizerMid != value) {
        m_equalizerMid = value;
        emit equalizerChanged();
        if (m_loaded && !m_audioUnavailable && currentIndex() >= 0
            && !m_playlist[currentIndex()].path.isEmpty()) {
            startStreams();
        }
    }
}

void PlayerController::setEqualizerTreble(int value)
{
    value = std::clamp(value, -12, 12);
    if (m_equalizerTreble != value) {
        m_equalizerTreble = value;
        emit equalizerChanged();
        if (m_loaded && !m_audioUnavailable && currentIndex() >= 0
            && !m_playlist[currentIndex()].path.isEmpty()) {
            startStreams();
        }
    }
}

void PlayerController::clearOutput(bool keepPicture)
{
    if (m_inspection) {
        *m_inspection = true;
        m_inspection.reset();
    }
    ++m_outputGeneration;
    m_timer.stop();
    m_streams.reset();
    m_frameStart = m_frameEnd = -1;
    m_recoveringVideo = false;
    m_snapToFrame = false;
    m_waitingForFrame = false;
    m_seeking = false;
    m_pendingPreviewMs = -1;
    if (m_videoSink && !keepPicture) {
        m_videoSink->setVideoFrame({});
    }
}

void PlayerController::select(int index)
{
    if (index >= 0 && index < m_playlist.size()) {
        setCurrentItem(index, true);
    }
}

void PlayerController::setCurrentItem(int index, bool play)
{
    rememberPosition();
    m_library.leave();
    dismissError();
    const quint64 request = ++m_request;
    const auto item = m_playlist.value(index);
    clearOutput();
    if (request != m_request)
        return;
    m_subtitles.reset();
    if (request != m_request)
        return;
    m_currentId = item.id;
    clearLoop();
    m_details.clear();
    m_chapters.clear();
    m_info = {};
    m_info.video_index = m_info.audio_index = -1;
    m_pendingAudio = m_pendingVideo = -1;
    m_hasVideo = m_audioUnavailable = m_silent = m_resumeOnReconnect = false;
    m_hardwareFailed = false;
    m_videoRecoveries = 0;
    m_videoDecoder.clear();
    m_failed = false;
    m_opening = play && !item.path.isEmpty();
    m_loaded = play && !m_opening;
    kadrio_session_close(m_session.get());
    if (m_loaded) {
        kadrio_session_open_demo(m_session.get(), 90'000'000);
        m_clock.start();
    }
    emit currentIndexChanged();
    emit mediaChanged();
    publish();
    if (!m_opening || request != m_request) {
        return;
    }

    auto *watcher = new QFutureWatcher<Inspection>(this);
    connect(watcher, &QFutureWatcher<Inspection>::finished, this, [this, watcher, request] {
        watcher->deleteLater();
        if (request != m_request) {
            return;
        }
        m_inspection.reset();
        const auto result = watcher->result();
        if (!result.error.isEmpty()) {
            fail(result.error);
            return;
        }
        m_info = result.info;
        m_chapters = result.chapters;
        const auto options = m_library.options();
        const int audio = preferredTrack(m_info, KADRIO_AUDIO, options.value("audioLanguage").toString());
        if (audio >= 0)
            m_info.audio_index = audio;
        m_details = describeTracks(m_info);
        m_hasVideo = result.info.video_index >= 0;
        if (m_hasVideo) {
            QVariantList tracks;
            int forced = -1;
            const QString audioTag = m_info.audio_index >= 0
                ? QString::fromUtf8(m_info.tracks[m_info.audio_index].language) : QString{};
            auto languageCode = [](QString tag) {
                return QLocale::codeToLanguage(tag.toLower().replace('_', '-').section('-', 0, 0));
            };
            auto spoken = languageCode(audioTag);
            if (spoken == QLocale::AnyLanguage || spoken == QLocale::C)
                spoken = languageCode(m_library.uiLanguage());
            for (int i = 0; i < m_info.track_count; ++i) {
                const auto &track = m_info.tracks[i];
                if (track.text_subtitle || track.bitmap_subtitle) {
                    const auto language = QString::fromUtf8(track.language).toUpper();
                    auto label = tr("Track %1 · %2").arg(i + 1).arg(QString::fromUtf8(track.codec));
                    if (!language.isEmpty())
                        label += " · " + language;
                    if (track.forced) {
                        label += " · " + tr("Forced");
                        if (selectable(track) && languageCode(language) == spoken
                            && (forced < 0 || track.is_default))
                            forced = i;
                    }
                    tracks.append(QVariantMap{{"index", i}, {"label", label}, {"forced", track.forced}});
                }
            }
            const int subtitle = preferredTrack(m_info, KADRIO_SUBTITLE,
                                                options.value("subtitleLanguage").toString());
            const bool automatic = options.value("subtitleLanguage").toString().isEmpty();
            m_subtitles.setMedia(m_playlist.at(currentIndex()).path, tracks, subtitle, automatic ? forced : -1);
        }
        if (request != m_request)
            return;
        kadrio_session_open_media(m_session.get(), result.info.duration_us);
        const auto resume = m_library.resumePosition(m_playlist[currentIndex()].path,
                                                     result.info.duration_us);
        if (resume > 0) {
            kadrio_session_seek(m_session.get(), resume);
        }
        startStreams();
    });
    m_inspection = std::make_shared<std::atomic_bool>(false);
    watcher->setFuture(QtConcurrent::run(inspect, item.path, m_inspection));
}

QVariantMap PlayerController::fileDetails() const
{
    if (!m_loaded || !m_info.track_count) {
        return {};
    }

    QVariantList tracks;
    for (int i = 0; i < m_info.track_count; ++i) {
        const auto &track = m_info.tracks[i];
        QString kind = track.kind == KADRIO_SUBTITLE ? tr("Subtitle") : tr("Other");
        QStringList properties;
        if (track.kind == KADRIO_VIDEO) {
            kind = track.attached_picture ? tr("Artwork") : tr("Video");
            properties << tr("%1 × %2 pixels").arg(track.width).arg(track.height);
            if (track.color_transfer == KADRIO_COLOR_TRANSFER_PQ) {
                properties << tr("HDR · PQ");
            } else if (track.color_transfer == KADRIO_COLOR_TRANSFER_HLG) {
                properties << tr("HDR · HLG");
            }
            if (i == m_info.video_index && !m_videoDecoder.isEmpty()) {
                properties << tr("Decoder: %1").arg(m_videoDecoder);
            }
        } else if (track.kind == KADRIO_AUDIO) {
            kind = tr("Audio");
            const auto channels = track.channels == 1 ? tr("Mono")
                : track.channels == 2 ? tr("Stereo") : tr("%1 channels").arg(track.channels);
            properties << tr("%1 Hz").arg(track.sample_rate) << channels;
        }
        const auto language = QString::fromUtf8(track.language);
        if (!language.isEmpty() && language != QStringLiteral("und")) {
            properties << language.toUpper();
        }
        if (track.is_default) {
            properties << tr("Default");
        }
        if (track.kind == KADRIO_SUBTITLE && track.forced)
            properties << tr("Forced");
        if (track.kind == KADRIO_SUBTITLE && !track.text_subtitle && !track.bitmap_subtitle) {
            properties << tr("Unsupported subtitle format");
        } else if (!track.decoder_available && track.kind != KADRIO_OTHER && track.kind != KADRIO_SUBTITLE) {
            properties << tr("Decoder unavailable");
        }
        tracks.append(QVariantMap{
            {"index", i}, {"video", track.kind == KADRIO_VIDEO && !track.attached_picture},
            {"audio", track.kind == KADRIO_AUDIO}, {"hdr", track.hdr},
            {"textSubtitle", track.text_subtitle}, {"bitmapSubtitle", track.bitmap_subtitle},
            {"endMs", qint64(track.end_us > 0 ? track.end_us / 1000 : 0)},
            {"dimensions", QStringLiteral("%1x%2").arg(track.width).arg(track.height)},
            {"available", selectable(track)},
            {"title", tr("%1 · %2").arg(kind, QString::fromUtf8(track.codec).toUpper())},
            {"description", properties.join(QStringLiteral(" · "))},
            {"selected", i == m_info.video_index || i == m_info.audio_index}});
    }

    const auto &item = m_playlist.at(currentIndex());
    const bool remote = !currentSourceLocal();
    QString format = QString::fromUtf8(m_info.container);
    if (format.startsWith(QStringLiteral("mov,mp4"))) {
        format = QStringLiteral("QuickTime / MP4");
    } else {
        format = format.toUpper().replace(',', QStringLiteral(" / "));
    }
    return {{"name", item.name}, {"path", item.path}, {"format", format}, {"remote", remote},
            {"identity", QString::fromLatin1(m_info.identity)},
            {"sizeBytes", qint64(m_info.size_bytes)}, {"modifiedSeconds", qint64(m_info.modified_seconds)},
            {"size", remote ? tr("Network stream") : QLocale().formattedDataSize(m_info.size_bytes)},
            {"durationMs", qint64(m_info.duration_us > 0 ? m_info.duration_us / 1000 : 0)},
            {"tracks", tracks}};
}

QVariantList PlayerController::audioTracks() const
{
    return streamTracks(KADRIO_AUDIO);
}

QVariantList PlayerController::videoTracks() const
{
    return streamTracks(KADRIO_VIDEO);
}

QVariantList PlayerController::streamTracks(kadrio_track_kind kind) const
{
    QVariantList tracks;
    if (!m_loaded) {
        return tracks;
    }
    for (int i = 0; i < m_info.track_count; ++i) {
        const auto &track = m_info.tracks[i];
        if (track.kind != kind || track.attached_picture) {
            continue;
        }
        QString language = QString::fromUtf8(track.language);
        if (language.isEmpty() || language == QStringLiteral("und")) {
            language = tr("Unknown language");
        } else {
            language = language.toUpper();
        }
        const auto format = kind == KADRIO_VIDEO
            ? tr("%1 × %2").arg(track.width).arg(track.height)
            : tr("%1 Hz · %2 ch").arg(track.sample_rate).arg(track.channels);
        auto label = tr("%1. %2 · %3 · %4").arg(tracks.size() + 1).arg(language)
                         .arg(QString::fromUtf8(track.codec).toUpper()).arg(format);
        if (!track.decoder_available) {
            label += tr(" (decoder unavailable)");
        } else if (track.is_default) {
            label += tr(" (default)");
        }
        tracks.append(QVariantMap{{"streamIndex", i}, {"label", label},
                                  {"available", selectable(track)}});
    }
    return tracks;
}

int PlayerController::audioDeviceIndex() const
{
    if (m_selectedDevice.isEmpty()) {
        return 0;
    }
    for (int i = 0; i < m_devices.size(); ++i) {
        if (m_devices[i].id == m_selectedDevice) {
            return i + 1;
        }
    }
    return m_devices.size() + 1;
}

QStringList PlayerController::audioDevices() const
{
    QStringList names{tr("System default")};
    for (const auto &device : m_devices) {
        names.append(device.name);
        if (device.isDefault) {
            names[0] = tr("System default (%1)").arg(device.name);
        }
    }
    if (audioDeviceIndex() > m_devices.size()) {
        names.append(tr("%1 (disconnected)").arg(m_selectedName));
    }
    return names;
}

QByteArray PlayerController::outputId() const
{
    for (const auto &device : m_devices) {
        if (m_selectedDevice.isEmpty() ? device.isDefault : device.id == m_selectedDevice) {
            return device.id;
        }
    }
    return {};
}

void PlayerController::refreshAudioDevices()
{
    const auto previous = outputId();
    m_devices = m_audio->devices();
    emit audioDevicesChanged();
    if (!m_silent && (previous != outputId() || (m_audioUnavailable && !outputId().isEmpty()))) {
        reconnectAudio();
    }
}

void PlayerController::selectAudioDevice(int index)
{
    if (index < 0 || index > m_devices.size()) {
        return;
    }
    const auto device = m_devices.value(index - 1);
    if (m_selectedDevice == device.id && !m_silent && !m_audioUnavailable) {
        return;
    }
    m_selectedDevice = device.id;
    m_selectedName = device.name;
    m_library.store("device", m_selectedDevice);
    m_library.store("deviceName", m_selectedName);
    m_silent = false;
    emit audioDevicesChanged();
    reconnectAudio();
}

void PlayerController::reconnectAudio()
{
    if (m_audioUnavailable) {
        if (outputId().isEmpty()) {
            return;
        }
        m_audioUnavailable = false;
        dismissError();
        if (m_resumeOnReconnect) {
            kadrio_session_play(m_session.get());
        }
        emit mediaChanged();
        startStreams();
    } else if (m_streams && m_info.audio_index >= 0) {
        startStreams();
    }
}

void PlayerController::setAudioDelayMs(int delay)
{
    delay = std::clamp(delay, -5000, 5000);
    if (delay != m_audioDelayMs) {
        m_audioDelayMs = delay;
        emit audioDelayChanged();
        if (m_streams && m_hasVideo && m_info.audio_index >= 0 && !m_silent) {
            startStreams();
        }
    }
}

void PlayerController::selectAudio(int streamIndex)
{
    selectStream(KADRIO_AUDIO, streamIndex);
}

void PlayerController::selectVideo(int streamIndex)
{
    selectStream(KADRIO_VIDEO, streamIndex);
}

void PlayerController::selectStream(kadrio_track_kind kind, int index)
{
    if (!m_loaded || index < 0 || index >= m_info.track_count
        || m_info.tracks[index].kind != kind || !selectable(m_info.tracks[index])) {
        return;
    }
    int &selected = kind == KADRIO_VIDEO ? m_info.video_index : m_info.audio_index;
    int &pending = kind == KADRIO_VIDEO ? m_pendingVideo : m_pendingAudio;
    if (index == (pending >= 0 ? pending : selected)) {
        return;
    }
    if (kind == KADRIO_VIDEO) {
        m_hardwareFailed = false;
    }
    if (!m_streams) {
        selected = index;
        if (kind == KADRIO_VIDEO) {
            m_videoDecoder.clear();
        }
        m_details = describeTracks(m_info);
        emit mediaChanged();
        return;
    }
    dismissError();
    pending = index == selected ? -1 : index;
    startStreams();
}

void PlayerController::startStreams(bool keepPicture, bool seeking, bool fresh)
{
    auto readers = m_streams && !fresh ? m_streams->readers() : nullptr;
    clearOutput(keepPicture);
    m_seeking = seeking;
    kadrio_session_reanchor(m_session.get());
    const auto position = kadrio_session_snapshot(m_session.get()).position_us;
    const int video = m_pendingVideo >= 0 ? m_pendingVideo : (m_hasVideo ? m_info.video_index : -1);
    const int audio = m_pendingAudio >= 0 ? m_pendingAudio : m_info.audio_index;
    // Avoid device setup overhead on small clips and thumbnail-sized previews.
    const bool adjusted = m_brightness != 100 || m_contrast != 100 || m_saturation != 100;
    const bool accelerate = m_hasVideo && !adjusted && m_hardwareDecoding && !m_hardwareFailed
        && int64_t(m_info.tracks[video].width) * m_info.tracks[video].height
            >= 1280 * 720;
    m_streams = std::make_unique<MediaPlayback>(*m_audio, m_playlist[currentIndex()].path,
                                                position, video, audio, m_silent,
                                                outputId(), m_audioDelayMs, m_speed, accelerate,
                                                m_nativeVideo && !adjusted,
                                                m_brightness, m_contrast, m_saturation,
                                                m_surroundEnabled, m_equalizerBass,
                                                m_equalizerMid, m_equalizerTreble, std::move(readers));
    m_waitingForFrame = true;
    m_clock.start();
    publish();
}

void PlayerController::fail(const QString &reason)
{
    clearLoop();
    m_library.leave();
    clearOutput();
    kadrio_session_close(m_session.get());
    m_pendingAudio = m_pendingVideo = -1;
    m_loaded = m_opening = m_hasVideo = false;
    m_subtitles.reset();
    m_failed = true;
    m_details.clear();
    m_error = tr("Could not play %1. %2").arg(m_playlist[currentIndex()].name, reason);
    emit errorChanged();
    emit mediaChanged();
    publish();
}

void PlayerController::playSilently()
{
    if (m_audioUnavailable) {
        m_silent = true;
        togglePlayback();
    }
}

void PlayerController::togglePlayback()
{
    if (m_opening) {
        return;
    }
    const int index = currentIndex();
    if (index < 0) {
        playDemo();
        return;
    }
    if (!m_loaded) {
        select(index);
        return;
    }
    if (playing()) {
        m_audio->setPaused(true);
        kadrio_session_pause(m_session.get());
        rememberPosition();
    } else {
        const bool atEnd = m_playback.duration_us && m_playback.position_us >= m_playback.duration_us;
        kadrio_session_play(m_session.get());
        const bool retryingAudio = m_audioUnavailable;
        if (retryingAudio) {
            m_audioUnavailable = false;
            dismissError();
        }
        if (!m_playlist[index].path.isEmpty() && (!m_streams || atEnd)) {
            startStreams();
            if (retryingAudio)
                emit mediaChanged();
            return;
        }
        m_audio->setPaused(false);
        m_clock.start();
    }
    publish();
}

void PlayerController::stop()
{
    clearLoop();
    ++m_request;
    m_pendingAudio = m_pendingVideo = -1;
    clearOutput();
    if (m_opening) {
        m_subtitles.reset();
        kadrio_session_close(m_session.get());
        m_hasVideo = false;
        m_details.clear();
    }
    if (m_audioUnavailable) {
        dismissError();
    }
    m_opening = false;
    m_audioUnavailable = false;
    kadrio_session_stop(m_session.get());
    rememberPosition();
    emit mediaChanged();
    publish();
}

bool PlayerController::canStep() const
{
    return m_loaded && m_hasVideo && m_playback.duration_us > 0 && !m_waitingForFrame
        && !m_audioUnavailable && m_frameStart >= 0;
}

bool PlayerController::currentSourceLocal() const
{
    const int index = currentIndex();
    if (index < 0 || m_playlist[index].path.isEmpty()) {
        return true;
    }
    const QUrl url(m_playlist[index].path, QUrl::StrictMode);
    return url.scheme().compare(QStringLiteral("http"), Qt::CaseInsensitive) != 0
        && url.scheme().compare(QStringLiteral("https"), Qt::CaseInsensitive) != 0;
}

bool PlayerController::addBookmark(const QString &name)
{
    return canBookmark() && m_library.addBookmark(positionMs(), name);
}

bool PlayerController::addBookmarkAt(qint64 positionMs)
{
    return canBookmark() && positionMs >= 0 && positionMs <= durationMs()
        && m_library.addBookmark(positionMs, {});
}

void PlayerController::jumpToBookmark(int index)
{
    const auto rows = m_library.bookmarks();
    if (index >= 0 && index < rows.size())
        seek(rows.at(index).toMap().value("position").toLongLong());
}

void PlayerController::removeBookmark(int index)
{
    m_library.removeBookmark(index);
}

void PlayerController::stepFrame(int direction)
{
    if (!canStep() || (direction != 1 && direction != -1)) {
        return;
    }
    if (playing()) {
        togglePlayback();
    }
    // The decoder uses the following timestamp as the frame end. One
    // microsecond before this frame belongs to its predecessor, even in VFR.
    const auto target = direction > 0 ? m_frameEnd : m_frameStart - 1;
    if (target < 0 || target >= m_playback.duration_us || (direction > 0 && target <= m_frameStart)) {
        return;
    }
    kadrio_session_seek(m_session.get(), target);
    startStreams();
    m_snapToFrame = true;
}

void PlayerController::previewFrame(qint64 positionMs)
{
    if (!m_loaded || !m_hasVideo || durationMs() <= 0 || m_audioUnavailable)
        return;
    if (playing())
        togglePlayback();

    // Let the current decode deliver a picture even during continuous dragging.
    // Only the most recent pointer position needs a follow-up seek.
    const auto target = std::clamp<qint64>(positionMs, 0, durationMs() - 1);
    if (m_waitingForFrame) {
        m_pendingPreviewMs = target;
        return;
    }
    if (canStep() && target == this->positionMs())
        return;
    kadrio_session_seek(m_session.get(), target * 1000);
    startStreams(true);
}

void PlayerController::setLoopStart()
{
    if (!loaded() || durationMs() <= positionMs())
        return;
    m_loopStartMs = positionMs();
    m_loopEndMs = -1;
    emit loopChanged();
}

void PlayerController::setLoopEnd()
{
    if (!loaded() || m_loopStartMs < 0 || positionMs() <= m_loopStartMs)
        return;
    m_loopEndMs = positionMs();
    seek(m_loopStartMs);
    emit loopChanged();
}

void PlayerController::clearLoop()
{
    if (m_loopStartMs < 0)
        return;
    m_loopStartMs = m_loopEndMs = -1;
    emit loopChanged();
}

void PlayerController::seek(qint64 positionMs)
{
    if (!m_loaded || durationMs() <= 0) {
        return;
    }
    const auto target = std::clamp<qint64>(positionMs, 0, durationMs());
    if (m_loopEndMs >= 0 && (target < m_loopStartMs || target >= m_loopEndMs))
        clearLoop();
    const auto targetUs = target == durationMs() ? m_playback.duration_us : target * 1000;
    // A duplicate seek must not cancel the workers already decoding this target.
    if (m_seeking && targetUs == m_playback.position_us)
        return;
    kadrio_session_seek(m_session.get(), targetUs);
    if (m_playlist[currentIndex()].path.isEmpty() || m_audioUnavailable) {
        m_clock.start();
        publish();
    } else if (playing() && target == durationMs()) {
        m_pendingAudio = m_pendingVideo = -1;
        clearOutput();
        kadrio_session_end(m_session.get());
        publish();
    } else {
        startStreams(false, true);
    }
}

int PlayerController::bufferProgress() const
{
    if (!m_streams || !playing() || !m_streams->refilling())
        return -1;
    return int(std::min<qint64>(99, m_streams->buffers().audioMs * 100 / 150));
}

QString PlayerController::playbackStatistics() const
{
    QStringList lines;
    if (m_hasVideo && m_info.video_index >= 0) {
        const auto &track = m_info.tracks[m_info.video_index];
        lines << tr("Video: %1 · %2 × %3").arg(QString::fromUtf8(track.codec).toUpper())
                     .arg(track.width).arg(track.height)
              << tr("Decoder: %1").arg(m_videoDecoder)
              << tr("Last video timestamp: %1").arg(m_frameStart < 0 ? tr("Unavailable")
                     : tr("%1 ms").arg(m_frameStart / 1000));
        if (track.average_fps > 0)
            lines << tr("Source average: %1 fps").arg(track.average_fps, 0, 'f', 3);
        if (m_frameStart >= 0)
            lines << tr("Frame time minus playback clock: %1 ms")
                     .arg((m_frameStart - kadrio_session_snapshot(m_session.get()).position_us) / 1000);
    }
    lines << tr("Source: %1").arg(currentSourceLocal() ? tr("File") : tr("Network stream"))
          << tr("Playback position: %1 ms").arg(positionMs());
    if (m_streams) {
        const auto queue = m_streams->buffers();
        lines << tr("Queued video frames: %1").arg(queue.videoFrames)
              << tr("Queued audio: %1 ms").arg(queue.audioMs);
        if (m_hasVideo) {
            lines << tr("Skipped video frames: %1").arg(queue.skipped);
            if (playing() && queue.deliveredFps >= 0)
                lines << tr("Video delivered: %1 fps").arg(queue.deliveredFps, 0, 'f', 1);
        }
        if (playing() && currentSourceLocal() && queue.readMBps >= 0)
            lines << tr("Combined file reads: %1 MB/s").arg(queue.readMBps, 0, 'f', 2);
    }
    lines << tr("Video recovery attempts: %1").arg(m_videoRecoveries);
    if (m_hardwareFailed)
        lines << tr("Hardware decoding disabled for this item after a failure.");
    return lines.join('\n');
}

void PlayerController::tick()
{
    const qint64 elapsedUs = m_clock.nsecsElapsed() / 1000;
    m_clock.restart();
    if (!m_streams) {
        kadrio_session_advance(m_session.get(), qRound64(elapsedUs * m_speed));
        if (m_loopEndMs >= 0 && playing()
            && kadrio_session_snapshot(m_session.get()).position_us >= m_loopEndMs * 1000) {
            kadrio_session_seek(m_session.get(), m_loopStartMs * 1000);
            kadrio_session_play(m_session.get());
        }
    } else {
        const auto generation = m_outputGeneration;
        const auto update = m_streams->tick(m_session.get(), elapsedUs, m_seeking);
        if (update.retrySoftware) {
            // Restart both workers at the current clock so no picture or
            // queued sample survives a failed device or transfer.
            m_hardwareFailed = true;
            const bool recovering = m_recoveringVideo;
            startStreams(false, m_seeking, true);
            m_recoveringVideo = recovering;
            return;
        }
        if (m_opening && (update.ready || update.deviceFailed)) {
            m_library.opened(m_playlist[currentIndex()].path);
        }
        if (!update.error.isEmpty()) {
            if (m_pendingAudio >= 0 || m_pendingVideo >= 0) {
                m_pendingAudio = m_pendingVideo = -1;
                m_error = tr("Could not switch tracks. %1").arg(update.error);
                emit errorChanged();
                startStreams();
                return;
            }
            fail(update.error);
            return;
        }
        if (update.deviceFailed) {
            m_resumeOnReconnect = m_playback.state == KADRIO_PLAYING;
            m_pendingAudio = m_pendingVideo = -1;
            clearOutput();
            kadrio_session_pause(m_session.get());
            m_opening = false;
            m_loaded = m_audioUnavailable = true;
            m_error = tr("Audio unavailable. Reconnect the device, choose another output in Audio or press Play to retry.");
            // A preview can request silent playback directly from mediaChanged.
            // Publish the paused state before that handler decides how to resume.
            publish();
            emit errorChanged();
            emit mediaChanged();
            return;
        }
        if (m_recoveringVideo && !update.ready && m_recoveryClock.elapsed() > 15000) {
            fail(tr("Video did not resume after reopening the file. Retry playback."));
            return;
        }
        if (update.ready)
            m_recoveringVideo = false;
        if (update.videoStarved && !m_seeking && currentSourceLocal() && durationMs() > 0) {
            if (m_videoRecoveries >= 2) {
                fail(tr("Video stopped advancing while audio continued. Retry playback."));
                return;
            }
            if (++m_videoRecoveries == 2 && update.hardware)
                m_hardwareFailed = true;
            startStreams(false, false, true);
            m_recoveringVideo = true;
            m_recoveryClock.start();
            return;
        }
        if (update.ready) {
            const auto position = kadrio_session_snapshot(m_session.get()).position_us;
            if (playing() && m_loopEndMs >= 0 && !m_waitingForFrame
                && (position >= m_loopEndMs * 1000 || update.ended)) {
                seek(m_loopStartMs);
                return;
            }
            m_subtitles.update(position);
        }
        if (update.picture.isValid()) {
            m_frameStart = update.picture.startTime();
            m_frameEnd = update.picture.endTime();
            if (m_snapToFrame && paused() && m_frameStart >= 0 && m_frameStart != m_playback.position_us) {
                // Re-anchor audio to the actual frame start before resuming.
                kadrio_session_seek(m_session.get(), m_frameStart);
                startStreams();
                return;
            }
            if (m_videoSink) {
                m_videoSink->setVideoFrame(update.picture);
                // A direct videoFrameChanged handler may switch files or seek.
                if (generation != m_outputGeneration)
                    return;
            }
        }
        if (!update.ready)
            return;
        m_snapToFrame = false;
        if (update.ended) {
            m_streams.reset();
            kadrio_session_end(m_session.get());
        }
        if (m_waitingForFrame) {
            if (m_hasVideo) {
                m_videoDecoder = update.hardware ? QString::fromLatin1(update.hardware).toUpper()
                                                 : tr("Software");
            }
            if (m_pendingVideo >= 0) {
                m_info.video_index = m_pendingVideo;
            }
            if (m_pendingAudio >= 0) {
                m_info.audio_index = m_pendingAudio;
            }
            m_pendingAudio = m_pendingVideo = -1;
            m_details = describeTracks(m_info);
            m_waitingForFrame = m_opening = m_seeking = false;
            m_loaded = true;
            emit mediaChanged();
            if (generation != m_outputGeneration)
                return;
            if (m_pendingPreviewMs >= 0 && !m_waitingForFrame) {
                const auto target = m_pendingPreviewMs;
                m_pendingPreviewMs = -1;
                if (!playing() && target != positionMs()) {
                    previewFrame(target);
                    return;
                }
            }
        } else if (!update.ended && kadrio_session_snapshot(m_session.get()).position_us
                       - m_playback.position_us < 100000) {
            return;
        }
    }
    publish();
}

void PlayerController::publish()
{
    m_playback = kadrio_session_snapshot(m_session.get());
    m_subtitles.update(m_waitingForFrame || m_playback.state == KADRIO_IDLE
                       || m_playback.state == KADRIO_ENDED ? -1 : m_playback.position_us);
    if (m_playback.state == KADRIO_ENDED) {
        rememberPosition();
        if (m_repeat == RepeatOne || (m_repeat == RepeatAll && m_playlist.size() == 1)) {
            togglePlayback();
            return;
        }
        if (hasNext()) {
            next();
            return;
        }
    }
    if (playing() || m_waitingForFrame) {
        const int interval = m_streams ? 8 : 100;
        if (!m_timer.isActive() || m_timer.interval() != interval) {
            m_timer.start(interval);
        }
    } else {
        m_timer.stop();
    }
    emit playbackChanged();
}

void PlayerController::dismissError()
{
    if (!m_folderError.isEmpty()) {
        m_folderError.clear();
        emit folderProgressChanged();
    }
    if (!m_error.isEmpty()) {
        m_error.clear();
        emit errorChanged();
    }
}
