#ifndef RECVX_BASELINE_H
#define RECVX_BASELINE_H
#include "host/disc/disc.h"
#include "host/disc/hash.h"
#ifdef __cplusplus
extern "C"
{
#endif
    /* Open disc required. Checks boot target and exact pinned executable fingerprint.
     * This does not certify the whole disc or prevent subsequent content changes. */
    int recvx_verify_us_baseline(RecvxDisc *disc, char elf_sha1[65]);
#ifdef __cplusplus
}
#endif
#endif
