#ifndef RECVX_GAME_EVENT_TIMER_H
#define RECVX_GAME_EVENT_TIMER_H

#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* Event_T_timer is distinct from the scheduler's host frame counter. */
typedef struct RecvxGameEventTimer
{
    uint32_t value;
} RecvxGameEventTimer;

int recvx_game_event_timer_tick(RecvxGameEventTimer *timer);
int recvx_game_event_timer_clear(RecvxGameEventTimer *timer);
/* Source convention: 0 when threshold is reached, 1 while pending. */
int recvx_game_event_timer_check(const RecvxGameEventTimer *timer,
                                 uint16_t threshold);

#ifdef __cplusplus
}
#endif

#endif
