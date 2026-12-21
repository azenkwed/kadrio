#include "media/session.h"

#include <stdio.h>
#include <stdlib.h>

// Keep checks active in release builds.
#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "Line %d failed: %s\n", __LINE__, #condition); \
        return EXIT_FAILURE; \
    } \
} while (0)

int main(void)
{
    kadrio_session *session = kadrio_session_create();
    CHECK(session);
    kadrio_session_play(session);
    kadrio_session_seek(session, 100);
    CHECK(kadrio_session_snapshot(session).state == KADRIO_IDLE);

    kadrio_session_open_demo(session, 1000000);
    kadrio_session_advance(session, 125000);
    CHECK(kadrio_session_snapshot(session).position_us == 125000);
    kadrio_session_pause(session);
    kadrio_session_seek(session, 600000);
    kadrio_session_advance(session, 400000);
    CHECK(kadrio_session_snapshot(session).state == KADRIO_PAUSED);
    CHECK(kadrio_session_snapshot(session).position_us == 600000);

    kadrio_session_seek(session, -1);
    CHECK(kadrio_session_snapshot(session).position_us == 0);
    kadrio_session_seek(session, INT64_MAX);
    CHECK(kadrio_session_snapshot(session).position_us == 1000000);
    CHECK(kadrio_session_snapshot(session).state == KADRIO_PAUSED);
    kadrio_session_play(session);
    CHECK(kadrio_session_snapshot(session).position_us == 0);
    kadrio_session_advance(session, 1);
    kadrio_session_advance(session, INT64_MAX);
    CHECK(kadrio_session_snapshot(session).position_us == 1000000);
    CHECK(kadrio_session_snapshot(session).state == KADRIO_ENDED);

    kadrio_session_play(session);
    CHECK(kadrio_session_snapshot(session).state == KADRIO_PLAYING);
    CHECK(kadrio_session_snapshot(session).position_us == 0);
    kadrio_session_seek(session, 200000);
    kadrio_session_stop(session);
    kadrio_session_advance(session, 500000);
    CHECK(kadrio_session_snapshot(session).position_us == 0);
    CHECK(kadrio_session_snapshot(session).state == KADRIO_IDLE);
    CHECK(kadrio_session_snapshot(session).duration_us == 1000000);
    kadrio_session_close(session);
    kadrio_session_play(session);
    CHECK(kadrio_session_snapshot(session).state == KADRIO_IDLE);
    CHECK(kadrio_session_snapshot(session).duration_us == 0);

    kadrio_session_open_media(session, 1000000);
    kadrio_session_seek(session, 300000);
    kadrio_session_sync(session, 150000, 500000);
    CHECK(kadrio_session_snapshot(session).position_us == 450000);
    kadrio_session_sync(session, 150000, 900000);
    CHECK(kadrio_session_snapshot(session).position_us == 450000);
    kadrio_session_pause(session);
    kadrio_session_sync(session, 400000, 100000);
    CHECK(kadrio_session_snapshot(session).position_us == 450000);
    kadrio_session_reanchor(session);
    kadrio_session_play(session);
    kadrio_session_sync(session, 200000, 0);
    CHECK(kadrio_session_snapshot(session).position_us == 650000);
    kadrio_session_sync(session, -1, 350000);
    CHECK(kadrio_session_snapshot(session).position_us == 1000000);
    CHECK(kadrio_session_snapshot(session).state == KADRIO_PLAYING);
    kadrio_session_end(session);
    CHECK(kadrio_session_snapshot(session).state == KADRIO_ENDED);

    kadrio_session_open_media(session, 0);
    kadrio_session_sync(session, -1, 500000);
    kadrio_session_seek(session, 123000);
    CHECK(kadrio_session_snapshot(session).position_us == 500000);
    kadrio_session_end(session);
    CHECK(kadrio_session_snapshot(session).position_us == 500000);
    kadrio_session_play(session);
    CHECK(kadrio_session_snapshot(session).position_us == 0);
    kadrio_session_destroy(session);
    return EXIT_SUCCESS;
}
