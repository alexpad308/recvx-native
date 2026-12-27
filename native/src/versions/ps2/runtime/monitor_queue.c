#include "versions/ps2/runtime/monitor_queue.h"

int recvx_monitor_queue_begin(RecvxMonitorQueue *queue, uint32_t *pending)
{
    if (!queue || !pending || queue->count > 8 || queue->dispatching)
        return -2;
    if ((*pending & 0xffu) && queue->count < 8)
    {
        queue->entries[queue->count++] = *pending;
        *pending = 0;
    }
    queue->active = queue->entries[0];
    queue->dispatching = 1;
    return 0;
}

int recvx_monitor_queue_finish(RecvxMonitorQueue *queue, uint32_t mode)
{
    if (!queue || queue->count > 8 || queue->dispatching != 1)
        return -2;
    queue->active = mode;
    queue->entries[0] = mode;
    if (!(mode & 0xffu) && queue->count)
    {
        --queue->count;
        for (unsigned i = 0; i < queue->count; ++i)
            queue->entries[i] = queue->entries[i + 1];
    }
    queue->dispatching = 0;
    return 0;
}
