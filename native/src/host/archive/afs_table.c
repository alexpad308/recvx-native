#include "host/archive/afs_table.h"
#include <string.h>

static uint32_t read_u32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
           ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

RecvxHostResult recvx_host_afs_header(const uint8_t *header, size_t size,
    uint64_t archive_size, uint32_t *count)
{
    uint32_t staged;
    if (!header || !count || size < 8 || archive_size < 8)
        return RECVX_HOST_MALFORMED;
    if (memcmp(header, "AFS", 3) || (header[3] != 0 && header[3] != 32))
        return RECVX_HOST_UNSUPPORTED;
    staged = read_u32(header + 4);
    if (staged > 1000000)
        return RECVX_HOST_BUDGET_EXHAUSTED;
    if (8 + (uint64_t)staged * 8 > archive_size)
        return RECVX_HOST_MALFORMED;
    *count = staged;
    return RECVX_HOST_OK;
}

RecvxHostResult recvx_host_afs_entry(const uint8_t *row, size_t size,
    uint64_t archive_size, uint32_t count, uint32_t index,
    RecvxHostAfsEntry *entry)
{
    RecvxHostAfsEntry staged;
    uint64_t table_end = 8 + (uint64_t)count * 8;
    if (!row || !entry || size < 8 || index >= count || count > 1000000 ||
        table_end > archive_size)
        return RECVX_HOST_MALFORMED;
    staged.offset = read_u32(row);
    staged.size = read_u32(row + 4);
    if (staged.offset > archive_size || staged.size > archive_size - staged.offset ||
        (staged.size && staged.offset < table_end))
        return RECVX_HOST_MALFORMED;
    *entry = staged;
    return RECVX_HOST_OK;
}

RecvxHostResult recvx_host_afs_table(const uint8_t *table, size_t table_size,
    uint64_t archive_size, RecvxHostAfsInfo *info)
{
    RecvxHostAfsInfo staged = {0};
    RecvxHostAfsEntry entry;
    RecvxHostResult result;
    uint32_t index;
    if (!info)
        return RECVX_HOST_MALFORMED;
    result = recvx_host_afs_header(table, table_size, archive_size, &staged.entries);
    if (result != RECVX_HOST_OK ||
        8 + (uint64_t)staged.entries * 8 > table_size)
        return result == RECVX_HOST_OK ? RECVX_HOST_MALFORMED : result;
    for (index = 0; index < staged.entries; ++index)
    {
        result = recvx_host_afs_entry(table + 8 + (size_t)index * 8, 8,
            archive_size, staged.entries, index, &entry);
        if (result != RECVX_HOST_OK)
            return result;
        staged.populated += entry.size != 0;
        staged.payload_bytes += entry.size;
    }
    *info = staged;
    return RECVX_HOST_OK;
}
