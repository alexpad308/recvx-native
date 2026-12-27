#ifndef RECVX_SOUND_TIMER_H
#define RECVX_SOUND_TIMER_H
#include "host/disc/disc.h"
#include "versions/ps2/content/sound_clock.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Exact local source profile: TSNDDRV + IOPRP213/TIMEMANI. This binds the
 * configured interrupt period, not an IOP allocation, worker wakeup or synth.
 * Unknown versions are REQUIRED; malformed sizes are INVALID. Both APIs
 * preserve output on failure. Original modules are never executed by runtime. */
int recvx_sound_timer_profile(const void *image, size_t image_size,
    const void *driver, size_t driver_size, RecvxSoundClock *output);
int recvx_sound_timer_load(RecvxDisc *disc, RecvxSoundClock *output);

#ifdef __cplusplus
}
#endif
#endif
