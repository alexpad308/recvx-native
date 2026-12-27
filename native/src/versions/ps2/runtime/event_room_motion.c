#include "versions/ps2/runtime/event_room_motion.h"

static const int32_t motion_rates[26] = {
    0x8000,0x10000,0x10000,0x8000,0x5555,0x4000,0x3333,0x2aaa,
    0x8000,0x4000,0x2aaa,0x2000,0x1999,0x1555,0x2492,0x2000,
    0x1c71,0x1999,0x1745,0x1555,0x1249,0x1000,0xe38,0xccc,0xba2,0xaaa};

int recvx_event_player_motion_prepare(const uint8_t *p, size_t size,
    const RecvxEventRoomMotionState *state, RecvxEventRoomMotionState *output)
{
    if (!p || !state || !output || size < 8 || p[0] != 0x69) return -1;
    if (p[1] != 25 || p[3] != 0 || p[6] > 1) return 1;
    RecvxEventRoomMotionState next = *state;
    if (p[2] < 26) next.add = motion_rates[p[2]];
    next.mode[0] = 7; next.mode[1] = p[4];
    next.mode[2] = 8; next.mode[3] = 0;
    next.counter0 = p[5]; next.counter1 = p[6]; next.counter2 = p[7];
    next.hokan_count = p[7] == 6 ? 0 : 8;
    if (p[7] == 6) next.motion_mode |= 8u;
    else next.motion_mode &= ~8u;
    next.frame = 0;
    *output = next;
    return 0;
}

int recvx_event_player_common_motion_prepare(const uint8_t *p, size_t size,
    const RecvxEventRoomMotionState *state, RecvxEventRoomMotionState *output)
{
    if (!p || !state || !output || size < 8 || p[0] != 0x69) return -1;
    if (p[1] != 24 && p[1] != 34) return 1;
    if (p[1] == 34 && size < 10) return -1;
    if (p[3] != 0 || p[6] > 1 || p[2] >= 26) return 1;
    RecvxEventRoomMotionState next = *state;
    next.add = motion_rates[p[2]];
    next.mode[0] = 7; next.mode[1] = p[4];
    next.mode[2] = 8; next.mode[3] = 0;
    next.counter0 = p[5]; next.counter1 = p[6]; next.counter2 = p[7];
    /* For the player work object, Common_controll does not assign mtn_md in
     * the rate switch (the 0x20/0x28 writes are only for an ID1 child). It
     * preserves the current player bits and adds bit 3 for non-immediate
     * rates or ct2==6, exactly as the source control-0 branch does. */
    if (p[2] != 1 && p[2] != 2) next.motion_mode |= 8u;
    if (p[7] == 6) {
        next.hokan_count = 0;
        next.motion_mode |= 8u;
    } else {
        next.hokan_count = 8;
    }
    /* Common34's extra little-endian u16 is a 16.16 frame bit pattern.
     * Common24 resets frame to zero; neither control0 changes mtn_no. */
    next.frame = p[1] == 34 ?
        (int32_t)(((uint32_t)p[8] | (uint32_t)p[9] << 8) << 16) : 0;
    *output = next;
    return 0;
}

int recvx_event_player_common24_motion_prepare(const uint8_t *p, size_t size,
    const RecvxEventRoomMotionState *state, RecvxEventRoomMotionState *output)
{
    if (!p || !state || !output || size < 8 || p[0] != 0x69) return -1;
    if (p[1] != 24 || p[6] != 1) return 1;
    return recvx_event_player_common_motion_prepare(p, size, state, output);
}

int recvx_event_room_motion_prepare(uint16_t actor_id, const uint8_t *p,
    size_t size, const RecvxEventRoomMotionState *state, RecvxEventRoomMotionState *output)
{
    if (!p || !state || !output || size < 8 || p[0] != 0x69) return -1;
    /* Control1 consumes +5 to select ordinary or scripted actor dispatch. */
    if (p[1] == 34 && size < 10) return -1;
    if (actor_id == 1 || (p[1] != 24 && p[1] != 34) || p[2] >= 26 || p[3] != 1 || p[6] != 1)
        return 1;
    RecvxEventRoomMotionState next = *state;
    next.add = motion_rates[p[2]];
    next.mode[0] = p[5] ? 5 : 1; next.mode[1] = p[4];
    next.mode[2] = next.mode[3] = 0;
    next.motion = (next.motion & ~0xffu) | p[4];
    next.motion_mode = (p[2] == 1 || p[2] == 2) ? 0x20u : 0x28u;
    next.hokan_rate = 0;
    next.counter1 = p[6];
    next.counter2 = p[7] > 8 ? 10 : p[7];
    if (p[7] == 6) next.motion_mode |= 8u;
    else if (p[7] > 8) next.hokan_count = p[7];
    next.frame = p[1] == 34 ?
        (int32_t)(((uint32_t)p[8] | (uint32_t)p[9] << 8) << 16) : 0;
    *output = next;
    return 0;
}
