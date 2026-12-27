#pragma once
#include "versions/ps2/runtime/typewriter_menu.h"
#include "versions/ps2/runtime/inventory_resource.h"
#include "versions/ps2/runtime/message_runtime.h"
#include "host/disc/disc.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct RecvxTypewriterScreen RecvxTypewriterScreen;
typedef struct RecvxTypewriterQuad {
    float x, y, width, height, u0, v0, u1, v1;
    uint32_t color;
    int texture; /* -1 is a solid rectangle; 0..2 are ITEM[144] pages. */
} RecvxTypewriterQuad;
typedef struct RecvxTypewriterTriangle {
    float x, y, width, height;
    uint32_t color;
    uint8_t down;
} RecvxTypewriterTriangle;
typedef struct RecvxTypewriterDraw {
    RecvxMessageDrawList text;
    /* CountDisplay submits fixed28x28 markers outside bhFontScaleSet. */
    uint8_t unscaled[RECVX_MESSAGE_MAX_GLYPHS];
    float font_scale;
    unsigned count;
    RecvxTypewriterQuad quads[12];
    unsigned triangle_count;
    RecvxTypewriterTriangle triangles[2];
} RecvxTypewriterDraw;
/* Concrete TypeWriterTextureInit owner. Reads source resources into independent
 * host allocations; Opening's arena rewind cannot invalidate this modal. */
int recvx_typewriter_screen_create(RecvxDisc *disc, RecvxTypewriterScreen **screen);
void recvx_typewriter_screen_destroy(RecvxTypewriterScreen *screen);
const RecvxInventoryResource *recvx_typewriter_screen_background(const RecvxTypewriterScreen *screen);
const RecvxModelTexture *recvx_typewriter_screen_font(const RecvxTypewriterScreen *screen, unsigned index);
int recvx_typewriter_screen_draw(const RecvxTypewriterScreen *screen,
    const RecvxTypewriterMenu *menu, RecvxTypewriterDraw *draw);
#ifdef __cplusplus
}
#endif
