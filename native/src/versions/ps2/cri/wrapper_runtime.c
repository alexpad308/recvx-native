#include "versions/ps2/cri/file_wrappers.h"
#include "versions/ps2/cri/adxf.h"
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
static DWORD owner;
static int depth;
static RecvxFilePump pump;
static void *pump_context;
void recvx_file_pump_set(RecvxFilePump callback, void *context)
{
    pump = callback;
    pump_context = context;
}
int recvx_mount_service_wait(int mode)
{
    /* Scoped replacement at CreatePartitionEx wait sites only, NOT sceGsSyncV.
     * No vblank/timing claim; pumps UI cancellation then actual queued I/O. */
    if (mode != 0 || depth)
        abort();
    if (pump && !pump(pump_context))
        return 0;
    ADXF_ExecServer();
    return 1;
}
void recvx_file_required_failure(const char *operation)
{
    fprintf(stderr, "File wrapper failed: %s: %s\n", operation, recvx_adxf_error());
    fflush(stderr);
    exit(78); /* Explicit stop until parent game state has a defined error route. */
}
void ADXPS2_Lock(void)
{
    DWORD current = GetCurrentThreadId();
    if (!owner)
        owner = current;
    if (owner != current || depth)
    {
        fputs("ADXF wrapper requires one service thread, non-recursive lock\n", stderr);
        abort();
    }
    depth = 1;
}
void ADXPS2_Unlock(void)
{
    if (owner != GetCurrentThreadId() || depth != 1)
        abort();
    depth = 0;
}
void FlushCache(int mode)
{
    /* SAFE NO-OP in this isolated host file path: no EE DMA/IOP or incoherent
     * alias exists; service and consumers access ordinary coherent CPU memory.
     * This is NOT a global replacement for GPU/device memory synchronization. */
    if (mode != 0)
        abort();
}
