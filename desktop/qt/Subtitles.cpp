#include "Subtitles.h"
#include "SubtitleRenderer.h"
#include "media/reader.h"

#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QRegularExpression>
#include <QtConcurrentRun>

#include <algorithm>

namespace {
struct Result {
    std::shared_ptr<SubtitleRenderer> renderer;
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
    if (ass && (!result.renderer || !result.renderer->addDialogue(start, end, data, length))) {
        return false;
    }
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
        for (const auto &suffix : {".srt", ".vtt", ".ass", ".sup"}) {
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
    kadrio_subtitle_callbacks callbacks{};
    callbacks.text = [](int64_t start, int64_t end, const char *data, int size, bool ass, void *user) {
        return collect(start, end, data, size, ass, *static_cast<Result *>(user));
    };
    callbacks.ass_header = [](const uint8_t *data, int length, void *user) {
        auto &renderer = static_cast<Result *>(user)->renderer;
        renderer = std::make_shared<SubtitleRenderer>();
        return renderer->setHeader(data, length);
    };
    callbacks.font = [](const char *name, const uint8_t *data, int length, void *user) {
        return static_cast<Result *>(user)->renderer->addFont(name, data, length);
    };
    callbacks.bitmap = [](int64_t start, int64_t end, const kadrio_subtitle_bitmap *rect, void *user) {
        auto &renderer = static_cast<Result *>(user)->renderer;
        if (!renderer) {
            renderer = std::make_shared<SubtitleRenderer>();
        }
        return renderer->addBitmap(start, end, rect);
    };
    auto stop = [](void *user) { return static_cast<Result *>(user)->cancelled->load(); };
    kadrio_error error{};
    if (!kadrio_read_subtitle_track(path.toUtf8().constData(), index, &callbacks, stop, &result, &error)
        || cancelled->load() || (result.renderer ? !result.renderer->prepare() : result.cues.isEmpty())) {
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
    m_renderer.reset();
    m_nextChange = -1;
    setDelayMs(0);
    m_name.clear();
    m_index = -1;
    m_enabled = false;
    update(-1);
    emit tracksChanged();
    emit selectionChanged();
}

void Subtitles::setMedia(const QString &path, const QVariantList &tracks, int preferredIndex, int fallback)
{
    m_path = path;
    m_tracks = tracks;
    emit tracksChanged();
    if (preferredIndex >= 0)
        select(preferredIndex);
    else
        load(path, -1, {}, fallback);
}

void Subtitles::openFile(const QUrl &url)
{
    if (m_path.isEmpty()) {
        return;
    }
    const QFileInfo file(url.toLocalFile());
    if (!url.isLocalFile() || !url.host().isEmpty() || file.isRelative()
        || !QStringList{"srt", "vtt", "ass", "sup"}.contains(file.suffix(), Qt::CaseInsensitive)) {
        emit error(tr("Choose a local SRT, WebVTT, ASS or SUP subtitle file."));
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

void Subtitles::load(const QString &path, int index, const QString &name, int fallback)
{
    cancel();
    m_cancel = std::make_shared<std::atomic_bool>(false);
    emit selectionChanged();
    auto *watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher, index, fallback] {
        watcher->deleteLater();
        const auto result = watcher->result();
        if (result.cancelled != m_cancel) {
            return;
        }
        m_cancel.reset();
        if (!result.error.isEmpty()) {
            emit error(result.error);
        } else if (result.renderer || !result.cues.isEmpty()) {
            m_index = index;
            m_name = result.name;
            m_cues = result.cues;
            m_renderer = result.renderer;
            m_maxDuration = result.maxDuration;
            m_enabled = true;
            m_nextChange = -1;
            update(m_position);
        } else if (fallback >= 0) {
            select(fallback);
            return;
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
    m_enabled = enabled && (m_renderer || !m_cues.isEmpty());
    m_nextChange = -1;
    update(m_position);
    emit selectionChanged();
}

void Subtitles::setDelayMs(int delay)
{
    delay = std::clamp(delay, -60000, 60000);
    if (m_delayMs != delay) {
        m_delayMs = delay;
        m_nextChange = -1;
        update(m_position);
        emit delayChanged();
    }
}

void Subtitles::setSizePercent(int percent)
{
    m_sizePercent = std::clamp(percent, 50, 200);
    emit appearanceChanged();
}

void Subtitles::setStyle(int style)
{
    m_style = std::clamp(style, 0, 2);
    emit appearanceChanged();
}

bool Subtitles::render(QSize size, QImage &frame)
{
    if (!m_renderer || !m_enabled || m_displayTime < 0) {
        frame = {};
        return true;
    }
    return m_renderer->render(m_displayTime, size, frame);
}

void Subtitles::update(qint64 positionUs)
{
    m_position = positionUs;
    const qint64 offset = m_delayMs * 1000LL;
    positionUs = positionUs < 0 ? -1 : offset < 0 && positionUs > INT64_MAX + offset
        ? INT64_MAX : std::max<qint64>(-1, positionUs - offset);
    const auto previous = m_displayTime;
    m_displayTime = positionUs;
    if (m_renderer && m_enabled && (m_nextChange < 0 || previous != positionUs)) {
        emit frameChanged();
    }
    if (positionUs >= previous && positionUs < m_nextChange) {
        return;
    }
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
