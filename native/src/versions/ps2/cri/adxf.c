#include "versions/ps2/cri/adxf.h"
#include "host/memory/arena.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>

typedef struct Partition
{
    RecvxRange *entries;
    uint32_t count;
} Partition;
struct RecvxAdxf
{
    int used, status, position, sectors, requested, done, chunks_per_service;
    RecvxRange range;
    unsigned char *buffer;
    size_t capacity;
};
static Partition partitions[256];
static struct RecvxAdxf handles[16];
static RecvxDisc *source;
static struct
{
    int id, status;
    char name[256];
} mount = {-1, 0, {0}};
static char error[192];
static int fail(int code, const char *message)
{
    snprintf(error, sizeof(error), "%s", message);
    return code;
}
const char *recvx_adxf_error(void)
{
    return error;
}
int recvx_adxf_attach(RecvxDisc *disc)
{
    if (source || !disc || (!disc->file && !disc->directory))
        return fail(0, "ADXF already attached or disc unavailable");
    source = disc;
    return 1;
}
void recvx_adxf_finish(void)
{
    for (unsigned i = 0; i < 256; i++)
    {
        free(partitions[i].entries);
        partitions[i] = (Partition){0};
    }
    memset(handles, 0, sizeof(handles));
    mount.id = -1;
    source = NULL;
}
int ADXF_LoadPartitionNw(int id, char *name, void *dir, void *token)
{
    if (!source || id < 0 || id >= 256 || !name || !token || dir)
        return fail(ADXF_ERR_PRM, "Invalid partition/unsupported directory");
    if (mount.id >= 0)
        return fail(ADXF_ERR_FATAL, "Only one partition load may be active");
    for (unsigned i = 0; i < 16; i++)
        if (handles[i].used)
            return fail(ADXF_ERR_FATAL, "Close files before loading partitions");
    /* Native restriction prevents stale range ownership during remount. */
    size_t n = 0;
    while (*name == '\\' || *name == '/')
        name++;
    while (n < sizeof(mount.name) && name[n])
        n++;
    if (!n || n == sizeof(mount.name))
        return fail(ADXF_ERR_PRM, "Invalid partition filename");
    memcpy(mount.name, name, n + 1);
    free(partitions[id].entries);
    partitions[id] = (Partition){0};
    mount.id = id;
    mount.status = ADXF_STAT_READING;
    return 0;
}
int ADXF_GetPtStat(int id)
{
    if (id != mount.id || id < 0)
        return fail(ADXF_ERR_PRM, "No matching partition request");
    const int status = mount.status;
    if (status != ADXF_STAT_READING)
        mount.id = -1; /* Original closes its load handle on terminal poll. */
    return status;
}
void ADXF_StopPtLd(void)
{
    if (mount.id >= 0 && mount.status == ADXF_STAT_READEND)
    {
        free(partitions[mount.id].entries);
        partitions[mount.id] = (Partition){0};
    }
    mount.id = -1;
}
static void load_partition(void)
{
    RecvxRange file;
    RecvxAfs afs;
    RecvxRange *entries = NULL;
    if (!recvx_disc_find(source, mount.name, &file) || !recvx_afs_open(source, file, &afs) ||
        !afs.count || afs.count > 65536)
        goto failed;
    entries = calloc(afs.count, sizeof(*entries));
    if (!entries)
        goto failed;
    uint64_t expected = 0;
    for (uint32_t i = 0; i < afs.count; i++)
    {
        RecvxRange r;
        if (!recvx_afs_entry(source, &afs, i, &r))
            goto failed;
        uint64_t padded = (r.size + 2047) / 2048 * 2048;
        /* Original partition representation stores first offset and each size
         * in uint16 sector units. Reject layouts it cannot represent faithfully. */
        if ((r.offset - file.offset) % 2048 || (!i && (r.offset - file.offset) / 2048 > 65535) ||
            (i && r.offset != expected) || padded / 2048 > 65535 ||
            r.offset > file.offset + file.size || padded > file.offset + file.size - r.offset)
            goto failed;
        entries[i] = (RecvxRange){r.offset, padded};
        expected = r.offset + padded;
    }
    partitions[mount.id] = (Partition){entries, afs.count};
    mount.status = ADXF_STAT_READEND;
    return;
failed:
    free(entries);
    mount.status = ADXF_STAT_ERROR;
    fail(ADXF_ERR_FATAL, "Partition I/O/format/contiguous sector layout unsupported");
}
static int valid(ADXF file)
{
    for (unsigned i = 0; i < 16; i++)
        if (file == &handles[i] && handles[i].used)
            return 1;
    fail(ADXF_ERR_PRM, "Invalid ADXF handle");
    return 0;
}
ADXF ADXF_OpenAfs(int id, int index)
{
    if (id < 0 || id >= 256 || index < 0 || !partitions[id].entries ||
        (uint32_t)index >= partitions[id].count || mount.id == id)
    {
        fail(ADXF_ERR_PRM, "Partition not ready or file index invalid");
        return NULL;
    }
    for (unsigned i = 0; i < 16; i++)
        if (!handles[i].used)
        {
            handles[i] = (struct RecvxAdxf){0};
            handles[i].used = 1;
            handles[i].status = ADXF_STAT_STOP;
            handles[i].range = partitions[id].entries[index];
            handles[i].sectors = (int)(handles[i].range.size / 2048);
            return &handles[i];
        }
    fail(ADXF_ERR_INTERNAL, "ADXF handle capacity exhausted");
    return NULL;
}
ADXF ADXF_OpenRange(RecvxRange range)
{
    const uint64_t padded = (range.size + 2047) / 2048 * 2048;
    if (!padded || padded > INT_MAX || range.offset % 2048)
    {
        fail(ADXF_ERR_PRM, "Ordinary ISO range is not sector aligned");
        return NULL;
    }
    for (unsigned i = 0; i < 16; i++)
        if (!handles[i].used)
        {
            handles[i] = (struct RecvxAdxf){0};
            handles[i].used = 1;
            handles[i].status = ADXF_STAT_STOP;
            handles[i].range = (RecvxRange){range.offset, padded};
            handles[i].sectors = (int)(padded / 2048);
            return &handles[i];
        }
    fail(ADXF_ERR_INTERNAL, "ADXF handle capacity exhausted");
    return NULL;
}
void ADXF_Close(ADXF f)
{
    if (valid(f))
        memset(f, 0, sizeof(*f));
}
int ADXF_GetStat(ADXF f)
{
    return valid(f) ? f->status : ADXF_ERR_PRM;
}
int ADXF_GetFsizeByte(ADXF f)
{
    return valid(f) ? (int)f->range.size : ADXF_ERR_PRM;
}
int ADXF_GetFsizeSct(ADXF f)
{
    return valid(f) ? f->sectors : ADXF_ERR_PRM;
}
int ADXF_Tell(ADXF f)
{
    return valid(f) ? f->position : ADXF_ERR_PRM;
}
int ADXF_GetNumReadSct(ADXF f)
{
    return valid(f) ? f->done : ADXF_ERR_PRM;
}
int ADXF_ReadNw32(ADXF f, int count, void *buffer)
{
    return ADXF_ReadNw32Host(f, count, buffer, recvx_arena_available(buffer));
}
int ADXF_ReadNw32Host(ADXF f, int count, void *buffer, size_t capacity)
{
    return recvx_adxf_read_asset(f, count, buffer, capacity, 0);
}
int recvx_adxf_read_asset(ADXF f, int count, void *buffer, size_t capacity, int checkpoint)
{
    if (!valid(f) || count < 0 || !buffer)
        return ADXF_ERR_PRM;
    if (f->status == ADXF_STAT_READING)
        return 0;
    int actual = count < f->sectors - f->position ? count : f->sectors - f->position;
    if ((uint64_t)actual * 2048 > capacity)
        return fail(ADXF_ERR_PRM, "ADXF destination outside live allocation/capacity");
    f->chunks_per_service = checkpoint ? 8 : 1;
    f->requested = actual;
    f->done = 0;
    f->buffer = buffer;
    f->capacity = capacity;
    f->status = actual ? ADXF_STAT_READING : ADXF_STAT_READEND;
    return actual;
}
int ADXF_Stop(ADXF f)
{
    if (!valid(f))
        return ADXF_ERR_PRM;
    f->status = ADXF_STAT_STOP;
    f->buffer = NULL;
    f->capacity = 0;
    /* Source Stop reports skpos without advancing it by partial rdsct. */
    return f->position;
}
int ADXF_Seek(ADXF f, int pos, int type)
{
    if (!valid(f))
        return ADXF_ERR_PRM;
    if (f->status == ADXF_STAT_READING)
        ADXF_Stop(f);
    if (type < 0 || type > 2)
        return ADXF_ERR_PRM;
    int64_t result = (int64_t)pos + (type == 1 ? f->position : type == 2 ? f->sectors : 0);
    f->position = result < 0 ? 0 : result > f->sectors ? f->sectors : (int)result;
    return f->position;
}
void ADXF_ExecServer(void)
{
    if (!source)
        return;
    if (mount.id >= 0 && mount.status == ADXF_STAT_READING)
        load_partition();
    for (unsigned i = 0; i < 16; i++)
    {
        ADXF f = &handles[i];
        if (!f->used || f->status != ADXF_STAT_READING)
            continue;
        /* Keep partial progress and failure offsets at the normal 64 KiB
         * boundary. Never run another FileManager, task or audio tick here. */
        for (int chunk = 0; chunk < f->chunks_per_service; ++chunk)
        {
            int count = f->requested - f->done;
            if (count > 32)
                count = 32;
            size_t required = (size_t)f->requested * 2048;
            if (f->capacity < required ||
                !recvx_disc_read(source, f->range, (uint64_t)(f->position + f->done) * 2048,
                                 f->buffer + (size_t)f->done * 2048, (size_t)count * 2048))
            {
                f->status = ADXF_STAT_ERROR;
                f->position += f->done;
                f->buffer = NULL;
                f->capacity = 0;
                fail(ADXF_ERR_FATAL, "ADXF I/O failure or destination lifetime ended");
                break;
            }
            f->done += count;
            if (f->done == f->requested)
            {
                f->position += f->done;
                f->status = ADXF_STAT_READEND;
                f->buffer = NULL;
                f->capacity = 0;
                break;
            }
        }
    }
}
