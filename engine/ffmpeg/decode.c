#include "reader_internal.h"
#include "pcm.h"

#include <libavcodec/avcodec.h>
#include <libavutil/channel_layout.h>
#include <libavutil/display.h>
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
    AVFrame *pending;
    kadrio_frame previous;
    kadrio_pcm pcm;
    const kadrio_stream_request *request;
    struct SwsContext *scaler;
    AVFormatContext *input;
    AVStream *video_stream;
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

static int display_rotation(const AVStream *stream, const AVFrame *src)
{
    const AVFrameSideData *side = av_frame_get_side_data(src, AV_FRAME_DATA_DISPLAYMATRIX);
    const uint8_t *data = NULL;
    size_t size = 0;
    if (side) {
        data = side->data;
        size = side->size;
    } else {
#if LIBAVCODEC_VERSION_INT >= AV_VERSION_INT(60, 30, 100)
        const AVCodecParameters *par = stream->codecpar;
        const AVPacketSideData *matrix = av_packet_side_data_get(
            par->coded_side_data, par->nb_coded_side_data, AV_PKT_DATA_DISPLAYMATRIX);
        if (matrix) {
            data = matrix->data;
            size = matrix->size;
        }
#else
        data = av_stream_get_side_data(stream, AV_PKT_DATA_DISPLAYMATRIX, &size);
#endif
    }
    if (!data || size < 9 * sizeof(int32_t)) {
        return 0;
    }
    // FFmpeg reports counterclockwise angles. Only handle quarter turns.
    double angle = av_display_rotation_get((const int32_t *)data);
    if (angle > 89.5 && angle < 90.5) {
        return 270;
    }
    if (angle < -89.5 && angle > -90.5) {
        return 90;
    }
    return angle > 179.5 || angle < -179.5 ? 180 : 0;
}

static int convert_video(output *out, AVFrame *src, kadrio_frame *frame)
{
    AVFrame *dst = out->rgba;
    if (src->width <= 0 || src->height <= 0
        || (int64_t)src->width * src->height > KADRIO_MAX_PIXELS) {
        return AVERROR_INVALIDDATA;
    }
    AVRational sar = av_guess_sample_aspect_ratio(out->input, out->video_stream, src);
    int64_t width = sar.num > 0 && sar.den > 0
        ? av_rescale(src->width, sar.num, sar.den) : src->width;
    if (width <= 0 || width > KADRIO_MAX_PIXELS / src->height) {
        return AVERROR_INVALIDDATA;
    }
    if (dst->width != width || dst->height != src->height) {
        av_frame_unref(dst);
        dst->format = AV_PIX_FMT_RGBA;
        dst->width = (int)width;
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
    int matrix = SWS_CS_DEFAULT;
    switch (src->colorspace) {
    case AVCOL_SPC_BT709: matrix = SWS_CS_ITU709; break;
    case AVCOL_SPC_BT2020_NCL: matrix = SWS_CS_BT2020; break;
    case AVCOL_SPC_SMPTE240M: matrix = SWS_CS_SMPTE240M; break;
    case AVCOL_SPC_FCC: matrix = SWS_CS_FCC; break;
    default: break;
    }
    if (src->color_range != AVCOL_RANGE_UNSPECIFIED || matrix != SWS_CS_DEFAULT) {
        const int *coefficients = sws_getCoefficients(matrix);
        if (sws_setColorspaceDetails(out->scaler, coefficients, src->color_range == AVCOL_RANGE_JPEG,
                                     coefficients, 1, 0, 1 << 16, 1 << 16) < 0) {
            return AVERROR_INVALIDDATA;
        }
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
    frame->rotation = display_rotation(out->video_stream, src);
    return 0;
}

static int present_previous(output *out, int64_t next_us)
{
    if (!out->pending->buf[0]) {
        return 0;
    }
    kadrio_frame *frame = &out->previous;
    int result = 0;
    if (next_us > frame->start_us) {
        frame->duration_us = av_sat_sub64(next_us, frame->start_us);
    }
    if (next_us == KADRIO_TIME_UNKNOWN || next_us > out->request->start_us) {
        result = convert_video(out, out->pending, frame);
        if (result == 0 && !out->sink(frame, out->user)) {
            result = 1;
        }
    }
    av_frame_unref(out->pending);
    return result;
}

static int deliver(decoder *dec, output *out)
{
    AVFrame *src = out->frame;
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
        frame.channels = src->ch_layout.nb_channels;
        frame.sample_rate = src->sample_rate;
        frame.sample_count = src->nb_samples;
        frame.audio_planes = (const uint8_t *const *)src->extended_data;
        frame.plane_count = av_sample_fmt_is_planar(src->format) ? src->ch_layout.nb_channels : 1;
        frame.sample_format = av_get_sample_fmt_name(src->format);
        av_channel_layout_describe(&src->ch_layout, frame.channel_layout, sizeof(frame.channel_layout));
        frame.duration_us = av_rescale(src->nb_samples, AV_TIME_BASE, src->sample_rate);
    } else {
        frame.kind = KADRIO_VIDEO;
        if (src->duration > 0) {
            frame.duration_us = av_rescale_q(src->duration, base, AV_TIME_BASE_Q);
        } else if (dec->stream->avg_frame_rate.num > 0) {
            frame.duration_us = av_rescale_q(1, av_inv_q(dec->stream->avg_frame_rate), AV_TIME_BASE_Q);
        }
    }
    dec->produced = true;
    dec->next_us = av_sat_add64(frame.start_us, frame.duration_us);
    if (frame.kind == KADRIO_AUDIO && out->request) {
        return kadrio_convert_pcm(&out->pcm, out->request, src, &frame, out->sink, out->user);
    }
    if (frame.kind == KADRIO_VIDEO) {
        if (out->request) {
            // Look ahead one timestamp so a paused seek displays the frame
            // covering the target even when the frame rate varies.
            int result = present_previous(out, frame.start_us);
            if (result != 0) {
                return result;
            }
            out->previous = frame;
            av_frame_move_ref(out->pending, out->frame);
            return 0;
        }
        int result = convert_video(out, src, &frame);
        if (result < 0) {
            return result;
        }
    }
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
                          const kadrio_stream_request *request, kadrio_frame_sink sink, void *user)
{
    decoder video = {0}, audio = {0};
    AVPacket *packet = av_packet_alloc();
    output out = {0};
    out.frame = av_frame_alloc();
    out.rgba = av_frame_alloc();
    out.pending = av_frame_alloc();
    out.request = request;
    out.input = input;
    out.origin_us = input->start_time == AV_NOPTS_VALUE ? 0 : input->start_time;
    out.sink = sink;
    out.user = user;
    int result = AVERROR(ENOMEM);
    if (!packet || !out.frame || !out.rgba || !out.pending) {
        goto done;
    }
    const int video_index = request && request->kind != KADRIO_VIDEO ? -1 : info->video_index;
    const int audio_index = request && request->kind != KADRIO_AUDIO ? -1 : info->audio_index;
    if (video_index < 0 && audio_index < 0) {
        result = AVERROR_STREAM_NOT_FOUND;
        goto done;
    }
    if (request && request->start_us > 0) {
        int index = video_index >= 0 ? video_index : audio_index;
        int64_t preroll = request->kind == KADRIO_AUDIO ? 200000 : 0;
        int64_t start = av_sat_add64(out.origin_us, FFMAX(0, request->start_us - preroll));
        int64_t timestamp = av_rescale_q_rnd(start, AV_TIME_BASE_Q,
            input->streams[index]->time_base, AV_ROUND_DOWN);
        result = av_seek_frame(input, index, timestamp, AVSEEK_FLAG_BACKWARD);
        if (result < 0) {
            goto done;
        }
    }
    result = open_decoder(input, video_index, &video);
    out.video_stream = video.stream;
    if (result >= 0) {
        result = open_decoder(input, audio_index, &audio);
    }
    if (result < 0) {
        goto done;
    }

    while ((result = av_read_frame(input, packet)) >= 0) {
        if (request && request->cancelled && request->cancelled(user)) {
            result = AVERROR_EXIT;
            goto done;
        }
        decoder *dec = packet->stream_index == video_index ? &video
            : packet->stream_index == audio_index ? &audio : NULL;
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
        if (result == 0 && request && video.codec) {
            result = present_previous(&out, KADRIO_TIME_UNKNOWN);
        }
        if (result == 0 && request && audio.codec) {
            kadrio_frame tail = {0};
            tail.stream_index = audio_index;
            result = kadrio_convert_pcm(&out.pcm, request, NULL, &tail, sink, user);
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
    av_frame_free(&out.pending);
    kadrio_free_pcm(&out.pcm);
    sws_freeContext(out.scaler);
    return result;
}
