#include "media/reader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Line %d failed: %s (%s)\n", __LINE__, #condition, error.message); \
        return EXIT_FAILURE; \
    } \
} while (0)

typedef struct {
    int frames, samples;
    int64_t last_video_us, last_audio_us;
    bool invalid;
    bool stop_after_first;
} fake_sinks;

static bool receive_frame(const kadrio_frame *frame, void *user)
{
    fake_sinks *sinks = user;
    if (frame->kind == KADRIO_VIDEO) {
        sinks->invalid |= !frame->rgba || frame->width != 128 || frame->height != 72
            || frame->stride < 512 || frame->start_us != sinks->frames * 40000
            || frame->duration_us != 40000 || frame->rgba[3] != 255;
        sinks->last_video_us = frame->start_us;
        ++sinks->frames;
    } else {
        sinks->invalid |= frame->sample_rate != 48000 || frame->sample_count <= 0
            || frame->plane_count < 1 || !frame->audio_planes || !frame->audio_planes[0]
            || (sinks->samples > 0 && frame->start_us <= sinks->last_audio_us);
        sinks->last_audio_us = frame->start_us;
        sinks->samples += frame->sample_count;
    }
    return !sinks->stop_after_first;
}

static bool cancel_inspection(void *user)
{
    (void)user;
    return true;
}

int main(int argc, char **argv)
{
    kadrio_error error = {0};
    kadrio_media_info info;
    fake_sinks sinks = {0};
    CHECK(argc == 3);
    CHECK(!kadrio_inspect_file(argv[1], &info, cancel_inspection, NULL, &error));
    CHECK(error.message[0]);
    CHECK(kadrio_read_file(argv[1], &info, NULL, NULL, &error));
    CHECK(info.track_count == 2 && info.video_index == 0 && info.audio_index == 1);
    CHECK(info.duration_us == 1280000 && info.size_bytes > 0);
    CHECK(strcmp(info.tracks[0].codec, "h264") == 0);
    CHECK(info.tracks[0].width == 128 && info.tracks[0].height == 72);
    CHECK(strcmp(info.tracks[1].codec, "aac") == 0);
    CHECK(strcmp(info.tracks[1].language, "eng") == 0);
    CHECK(info.tracks[1].channels == 1 && info.tracks[1].sample_rate == 48000);

    CHECK(kadrio_read_file(argv[1], &info, receive_frame, &sinks, &error));
    CHECK(!sinks.invalid);
    CHECK(sinks.frames == 32 && sinks.last_video_us == 1240000);
    CHECK(sinks.samples == 61440 && sinks.last_audio_us == 1258667);

    sinks = (fake_sinks){0};
    sinks.stop_after_first = true;
    CHECK(kadrio_read_file(argv[1], &info, receive_frame, &sinks, &error));
    CHECK(sinks.frames + (sinks.samples > 0) == 1);
    CHECK(!kadrio_read_file(argv[2], &info, receive_frame, &sinks, &error));
    CHECK(error.message[0] != '\0');
    CHECK(!kadrio_read_file(".", &info, NULL, NULL, &error));
    CHECK(!kadrio_read_file("https://user@example.org/a.mp4", &info, NULL, NULL, &error));
    CHECK(!kadrio_read_file("missing-file.mp4", &info, NULL, NULL, &error));
    return EXIT_SUCCESS;
}
