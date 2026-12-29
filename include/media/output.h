#ifndef KADRIO_MEDIA_OUTPUT_H
#define KADRIO_MEDIA_OUTPUT_H

#include "media/reader.h"

#ifdef __cplusplus
extern "C" {
#endif

// One output belongs to exactly one open/seek generation. Each track has
// one producer. A single consumer presents video and writes audio.
typedef struct kadrio_output kadrio_output;

typedef struct {
    int audio_bytes, video_frames;
    int64_t skipped_frames, bytes_read;
    bool audio_done, video_done;
    bool video_error;
    const char *hardware;
    kadrio_error error;
} kadrio_output_status;

typedef struct {
    int64_t start_us, duration_us;
    int width, height;
    uint8_t *rgba;
    kadrio_video_planes video;
} kadrio_picture;

// Use zero rate and channels to disable audio. The owner must cancel before
// releasing its reference, and destroy only after both producers return.
kadrio_output *kadrio_output_create(int64_t start_us, int rate, int channels, bool video);
// The default constructor above uses KADRIO_PCM_S16. A negative audio
// origin inserts leading silence for delayed playback (up to five seconds).
kadrio_output *kadrio_output_create_pcm(int64_t start_us, int rate, int channels, bool video,
                                        kadrio_pcm_format format);
void kadrio_output_destroy(kadrio_output *output);
void kadrio_output_cancel(kadrio_output *output);
bool kadrio_output_cancelled(void *output);
void kadrio_output_count_read(void *output, int64_t bytes);

// Pass directly to kadrio_read_stream. Waits for room or cancellation.
// Call finish once on return, passing NULL for a successful decode.
bool kadrio_output_push(const kadrio_frame *frame, void *output);
void kadrio_output_finish(kadrio_output *output, kadrio_track_kind kind, const kadrio_error *error);

kadrio_output_status kadrio_output_snapshot(kadrio_output *output);
// Borrow the contiguous head of the PCM ring until consume. Only consume
// the number of bytes accepted by the audio device.
int kadrio_output_audio(kadrio_output *output, const uint8_t **data);
void kadrio_output_consume(kadrio_output *output, int bytes);
// Take the latest due picture. Release it exactly once.
bool kadrio_output_video(kadrio_output *output, int64_t position_us, kadrio_picture *picture);
void kadrio_picture_dispose(kadrio_picture *picture);
// For applications taking ownership of packed RGBA pixels only.
void kadrio_picture_release(void *rgba);

#ifdef __cplusplus
}
#endif

#endif
