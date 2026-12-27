#include "game/input_gate.h"

int recvx_game_input_gate_check(uint32_t pad_on, uint32_t pad_press,
                                uint32_t ts_flags, unsigned bit,
                                unsigned selector)
{
    uint32_t mask;

    if (ts_flags & 0x80u)
        return 1;
    switch (selector) {
    case 0:
        if (bit >= 32u) return 1;
        mask = UINT32_C(1) << bit;
        return (pad_press & mask) && !(pad_press & 0xe000u) ? 0 : 1;
    case 1:
        if (bit >= 32u) return 1;
        mask = UINT32_C(1) << bit;
        return (pad_on & mask) && !(pad_press & 0xe000u) ? 0 : 1;
    case 2:
        if (bit >= 32u) return 1;
        mask = UINT32_C(1) << bit;
        return ((pad_press | pad_on) & mask) && !(pad_press & 0xe000u) ? 0 : 1;
    case 3:
        return pad_press && !(pad_press & 0xe000u) ? 0 : 1;
    case 4:
        return pad_on && !(pad_press & 0xe000u) ? 0 : 1;
    case 5:
        return (pad_press || pad_on) && !(pad_press & 0xe000u) ? 0 : 1;
    case 6:
        return (pad_press & 0x200u) && !(pad_on & 0x10u) &&
                       !(pad_press & 0xe000u) ? 0 : 1;
    default:
        return 1;
    }
}
