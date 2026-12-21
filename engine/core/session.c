#include "media/session.h"

#include <stdlib.h>

struct kadrio_session {
    kadrio_snapshot playback;
};

kadrio_session *kadrio_session_create(void)
{
    return calloc(1, sizeof(kadrio_session));
}

void kadrio_session_destroy(kadrio_session *session)
{
    free(session);
}

kadrio_snapshot kadrio_session_snapshot(const kadrio_session *session)
{
    return session->playback;
}

void kadrio_session_open_demo(kadrio_session *session, int64_t duration_us)
{
    if (duration_us > 0) {
        session->playback = (kadrio_snapshot){KADRIO_PLAYING, 0, duration_us};
    }
}

void kadrio_session_advance(kadrio_session *session, int64_t elapsed_us)
{
    kadrio_snapshot *p = &session->playback;
    if (p->state != KADRIO_PLAYING || elapsed_us <= 0) {
        return;
    }
    if (elapsed_us >= p->duration_us - p->position_us) {
        p->position_us = p->duration_us;
        p->state = KADRIO_ENDED;
    } else {
        p->position_us += elapsed_us;
    }
}

void kadrio_session_play(kadrio_session *session)
{
    kadrio_snapshot *p = &session->playback;
    if (p->duration_us > 0) {
        if (p->position_us == p->duration_us) {
            p->position_us = 0;
        }
        p->state = KADRIO_PLAYING;
    }
}

void kadrio_session_pause(kadrio_session *session)
{
    if (session->playback.state == KADRIO_PLAYING) {
        session->playback.state = KADRIO_PAUSED;
    }
}

void kadrio_session_seek(kadrio_session *session, int64_t position_us)
{
    kadrio_snapshot *p = &session->playback;
    if (p->duration_us == 0) {
        return;
    }
    if (position_us < 0) {
        position_us = 0;
    }
    p->position_us = position_us > p->duration_us ? p->duration_us : position_us;
    if (p->state != KADRIO_PLAYING) {
        p->state = KADRIO_PAUSED;
    }
}

void kadrio_session_stop(kadrio_session *session)
{
    session->playback.position_us = 0;
    session->playback.state = KADRIO_IDLE;
}

void kadrio_session_close(kadrio_session *session)
{
    session->playback = (kadrio_snapshot){0};
}
