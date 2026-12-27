#include "versions/ps2/ninja/title_draw.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(sizeof(QUAD) == 32, "Original shadow copies exactly 32 bytes");
_Static_assert(offsetof(QUAD, u1) == 16, "Original QUAD UV offset");

static RecvxTitleFrame *active;
static uint32_t texture_widths[2], texture_heights[2];
static int filter;

static void fail(const char *message)
{
    if (!active)
    {
        fprintf(stderr, "Title capture required: %s\n", message);
        exit(78);
    }
    if (!active->error)
        active->error = message;
}

/* Required implementation: resolve dimensions through a private host registry,
 * never through PS2 NJS_TEXNAME.texaddr (a 32-bit pointer carrier). */
void SetQuadUv2Ex(float u, float v, float w, float h, unsigned list, unsigned tex, QUAD *q)
{
    if (!active || list != 0 || tex >= 2 || !q)
    {
        fail("Unregistered Title texture/list or missing capture");
        return;
    }
    q->u1 = u / (float)texture_widths[tex];
    q->v1 = v / (float)texture_heights[tex];
    q->u2 = (u + (w - 1.0f)) / (float)texture_widths[tex];
    q->v2 = (v + (h - 1.0f)) / (float)texture_heights[tex];
}

/* Diagnostic implementation: store requested state. Ps2TexLoad hardcodes linear
 * in the pinned source; renderer mapping must be established separately. */
void njTextureFilterMode(int mode)
{
    if (!active || (mode != 0 && mode != 1))
    {
        fail("Unsupported Title filter request");
        return;
    }
    filter = mode;
}

/* Diagnostic boundary replacing the original TIM2 ClutChange pointer mutation
 * and Ninja submission. No fake TIM2 runtime struct or GS no-op is installed.
 * Consuming these commands as pixels requires a separate verified renderer. */
void AdvEasyDrawTexture(int tex, unsigned color, QUAD *q, float z, int transparent)
{
    if (!active || !q || tex < 0 || tex >= 2 || !isfinite(z) || z < 0 ||
        (transparent != 0 && transparent != 1))
    {
        fail("Unsupported Title draw state");
        return;
    }
    float coordinates[8];
    memcpy(coordinates, q, sizeof(coordinates));
    for (unsigned i = 0; i < 8; ++i)
        if (!isfinite(coordinates[i]))
        {
            fail("Non-finite Title coordinate");
            return;
        }
    if (active->count >= RECVX_TITLE_MAX_COMMANDS)
    {
        fail("Title command capacity exhausted");
        return;
    }
    RecvxTitleCommand *command = &active->commands[active->count++];
    command->quad = *q;
    command->color = color;
    command->z = z;
    command->texture = (unsigned)tex;
    command->transparent = transparent;
    command->requested_filter = filter;
    command->solid = 0;
}

/* Required native draw implementation at Ninja intent boundary. Only a uniform
 * axis-aligned four-vertex strip is supported; other polygons fail visibly. */
void njDrawPolygon(NJS_POLYGON_VTX *p, int count, int transparent)
{
    if (!active || !p || count != 4 || transparent != 1)
    {
        fail("Only transparent uniform four-vertex strips are supported");
        return;
    }
    for (unsigned i = 0; i < 4; ++i)
        if (!isfinite(p[i].x) || !isfinite(p[i].y) || !isfinite(p[i].z) ||
            p[i].x != floorf(p[i].x) || p[i].y != floorf(p[i].y) || fabsf(p[i].x) > 2047 ||
            fabsf(p[i].y) > 2047 || p[i].z != p[0].z || p[i].col != p[0].col || p[i].z < 0 ||
            p[i].z > 2)
        {
            fail("Unsupported solid strip coordinates/color/depth");
            return;
        }
    if (p[0].x != p[1].x || p[2].x != p[3].x || p[0].y != p[2].y || p[1].y != p[3].y ||
        p[2].x <= p[0].x || p[1].y <= p[0].y || active->count >= RECVX_TITLE_MAX_COMMANDS)
    {
        fail("Non-rectangular strip or command capacity exceeded");
        return;
    }
    RecvxTitleCommand *c = &active->commands[active->count++];
    memset(c, 0, sizeof(*c));
    c->quad.x1 = p[0].x;
    c->quad.y1 = p[0].y;
    c->quad.x2 = p[3].x;
    c->quad.y2 = p[3].y;
    c->color = p[0].col;
    c->z = p[0].z;
    c->transparent = c->solid = 1;
}

int recvx_title_begin(RecvxTitleFrame *frame, const uint32_t widths[2], const uint32_t heights[2])
{
    if (!frame)
        return 0;
    if (active)
    {
        fail("Title capture reentry");
        return 0;
    }
    memset(frame, 0, sizeof(*frame));
    if (!widths || !heights || widths[0] != 1024 || heights[0] != 512 || widths[1] != 512 ||
        heights[1] != 512)
    {
        frame->error = "Only known Title dimensions and alpha range are supported";
        return 0;
    }
    memcpy(texture_widths, widths, sizeof(texture_widths));
    memcpy(texture_heights, heights, sizeof(texture_heights));
    memset(Qtex, 0, sizeof(Qtex));
    filter = 0;
    active = frame;
    return 1;
}

int recvx_title_end(void)
{
    if (!active)
        return 0;
    const int ok = active->error == NULL;
    active = NULL;
    return ok;
}

int recvx_title_capture(RecvxTitleFrame *frame, const uint32_t widths[2], const uint32_t heights[2],
                        float fade)
{
    if (!recvx_title_begin(frame, widths, heights))
        return 0;
    if (!isfinite(fade) || fade < 0 || fade > 255)
        fail("Invalid Title fade alpha");
    else
        DisplayPressStartPlate(fade);
    return recvx_title_end();
}
