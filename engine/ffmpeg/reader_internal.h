#ifndef KADRIO_READER_INTERNAL_H
#define KADRIO_READER_INTERNAL_H

#include "media/reader.h"

#include <libavformat/avformat.h>

int kadrio_decode_streams(AVFormatContext *input, const kadrio_media_info *info,
                          const kadrio_stream_request *request, kadrio_frame_sink sink, void *user);

#endif
