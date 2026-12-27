#ifndef RECVX_ADXF_H
#define RECVX_ADXF_H
#include "host/disc/disc.h"

#ifdef __cplusplus
extern "C" {
#endif
/* Narrow native AFS service, not the CRI audio/streaming runtime. Numeric API
 * constants cross-checked against pinned GC cri_adxf.h and PS2 call sites. */
enum
{
    ADXF_STAT_STOP = 1,
    ADXF_STAT_READING = 2,
    ADXF_STAT_READEND = 3,
    ADXF_STAT_ERROR = 4,
    ADXF_ERR_FATAL = -1,
    ADXF_ERR_INTERNAL = -2,
    ADXF_ERR_PRM = -3
};
typedef struct RecvxAdxf *ADXF;
int recvx_adxf_attach(RecvxDisc *disc);
void recvx_adxf_finish(void);
const char *recvx_adxf_error(void);
/* ptinfo is a non-null identity token only; no PS2 pointer-bearing ADXF_PTINFO
 * is written. Native partition metadata is owned internally. dir must be NULL. */
int ADXF_LoadPartitionNw(int ptid, char *name, void *dir, void *ptinfo);
int ADXF_GetPtStat(int ptid);
void ADXF_StopPtLd(void);
ADXF ADXF_OpenAfs(int ptid, int fileid);
/* Host-only ordinary ISO range handle. It preserves the ADXF request/status
 * contract without exposing a console filename/path object. */
ADXF ADXF_OpenRange(RecvxRange range);
void ADXF_Close(ADXF file);
int ADXF_GetStat(ADXF file);
int ADXF_GetFsizeByte(ADXF file);
int ADXF_GetFsizeSct(ADXF file);
int ADXF_ReadNw32(ADXF file, int sectors, void *buffer);
/* Native host-buffer variant for persistent owners whose storage is not the
 * source-compatible syMalloc arena. The request/status and single-threaded
 * service semantics remain identical; capacity is checked before every pump. */
int ADXF_ReadNw32Host(ADXF file, int sectors, void *buffer, size_t capacity);
/* Initial checkpoint assets may complete up to eight checked 32-sector
 * chunks at one service point. The budget belongs to this request only. */
int recvx_adxf_read_asset(ADXF file, int sectors, void *buffer, size_t capacity, int checkpoint);
int ADXF_Stop(ADXF file);
int ADXF_Seek(ADXF file, int position, int type);
int ADXF_Tell(ADXF file);
int ADXF_GetNumReadSct(ADXF file);
/* Explicit single-threaded service point. Performs bounded 32-sector reads;
 * may block on host I/O. No worker thread, lock stub or implicit GetStat work. */
void ADXF_ExecServer(void);
#ifdef __cplusplus
}
#endif
#endif
