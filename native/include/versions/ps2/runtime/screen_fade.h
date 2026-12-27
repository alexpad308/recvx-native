#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void bhSetScreenFade(unsigned int color, float ticks);
void bhControlScreenFade(void);
/* Observation only: -1 invalid, 0 invisible, 1 packed bhDrawScreenFade color.
 * Does not advance the game loop or write output on error. */
int recvx_screen_fade_color(uint32_t *argb);
int recvx_screen_fade_contracts(void);
#ifdef __cplusplus
}
#endif
