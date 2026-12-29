#include "media/output.h"

#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <future>
#include <memory>

using namespace std::chrono_literals;

#define CHECK(condition) do { \
    if (!(condition)) { \
        std::fprintf(stderr, "Line %d failed: %s\n", __LINE__, #condition); \
        return EXIT_FAILURE; \
    } \
} while (0)

int main()
{
    std::unique_ptr<kadrio_output, decltype(&kadrio_output_destroy)> output(
        kadrio_output_create(100000, 8000, 1, true), kadrio_output_destroy);
    auto *out = output.get();
    CHECK(out);

    // Three borrowed, padded pictures must survive decoder buffer reuse.
    uint8_t rgba[16]{};
    kadrio_frame video{};
    video.kind = KADRIO_VIDEO;
    video.width = 1;
    video.height = 2;
    video.stride = 8;
    video.rgba = rgba;
    video.duration_us = 40000;
    for (int i = 0; i < 3; ++i) {
        video.start_us = 100000 + i * 40000;
        rgba[0] = i;
        rgba[8] = 10 + i;
        CHECK(kadrio_output_push(&video, out));
    }
    kadrio_picture picture{};
    CHECK(!kadrio_output_video(out, 99999, &picture));
    CHECK(kadrio_output_video(out, 179999, &picture));
    CHECK(picture.start_us == 140000 && picture.rgba[0] == 1 && picture.rgba[4] == 11);
    kadrio_picture_release(picture.rgba);
    CHECK(kadrio_output_snapshot(out).video_frames == 1);
    CHECK(kadrio_output_snapshot(out).skipped_frames == 1);
    kadrio_output_count_read(out, 100);
    kadrio_output_count_read(out, 250);
    CHECK(kadrio_output_snapshot(out).bytes_read == 350);
    CHECK(!kadrio_output_video(out, 179999, &picture));
    CHECK(kadrio_output_push(&video, out));
    CHECK(kadrio_output_push(&video, out));

    // One ms of initial silence and 1,992 mono samples fill the 250 ms ring.
    std::array<uint8_t, 3984> samples;
    samples.fill(42);
    const uint8_t *plane = samples.data();
    kadrio_frame audio{};
    audio.kind = KADRIO_AUDIO;
    audio.start_us = 101000;
    audio.sample_rate = 8000;
    audio.sample_count = 1992;
    audio.channels = 1;
    audio.sample_format = "s16";
    audio.audio_planes = &plane;
    audio.plane_count = 1;
    CHECK(kadrio_output_push(&audio, out));
    const uint8_t *data = nullptr;
    CHECK(kadrio_output_audio(out, &data) == 4000);
    CHECK(data[0] == 0 && data[15] == 0 && data[16] == 42);
    kadrio_output_consume(out, 3984);
    samples.fill(77);
    CHECK(kadrio_output_push(&audio, out));
    CHECK(kadrio_output_audio(out, &data) == 16 && data[0] == 42);
    kadrio_output_consume(out, 16);
    CHECK(kadrio_output_audio(out, &data) == 3984);
    CHECK(std::memcmp(data, samples.data(), samples.size()) == 0);
    audio.sample_count = 8;
    CHECK(kadrio_output_push(&audio, out));

    // Cancellation must wake both producers with the consumer paused.
    auto blockedVideo = std::async(std::launch::async, kadrio_output_push, &video, out);
    auto blockedAudio = std::async(std::launch::async, kadrio_output_push, &audio, out);
    CHECK(blockedVideo.wait_for(20ms) == std::future_status::timeout);
    CHECK(blockedAudio.wait_for(20ms) == std::future_status::timeout);
    kadrio_output_cancel(out);
    CHECK(!blockedVideo.get() && !blockedAudio.get());
    CHECK(kadrio_output_cancelled(out));
    return EXIT_SUCCESS;
}
