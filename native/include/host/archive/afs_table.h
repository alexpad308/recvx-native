#ifndef RECVX_HOST_AFS_TABLE_H
#define RECVX_HOST_AFS_TABLE_H

#include <stddef.h>
#include <stdint.h>
#include "host/host_result.h"

typedef struct RecvxHostAfsInfo
{
    uint32_t entries;
    uint32_t populated;
    uint64_t payload_bytes;
} RecvxHostAfsInfo;

typedef struct RecvxHostAfsEntry
{
    uint32_t offset;
    uint32_t size;
} RecvxHostAfsEntry;

RecvxHostResult recvx_host_afs_header(const uint8_t *header, size_t size,
    uint64_t archive_size, uint32_t *count);
RecvxHostResult recvx_host_afs_entry(const uint8_t *row, size_t size,
    uint64_t archive_size, uint32_t count, uint32_t index,
    RecvxHostAfsEntry *entry);
RecvxHostResult recvx_host_afs_table(const uint8_t *table, size_t table_size,
    uint64_t archive_size, RecvxHostAfsInfo *info);

#endif
