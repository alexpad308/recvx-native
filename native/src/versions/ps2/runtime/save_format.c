#include "versions/ps2/runtime/save_format.h"

static uint32_t read_u32_le(const uint8_t *value)
{
    return (uint32_t)value[0] |
        ((uint32_t)value[1] << 8) |
        ((uint32_t)value[2] << 16) |
        ((uint32_t)value[3] << 24);
}

int recvx_save_timer_valid(uint32_t word, uint32_t flags)
{
    if ((word >> 24) != (RECVX_TIMER_TAG >> 24)) return word <= RECVX_SAVE_HARD;
    const unsigned timer = (word >> 22) & 3u;
    const unsigned spoken = (word >> 18) & 15u;
    const unsigned remaining = ((word >> 4) & 0x3fffu) * 2u;
    const unsigned marker = timer == 1u ? 0x04000000u : timer == 2u ? 0x10000000u : 0x02000000u;
    if (!timer || !(flags & marker) || !recvx_story_mode_valid(recvx_save_mode(word)) ||
        remaining > (timer == 1u ? 2700u : 18000u)) return 0;
    if (timer != 3u) return spoken == 0u;
    return spoken <= 11u && (!spoken || remaining <= (spoken == 1u ? 900u : 720u - 60u * spoken));
}

uint32_t recvx_ps2_payload_checksum(const uint8_t *payload, size_t size)
{
    uint32_t checksum = 0;
    if (!payload || size < sizeof(uint32_t))
        return 0;
    for (size_t index = 0; index + sizeof(uint32_t) < size; ++index)
        checksum += payload[index];
    return checksum;
}

static int payload_valid(const uint8_t *payload, size_t size, size_t expected)
{
    if (!payload || size != expected)
        return 0;
    return read_u32_le(payload + size - sizeof(uint32_t)) ==
        recvx_ps2_payload_checksum(payload, size);
}

int recvx_ps2_config_payload_valid(const uint8_t *payload, size_t size)
{
    return payload_valid(payload, size, RECVX_PS2_CONFIG_PAYLOAD_SIZE);
}

int recvx_ps2_save_payload_valid(const uint8_t *payload, size_t size)
{
    return payload_valid(payload, size, RECVX_PS2_SAVE_PAYLOAD_SIZE);
}

int recvx_story_save_fields_valid(const uint8_t *payload, size_t size)
{
    if (!payload || size != RECVX_PS2_SAVE_PAYLOAD_SIZE ||
        read_u32_le(payload) != 10u || read_u32_le(payload + 4) > 99u ||
        payload[8] >= 4u || payload[9] > 9u || payload[10] > 99u ||
        payload[0x0c] > 31u || payload[0x814 + payload[8]] >= 30u)
        return 0;
    const uint32_t mode = read_u32_le(payload + 0x10);
    if (!recvx_story_mode_valid(recvx_save_mode(mode)) ||
        !recvx_save_timer_valid(mode, read_u32_le(payload + 0x1c)))
        return 0;
    /* Reject non-finite PS2 binary32 coordinates without loading a NaN. */
    for (unsigned offset = 0x804; offset < 0x810; offset += 4u)
        if ((read_u32_le(payload + offset) & 0x7f800000u) == 0x7f800000u)
            return 0;
    return 1;
}

int recvx_typewriter_slot_fields_valid(const uint8_t *payload, size_t size)
{
    return recvx_story_save_fields_valid(payload, size) &&
        (read_u32_le(payload + 4) != 0u ||
         (payload[9] == 6u && !payload[10] && !payload[11] && !payload[12]));
}
