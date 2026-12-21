#ifndef KADRIO_READER_INTERNAL_H
#define KADRIO_READER_INTERNAL_H

#include "media/reader.h"

#include <libavformat/avformat.h>

#define KADRIO_MAX_PIXELS (8192LL * 4320)

int kadrio_decode_streams(AVFormatContext *input, const kadrio_media_info *info,
                          kadrio_frame_sink sink, void *user);

#endif
