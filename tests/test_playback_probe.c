#include "media/reader.h"

#include <libavformat/avformat.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

typedef struct {
    int count;
    int64_t first, last;
    time_t deadline;
} stats;

static bool expired(void *user)
{
    return time(NULL) >= ((stats *)user)->deadline;
}

static bool receive(const kadrio_frame *frame, void *user)
{
    stats *s = user;
    if (!s->count++)
        s->first = frame->start_us;
    s->last = frame->start_us;
    return s->last - s->first < 3000000 && s->count < 1000;
}

int main(int argc, char **argv)
{
    if (argc != 3)
        return 2;
    if (!strcmp(argv[1], "supports"))
        return av_find_input_format(argv[2]) ? 0 : 77;
    bool cycles = !strcmp(argv[1], "cycles");
    kadrio_error error = {0};
    if (!strcmp(argv[1], "cancel") || !strcmp(argv[1], "inspect")) {
        kadrio_media_info info;
        stats s = {.deadline = time(NULL) + (!strcmp(argv[1], "cancel") ? 2 : 30)};
        if (kadrio_inspect_file(argv[2], &info, expired, &s, &error))
            return 0;
        fprintf(stderr, "%s\n", error.message);
        return expired(&s) ? 3 : 1;
    }
    for (int i = 0; i < (cycles ? 100 : 1); ++i) {
        kadrio_media_info info;
        stats s = {.deadline = time(NULL) + 60};
        if (!kadrio_inspect_file(argv[2], &info, expired, &s, &error)
            || (!cycles && strcmp(argv[1], info.container))) {
            fprintf(stderr, "Inspection failed or unexpected format: %s\n", error.message);
            return 1;
        }
        for (int kind = KADRIO_VIDEO; kind <= KADRIO_AUDIO; ++kind) {
            kadrio_stream_request req = {.kind = (kadrio_track_kind)kind,
                .start_us = cycles ? 535000 : 0, .sample_rate = 48000, .channels = 2,
                .cancelled = expired};
            s.count = 0;
            if (!kadrio_read_stream(argv[2], &req, receive, &s, &error)
                || s.count < 2 || s.last - s.first < (cycles ? 500000 : 3000000)) {
                fprintf(stderr, "Cycle %d stream %d failed (%d frames): %s\n", i, kind, s.count, error.message);
                return 1;
            }
            if (!cycles)
                printf("%s stream %d: %d frames, %lld us\n", info.container, kind, s.count,
                       (long long)(s.last - s.first));
        }
    }
    return 0;
}
