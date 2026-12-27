#include "host/memory/arena.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum
{
    ARENA_BYTES = 13422592,
    HEADER_BYTES = 64,
    FREE_BYTES = ARENA_BYTES - HEADER_BYTES
};
#define END_OFFSET UINT32_MAX

/* Native-owned metadata, NOT the PS2 HM wire/runtime layout. Only arena-relative
 * offsets are stored. Preserve 64-byte overhead independently of pointer width. */
typedef struct Header
{
    uint32_t used, total, next;
} Header;
__declspec(align(64)) static unsigned char arena[ARENA_BYTES];
static uint32_t free_bytes;
static int initialized;
static unsigned char *external_base;
static size_t external_size;

static void require_initialized(void)
{
    if (!initialized)
    {
        fputs("syMalloc: arena not initialized\n", stderr);
        abort();
    }
}

static Header load(uint32_t offset)
{
    Header result;
    memcpy(&result, arena + offset, sizeof(result));
    return result;
}

static void store(uint32_t offset, Header header)
{
    memcpy(arena + offset, &header, sizeof(header));
}

void syMallocInit(void *heap, uint32_t size)
{
    const Header root = {0, FREE_BYTES, END_OFFSET};
    (void)heap;
    (void)size;
    store(0, root);
    free_bytes = FREE_BYTES;
    initialized = 1;
}

void recvx_arena_register_external(void *pointer, size_t size)
{
    external_base = (unsigned char *)pointer;
    external_size = pointer ? size : 0;
}

void recvx_arena_unregister_external(void *pointer)
{
    if (!pointer || pointer == external_base) {
        external_base = NULL;
        external_size = 0;
    }
}

void *syMalloc(uint32_t nbytes)
{
    require_initialized();
    /* Oversized requests cannot fit; reject before arithmetic can wrap. Original
     * signed ALIGN overflow is undefined and is intentionally not reproduced. */
    if (nbytes > FREE_BYTES - HEADER_BYTES)
        return NULL;
    nbytes = (nbytes + HEADER_BYTES - 1u) & ~(HEADER_BYTES - 1u);
    uint32_t offset = 0;
    for (;;)
    {
        Header current = load(offset);
        if (current.total - current.used >= nbytes + HEADER_BYTES)
        {
            const uint32_t next = offset + HEADER_BYTES + current.used;
            const Header inserted = {nbytes, current.total - current.used - HEADER_BYTES,
                                     current.next};
            current.next = next;
            current.total = current.used;
            store(next, inserted);
            store(offset, current);
            free_bytes -= nbytes + HEADER_BYTES;
            return arena + next + HEADER_BYTES;
        }
        if (current.next == END_OFFSET)
            return NULL;
        offset = current.next;
    }
}

void syFree(void *pointer)
{
    if (!pointer)
        return;
    require_initialized();
    uint32_t offset = 0;
    for (;;)
    {
        Header current = load(offset);
        if (current.next == END_OFFSET)
            return; /* Source-confirmed: unknown/interior/already-freed pointers ignored. */
        Header next = load(current.next);
        if (pointer == arena + current.next + HEADER_BYTES)
        {
            current.total += next.total + HEADER_BYTES;
            free_bytes += next.used + HEADER_BYTES;
            current.next = next.next;
            store(offset, current);
            return;
        }
        offset = current.next;
    }
}

void syMallocStat(uint32_t *whole_free, uint32_t *largest_gap)
{
    require_initialized();
    if (!whole_free || !largest_gap)
    {
        fputs("syMallocStat: null output\n", stderr);
        abort();
    }
    uint32_t biggest = 0, offset = 0;
    for (;;)
    {
        Header current = load(offset);
        if (biggest < current.total - current.used)
            biggest = current.total - current.used;
        if (current.next == END_OFFSET)
            break;
        offset = current.next;
    }
    *whole_free = free_bytes;
    *largest_gap = biggest;
}

void syMallocFinish(void)
{
    /* SAFE NO-OP: the pinned upstream body is empty. Storage lasts for process
     * lifetime; callers may still inspect allocations until the next Init. */
}

size_t recvx_arena_available(const void *pointer)
{
    if (!initialized || !pointer)
        return 0;
    if (external_base) {
        const uintptr_t value = (uintptr_t)pointer;
        const uintptr_t begin = (uintptr_t)external_base;
        if (value >= begin && value < begin + external_size)
            return external_size - (size_t)(value - begin);
    }
    uint32_t offset = load(0).next;
    while (offset != END_OFFSET)
    {
        const Header header = load(offset);
        const uintptr_t begin = (uintptr_t)(arena + offset + HEADER_BYTES);
        const uintptr_t value = (uintptr_t)pointer;
        if (value >= begin && value - begin < header.used)
            return header.used - (size_t)(value - begin);
        offset = header.next;
    }
    return 0;
}
