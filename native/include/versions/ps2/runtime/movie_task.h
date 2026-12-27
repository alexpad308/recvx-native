#ifndef RECVX_MOVIE_TASK_H
#define RECVX_MOVIE_TASK_H
#include <stdint.h>
#include <stddef.h>
#include <limits.h>

/* Source bhSysCallEvent tail state, independent of any decoder. */
typedef struct RecvxMovieTaskState {
    uint32_t saved_tasks, saved_special;
    uint16_t mode;
    uint8_t number, requested;
    unsigned char *saved_memory; /* host allocator cursor, never serialized */
    uint8_t texture_backup;
} RecvxMovieTaskState;

/* Source modes 5/6 restore memory and masks on separate task turns after
 * PlayStopMovieEx has succeeded. The caller owns the host SYS view and
 * validates the saved cursor against the live arena before mode 5. */
static inline int recvx_movie_task_restore_memory(RecvxMovieTaskState *movie,
                                                  unsigned char **cursor)
{
    if (!movie || !movie->requested || movie->mode != 5 || !movie->saved_memory ||
        !cursor || !*cursor)
        return -1;
    *cursor = movie->saved_memory;
    movie->mode = 6;
    return 0;
}

static inline int recvx_movie_task_restore_flags(RecvxMovieTaskState *movie,
                                                 uint32_t *tasks, uint32_t *special)
{
    if (!movie || !movie->requested || movie->mode != 6 || !tasks || !special)
        return -1;
    *tasks = movie->saved_tasks;
    *special = movie->saved_special;
    return 0;
}

static inline void recvx_movie_task_request(RecvxMovieTaskState *movie, uint8_t number,
                                           uint32_t *tasks, uint32_t *special,
                                           uint32_t *callback)
{
    if (!(*callback & 0x04000000u)) return;
    *special |= 0x20u;
    movie->mode = 0;
    movie->number = number;
    movie->requested = 1;
    movie->saved_memory = NULL;
    movie->texture_backup = 0;
    movie->saved_tasks = *tasks;
    movie->saved_special = *special;
    *special = 4;
    *callback &= ~0x04000000u;
    *tasks = (*tasks & ~0x1000u) | 0x7cf00u;
}

/* US njCalcTexture is exactly 0x100000, so mode 0 chooses mvi_flg=0.
 * Align the host address without truncation; caller supplies owned bytes
 * remaining at the cursor. On invalid/exhausted input nothing is changed. */
static inline int recvx_movie_task_prepare(RecvxMovieTaskState *movie,
                                          unsigned char **cursor, size_t available)
{
    if (!movie || !movie->requested || movie->mode != 0 || !cursor || !*cursor)
        return -1;
    const uintptr_t address = (uintptr_t)*cursor;
    if (address > UINTPTR_MAX - 63u) return -1;
    const size_t padding = (size_t)((64u - (address & 63u)) & 63u);
    if (!available || padding >= available) return -1;
    unsigned char *aligned = *cursor + padding;
    movie->texture_backup = 0;
    movie->saved_memory = aligned;
    *cursor = aligned;
    movie->mode = 1;
    return 0;
}

/* mwwrap.c::GetMwPlayTimeEx uses double division/multiplication then signed
 * truncation. Inputs must come from decoder GetTime, never a host wall clock.
 * Negative/zero scale and values outside source int32 range stay invalid. */
static inline int recvx_movie_time_centiseconds(int32_t count, int32_t scale,
                                               uint32_t *centiseconds)
{
    if (!centiseconds || count < 0 || scale <= 0) return -1;
    const double value = ((double)count / (double)scale) * 100.0;
    if (value > INT32_MAX) return -1;
    *centiseconds = (uint32_t)(int32_t)value;
    return 0;
}
#endif
