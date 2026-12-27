/* Isolated services for the complete pinned njDrawTextureH/SubH producers. */
#include "versions/ps2/runtime/screen_draw_host.h"
#include <math.h>
#include <setjmp.h>
#include <string.h>

typedef RecvxScreenVertex NJS_TEXTUREH_VTX;
typedef struct ScreenDrawContext {
    jmp_buf escape;
    const RecvxScreenDrawServices *services;
    void *service_context;
    RecvxScreenDrawPacket *packet;
    const char *reason;
} ScreenDrawContext;

_Static_assert(sizeof(float) == 4 && sizeof(uint32_t) == 4 && sizeof(int) == 4,
    "Source H scalar/packet widths");
_Static_assert(sizeof(RecvxScreenDrawPacketVertex) == 48,
    "Source H three four-word vectors");

__declspec(noreturn) static void screen_draw_refuse(ScreenDrawContext *ctx,
    const char *reason)
{
    ctx->reason = reason;
    longjmp(ctx->escape, 1);
}

static float screen_draw_scalar(ScreenDrawContext *ctx, float value,
    const char *reason)
{
    if (!isfinite(value)) screen_draw_refuse(ctx, reason);
    return value;
}

static void screen_draw_store_word(float *destination, uint32_t value)
{
    memcpy(destination, &value, sizeof(value));
}

static void screen_draw_fog(ScreenDrawContext *ctx, uint32_t red,
    uint32_t green, uint32_t blue)
{
    if (!ctx->services || !ctx->services->set_fog_rgb ||
        ctx->services->set_fog_rgb(ctx->service_context, red, green, blue))
        screen_draw_refuse(ctx, "screen.h.fog-color-owner");
    ctx->packet->fog_rgb = (red << 16) | (green << 8) | blue;
    ctx->packet->fog_set = 1;
}

static void screen_draw_texture(ScreenDrawContext *ctx, uint32_t global_index)
{
    if (!ctx->services || !ctx->services->load_global_index ||
        ctx->services->load_global_index(ctx->service_context, global_index))
        screen_draw_refuse(ctx, "screen.h.global-index-owner");
    ctx->packet->global_index = global_index;
    ctx->packet->texture_accepted = 1;
}

static void screen_draw_restore(ScreenDrawContext *ctx)
{
    if (!ctx->services || !ctx->services->restore_fog ||
        ctx->services->restore_fog(ctx->service_context))
        screen_draw_refuse(ctx, "screen.h.fog-restore-owner");
    ctx->packet->fog_restored = 1;
}

static void screen_draw_emit(ScreenDrawContext *ctx, uint64_t primitive,
    float packet[][4], int count)
{
    if (!ctx->packet->fog_set || !ctx->packet->texture_accepted ||
        ctx->packet->emitted || count < 1 || count > 32 ||
        (primitive != UINT64_C(0x3E000000000000) &&
         primitive != UINT64_C(0x1E000000000000)))
        screen_draw_refuse(ctx, "screen.h.primitive-contract");
    for (unsigned i = 0; i < (unsigned)count; ++i) {
        RecvxScreenDrawPacketVertex *vertex = &ctx->packet->vertices[i];
        memcpy(vertex->stq, packet[i * 3u], sizeof(vertex->stq));
        memcpy(vertex->rgba, packet[i * 3u + 1u], sizeof(vertex->rgba));
        memcpy(vertex->xyzf, packet[i * 3u + 2u], sizeof(vertex->xyzf));
    }
    ctx->packet->primitive = primitive;
    ctx->packet->count = (unsigned)count;
    ctx->packet->emitted = 1;
    if (!ctx->services || !ctx->services->emit_packet ||
        ctx->services->emit_packet(ctx->service_context, ctx->packet))
        screen_draw_refuse(ctx, "screen.h.primitive-consumer-owner");
}

#define Ps2SetFogColorSys(r,g,b) screen_draw_fog(ctx,(r),(g),(b))
#define Ps2GlobalIndexTexLoad(index) screen_draw_texture(ctx,(uint32_t)(index))
#define Ps2AddPrim2D(primitive,packet,count) screen_draw_emit(ctx,(primitive),(packet),(count))
#define Ps2SetFogColor() screen_draw_restore(ctx)
#define njDrawTextureSubH(polygon,count,flag) source_njDrawTextureSubH(ctx,(polygon),(count),(flag))
#include "screen_draw_source.c"
#undef njDrawTextureSubH
#undef Ps2SetFogColor
#undef Ps2AddPrim2D
#undef Ps2GlobalIndexTexLoad
#undef Ps2SetFogColorSys

/* The changed context lives in the upper caller. After longjmp this function
 * reads only its unchanged pointer; no changed automatic aggregate is read. */
static int screen_draw_execute(ScreenDrawContext *ctx,
    const RecvxScreenVertex *polygon, int count, int texture, int flag)
{
    if (setjmp(ctx->escape)) return -2;
    source_njDrawTextureH(ctx, polygon, count, texture, flag);
    return 0;
}

int recvx_screen_draw_source(const RecvxScreenVertex *polygon, int count,
    int texture, int flag, const RecvxScreenDrawServices *services, void *context,
    RecvxScreenDrawPacket *packet, const char **reason)
{
    if (reason) *reason = NULL;
    if (!packet) {
        if (reason) *reason = "screen.h.output-contract";
        return -1;
    }
    memset(packet, 0, sizeof(*packet));
    if (!polygon || count < 1 || count > 32 || (flag != 0 && flag != 1)) {
        if (reason) *reason = "screen.h.input-contract";
        return -1;
    }
    ScreenDrawContext draw;
    memset(&draw, 0, sizeof(draw));
    draw.services = services;
    draw.service_context = context;
    draw.packet = packet;
    const int result = screen_draw_execute(&draw, polygon, count, texture, flag);
    if (reason) *reason = draw.reason;
    return result;
}
