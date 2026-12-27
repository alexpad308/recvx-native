#include "game/event_timer.h"

int recvx_game_event_timer_tick(RecvxGameEventTimer *timer)
{
    if (!timer) return -1;
    ++timer->value;
    return 0;
}

int recvx_game_event_timer_clear(RecvxGameEventTimer *timer)
{
    if (!timer) return -1;
    timer->value = 0;
    return 0;
}

int recvx_game_event_timer_check(const RecvxGameEventTimer *timer,
                                 uint16_t threshold)
{
    if (!timer) return -1;
    return timer->value >= threshold ? 0 : 1;
}
