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
    int64_t first_us, end_us;
    bool invalid;
    bool cancelled;
    kadrio_video_planes saved;
} recording;

static bool receive(const kadrio_frame *frame, void *user)
{
    recording *record = user;
    if (record->frames++ == 0) {
        record->first_us = frame->start_us;
    } else {
        record->invalid |= llabs(frame->start_us - record->end_us) > 1;
    }
    record->end_us = frame->start_us + frame->duration_us;
    if (frame->kind == KADRIO_VIDEO) {
        record->invalid |= frame->duration_us != 40000;
        if (frame->video.format == KADRIO_RGBA) {
            record->invalid |= !frame->rgba;
        } else {
            record->invalid |= frame->rgba || frame->rotation || !frame->video.data[0]
                || !frame->video.data[1] || frame->video.stride[0] < frame->width;
            if (!record->saved.owner) {
                record->saved = frame->video;
                record->saved.owner = frame->video.retain(frame->video.owner);
            }
        }
    } else {
        record->invalid |= frame->plane_count != 1 || strcmp(frame->sample_format, "s16")
            || !frame->audio_planes[0] || frame->sample_count <= 0 || strcmp(frame->channel_layout, "stereo");
        record->samples += frame->sample_count;
    }
    return true;
}

static bool cancelled(void *user)
{
    return ((recording *)user)->cancelled;
}

int main(int argc, char **argv)
{
    kadrio_error error = {0};
    recording record = {0};
    CHECK(argc == 3);
    kadrio_stream_request request = {KADRIO_VIDEO, 535000, 0, 0, cancelled, false, 0};
    CHECK(kadrio_read_stream(argv[1], &request, receive, &record, &error));
    CHECK(!record.invalid && record.first_us == 520000 && record.frames == 19);
    CHECK(record.end_us == 1280000 && record.samples == 0);
    CHECK(!record.saved.owner);

    kadrio_seek_reader *reader = kadrio_seek_reader_create(argv[1]);
    CHECK(reader);
    const int64_t jumps[] = {535000, 1123000, 301000, 0, 913000};
    for (size_t i = 0; i < sizeof(jumps) / sizeof(jumps[0]); ++i) {
        recording video = {0};
        request.start_us = jumps[i];
        CHECK(kadrio_seek_reader_read(reader, &request, receive, &video, &error));
        CHECK(!video.invalid && video.first_us == jumps[i] / 40000 * 40000);
        CHECK(video.end_us == 1280000);
    }
    kadrio_seek_reader_destroy(reader);
    request.start_us = 535000;

    record = (recording){0};
    request.accept_yuv = true;
    CHECK(kadrio_read_stream(argv[1], &request, receive, &record, &error));
    CHECK(!record.invalid && record.first_us == 520000 && record.frames == 19);
    CHECK(record.saved.format == KADRIO_YUV420P && record.saved.owner);
    CHECK(record.saved.data[2] && record.saved.data[0][0] > 0);
    record.saved.release(record.saved.owner);

    record = (recording){0};
    request = (kadrio_stream_request){KADRIO_AUDIO, 535000, 48000, 2, cancelled, true, 1};
    CHECK(kadrio_read_stream(argv[1], &request, receive, &record, &error));
    CHECK(!record.invalid && record.first_us == 535000 && record.samples == 35760);
    CHECK(llabs(record.end_us - 1280000) <= 1);
    reader = kadrio_seek_reader_create(argv[1]);
    CHECK(reader);
    for (size_t i = 0; i < sizeof(jumps) / sizeof(jumps[0]); ++i) {
        recording audio = {0};
        request.start_us = jumps[i];
        CHECK(kadrio_seek_reader_read(reader, &request, receive, &audio, &error));
        CHECK(!audio.invalid && audio.first_us == jumps[i]);
        CHECK(llabs(audio.end_us - 1280000) <= 1);
    }
    kadrio_seek_reader_destroy(reader);

    record = (recording){0};
    request.stream_index = 0; // A video stream cannot satisfy an audio request.
    CHECK(!kadrio_read_stream(argv[1], &request, receive, &record, &error));
    request.stream_index = 2;
    CHECK(!kadrio_read_stream(argv[1], &request, receive, &record, &error));
    CHECK(record.frames == 0);

    request.select_stream = false;
    request.start_us = 0;
    request.sample_rate = 44100;
    CHECK(kadrio_read_stream(argv[2], &request, receive, &record, &error));
    CHECK(!record.invalid && record.first_us == 0 && record.samples == 11025);

    record = (recording){0};
    record.cancelled = true;
    CHECK(!kadrio_read_stream(argv[1], &request, receive, &record, &error));
    CHECK(record.frames == 0);
    return EXIT_SUCCESS;
}
