#pragma once
#include "host/disc/disc.h"
#ifdef __cplusplus
extern "C"
{
#endif
    int recvx_title_media_open(RecvxDisc *disc);
    void recvx_title_media_close(void);
    // Resolve the optional plate synchronously at PlayAdx, even when Title
    // uploads or retires art in the same tick. Never lend bytes to the device.
    typedef const unsigned char *(*RecvxTitleVoiceSource)(const void *owner, size_t *size);
    void recvx_title_media_plate(RecvxTitleVoiceSource resolve, const void *owner);
    int recvx_title_media_healthy(void);
    int recvx_title_media_has_voice(void);
    int recvx_title_adx_wait(void);
    void SetVolumeAdx2(int slot, int volume);
    void PlayAdx(int slot, int partition, int file);
    void StopAdx(int slot);
    void recvx_title_vibration_enable(int enabled);
    int recvx_title_vibration_enabled(void);
    void recvx_title_vibration_start(void);
    void recvx_title_vibration_tick(void);
    void recvx_title_vibration_stop(void);
    /* Read the same source pool used by event/actor/weapon and motor tick. */
    unsigned recvx_title_vibration_active(unsigned slot);
    int recvx_title_event_vibration(void *context, unsigned attribute, unsigned pattern);
    int recvx_title_actor_vibration(void *context, unsigned attribute, unsigned pattern);
    int recvx_title_weapon_vibration(void *context,unsigned attribute,unsigned pattern);
#ifdef __cplusplus
}
#endif
