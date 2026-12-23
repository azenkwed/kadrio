#include "SubtitleRenderer.h"

#include <ass/ass.h>
#include <QPainter>

#include <algorithm>

namespace {
struct Region {
    QRectF bounds;
    QSize size;
    QList<QRgb> palette;
    QByteArray pixels;
};

struct Display {
    qint64 start, end;
    QList<Region> regions;
};
}

struct SubtitleRenderer::Data {
    ASS_Library *library = nullptr;
    ASS_Renderer *renderer = nullptr;
    ASS_Track *track = nullptr;
    QList<Display> displays;
    int current = -2; // -1 is the empty display before the first cue.
    qint64 bytes = 0;
    bool hasBitmap = false;
};

SubtitleRenderer::SubtitleRenderer() : d(std::make_unique<Data>()) {}

SubtitleRenderer::~SubtitleRenderer()
{
    if (d->track) ass_free_track(d->track);
    if (d->renderer) ass_renderer_done(d->renderer);
    if (d->library) ass_library_done(d->library);
}

bool SubtitleRenderer::setHeader(const uint8_t *data, int length)
{
    if (length < 0 || length > 8 * 1024 * 1024 || !(d->library = ass_library_init())) {
        return false;
    }
    ass_set_extract_fonts(d->library, 1);
    d->track = ass_new_track(d->library);
    if (!d->track) {
        return false;
    }
    if (length) {
        QByteArray header(reinterpret_cast<const char *>(data), length);
        ass_process_codec_private(d->track, header.data(), length);
    }
    return true;
}

bool SubtitleRenderer::addFont(const char *name, const uint8_t *data, int length)
{
    if (length <= 0 || d->bytes + length > 32 * 1024 * 1024) {
        return true; // Missing fonts fall back to the system provider.
    }
    d->bytes += length;
    ass_add_font(d->library, name, reinterpret_cast<const char *>(data), length);
    return true;
}

bool SubtitleRenderer::addDialogue(qint64 start, qint64 end, const char *data, int length)
{
    if (!d->track) {
        return false;
    }
    QByteArray packet(data, length);
    ass_process_chunk(d->track, packet.data(), length, start / 1000, end / 1000 - start / 1000);
    return true;
}

bool SubtitleRenderer::addBitmap(qint64 start, qint64 end, const kadrio_subtitle_bitmap *rect)
{
    if (!rect) {
        if (d->displays.size() >= 100000 || (!d->displays.isEmpty() && start < d->displays.last().start)) {
            return false;
        }
        d->displays.append(Display{start, end, {}});
        return true;
    }
    if (d->displays.isEmpty() || d->displays.last().regions.size() >= 64) {
        return false;
    }
    const int width = rect->canvas_width > 0 ? rect->canvas_width : 720;
    const int height = rect->canvas_height > 0 ? rect->canvas_height : 576;
    Region region;
    region.bounds = QRectF(double(rect->x) / width, double(rect->y) / height,
                           double(rect->width) / width, double(rect->height) / height);
    region.size = QSize(rect->width, rect->height);
    region.palette.resize(256);
    std::copy_n(rect->argb, rect->colors, region.palette.begin());
    QByteArray indices(rect->width * rect->height, Qt::Uninitialized);
    for (int y = 0; y < rect->height; ++y) {
        std::copy_n(rect->indices + qsizetype(y) * rect->stride, rect->width,
                    indices.data() + y * rect->width);
    }
    region.pixels = qCompress(indices, 1);
    d->bytes += region.pixels.size() + 256 * sizeof(QRgb);
    if (d->bytes > 128 * 1024 * 1024) {
        return false;
    }
    d->displays.last().regions.append(std::move(region));
    d->hasBitmap = true;
    return true;
}

bool SubtitleRenderer::prepare()
{
    if (!d->track) {
        return d->hasBitmap;
    }
    d->renderer = ass_renderer_init(d->library);
    if (!d->renderer || !d->track->n_events) {
        return false;
    }
    ass_set_fonts(d->renderer, nullptr, "Arial", ASS_FONTPROVIDER_AUTODETECT, nullptr, 1);
    return true;
}

bool SubtitleRenderer::render(qint64 timeUs, QSize size, QImage &frame)
{
    if (timeUs < 0 || size.isEmpty()) {
        d->current = -1;
        frame = {};
        return true;
    }
    if (d->renderer) {
        ass_set_frame_size(d->renderer, size.width(), size.height());
        int changed = 0;
        ASS_Image *images = ass_render_frame(d->renderer, d->track, timeUs / 1000, &changed);
        if (!changed && frame.size() == size) {
            return false;
        }
        frame = QImage(size, QImage::Format_ARGB32_Premultiplied);
        frame.fill(Qt::transparent);
        QPainter painter(&frame);
        for (auto *image = images; image; image = image->next) {
            if (!image->w || !image->h) {
                continue;
            }
            QImage glyph(image->w, image->h, QImage::Format_ARGB32_Premultiplied);
            if (glyph.isNull()) {
                continue;
            }
            const auto rgb = image->color >> 8;
            const auto opacity = 255 - (image->color & 255);
            for (int y = 0; y < image->h; ++y) {
                auto *line = reinterpret_cast<QRgb *>(glyph.scanLine(y));
                const auto *mask = image->bitmap + y * image->stride;
                for (int x = 0; x < image->w; ++x) {
                    line[x] = qPremultiply(rgb | (((mask[x] * opacity + 127) / 255) << 24));
                }
            }
            painter.drawImage(image->dst_x, image->dst_y, glyph);
        }
        return true;
    }
    const auto it = std::upper_bound(d->displays.cbegin(), d->displays.cend(), timeUs,
                                     [](qint64 t, const Display &item) { return t < item.start; });
    const int index = it != d->displays.cbegin() && timeUs < (it - 1)->end
        ? int(it - d->displays.cbegin()) - 1 : -1;
    if (index == d->current && frame.size() == size) {
        return false;
    }
    d->current = index;
    frame = QImage(size, QImage::Format_ARGB32_Premultiplied);
    frame.fill(Qt::transparent);
    if (index >= 0) {
        QPainter painter(&frame);
        painter.setRenderHint(QPainter::SmoothPixmapTransform);
        for (const auto &region : d->displays.at(index).regions) {
            const auto bytes = qUncompress(region.pixels);
            QImage image(reinterpret_cast<const uchar *>(bytes.constData()), region.size.width(),
                         region.size.height(), region.size.width(), QImage::Format_Indexed8);
            image.setColorTable(region.palette);
            const auto &r = region.bounds;
            painter.drawImage(QRectF(r.x() * size.width(), r.y() * size.height(),
                                     r.width() * size.width(), r.height() * size.height()), image);
        }
    }
    return true;
}
