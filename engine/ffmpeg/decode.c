#include "reader_internal.h"

#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/imgutils.h>
#include <libavutil/mathematics.h>
#include <libavutil/samplefmt.h>
#include <libswscale/swscale.h>

#include <errno.h>

typedef struct {
    AVStream *stream;
    AVCodecContext *codec;
    int64_t next_us;
    bool produced;
} decoder;

typedef struct {
    AVFrame *frame;
    AVFrame *rgba;
    struct SwsContext *scaler;
    int64_t origin_us;
    kadrio_frame_sink sink;
    void *user;
} output;

static int open_decoder(AVFormatContext *input, int index, decoder *dec)
{
    if (index < 0) {
        return 0;
    }
    dec->stream = input->streams[index];
    const AVCodecParameters *par = dec->stream->codecpar;
    const AVCodec *codec = avcodec_find_decoder(par->codec_id);
    dec->codec = avcodec_alloc_context3(codec);
    if (!dec->codec) {
        return AVERROR(ENOMEM);
    }
    int result = avcodec_parameters_to_context(dec->codec, par);
    if (result < 0) {
        return result;
    }
    dec->codec->pkt_timebase = dec->stream->time_base;
    dec->codec->max_pixels = KADRIO_MAX_PIXELS;
    dec->codec->err_recognition = AV_EF_EXPLODE;
    dec->codec->thread_count = 2;
    return avcodec_open2(dec->codec, codec, NULL);
}

static int convert_video(output *out, kadrio_frame *frame)
{
    const AVFrame *src = out->frame;
    AVFrame *dst = out->rgba;
    if (src->width <= 0 || src->height <= 0
        || (int64_t)src->width * src->height > KADRIO_MAX_PIXELS) {
        return AVERROR_INVALIDDATA;
    }
    if (dst->width != src->width || dst->height != src->height) {
        av_frame_unref(dst);
        dst->format = AV_PIX_FMT_RGBA;
        dst->width = src->width;
        dst->height = src->height;
        int result = av_frame_get_buffer(dst, 32);
        if (result < 0) {
            return result;
        }
    }
    out->scaler = sws_getCachedContext(out->scaler, src->width, src->height, src->format,
                                      dst->width, dst->height, AV_PIX_FMT_RGBA, SWS_BILINEAR,
                                      NULL, NULL, NULL);
    if (!out->scaler) {
        return AVERROR(ENOMEM);
    }
    int rows = sws_scale(out->scaler, (const uint8_t *const *)src->data, src->linesize,
                         0, src->height, dst->data, dst->linesize);
    if (rows != src->height) {
        return AVERROR_INVALIDDATA;
    }
    frame->width = dst->width;
    frame->height = dst->height;
    frame->stride = dst->linesize[0];
    frame->rgba = dst->data[0];
    return 0;
}

static int deliver(decoder *dec, output *out)
{
    const AVFrame *src = out->frame;
    if (src->flags & AV_FRAME_FLAG_CORRUPT) {
        return AVERROR_INVALIDDATA;
    }
    const AVRational base = dec->stream->time_base;
    kadrio_frame frame = {0};
    frame.stream_index = dec->stream->index;
    frame.start_us = dec->next_us;
    if (src->best_effort_timestamp != AV_NOPTS_VALUE) {
        int64_t pts = av_rescale_q(src->best_effort_timestamp, base, AV_TIME_BASE_Q);
        frame.start_us = av_sat_sub64(pts, out->origin_us);
    }
    if (dec->codec->codec_type == AVMEDIA_TYPE_AUDIO) {
        if (src->sample_rate <= 0 || src->nb_samples <= 0 || !src->extended_data) {
            return AVERROR_INVALIDDATA;
        }
        frame.kind = KADRIO_AUDIO;
        frame.sample_rate = src->sample_rate;
        frame.sample_count = src->nb_samples;
        frame.audio_planes = (const uint8_t *const *)src->extended_data;
        frame.plane_count = av_sample_fmt_is_planar(src->format) ? src->ch_layout.nb_channels : 1;
        frame.sample_format = av_get_sample_fmt_name(src->format);
        av_channel_layout_describe(&src->ch_layout, frame.channel_layout, sizeof(frame.channel_layout));
        frame.duration_us = av_rescale(src->nb_samples, AV_TIME_BASE, src->sample_rate);
    } else {
        frame.kind = KADRIO_VIDEO;
        int result = convert_video(out, &frame);
        if (result < 0) {
            return result;
        }
        if (src->duration > 0) {
            frame.duration_us = av_rescale_q(src->duration, base, AV_TIME_BASE_Q);
        } else if (dec->stream->avg_frame_rate.num > 0) {
            frame.duration_us = av_rescale_q(1, av_inv_q(dec->stream->avg_frame_rate), AV_TIME_BASE_Q);
        }
    }
    dec->produced = true;
    dec->next_us = av_sat_add64(frame.start_us, frame.duration_us);
    return out->sink(&frame, out->user) ? 0 : 1;
}

// A positive result is an intentional early stop. Always consume all available
// frames before sending more data, including after a null packet at EOF.
static int submit(decoder *dec, const AVPacket *packet, output *out)
{
    int result;
    do {
        result = avcodec_send_packet(dec->codec, packet);
        if (result < 0 && result != AVERROR(EAGAIN)) {
            return result;
        }
        for (;;) {
            int received = avcodec_receive_frame(dec->codec, out->frame);
            if (received == AVERROR(EAGAIN)) {
                break;
            }
            if (received == AVERROR_EOF) {
                return 0;
            }
            if (received < 0) {
                return received;
            }
            int status = deliver(dec, out);
            av_frame_unref(out->frame);
            if (status != 0) {
                return status;
            }
        }
    } while (result == AVERROR(EAGAIN));
    return 0;
}

int kadrio_decode_streams(AVFormatContext *input, const kadrio_media_info *info,
                          kadrio_frame_sink sink, void *user)
{
    decoder video = {0}, audio = {0};
    AVPacket *packet = av_packet_alloc();
    output out = {0};
    out.frame = av_frame_alloc();
    out.rgba = av_frame_alloc();
    out.origin_us = input->start_time == AV_NOPTS_VALUE ? 0 : input->start_time;
    out.sink = sink;
    out.user = user;
    int result = AVERROR(ENOMEM);
    if (!packet || !out.frame || !out.rgba) {
        goto done;
    }
    result = open_decoder(input, info->video_index, &video);
    if (result >= 0) {
        result = open_decoder(input, info->audio_index, &audio);
    }
    if (result < 0) {
        goto done;
    }

    while ((result = av_read_frame(input, packet)) >= 0) {
        decoder *dec = packet->stream_index == info->video_index ? &video
            : packet->stream_index == info->audio_index ? &audio : NULL;
        if (dec) {
            result = packet->flags & AV_PKT_FLAG_CORRUPT
                ? AVERROR_INVALIDDATA : submit(dec, packet, &out);
        }
        av_packet_unref(packet);
        if (result != 0) {
            goto done;
        }
    }
    if (result == AVERROR_EOF) {
        result = input->pb->error;
        if (result == 0 && video.codec) {
            result = submit(&video, NULL, &out);
        }
        if (result == 0 && audio.codec) {
            result = submit(&audio, NULL, &out);
        }
        if (result == 0 && ((video.codec && !video.produced) || (audio.codec && !audio.produced))) {
            result = AVERROR_INVALIDDATA;
        }
    }

done:
    avcodec_free_context(&video.codec);
    avcodec_free_context(&audio.codec);
    av_packet_free(&packet);
    av_frame_free(&out.frame);
    av_frame_free(&out.rgba);
    sws_freeContext(out.scaler);
    return result;
}
