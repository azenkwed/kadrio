#include "Subtitles.h"
#include "media/reader.h"

#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QRegularExpression>
#include <QtConcurrentRun>

#include <algorithm>

namespace {
struct Result {
    QList<SubtitleCue> cues;
    QString name;
    QString error;
    std::shared_ptr<std::atomic_bool> cancelled;
    qint64 maxDuration = 0;
    int bytes = 0;
};

bool collect(qint64 start, qint64 end, const char *data, int length, bool ass, Result &result)
{
    if (length > 16384 || result.bytes + length > 8 * 1024 * 1024 || result.cues.size() >= 100000) {
        return false;
    }
    result.bytes += length;
    QString text = QString::fromUtf8(data, length);
    if (ass) {
        // FFmpeg uses eight comma-separated fields before the dialogue text.
        text = text.section(',', 8);
        text.replace("\\N", "\n").replace("\\n", "\n").replace("\\h", " ");
    }
    static const QRegularExpression markup(
        R"(\{\\[^}]*\}|</?(?:b|i|u|s|font|c|v|lang|ruby|rt)(?:[.\s][^>]*)?>)",
        QRegularExpression::CaseInsensitiveOption);
    text.remove(markup);
    text.replace("&lt;", "<").replace("&gt;", ">").replace("&amp;", "&");
    text = text.trimmed();
    if (!text.isEmpty()) {
        start = std::max<qint64>(0, start);
        result.maxDuration = std::max(result.maxDuration, end - start);
        result.cues.append({start, end, text});
    }
    return true;
}

Result readTrack(QString path, int index, QString name, std::shared_ptr<std::atomic_bool> cancelled)
{
    Result result;
    result.cancelled = cancelled;
    if (index < 0 && name.isEmpty()) {
        const QFileInfo movie(path);
        for (const auto &suffix : {".srt", ".vtt", ".ass"}) {
            const QFileInfo candidate(movie.dir(), movie.completeBaseName() + suffix);
            if (candidate.isFile() && !candidate.isSymLink() && candidate.isReadable()) {
                path = candidate.absoluteFilePath();
                name = candidate.fileName();
                break;
            }
        }
        if (name.isEmpty()) {
            return result;
        }
    }
    auto sink = [](int64_t start, int64_t end, const char *data, int size, bool ass, void *user) {
        return collect(start, end, data, size, ass, *static_cast<Result *>(user));
    };
    auto stop = [](void *user) { return static_cast<Result *>(user)->cancelled->load(); };
    kadrio_error error{};
    if (!kadrio_read_subtitles(path.toUtf8().constData(), index, sink, stop, &result, &error)
        || result.cues.isEmpty()) {
        result.error = Subtitles::tr("Could not load subtitles from %1. %2")
                           .arg(name, QString::fromUtf8(error.message)).trimmed();
        return result;
    }
    result.name = name;
    std::stable_sort(result.cues.begin(), result.cues.end(),
                     [](const auto &a, const auto &b) { return a.start < b.start; });
    return result;
}
} // namespace

Subtitles::~Subtitles()
{
    cancel();
}

void Subtitles::cancel()
{
    if (m_cancel) {
        *m_cancel = true;
        m_cancel.reset();
    }
}

void Subtitles::reset()
{
    cancel();
    m_path.clear();
    m_tracks.clear();
    m_cues.clear();
    m_name.clear();
    m_index = -1;
    m_enabled = false;
    update(-1);
    emit tracksChanged();
    emit selectionChanged();
}

void Subtitles::setMedia(const QString &path, const QVariantList &tracks)
{
    m_path = path;
    m_tracks = tracks;
    emit tracksChanged();
    load(path, -1, {});
}

void Subtitles::openFile(const QUrl &url)
{
    if (m_path.isEmpty()) {
        return;
    }
    const QFileInfo file(url.toLocalFile());
    if (!url.isLocalFile() || !url.host().isEmpty() || file.isRelative()
        || !QStringList{"srt", "vtt", "ass"}.contains(file.suffix(), Qt::CaseInsensitive)) {
        emit error(tr("Choose a local SRT, WebVTT or ASS subtitle file."));
        return;
    }
    load(file.absoluteFilePath(), -1, file.fileName());
}

void Subtitles::select(int index)
{
    for (const auto &entry : m_tracks) {
        const auto track = entry.toMap();
        if (track.value("index").toInt() == index) {
            load(m_path, index, track.value("label").toString());
            return;
        }
    }
}

void Subtitles::load(const QString &path, int index, const QString &name)
{
    cancel();
    m_cancel = std::make_shared<std::atomic_bool>(false);
    emit selectionChanged();
    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher, index] {
        watcher->deleteLater();
        const auto result = watcher->result();
        if (result.cancelled != m_cancel) {
            return;
        }
        m_cancel.reset();
        if (!result.error.isEmpty()) {
            emit error(result.error);
        } else if (!result.cues.isEmpty()) {
            m_index = index;
            m_name = result.name;
            m_cues = result.cues;
            m_maxDuration = result.maxDuration;
            m_enabled = true;
            m_nextChange = -1;
            update(m_position);
        }
        emit selectionChanged();
    });
    watcher->setFuture(QtConcurrent::run(readTrack, path, index, name, m_cancel));
}

void Subtitles::setEnabled(bool enabled)
{
    if (!enabled) {
        cancel();
    }
    m_enabled = enabled && !m_cues.isEmpty();
    m_nextChange = -1;
    update(m_position);
    emit selectionChanged();
}

void Subtitles::update(qint64 positionUs)
{
    if (positionUs >= m_position && positionUs < m_nextChange) {
        m_position = positionUs;
        return;
    }
    m_position = positionUs;
    m_nextChange = -1;
    QStringList lines;
    if (m_enabled && positionUs >= 0) {
        // A seek can land inside multiple overlapping cues. Skip anything
        // earlier than the longest possible cue at this position.
        auto it = std::lower_bound(m_cues.cbegin(), m_cues.cend(), positionUs - m_maxDuration,
                                   [](const auto &cue, qint64 time) { return cue.start < time; });
        m_nextChange = INT64_MAX;
        for (; it != m_cues.cend(); ++it) {
            if (it->start > positionUs) {
                m_nextChange = std::min(m_nextChange, it->start);
                break;
            }
            if (it->end > positionUs) {
                lines.append(it->text);
                m_nextChange = std::min(m_nextChange, it->end);
                if (lines.size() == 8) {
                    break;
                }
            }
        }
    }
    const auto text = lines.join('\n');
    if (text != m_text) {
        m_text = text;
        emit textChanged();
    }
}
