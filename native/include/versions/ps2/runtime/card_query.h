#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C"
{
#endif
    /* Native read-only directory-card query. No configured mounts means no
     * inserted media. This does not promise save payload or write support. */
    int recvx_card_mount(unsigned port, const wchar_t *directory);
    /* Publish the default native directory only when neither port is mounted.
     * Missing directory is absent media; config validity is checked by its reader. */
    int recvx_card_mount_native_default(void);
    void recvx_card_reset(void);
    int CheckMcSelectPortInfoType(unsigned port);
    int CheckMcSelectPortInfoState(unsigned port);
#ifdef __cplusplus
}
#endif
