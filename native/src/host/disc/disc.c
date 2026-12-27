#include "host/disc/disc.h"
#include "host/disc/directory.h"
#include "host/archive/afs_table.h"
#include <windows.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define SECTOR 2048u

static uint16_t le16(const unsigned char *p)
{
    return (uint16_t)(p[0] | (uint16_t)p[1] << 8);
}

static uint32_t le32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static uint32_t be32(const unsigned char *p)
{
    return (uint32_t)p[3] | (uint32_t)p[2] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[0] << 24;
}

static int fail(RecvxDisc *disc, const char *message)
{
    snprintf(disc->error, sizeof(disc->error), "%s", message);
    return 0;
}

static int within(uint64_t offset, uint64_t size, uint64_t limit)
{
    return offset <= limit && size <= limit - offset;
}

int recvx_disc_read(RecvxDisc *disc, RecvxRange range, uint64_t offset, void *data, size_t size)
{
    if ((!disc->file && !disc->memory && !disc->directory) || (!data && size) ||
        !within(range.offset, range.size, disc->size) || !within(offset, size, range.size))
        return fail(disc, "Read outside bounded file/entry");
    if (disc->directory)
        return recvx_directory_read(disc, range.offset + offset, data, size);
    if (disc->memory)
    {
        if (size)
            memcpy(data, disc->memory + (size_t)(range.offset + offset), size);
        return 1;
    }
    if (_fseeki64(disc->file, (__int64)(range.offset + offset), SEEK_SET) ||
        fread(data, 1, size, disc->file) != size)
        return fail(disc, "Image I/O failed or truncated");
    return 1;
}

int recvx_content_view(RecvxDisc *view, const void *bytes, size_t size)
{
    memset(view, 0, sizeof(*view));
    if (!bytes || !size)
        return fail(view, "Invalid content view");
    view->memory = bytes;
    view->size = size;
    return 1;
}

static int record(RecvxDisc *disc, const unsigned char *r, size_t available, RecvxRange *range)
{
    if (available < 34 || r[0] < 34 || r[0] > available || !r[32] || 33u + r[32] > r[0])
        return fail(disc, "Invalid ISO directory record length");
    if (r[1] || r[26] || r[27] || (r[25] & ~3u))
        return fail(disc, "Unsupported ISO extended/interleaved/multi-extent record");
    if (le32(r + 2) != be32(r + 6) || le32(r + 10) != be32(r + 14) || le16(r + 28) != 1 ||
        r[30] != 0 || r[31] != 1)
        return fail(disc, "ISO endian or volume-sequence mismatch");
    range->offset = (uint64_t)le32(r + 2) * SECTOR;
    range->size = le32(r + 10);
    if (!within(range->offset, range->size, disc->volume_size))
        return fail(disc, "ISO extent outside declared volume");
    return 1;
}

int recvx_disc_open(RecvxDisc *disc, const wchar_t *path)
{
    unsigned char pvd[SECTOR];
    RecvxRange image;
    int found = 0, terminated = 0;
    memset(disc, 0, sizeof(*disc));
    DWORD attributes = GetFileAttributesW(path);
    if (attributes != INVALID_FILE_ATTRIBUTES && attributes & FILE_ATTRIBUTE_DIRECTORY)
        return recvx_directory_open(disc, path);
    disc->file = _wfopen(path, L"rb");
    if (!disc->file)
        return fail(disc, "Cannot open ISO read-only");
    if (_fseeki64(disc->file, 0, SEEK_END))
        goto invalid;
    __int64 length = _ftelli64(disc->file);
    if (length < 0 || length % SECTOR)
        goto invalid;
    disc->size = (uint64_t)length;
    image.offset = 0;
    image.size = disc->size;
    for (uint32_t sector = 16; sector < 80; sector++)
    {
        if (!recvx_disc_read(disc, image, (uint64_t)sector * SECTOR, pvd, sizeof(pvd)))
            goto cleanup;
        if (memcmp(pvd + 1, "CD001", 5) || pvd[6] != 1)
            goto invalid;
        if (pvd[0] == 255)
        {
            terminated = 1;
            break;
        }
        if (pvd[0] != 1)
            continue;
        if (found || le16(pvd + 128) != SECTOR || pvd[130] != 8 || pvd[131] != 0 ||
            le32(pvd + 80) != be32(pvd + 84))
            goto invalid;
        disc->volume_size = (uint64_t)le32(pvd + 80) * SECTOR;
        if (disc->volume_size > disc->size || !(pvd[181] & 2) ||
            !record(disc, pvd + 156, SECTOR - 156, &disc->root))
            goto invalid;
        found = 1;
    }
    if (!found || !terminated)
        goto invalid;
    return 1;
invalid:
    fail(disc, "Invalid/unsupported 2048-byte ISO9660 volume");
cleanup:
    recvx_disc_close(disc);
    return 0;
}

void recvx_disc_close(RecvxDisc *disc)
{
    recvx_directory_close(disc);
    if (disc->file)
        fclose(disc->file);
    disc->file = NULL;
    disc->memory = NULL;
    disc->size = 0;
}

int recvx_disc_find(RecvxDisc *disc, const char *path, RecvxRange *result)
{
    if (disc->directory)
        return recvx_directory_find(disc, path, result);
    RecvxRange dir = disc->root;
    unsigned char block[SECTOR];
    if (*path == '/')
        path++;
    for (unsigned depth = 0; depth < 32; depth++)
    {
        const char *slash = strchr(path, '/');
        size_t length = slash ? (size_t)(slash - path) : strlen(path);
        int found = 0;
        RecvxRange matched = {0, 0};
        unsigned flags = 0;
        if (!length || length > 255 || (length == 1 && path[0] == '.') ||
            (length == 2 && path[0] == '.' && path[1] == '.'))
            return fail(disc, "Invalid ISO path component");
        if (dir.size > 16u * 1024u * 1024u)
            return fail(disc, "Directory exceeds reader limit");
        for (uint64_t start = 0; start < dir.size; start += SECTOR)
        {
            size_t bytes = (size_t)((dir.size - start < SECTOR) ? dir.size - start : SECTOR);
            if (!recvx_disc_read(disc, dir, start, block, bytes))
                return 0;
            for (size_t pos = 0; pos < bytes && block[pos]; pos += block[pos])
            {
                const unsigned char *r = block + pos;
                RecvxRange candidate;
                if (!record(disc, r, bytes - pos, &candidate))
                    return 0;
                if (r[32] == 1 && r[33] <= 1)
                    continue;
                size_t namesize = r[32];
                for (size_t i = 0; i < namesize; i++)
                    if (r[33 + i] == ';')
                    {
                        namesize = i;
                        break;
                    }
                if (namesize == length && !_strnicmp(path, (const char *)r + 33, length))
                {
                    if (found)
                        return fail(disc, "Ambiguous ISO path/version");
                    matched = candidate;
                    flags = r[25];
                    found = 1;
                }
            }
        }
        if (!found)
            return fail(disc, "ISO file not found");
        if (!slash)
        {
            if (flags & 2)
                return fail(disc, "Requested ISO path is a directory");
            *result = matched;
            return 1;
        }
        if (!(flags & 2))
            return fail(disc, "Non-directory in ISO path");
        dir = matched;
        path = slash + 1;
    }
    return fail(disc, "ISO path depth limit");
}

int recvx_afs_open(RecvxDisc *disc, RecvxRange range, RecvxAfs *archive)
{
    unsigned char header[8];
    uint32_t count;
    RecvxHostResult result;
    if (!archive)
        return fail(disc, "Missing AFS output owner");
    if (!recvx_disc_read(disc, range, 0, header, sizeof(header)))
        return 0;
    result = recvx_host_afs_header(header, sizeof(header), range.size, &count);
    if (result == RECVX_HOST_UNSUPPORTED)
        return fail(disc, "Unsupported AFS signature");
    if (result == RECVX_HOST_BUDGET_EXHAUSTED)
        return fail(disc, "AFS entry table budget exhausted");
    if (result != RECVX_HOST_OK)
        return fail(disc, "Invalid AFS entry table");
    archive->file = range;
    archive->count = count;
    return 1;
}

int recvx_afs_entry(RecvxDisc *disc, const RecvxAfs *archive, uint32_t index, RecvxRange *entry)
{
    unsigned char row[8];
    RecvxHostAfsEntry decoded;
    if (!archive || !entry)
        return fail(disc, "Missing AFS entry owner");
    if (index >= archive->count)
        return fail(disc, "AFS entry index out of range");
    if (!recvx_disc_read(disc, archive->file, 8 + (uint64_t)index * 8, row, sizeof(row)))
        return 0;
    if (recvx_host_afs_entry(row, sizeof(row), archive->file.size, archive->count,
                            index, &decoded) != RECVX_HOST_OK)
        return fail(disc, "AFS entry outside archive or overlapping table");
    if (decoded.offset > UINT64_MAX - archive->file.offset)
        return fail(disc, "AFS absolute offset overflow");
    entry->offset = archive->file.offset + decoded.offset;
    entry->size = decoded.size;
    return 1;
}

static int adv_picture(RecvxDisc *disc, RecvxRange title, uint32_t resource_id,
                       uint32_t start, uint64_t end, RecvxTextureInfo *info);

int recvx_startup_texture(RecvxDisc *disc, RecvxRange entry, unsigned page, RecvxTextureInfo *info)
{
    /* adv.c FirstWarningMessage uses resources 2 and 3. CapcomLogo
     * receives a single direct texture wrapper in ADV.AFS[1]. */
    if (page == 2) return adv_picture(disc, entry, 0, 0, entry.size, info);
    unsigned char table[16];
    if (page > 1 || !recvx_disc_read(disc, entry, 0, table, sizeof(table))) return 0;
    const uint32_t first = le32(table + 8), second = le32(table + 12);
    if (first < 32 || first >= second || second >= entry.size)
        return fail(disc, "Invalid startup resource offsets");
    return adv_picture(disc, entry, page + 2, page ? second : first,
                       page ? entry.size : second, info);
}

int recvx_title_texture(RecvxDisc *disc, RecvxRange title, uint32_t resource_id,
                        RecvxTextureInfo *info)
{
    unsigned char table[12];
    uint32_t offsets[3];
    if (resource_id != 0 && resource_id != 2)
        return fail(disc, "Only title resource IDs 0 and 2 are implemented");
    if (!recvx_disc_read(disc, title, 0, table, sizeof(table)))
        return 0;
    for (unsigned i = 0; i < 3; i++)
    {
        offsets[i] = le32(table + i * 4);
        if (offsets[i] < 32 || offsets[i] >= title.size || (i && offsets[i] <= offsets[i - 1]))
            return fail(disc, "Invalid title resource offsets");
    }
    uint64_t end = resource_id == 0 ? offsets[1] : title.size;
    return adv_picture(disc, title, resource_id, offsets[resource_id], end, info);
}

static int adv_picture(RecvxDisc *disc, RecvxRange title, uint32_t resource_id,
                       uint32_t start, uint64_t end, RecvxTextureInfo *info)
{
    unsigned char wrapper[8], file_header[16], picture[48];
    if (end > title.size || end <= start || title.offset > UINT64_MAX - end)
        return fail(disc, "Invalid ADV texture range");
    RecvxRange resource = {title.offset + start, end - start};
    if (!recvx_disc_read(disc, resource, 0, wrapper, sizeof(wrapper)))
        return 0;
    uint32_t texture_offset = le32(wrapper + 4), palette_offset = le32(wrapper);
    if (texture_offset < 8 || texture_offset > resource.size || texture_offset > UINT32_MAX - start ||
        (palette_offset && !within(palette_offset, 16, resource.size)))
        return fail(disc, "Invalid title texture/palette offset");
    RecvxRange texture = {resource.offset + texture_offset, resource.size - texture_offset};
    if (!recvx_disc_read(disc, texture, 0, file_header, sizeof(file_header)))
        return 0;
    if (memcmp(file_header, "TIM2", 4) || file_header[4] != 4 || file_header[5] != 1 ||
        le16(file_header + 6) != 1)
        return fail(disc, "Unsupported title TIM2 version/format/picture count");
    if (!recvx_disc_read(disc, texture, 128, picture, sizeof(picture)))
        return 0;
    uint32_t total = le32(picture), clut = le32(picture + 4), image = le32(picture + 8);
    uint16_t header = le16(picture + 12), width = le16(picture + 20);
    uint16_t height = le16(picture + 22), colors = le16(picture + 14);
    uint8_t type = picture[19];
    uint64_t pixels = (uint64_t)width * height;
    if (header != 128 || picture[17] != 1 || !width || !height || (type != 4 && type != 5) ||
        !within(128, total, texture.size) || (uint64_t)header + image + clut != total ||
        image != (type == 4 ? (pixels + 1) / 2 : pixels) || colors != (type == 4 ? 16 : 256) ||
        clut < (uint32_t)colors * 4)
        return fail(disc, "Invalid/unsupported title TIM2 picture layout");
    memset(info, 0, sizeof(*info));
    info->resource_id = resource_id;
    info->resource_offset = start;
    info->texture_offset = start + texture_offset;
    info->global_index = le32(file_header + 8);
    info->image_size = image;
    info->clut_size = clut;
    info->width = width;
    info->height = height;
    info->clut_colors = colors;
    info->image_type = type;
    return 1;
}
