#ifndef KADRIO_MEDIA_READER_H
#define KADRIO_MEDIA_READER_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define KADRIO_MAX_TRACKS 64
#define KADRIO_MAX_PIXELS (8192LL * 4320)
#define KADRIO_TIME_UNKNOWN INT64_MIN

typedef enum {
    KADRIO_VIDEO,
    KADRIO_AUDIO,
    KADRIO_OTHER,
    KADRIO_SUBTITLE
} kadrio_track_kind;

typedef enum {
    KADRIO_COLOR_SPACE_UNKNOWN,
    KADRIO_COLOR_SPACE_BT601,
    KADRIO_COLOR_SPACE_BT709,
    KADRIO_COLOR_SPACE_BT2020
} kadrio_color_space;

typedef enum {
    KADRIO_COLOR_TRANSFER_UNKNOWN,
    KADRIO_COLOR_TRANSFER_BT709,
    KADRIO_COLOR_TRANSFER_BT2020,
    KADRIO_COLOR_TRANSFER_PQ,
    KADRIO_COLOR_TRANSFER_HLG
} kadrio_color_transfer;

typedef struct {
    int index;
    kadrio_track_kind kind;
    char codec[48];
    char language[32];
    bool is_default;
    bool attached_picture;
    bool decoder_available;
    bool text_subtitle;
    bool bitmap_subtitle;
    bool hdr;
    bool forced;
    kadrio_color_transfer color_transfer;
    int64_t end_us; // Relative to the shared media origin, or KADRIO_TIME_UNKNOWN.
    int width, height;
    int sample_rate, channels;
    double average_fps;
} kadrio_track;

typedef struct {
    char container[64];
    int64_t size_bytes;
    int64_t modified_seconds;
    char identity[128]; // Local file ID and modification time, or "network" for HTTP(S).
    int64_t duration_us;
    int audio_index, video_index; // -1 when absent
    int track_count;
    kadrio_track tracks[KADRIO_MAX_TRACKS];
} kadrio_media_info;

typedef struct {
    char message[256];
} kadrio_error;

// Text is borrowed for the callback. Times are relative to the playback origin.
// Use stream_index -1 for a separate SRT, ASS or WebVTT file.
typedef bool (*kadrio_subtitle_sink)(int64_t start_us, int64_t end_us, const char *text,
                                     int length, bool ass, void *user);

bool kadrio_read_subtitles(const char *path, int stream_index, kadrio_subtitle_sink sink,
                           bool (*cancelled)(void *), void *user, kadrio_error *error);

// All buffers are borrowed. A bitmap display replaces its predecessor.
// Each display begins with a NULL rectangle, including empty (clear) displays.
typedef struct {
    int canvas_width, canvas_height, x, y, width, height, stride;
    const uint8_t *indices;
    const uint32_t *argb;
    int colors;
} kadrio_subtitle_bitmap;

typedef struct {
    kadrio_subtitle_sink text;
    bool (*ass_header)(const uint8_t *data, int length, void *user);
    bool (*font)(const char *name, const uint8_t *data, int length, void *user);
    bool (*bitmap)(int64_t start_us, int64_t end_us, const kadrio_subtitle_bitmap *rect, void *user);
} kadrio_subtitle_callbacks;

bool kadrio_read_subtitle_track(const char *path, int stream_index,
                                const kadrio_subtitle_callbacks *callbacks,
                                bool (*cancelled)(void *), void *user, kadrio_error *error);

typedef enum {
    KADRIO_RGBA,
    KADRIO_YUV420P,
    KADRIO_NV12,
    KADRIO_P010
} kadrio_pixel_format;

// Optional read-only 4:2:0 planes. Retaining the owner keeps all plane
// addresses valid until release is called on the returned reference.
typedef struct {
    kadrio_pixel_format format;
    const uint8_t *data[3];
    int stride[3];
    kadrio_color_space color_space;
    kadrio_color_transfer color_transfer;
    bool full_range;
    void *owner;
    void *(*retain)(void *owner);
    void (*release)(void *owner);
} kadrio_video_planes;

// Pointers are borrowed until the sink returns. By default video is
// RGBA8888. kadrio_read_file keeps the decoder's audio format.
typedef struct {
    kadrio_track_kind kind;
    int stream_index;
    int64_t start_us, duration_us;
    const uint8_t *rgba;
    int width, height, stride;
    int rotation; // Clockwise degrees to apply to the square-pixel image.
    const uint8_t *const *audio_planes;
    const char *sample_format;
    char channel_layout[128];
    int plane_count, sample_rate, sample_count, channels;
    kadrio_video_planes video;
    const char *hardware; // Static device name, NULL for software frames.
} kadrio_frame;

// Return false to finish successfully after this frame (e.g. a poster image).
typedef bool (*kadrio_frame_sink)(const kadrio_frame *frame, void *user);

// Inspect one UTF-8 path or URL. With a sink, decode the selected streams in
// presentation order per track. The snapshot is populated before callbacks.
// This is synchronous. Run it on a worker when called from a desktop app.
// Accepts one local regular file or an HTTP(S) media URL. HLS/DASH may read
// nested HTTP(S) resources; nested local files and other protocols are rejected.
bool kadrio_read_file(const char *path, kadrio_media_info *info,
                      kadrio_frame_sink sink, void *user, kadrio_error *error);

bool kadrio_inspect_file(const char *path, kadrio_media_info *info,
                         bool (*cancelled)(void *), void *user, kadrio_error *error);

// Chapter times are relative to playback start. Copy the UTF-8 title during the callback.
typedef void (*kadrio_chapter_sink)(int64_t start_us, const char *title, void *user);
bool kadrio_inspect_chapters(const char *path, kadrio_media_info *info,
                             kadrio_chapter_sink chapter, bool (*cancelled)(void *),
                             void *user, kadrio_error *error);

typedef enum {
    KADRIO_PCM_S16 = 0,
    KADRIO_PCM_F32
} kadrio_pcm_format;

// Each playback worker owns one decoder and its own seekable input. Audio
// output is interleaved PCM at the requested rate and layout.
typedef struct {
    kadrio_track_kind kind;
    int64_t start_us;
    int sample_rate;
    int channels;
    bool (*cancelled)(void *user);
    // Omit both fields for the default track. Explicit indices come from
    // the inspector and are checked against the reopened file.
    bool select_stream;
    int stream_index;
    kadrio_pcm_format pcm_format; // Defaults to signed 16-bit PCM.
    bool hardware_decode; // Try the platform video accelerator.
    bool accept_yuv; // Accept native planes as well as RGBA.
    void (*read_bytes)(void *user, int64_t bytes); // Optional demuxer I/O deltas.
} kadrio_stream_request;

bool kadrio_read_stream(const char *path, const kadrio_stream_request *request,
                        kadrio_frame_sink sink, void *user, kadrio_error *error);

// One serial reader per playback track. Keeps an indexed file open between
// seeks where possible. Destroy only when no read is in progress.
typedef struct kadrio_seek_reader kadrio_seek_reader;
kadrio_seek_reader *kadrio_seek_reader_create(const char *path);
void kadrio_seek_reader_destroy(kadrio_seek_reader *reader);
bool kadrio_seek_reader_read(kadrio_seek_reader *reader, const kadrio_stream_request *request,
                             kadrio_frame_sink sink, void *user, kadrio_error *error);

#ifdef __cplusplus
}
#endif

#endif
