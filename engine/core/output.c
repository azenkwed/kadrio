#include "media/output.h"

#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
typedef SRWLOCK mutex;
typedef CONDITION_VARIABLE condition;
#define lock(o) AcquireSRWLockExclusive(&(o)->guard)
#define unlock(o) ReleaseSRWLockExclusive(&(o)->guard)
#define wait_for_space(o) SleepConditionVariableSRW(&(o)->space, &(o)->guard, INFINITE, 0)
#define wake_all(o) WakeAllConditionVariable(&(o)->space)
#else
#include <pthread.h>
typedef pthread_mutex_t mutex;
typedef pthread_cond_t condition;
#define lock(o) pthread_mutex_lock(&(o)->guard)
#define unlock(o) pthread_mutex_unlock(&(o)->guard)
#define wait_for_space(o) pthread_cond_wait(&(o)->space, &(o)->guard)
#define wake_all(o) pthread_cond_broadcast(&(o)->space)
#endif

enum { VIDEO_CAPACITY = 3 };

struct kadrio_output {
    mutex guard;
    condition space;
    bool cancelled;
    kadrio_output_status status;

    kadrio_picture video[VIDEO_CAPACITY];
    int first;
    uint8_t *audio;
    int head, capacity, rate, channels, stride;
    const char *sample_format;
    int64_t start_us;
    int64_t samples_written;
};

kadrio_output *kadrio_output_create(int64_t start_us, int rate, int channels, bool video)
{
    return kadrio_output_create_pcm(start_us, rate, channels, video, KADRIO_PCM_S16);
}

kadrio_output *kadrio_output_create_pcm(int64_t start_us, int rate, int channels, bool video,
                                        kadrio_pcm_format format)
{
    if (format != KADRIO_PCM_S16 && format != KADRIO_PCM_F32) {
        return NULL;
    }
    if (start_us < -5000000 || ((rate || channels)
        && (rate < 8000 || rate > 384000 || channels < 1 || channels > 8))) {
        return NULL;
    }
    kadrio_output *out = calloc(1, sizeof(*out));
    if (!out) {
        return NULL;
    }
#ifdef _WIN32
    InitializeSRWLock(&out->guard);
    InitializeConditionVariable(&out->space);
#else
    if (pthread_mutex_init(&out->guard, NULL)) {
        free(out);
        return NULL;
    }
    if (pthread_cond_init(&out->space, NULL)) {
        pthread_mutex_destroy(&out->guard);
        free(out);
        return NULL;
    }
#endif
    out->start_us = start_us;
    out->status.video_done = !video;
    out->status.audio_done = !rate;
    out->rate = rate;
    out->channels = channels;
    out->sample_format = format == KADRIO_PCM_F32 ? "flt" : "s16";
    out->stride = channels * (format == KADRIO_PCM_F32 ? (int)sizeof(float) : (int)sizeof(int16_t));
    out->capacity = (rate / 4) * out->stride;
    if (rate && !(out->audio = malloc(out->capacity))) {
        kadrio_output_destroy(out);
        return NULL;
    }
    return out;
}

void kadrio_output_destroy(kadrio_output *out)
{
    if (!out) {
        return;
    }
    for (int i = 0; i < VIDEO_CAPACITY; ++i) {
        kadrio_picture_dispose(&out->video[i]);
    }
    free(out->audio);
#ifndef _WIN32
    pthread_cond_destroy(&out->space);
    pthread_mutex_destroy(&out->guard);
#endif
    free(out);
}

void kadrio_output_count_read(void *output, int64_t bytes)
{
    kadrio_output *out = output;
    lock(out);
    if (bytes > 0 && bytes <= INT64_MAX - out->status.bytes_read)
        out->status.bytes_read += bytes;
    unlock(out);
}

void kadrio_output_cancel(kadrio_output *out)
{
    lock(out);
    out->cancelled = true;
    wake_all(out);
    unlock(out);
}

bool kadrio_output_cancelled(void *user)
{
    kadrio_output *out = user;
    lock(out);
    bool cancelled = out->cancelled;
    unlock(out);
    return cancelled;
}

void kadrio_output_finish(kadrio_output *out, kadrio_track_kind kind, const kadrio_error *error)
{
    lock(out);
    if (kind == KADRIO_AUDIO) {
        out->status.audio_done = true;
    } else {
        out->status.video_done = true;
    }
    if (error && !out->status.error.message[0]) {
        out->status.video_error = kind == KADRIO_VIDEO;
        out->status.error = *error;
    }
    unlock(out);
}

kadrio_output_status kadrio_output_snapshot(kadrio_output *out)
{
    lock(out);
    kadrio_output_status status = out->status;
    unlock(out);
    return status;
}

static bool write_pcm(kadrio_output *out, const uint8_t *data, int64_t bytes)
{
    lock(out);
    while (bytes > 0 && !out->cancelled) {
        int used = out->status.audio_bytes;
        if (used == out->capacity) {
            wait_for_space(out);
            continue;
        }
        int tail = (out->head + used) % out->capacity;
        int n = out->capacity - used;
        if (n > out->capacity - tail) {
            n = out->capacity - tail;
        }
        if (n > bytes) {
            n = (int)bytes;
        }
        if (data) {
            memcpy(out->audio + tail, data, n);
            data += n;
        } else {
            memset(out->audio + tail, 0, n);
        }
        out->status.audio_bytes += n;
        bytes -= n;
    }
    bool ok = !out->cancelled;
    unlock(out);
    return ok;
}

static bool copy_rgba(kadrio_output *out, const kadrio_frame *frame, kadrio_picture *picture)
{
    if (!frame->rgba || frame->stride < (int64_t)frame->width * 4) {
        return false;
    }

    // The single producer owns the vacant slot. Copy outside the lock so
    // presenting a large picture cannot stall the audio consumer.
    size_t row = (size_t)frame->width * 4;
    uint8_t *pixels = malloc(row * frame->height);
    if (!pixels) {
        kadrio_error error = {"Could not allocate a video frame."};
        kadrio_output_finish(out, KADRIO_VIDEO, &error);
        return false;
    }
    const int w = frame->width, h = frame->height;
    const bool sideways = frame->rotation == 90 || frame->rotation == 270;
    for (int y = 0; y < h; ++y) {
        const uint8_t *src = frame->rgba + (size_t)y * frame->stride;
        if (!frame->rotation) {
            memcpy(pixels + y * row, src, row);
            continue;
        }
        // Rotate during the worker's ownership copy, before queuing the image.
        for (int x = 0; x < w; ++x) {
            size_t index;
            switch (frame->rotation) {
            case 90:  index = x * h + (h - 1 - y); break;
            case 270: index = (w - 1 - x) * h + y; break;
            default:  index = (h - 1 - y) * w + (w - 1 - x); break;
            }
            memcpy(pixels + index * 4, src + x * 4, 4);
        }
    }
    picture->width = sideways ? h : w;
    picture->height = sideways ? w : h;
    picture->rgba = pixels;
    return true;
}

static bool queue_video(kadrio_output *out, const kadrio_frame *frame)
{
    if (frame->width <= 0 || frame->height <= 0
        || (int64_t)frame->width * frame->height > KADRIO_MAX_PIXELS) {
        return false;
    }
    lock(out);
    while (!out->cancelled && out->status.video_frames == VIDEO_CAPACITY) {
        wait_for_space(out);
    }
    bool cancelled = out->cancelled;
    unlock(out);
    if (cancelled) {
        return false;
    }
    kadrio_picture picture = {frame->start_us, frame->duration_us, frame->width, frame->height};
    if (frame->video.format != KADRIO_RGBA) {
        picture.video = frame->video;
        if (!picture.video.retain || !picture.video.release || !picture.video.owner
            || !(picture.video.owner = picture.video.retain(picture.video.owner))) {
            kadrio_error error = {"Could not retain a video frame."};
            kadrio_output_finish(out, KADRIO_VIDEO, &error);
            return false;
        }
    } else if (!copy_rgba(out, frame, &picture)) {
        return false;
    }
    lock(out);
    if (out->cancelled) {
        unlock(out);
        kadrio_picture_dispose(&picture);
        return false;
    }
    int tail = (out->first + out->status.video_frames) % VIDEO_CAPACITY;
    out->video[tail] = picture;
    out->status.hardware = frame->hardware;
    ++out->status.video_frames;
    unlock(out);
    return true;
}

bool kadrio_output_push(const kadrio_frame *frame, void *user)
{
    kadrio_output *out = user;
    if (frame->kind == KADRIO_VIDEO) {
        return queue_video(out, frame);
    }
    if (frame->kind != KADRIO_AUDIO || !out->rate || frame->sample_rate != out->rate
        || frame->channels != out->channels
        || !frame->sample_format || strcmp(frame->sample_format, out->sample_format)
        || frame->sample_count <= 0 || frame->plane_count != 1
        || !frame->audio_planes || !frame->audio_planes[0]) {
        return false;
    }
    // Fill initial offsets and timestamp gaps through the bounded ring.
    if (frame->start_us > out->start_us) {
        if (out->start_us < 0 && frame->start_us > INT64_MAX + out->start_us) {
            return false;
        }
        int64_t gap = frame->start_us - out->start_us;
        int64_t samples = gap / 1000000 * out->rate
            + (gap % 1000000 * out->rate + 500000) / 1000000;
        if (samples > out->samples_written) {
            if (!write_pcm(out, NULL, (samples - out->samples_written) * out->stride)) {
                return false;
            }
            out->samples_written = samples;
        }
    }
    out->samples_written += frame->sample_count;
    return write_pcm(out, frame->audio_planes[0], (int64_t)frame->sample_count * out->stride);
}

int kadrio_output_audio(kadrio_output *out, const uint8_t **data)
{
    lock(out);
    int bytes = out->status.audio_bytes;
    if (bytes > out->capacity - out->head) {
        bytes = out->capacity - out->head;
    }
    *data = bytes ? out->audio + out->head : NULL;
    unlock(out);
    return bytes;
}

void kadrio_output_consume(kadrio_output *out, int bytes)
{
    lock(out);
    if (bytes > 0 && bytes <= out->status.audio_bytes) {
        out->head = (out->head + bytes) % out->capacity;
        out->status.audio_bytes -= bytes;
        wake_all(out);
    }
    unlock(out);
}

bool kadrio_output_video(kadrio_output *out, int64_t position_us, kadrio_picture *picture)
{
    lock(out);
    bool found = false;
    while (out->status.video_frames && out->video[out->first].start_us <= position_us) {
        if (found) {
            ++out->status.skipped_frames;
            kadrio_picture_dispose(picture);
        }
        *picture = out->video[out->first];
        out->video[out->first] = (kadrio_picture){0};
        out->first = (out->first + 1) % VIDEO_CAPACITY;
        --out->status.video_frames;
        found = true;
    }
    if (found) {
        wake_all(out);
    }
    unlock(out);
    return found;
}

void kadrio_picture_release(void *rgba)
{
    free(rgba);
}

void kadrio_picture_dispose(kadrio_picture *picture)
{
    if (picture->video.owner) {
        picture->video.release(picture->video.owner);
    }
    free(picture->rgba);
    *picture = (kadrio_picture){0};
}
