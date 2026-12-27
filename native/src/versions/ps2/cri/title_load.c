#include "versions/ps2/cri/title_load.h"
#include "versions/ps2/cri/adxf.h"
#include "host/memory/arena.h"
#include <string.h>

int recvx_load_title_original(RecvxDisc *disc, RecvxImage images[2], RecvxFilePump pump,
                              void *context, unsigned *ticks)
{
    unsigned char *data = NULL;
    unsigned char token = 0;
    AFS_PATINFO table[] = {{"ADV.AFS", 0, 0, &token}, {NULL, 0, 0, NULL}};
    int slot = -1, result = 0;
    *ticks = 0;
    memset(images, 0, sizeof(*images) * 2);
    if (!recvx_adxf_attach(disc))
        return 0;
    recvx_reset_file_wrappers();
    syMallocInit(NULL, 0);
    recvx_file_pump_set(pump, context);
    if (CreatePartitionEx(table) != 0)
        goto cleanup;
    slot = OpenAfsInsideFile(0, 2);
    if (slot < 0)
        goto cleanup;
    int bytes = GetAfsInsideFileSize(slot);
    if (bytes <= 0 || !(data = syMalloc((uint32_t)bytes)))
        goto cleanup;
    RequestReadAfsInsideFile(slot, data);
    while (!CheckReadEndAfsInsideFile(slot))
    {
        if (pump && !pump(context))
            goto cleanup;
        ADXF_ExecServer();
        (*ticks)++;
    }
    slot = -1; /* Original completion function closed the handle. */
    RecvxDisc view;
    RecvxRange title = {0, (uint64_t)bytes};
    if (!recvx_content_view(&view, data, (size_t)bytes) ||
        !recvx_title_decode(&view, title, 0, &images[0]) ||
        !recvx_title_decode(&view, title, 2, &images[1]))
    {
        snprintf(disc->error, sizeof(disc->error), "Title memory decode: %.160s", view.error);
        goto cleanup;
    }
    result = 1;
cleanup:
    if (slot >= 0)
        StopAfsInsideFile(slot);
    recvx_reset_file_wrappers();
    recvx_adxf_finish();
    recvx_file_pump_set(NULL, NULL);
    syFree(data);
    if (!result)
    {
        recvx_image_free(&images[0]);
        recvx_image_free(&images[1]);
    }
    return result;
}
