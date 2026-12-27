#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C"
{
#endif
    enum
    {
        RECVX_SAVE_WORKSPACE_BYTES = 2100
    };
    void recvx_opening_reset(void);
    void recvx_opening_workspace_init(void);
    void recvx_opening_close(void);
    // Diagnostic of the real allocated workspace and object clear function.
    // Tests poison native pools only when no Opening/game state is active.
    int recvx_opening_workspace_check(void);
    int recvx_opening_pool_check(void);
    int recvx_opening_contracts(void);
    void recvx_opening_next_task(void);
    int recvx_opening_title_return(void);
    void recvx_opening_clear_title_return(void);
    size_t recvx_opening_keep_offset(void);
#ifdef __cplusplus
}
#endif
