#include "host/disc/hash.h"
#include <windows.h>
#include <bcrypt.h>
#include <limits.h>
#include <stdio.h>

int recvx_sha256_bytes(const void *data, size_t size, char hex[65])
{
    BCRYPT_ALG_HANDLE provider = NULL;
    BCRYPT_HASH_HANDLE hash = NULL;
    unsigned char digest[32];
    int ok = 0;
    if (!hex || (!data && size) || size > ULONG_MAX)
        return 0;
    if (BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM, NULL, 0) >= 0 &&
        BCryptCreateHash(provider, &hash, NULL, 0, NULL, 0, 0) >= 0 &&
        BCryptHashData(hash, (PUCHAR)data, (ULONG)size, 0) >= 0 &&
        BCryptFinishHash(hash, digest, sizeof(digest), 0) >= 0)
    {
        for (unsigned i = 0; i < sizeof(digest); i++)
            snprintf(hex + i * 2, 3, "%02x", digest[i]);
        ok = 1;
    }
    if (hash)
        BCryptDestroyHash(hash);
    if (provider)
        BCryptCloseAlgorithmProvider(provider, 0);
    return ok;
}

int recvx_hash_range(RecvxDisc *disc, RecvxRange range,
                     const wchar_t *algorithm, char *hex)
{
    BCRYPT_ALG_HANDLE provider = NULL;
    BCRYPT_HASH_HANDLE hash = NULL;
    unsigned char bytes[65536], digest[32];
    DWORD length = 0, written = 0;
    int ok = 0;
    if (BCryptOpenAlgorithmProvider(&provider, algorithm, NULL, 0) < 0 ||
        BCryptGetProperty(provider, BCRYPT_HASH_LENGTH, (PUCHAR)&length, sizeof(length), &written,
                          0) < 0 ||
        length > sizeof(digest) || BCryptCreateHash(provider, &hash, NULL, 0, NULL, 0, 0) < 0)
        goto cleanup;
    for (uint64_t offset = 0; offset < range.size;)
    {
        size_t n = (size_t)((range.size - offset < sizeof(bytes)) ?
                            range.size - offset : sizeof(bytes));
        if (!recvx_disc_read(disc, range, offset, bytes, n) ||
            BCryptHashData(hash, bytes, (ULONG)n, 0) < 0)
            goto cleanup;
        offset += n;
    }
    if (BCryptFinishHash(hash, digest, length, 0) < 0)
        goto cleanup;
    for (DWORD i = 0; i < length; i++)
        snprintf(hex + i * 2, 3, "%02x", digest[i]);
    ok = 1;
cleanup:
    if (hash)
        BCryptDestroyHash(hash);
    if (provider)
        BCryptCloseAlgorithmProvider(provider, 0);
    if (!ok && disc && !disc->error[0])
        snprintf(disc->error, sizeof(disc->error), "Windows hash provider failed");
    return ok;
}
