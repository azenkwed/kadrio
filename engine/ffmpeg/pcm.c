#include "pcm.h"

#include <libavutil/avutil.h>
#include <libavutil/mem.h>
#include <libavutil/samplefmt.h>

#include <errno.h>

void kadrio_free_pcm(kadrio_pcm *pcm)
{
    swr_free(&pcm->converter);
    av_channel_layout_uninit(&pcm->input_layout);
    av_freep(&pcm->buffer);
}

int kadrio_convert_pcm(kadrio_pcm *pcm, const kadrio_stream_request *request,
                       const AVFrame *source, kadrio_frame *frame,
                       kadrio_frame_sink sink, void *user)
{
    const int rate = request->sample_rate;
    const enum AVSampleFormat format = request->pcm_format == KADRIO_PCM_F32
        ? AV_SAMPLE_FMT_FLT : AV_SAMPLE_FMT_S16;
    AVChannelLayout layout;
    av_channel_layout_default(&layout, request->channels);
    if (!pcm->converter) {
        if (!source) {
            return 0;
        }
        // A decoded PTS has already been rounded to microseconds. Convert
        // both endpoints to sample indices before subtracting, or a seek
        // exactly on a sample can discard one extra sample.
        pcm->next_sample = av_rescale(frame->start_us, rate, AV_TIME_BASE);
        pcm->target_sample = av_rescale_rnd(request->start_us, rate, AV_TIME_BASE, AV_ROUND_UP);
        pcm->input_rate = source->sample_rate;
        pcm->input_format = source->format;
        int result = av_channel_layout_copy(&pcm->input_layout, &source->ch_layout);
        if (result < 0) {
            return result;
        }
        result = swr_alloc_set_opts2(&pcm->converter, &layout, format, rate,
                                     &pcm->input_layout, source->format, source->sample_rate, 0, NULL);
        if (result < 0 || (result = swr_init(pcm->converter)) < 0) {
            return result;
        }
    } else if (source && (source->format != pcm->input_format || source->sample_rate != pcm->input_rate
               || av_channel_layout_compare(&source->ch_layout, &pcm->input_layout))) {
        // Never feed changed plane counts or sample sizes to an old converter.
        return AVERROR_INPUT_CHANGED;
    }

    if (source && source->best_effort_timestamp != AV_NOPTS_VALUE) {
        // The resampler may still hold samples preceding this input block.
        // Allow millisecond time-base rounding without introducing jitter.
        int64_t pts = av_rescale(frame->start_us, rate, AV_TIME_BASE);
        int64_t start = av_sat_sub64(pts, swr_get_delay(pcm->converter, rate));
        int64_t delta = av_sat_sub64(start, pcm->next_sample);
        if (delta > rate / 500 || delta < -rate / 500) {
            // Keep the high-water mark to trim overlapping blocks like preroll.
            pcm->target_sample = FFMAX(pcm->target_sample, pcm->next_sample);
            pcm->next_sample = start;
        }
    }

    frame->kind = KADRIO_AUDIO;
    frame->channels = request->channels;
    frame->sample_rate = rate;
    frame->sample_format = av_get_sample_fmt_name(format);
    frame->plane_count = 1;
    av_channel_layout_describe(&layout, frame->channel_layout, sizeof(frame->channel_layout));
    const int input_count = source ? source->nb_samples : 0;
    const uint8_t **data = source ? (const uint8_t **)source->extended_data : NULL;
    do {
        int capacity = swr_get_out_samples(pcm->converter, input_count);
        if (capacity < 0 || capacity > rate * 4) {
            return AVERROR_INVALIDDATA;
        }
        if (!capacity) {
            return 0;
        }
        const int stride = request->channels * av_get_bytes_per_sample(format);
        av_fast_malloc(&pcm->buffer, &pcm->capacity, (size_t)capacity * stride);
        if (!pcm->buffer) {
            return AVERROR(ENOMEM);
        }
        int count = swr_convert(pcm->converter, &pcm->buffer, capacity, data, input_count);
        if (count <= 0) {
            return count;
        }

        // Derive every timestamp from the sample index to avoid accumulating
        // rounding errors. Discard the keyframe preroll, including partial blocks.
        int64_t before_target = av_sat_sub64(pcm->target_sample, pcm->next_sample);
        int skip = (int)av_clip64(before_target, 0, count);
        frame->start_us = av_rescale(av_sat_add64(pcm->next_sample, skip), AV_TIME_BASE, rate);
        pcm->next_sample = av_sat_add64(pcm->next_sample, count);
        frame->sample_count = count - skip;
        frame->duration_us = av_rescale(frame->sample_count, AV_TIME_BASE, rate);
        const uint8_t *plane = pcm->buffer + skip * stride;
        frame->audio_planes = &plane;
        if (frame->sample_count && !sink(frame, user)) {
            return 1;
        }
    } while (!source);
    return 0;
}
