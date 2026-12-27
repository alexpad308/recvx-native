#include "versions/ps2/runtime/background.h"
#include <limits.h>

int recvx_background_eor(uint32_t tasks, uint32_t *game_flags, int32_t *count,
                         RecvxBackgroundPublish publish, void *context)
{
    if (!game_flags || !count) return 2;
    const uint32_t gated = 0x200u | 0x400u | 0x800u | 0x1000u | 0x4000u |
                           0x8000u | 0x10000u | 0x20000u;
    if ((tasks & gated) != gated || (tasks & 0x80u) || !(*game_flags & 0x8000u)) return 0;
    if (*count) {
        if (*count == INT32_MIN) return 2;
        --*count;
        return 0;
    }
    if (!publish) return 1;
    const int result = publish(context);
    if (result) return result;
    *game_flags &= ~0x8000u;
    return 0;
}
