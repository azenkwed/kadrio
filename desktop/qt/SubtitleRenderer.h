#pragma once

#include "media/reader.h"

#include <QImage>
#include <memory>

// Built on the subtitle worker. After loading, only the GUI thread renders.
class SubtitleRenderer
{
public:
    SubtitleRenderer();
    ~SubtitleRenderer();
    bool setHeader(const uint8_t *data, int length);
    bool addFont(const char *name, const uint8_t *data, int length);
    bool addDialogue(qint64 start, qint64 end, const char *data, int length);
    bool addBitmap(qint64 start, qint64 end, const kadrio_subtitle_bitmap *rect);
    bool prepare();
    bool render(qint64 timeUs, QSize size, QImage &frame);

private:
    struct Data;
    std::unique_ptr<Data> d;
};
