#ifndef KADRIO_PCM_H
#define KADRIO_PCM_H

#include "media/reader.h"

#include <libavutil/frame.h>
#include <libswresample/swresample.h>

typedef struct {
    SwrContext *converter;
    AVChannelLayout input_layout;
    int input_rate, input_format;
    uint8_t *buffer;
    unsigned capacity;
    int64_t next_sample;
    int64_t target_sample;
} kadrio_pcm;

// Pass a null source at EOF to drain the resampler. The sink borrows the
// output only for the duration of the callback.
int kadrio_convert_pcm(kadrio_pcm *pcm, const kadrio_stream_request *request,
                       const AVFrame *source, kadrio_frame *frame,
                       kadrio_frame_sink sink, void *user);

void kadrio_free_pcm(kadrio_pcm *pcm);

#endif
