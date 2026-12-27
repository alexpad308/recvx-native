#ifndef RECVX_GAME_BIT_FLAGS_H
#define RECVX_GAME_BIT_FLAGS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C"
{
#endif

/* Source-compatible MSB-first bit storage used by CVX event and room flags. */
int recvx_game_bit_flag_set(uint32_t *words, size_t word_count, unsigned bit);
int recvx_game_bit_flag_clear(uint32_t *words, size_t word_count, unsigned bit);
int recvx_game_bit_flag_check(const uint32_t *words, size_t word_count,
                             unsigned bit, int *set);

#ifdef __cplusplus
}
#endif

#endif
