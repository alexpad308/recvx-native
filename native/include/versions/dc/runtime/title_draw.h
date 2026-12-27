#ifndef RECVX_DC_TITLE_DRAW_H
#define RECVX_DC_TITLE_DRAW_H

#include "host/render/textured_quad.h"

#ifdef __cplusplus
extern "C" {
#endif
/* US DisplayTitleBg / DisplayPressStartPlate: texture1 is the 512 PAL4 atlas.
 * Caller supplies the original plate alpha.
 * Source inclusive endpoints and main-before-shadow order are retained. */
int recvx_dc_title_press_draw(uint32_t atlas_width, uint32_t atlas_height,
    uint8_t alpha, RecvxTexturedQuadBatch *batch);
/* DisplayTitleBg copyright passes retained while mode17 hides menu plates. */
int recvx_dc_title_copyright_draw(uint32_t atlas_width, uint32_t atlas_height,
    RecvxTexturedQuadBatch *batch);
/* DisplayGameModePlate ordinary (AdvWork+0x96 == 0) three-row layout:
 * LoadGame/NewGame/Option. fade_visible1 applies plate/flash alpha;0 forces
 * main alpha255, retaining shadow alpha. State/unlock/card owners are separate. */
int recvx_dc_title_menu_draw(uint32_t atlas_width, uint32_t atlas_height,
    uint32_t cursor, uint8_t alpha, uint32_t selected_rgb, int32_t flash_offset, uint8_t fade_visible,
    RecvxTexturedQuadBatch *batch);
/* DisplayNewGamePlate: Normal/Easy/VeryEasy plus MODE SELECT. Explicit
 * alpha/selected RGB/flash/visibility operands; entry context is separate. */
int recvx_dc_title_difficulty_draw(uint32_t atlas_width, uint32_t atlas_height,
    uint32_t cursor, uint8_t alpha, uint32_t selected_rgb, int32_t flash_offset, uint8_t fade_visible,
    RecvxTexturedQuadBatch *batch);
/* AdvDrawFadePolygon mode3/default black: original -2..642/-2..482 extent
 * and FTRC(fade*256)&255 alpha. Texture0 must be an opaque white host texel. */
int recvx_dc_title_confirm_fade_draw(float fade, RecvxTexturedQuadBatch *batch);
/* Mode17 FlashCount is white at depth0.9, below fade depth0.98. Draw before
 * subtracting3 from the source count. Texture0 is an opaque host white texel. */
int recvx_dc_title_confirm_transition_draw(float fade, float flash_count,
    RecvxTexturedQuadBatch *batch);
#ifdef __cplusplus
}
#endif
#endif
