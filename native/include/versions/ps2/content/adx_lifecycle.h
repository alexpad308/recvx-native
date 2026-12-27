#pragma once
#include <stdint.h>
#include "adx_fade_source.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Native BGM/voice stream ownership. Sleep destroys both PCM device owners;
 * it is not a pause/resume of the old audio position. Single host thread. */
int recvx_adx_runtime_sleeping(void);
/* Source AdxPlayFlag[2] on the existing stream owners. Query is pure;
 * task21 observes completion in slot order before enemy/object managers. */
int recvx_adx_runtime_play_flag(unsigned slot,unsigned *flag);
int recvx_adx_runtime_monitor(void);
/* RequestAllStopSoundEx per-slot positive fade prefix: clear source flag
 * immediately after the accepted request, while audible fade may continue. */
int recvx_adx_runtime_all_fade_slot(unsigned slot,int frames);
int recvx_adx_runtime_sleep(void);
/* Recreate the two idle US AdxDef streams. Publish neither on failure;
 * keep sleep set. Does not resume old PCM or reset game BGM bookkeeping. */
int recvx_adx_runtime_wakeup(void);
/* RequestSoundFade Func2: bits0/1 select BGM/voice. Stage every selected
 * stream before publishing either fade; rejection preserves both owners.
 * Acceptance is a fade request, not completed or audible device output. */
/* Call-local admission for the independent atomic room command. A successful
 * prepare owns only copied source fade values, never device handles or effects.
 * Commit each admitted slot once on the same serialized game-thread call. */
typedef struct RecvxAdxFadeOutStage {
    RecvxAdxSourceState state[2];
    unsigned mask;
} RecvxAdxFadeOutStage;
int recvx_adx_runtime_prepare_fade_out(unsigned mask, uint16_t rate, RecvxAdxFadeOutStage *stage);
void recvx_adx_runtime_commit_fade_out_slot(const RecvxAdxFadeOutStage *stage, unsigned slot);
int recvx_adx_runtime_fade_out(unsigned mask, uint16_t rate);
int recvx_adx_runtime_voice_fade_in(uint16_t rate);
/* New source session/terminal shutdown only, not WakeupAdxStream semantics. */
void recvx_adx_runtime_reset_session(void);
#ifdef __cplusplus
}
#endif
