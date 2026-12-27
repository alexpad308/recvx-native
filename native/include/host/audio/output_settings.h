#pragma once
#ifdef __cplusplus
extern "C" {
#endif
/* Shared PCM device stereo/mono projection. Zero succeeds, -1 rejects.
 * Retained when no device is open and applied to every later source voice. */
int recvx_pcm_sound_mode_set(int mode);
int recvx_pcm_sound_mode(void);
/* Native process preference. Old save reads still round-trip their own mode. */
int recvx_pcm_native_output(int mono);
int recvx_pcm_scene_mute(int muted);
#ifdef __cplusplus
}
#endif
