#include "game/bit_flags.h"

static int recvx_game_bit_flag_location(size_t word_count, unsigned bit,
                                        size_t *word, uint32_t *mask)
{
    if (!word || !mask || bit / 32u >= word_count)
        return -1;
    *word = bit / 32u;
    *mask = UINT32_C(0x80000000) >> (bit & 31u);
    return 0;
}

int recvx_game_bit_flag_set(uint32_t *words, size_t word_count, unsigned bit)
{
    size_t word;
    uint32_t mask;
    if (!words || recvx_game_bit_flag_location(word_count, bit, &word, &mask))
        return -1;
    words[word] |= mask;
    return 0;
}

int recvx_game_bit_flag_clear(uint32_t *words, size_t word_count, unsigned bit)
{
    size_t word;
    uint32_t mask;
    if (!words || recvx_game_bit_flag_location(word_count, bit, &word, &mask))
        return -1;
    words[word] &= ~mask;
    return 0;
}

int recvx_game_bit_flag_check(const uint32_t *words, size_t word_count,
                             unsigned bit, int *set)
{
    size_t word;
    uint32_t mask;
    if (!words || !set || recvx_game_bit_flag_location(word_count, bit, &word, &mask))
        return -1;
    *set = (words[word] & mask) != 0;
    return 0;
}
