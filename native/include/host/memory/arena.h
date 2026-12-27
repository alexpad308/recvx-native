#ifndef RECVX_ARENA_H
#define RECVX_ARENA_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C"
{
#endif
    /* Single-threaded syMalloc contract from the pinned ps2_sg_maloc.c.
     * Fixed capacity and 64-byte charging/alignment; host pointers never serialized.
     * Init resets the arena and invalidates all outstanding allocations. As upstream,
     * heap/size are ignored. Finish is a source-confirmed safe no-op. */
    void syMallocInit(void *heap, uint32_t size);
    void *syMalloc(uint32_t nbytes);
    void syFree(void *pointer);
    void syMallocStat(uint32_t *whole_free, uint32_t *largest_gap);
    void syMallocFinish(void);
    /* Native safety boundary: remaining charged bytes in a live allocation.
     * Accepts interior pointers; returns zero for foreign/freed/one-past pointers. */
    size_t recvx_arena_available(const void *pointer);
    void recvx_arena_register_external(void *pointer, size_t size);
    void recvx_arena_unregister_external(void *pointer);
#ifdef __cplusplus
}
#endif
#endif
