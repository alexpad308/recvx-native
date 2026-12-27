#ifndef RECVX_SUBTASK_H
#define RECVX_SUBTASK_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
typedef enum RecvxSubtaskRequest {
    RECVX_SUBTASK_NONE, RECVX_SUBTASK_TYPEWRITER, RECVX_SUBTASK_COMPUTER,
    RECVX_SUBTASK_INVENTORY, RECVX_SUBTASK_MAP, RECVX_SUBTASK_OPTIONS
} RecvxSubtaskRequest;
uint32_t recvx_game_skip_request(uint32_t system_flags, uint32_t state_flags,
                                uint32_t callback_flags, uint32_t pad_press);
/* system.c::bhSysCallEvent tail after successful bhControlEvent. */
void recvx_event_player_release(uint32_t previous_callback, uint32_t *callback,
    uint32_t *player_flags, uint32_t *player_status, uint8_t *mode3);
/* Pure selection before source branch side effects. No flags are consumed. */
RecvxSubtaskRequest recvx_subtask_select(uint32_t system_flags, uint32_t state_flags,
    uint32_t callback_flags, uint32_t suppressed_tasks, uint32_t player_flags,
    uint32_t pad_on, uint32_t pad_press, int game_mode, unsigned pause_button);
#ifdef __cplusplus
}
#endif
#endif
