#include "versions/ps2/runtime/sound_monitor.h"
#include "versions/ps2/runtime/title_state_host.h"
#include "versions/ps2/runtime/monitor.h"
#include "versions/ps2/runtime/system_sound.h"
#include "versions/ps2/runtime/game_sound.h"
#include "versions/ps2/content/adx_lifecycle.h"
#include <stdio.h>

/* Reproducible PS2 bank switch; remaining ExecSoundSystemMonitor services
 * below retain their existing single owners. */
#include "sound_bank_monitor.inc"

static unsigned ticks;
static int initialized;
static const char *failed_service;

static int reject_sound_service(const char *service)
{
    failed_service = service;
    return 0;
}

const char *recvx_sound_monitor_failure(void)
{
    return failed_service ? failed_service : "sound.monitor";
}

void recvx_sound_monitor_reset(void)
{
    ticks = 0;
    initialized = 0;
    failed_service = NULL;
}

int recvx_sound_monitor_tick(void)
{
    failed_service = NULL;
    if (!sys || !sys->memp)
        return reject_sound_service("sound.owner");
    /* bhSysCallSndMonitor is a persistent service task.  Its initial
     * bhFirstGameStart state has an empty bank queue, but after a room change
     * it continues to run while the new room's host-owned transfer advances.
     * Restricting this boundary to stage0/room0 made the first real room
     * transition look like an unimplemented sound-bank request even though
     * the room and bank owners were already published. */
    if (!initialized)
    {
        initialized = 1;
        fprintf(stderr, "Sound monitor initialized: stage=%u room=%u player=%u "
                "bank_queue=service-task server=pending\n",
                (unsigned)(uint8_t)sys->stg_no, (unsigned)(uint8_t)sys->rom_no,
                (unsigned)(uint8_t)sys->ply_id);
    }
    if ((sys->sdm_flg & 1u) && sys->sdm_mode != 0u && sys->sdm_mode != 1u &&
        sys->sdm_mode != 2u && sys->sdm_mode != 3u && sys->sdm_mode != 4u &&
        sys->sdm_mode != 5u && sys->sdm_mode != 10u) return reject_sound_service("sound.mode");
    if (recvx_monitor_sound_bank_pending() < 0) return reject_sound_service("sound.bank.pending");
    if (!source_sound_bank_monitor()) return reject_sound_service("sound.bank.transfer");
    if (!recvx_monitor_sound_camera_tick()) return reject_sound_service("sound.camera");
    /* Original ExecSoundSystemMonitor: source flag completion before managers,
     * independent of scene-ready and frame-tail fade/clock advancement. */
    if (recvx_adx_runtime_monitor()) return reject_sound_service("sound.adx");
    /* Native room attachment spans scans without a published camera/ATR.
     * Keep bank/SHOT transport running, but do not consume scene requests
     * until their shared room owner is published. Departure phase7 still
     * services the old published room; command3 owns the eventual reset. */
    if (recvx_monitor_room_ready())
    {
        if (recvx_game_sound_tick_enemy()) return reject_sound_service("sound.enemy");
        if (recvx_game_sound_tick_object()) return reject_sound_service("sound.object");
    }
    if (recvx_system_sound_tick_shot()) {
        failed_service = "sound.shot";
        return recvx_game_sound_object_tick_result(0);
    }
    ++ticks;
    /* ExecSoundSynchProgram belongs to the frame-tail VsyncFunc, not this
     * task. In particular, masking task21 must not freeze MIDI controls. */
    return recvx_game_sound_object_tick_result(1);
}

unsigned recvx_sound_monitor_ticks(void)
{
    return ticks;
}
