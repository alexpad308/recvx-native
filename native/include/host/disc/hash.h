#ifndef RECVX_HOST_DISC_HASH_H
#define RECVX_HOST_DISC_HASH_H

#include "host/disc/disc.h"

#ifdef __cplusplus
extern "C"
{
#endif

int recvx_sha256_bytes(const void *data, size_t size, char hex[65]);
int recvx_hash_range(RecvxDisc *disc, RecvxRange range,
                     const wchar_t *algorithm, char *hex);

#ifdef __cplusplus
}
#endif

#endif
