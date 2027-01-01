#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C"
{
#endif
    // Live task masks from the original bridge, never a serialized SYS_WORK.
    uint32_t recvx_system_tasks(void);
    /* Session telemetry only. Never restored from SAVEFILE or used as game time. */
    uint64_t recvx_system_play_vblanks(void);
    uint64_t recvx_system_loading_vblanks(void);
    void recvx_system_flow_reset(void);
    /* Accepted room/session retirement revokes a pending Game task cursor. */
    void recvx_system_task_continuation_retire(void);
    int recvx_system_title_tick(void);
    int recvx_system_open_typewriter_load(void);
    int recvx_system_restart_merc(void);
    // Execute the complete original njUserMain. Unsupported active tasks fail78.
    void recvx_system_continue(void);
    // JSONL observer; no masks, services or timing are changed by enabling it.
    /* Successful frame chatter is sampled (first four, then every 120 frames).
     * RECVX_FRAME_TRACE=1 restores full output. Failures stay unconditional. */
    int recvx_system_frame_diagnostics(void);
    void recvx_system_frame_log(const char *format, ...);
    void recvx_system_trace_enable(int enabled);
    void recvx_system_capture_required(const char *operation);
    const char *recvx_system_required_context(void);
    void recvx_system_trace_required(const char *operation);
#ifdef __cplusplus
}
#endif
