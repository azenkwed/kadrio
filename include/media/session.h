#ifndef KADRIO_MEDIA_SESSION_H
#define KADRIO_MEDIA_SESSION_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct kadrio_session kadrio_session;

typedef enum {
    KADRIO_IDLE,
    KADRIO_PLAYING,
    KADRIO_PAUSED,
    KADRIO_ENDED
} kadrio_state;

typedef struct {
    kadrio_state state;
    int64_t position_us;
    int64_t duration_us;
} kadrio_snapshot;

// The caller owns the session and serializes all access to it.
kadrio_session *kadrio_session_create(void);
void kadrio_session_destroy(kadrio_session *session);
kadrio_snapshot kadrio_session_snapshot(const kadrio_session *session);

// A simulated source starts playing immediately. Supply elapsed time from a
// monotonic clock or a test. No media or wall clock is read by the session.
void kadrio_session_open_demo(kadrio_session *session, int64_t duration_us);
void kadrio_session_advance(kadrio_session *session, int64_t elapsed_us);

// For decoded media, zero duration means the length is unknown. Use
// processed audio time relative to the last seek, or a monotonic delta
// when no more audio is expected. Only drained outputs signal completion.
void kadrio_session_open_media(kadrio_session *session, int64_t duration_us);
// Start a new device clock at the current position, including after device loss.
void kadrio_session_reanchor(kadrio_session *session);
// Pass -1 for processed_us when no audio clock remains.
void kadrio_session_sync(kadrio_session *session, int64_t processed_us, int64_t elapsed_us);
void kadrio_session_end(kadrio_session *session);
void kadrio_session_play(kadrio_session *session);
void kadrio_session_pause(kadrio_session *session);
void kadrio_session_seek(kadrio_session *session, int64_t position_us);
void kadrio_session_stop(kadrio_session *session);
void kadrio_session_close(kadrio_session *session);

#ifdef __cplusplus
}
#endif

#endif
