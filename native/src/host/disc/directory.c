#include "host/disc/directory.h"
#include "host/disc/hash.h"
#include <windows.h>
#include <bcrypt.h>
#include <share.h>
#include <stdlib.h>
#include <string.h>

typedef struct DirectoryEntry
{
    uint64_t offset, size, tail;
    char name[256], hash[65];
    FILE *file;
    int verified;
} DirectoryEntry;

struct RecvxDirectory
{
    unsigned count;
    DirectoryEntry *entries;
    unsigned char *index;
};

static int fail(RecvxDisc *disc, const char *message)
{
    snprintf(disc->error, sizeof(disc->error), "%s", message);
    return 0;
}

static uint64_t little(const unsigned char *bytes, unsigned count)
{
    uint64_t result = 0;
    for (unsigned i = 0; i < count; ++i)
        result |= (uint64_t)bytes[i] << (i * 8);
    return result;
}

/* Index names are original ASCII ISO paths, never arbitrary host paths. */
static int safe_name(const char *name)
{
    const char *part = name;
    for (const char *p = name;; ++p)
    {
        if (!*p || *p == '/')
        {
            size_t length = (size_t)(p - part);
            if (!length || part[length - 1] == '.' || length > 255)
                return 0;
            char component[256];
            memcpy(component, part, length);
            component[length] = 0;
            char *dot = strchr(component, '.');
            if (dot)
                *dot = 0;
            if (!_stricmp(component, "CON") || !_stricmp(component, "PRN") ||
                !_stricmp(component, "AUX") || !_stricmp(component, "NUL") ||
                (strlen(component) == 4 &&
                 (!_strnicmp(component, "COM", 3) || !_strnicmp(component, "LPT", 3)) &&
                 component[3] >= '1' && component[3] <= '9'))
                return 0;
            if (!*p)
                return 1;
            part = p + 1;
        }
        else if (!((*p >= 'A' && *p <= 'Z') || (*p >= 'a' && *p <= 'z') ||
                   (*p >= '0' && *p <= '9') || *p == '_' || *p == '-' || *p == '.'))
            return 0;
    }
}

static int no_reparse(wchar_t *path)
{
    /* Full local drive paths only. Inspect each existing ancestor and leaf. */
    if (path[0] == L'\\' || path[1] != L':')
        return 0;
    for (wchar_t *p = path + 3;; ++p)
    {
        if (!*p || *p == L'/' || *p == L'\\')
        {
            wchar_t saved = *p;
            *p = 0;
            DWORD attributes = GetFileAttributesW(path);
            *p = saved;
            if (attributes == INVALID_FILE_ATTRIBUTES || attributes & FILE_ATTRIBUTE_REPARSE_POINT)
                return 0;
            if (!saved)
                return 1;
        }
    }
}

void recvx_directory_close(RecvxDisc *disc)
{
    struct RecvxDirectory *directory = disc->directory;
    if (!directory)
        return;
    for (unsigned i = 0; i < directory->count; ++i)
        if (directory->entries[i].file)
            fclose(directory->entries[i].file);
    free(directory->entries);
    free(directory->index);
    free(directory);
    disc->directory = NULL;
}

int recvx_directory_open(RecvxDisc *disc, const wchar_t *path)
{
    wchar_t root[32768], filename[32768];
    FILE *index_file = NULL;
    DWORD length = GetFullPathNameW(path, 32768, root, NULL);
    if (!length || length >= 32768 || !no_reparse(root))
        return fail(disc, "Directory source must be a local path without reparse points");
    if (swprintf(filename, 32768, L"%ls/disc_index.bin", root) < 0 || !no_reparse(filename))
        return fail(disc, "Missing or unsafe disc_index.bin; rerun tools/assets/extract_disc.py");
    index_file = _wfsopen(filename, L"rb", _SH_DENYWR);
    if (!index_file)
        return fail(disc, "Cannot open directory index");
    unsigned char header[24];
    if (fread(header, 1, sizeof(header), index_file) != sizeof(header) ||
        memcmp(header, "RVXDIR1\0", 8) || little(header + 12, 4) != 2048)
        goto invalid;
    unsigned count = (unsigned)little(header + 8, 4);
    uint64_t image_size = little(header + 16, 8);
    if (!count || count > 4096 || !image_size || image_size > INT64_MAX || image_size % 2048 ||
        _fseeki64(index_file, 0, SEEK_END))
        goto invalid;
    __int64 bytes = _ftelli64(index_file);
    if (bytes < 24 + (__int64)count * 312 || bytes > 24 + (__int64)count * (312 + 2047))
        goto invalid;
    disc->directory = calloc(1, sizeof(*disc->directory));
    if (!disc->directory)
        goto invalid;
    struct RecvxDirectory *directory = disc->directory;
    directory->entries = calloc(count, sizeof(*directory->entries));
    directory->index = malloc((size_t)bytes);
    if (!directory->entries || !directory->index)
        goto invalid;
    directory->count = count;
    if (_fseeki64(index_file, 0, SEEK_SET) ||
        fread(directory->index, 1, (size_t)bytes, index_file) != (size_t)bytes)
        goto invalid;
    uint64_t previous_end = 0, next_tail = 24 + (uint64_t)count * 312;
    for (unsigned i = 0; i < count; ++i)
    {
        const unsigned char *row = directory->index + 24 + (size_t)i * 312;
        DirectoryEntry *entry = directory->entries + i;
        entry->offset = little(row, 8);
        entry->size = little(row + 8, 8);
        entry->tail = little(row + 16, 8);
        if (!entry->size || entry->offset % 2048 || entry->offset < previous_end ||
            entry->offset > image_size || entry->size > image_size - entry->offset)
            goto invalid;
        uint64_t padding = (2048 - entry->size % 2048) % 2048;
        if (padding > image_size - entry->offset - entry->size || entry->tail != next_tail ||
            entry->tail > (uint64_t)bytes || padding > (uint64_t)bytes - entry->tail ||
            !memchr(row + 56, 0, 256))
            goto invalid;
        next_tail += padding;
        previous_end = entry->offset + entry->size + padding;
        memcpy(entry->name, row + 56, 256);
        if (!safe_name(entry->name))
            goto invalid;
        for (unsigned j = 0; j < i; ++j)
            if (!_stricmp(entry->name, directory->entries[j].name))
                goto invalid;
        for (unsigned j = 0; j < 32; ++j)
            snprintf(entry->hash + 2 * j, 3, "%02x", row[24 + j]);
        wchar_t relative[256];
        for (unsigned j = 0; j <= strlen(entry->name); ++j)
            relative[j] = (wchar_t)(unsigned char)entry->name[j];
        if (swprintf(filename, 32768, L"%ls/files/%ls", root, relative) < 0 ||
            !no_reparse(filename))
            goto invalid;
        /* Retain read handles denying writes; later hashing and reads use the same handle. */
        entry->file = _wfsopen(filename, L"rb", _SH_DENYWR);
        if (!entry->file || _fseeki64(entry->file, 0, SEEK_END) ||
            _ftelli64(entry->file) != (__int64)entry->size)
            goto invalid;
    }
    if (next_tail != (uint64_t)bytes)
        goto invalid;
    fclose(index_file);
    disc->size = disc->volume_size = image_size;
    return 1;
invalid:
    fclose(index_file);
    recvx_directory_close(disc);
    return fail(
        disc, "Invalid directory index, missing/unsafe file, size mismatch or unsupported extent");
}

int recvx_directory_find(RecvxDisc *disc, const char *path, RecvxRange *result)
{
    if (*path == '/')
        ++path;
    if (!safe_name(path))
        return fail(disc, "Invalid extracted-file path");
    for (unsigned i = 0; i < disc->directory->count; ++i)
    {
        DirectoryEntry *entry = disc->directory->entries + i;
        if (!_stricmp(path, entry->name))
        {
            *result = (RecvxRange){entry->offset, entry->size};
            return 1;
        }
    }
    return fail(disc, "Extracted file not found");
}

int recvx_directory_read(RecvxDisc *disc, uint64_t offset, void *data, size_t size)
{
    for (unsigned i = 0; i < disc->directory->count; ++i)
    {
        DirectoryEntry *entry = disc->directory->entries + i;
        uint64_t padded = (entry->size + 2047) / 2048 * 2048;
        if (offset < entry->offset || offset - entry->offset > padded ||
            size > padded - (offset - entry->offset))
            continue;
        if (!entry->verified)
        {
            RecvxDisc file_view = {0};
            char hash[65];
            file_view.file = entry->file;
            file_view.size = entry->size;
            if (!recvx_hash_range(&file_view, (RecvxRange){0, entry->size}, BCRYPT_SHA256_ALGORITHM,
                                  hash) ||
                strcmp(hash, entry->hash))
                return fail(disc, "Extracted file SHA-256 mismatch");
            entry->verified = 1;
        }
        uint64_t position = offset - entry->offset;
        size_t payload =
            position < entry->size
                ? (size_t)((entry->size - position < size) ? entry->size - position : size)
                : 0;
        if (payload && (_fseeki64(entry->file, (__int64)position, SEEK_SET) ||
                        fread(data, 1, payload, entry->file) != payload))
            return fail(disc, "Extracted-file read failed");
        if (size > payload)
            memcpy((unsigned char *)data + payload,
                   disc->directory->index +
                       (size_t)(entry->tail + position + payload - entry->size),
                   size - payload);
        return 1;
    }
    return fail(disc,
                "Directory read touches unavailable ISO metadata/gap or crosses file extents");
}
