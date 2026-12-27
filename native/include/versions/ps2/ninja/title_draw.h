#ifndef RECVX_TITLE_DRAW_H
#define RECVX_TITLE_DRAW_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C"
{
#endif
    /* Original pointer-free QUAD layout: 8 floats, 32 bytes. */
    typedef struct QUAD
    {
        float x1, y1, x2, y2, u1, v1, u2, v2;
    } QUAD;
    typedef struct RecvxTitleCommand
    {
        QUAD quad;
        uint32_t color;
        float z;
        unsigned texture;
        int transparent;
        /* Recorded Ninja request, NOT proof of the effective GS sampler. */
        int requested_filter;
        /* 0: textured Title sprite; 1: uniform untextured rectangle strip. */
        int solid;
    } RecvxTitleCommand;
    enum
    {
        RECVX_TITLE_MAX_COMMANDS = 32
    };
    typedef struct RecvxTitleFrame
    {
        RecvxTitleCommand commands[RECVX_TITLE_MAX_COMMANDS];
        size_t count;
        const char *error;
    } RecvxTitleFrame;

    /* Isolated command capture, not the full Ninja runtime. Single thread only.
     * Only registered Title texture dimensions and finite alpha 0..255 accepted.
     * No GS execution occurs here. Commands retain original submission order.
     * Returns zero with an explicit error on unsupported state or reentry. */
    int recvx_title_capture(RecvxTitleFrame *frame, const uint32_t widths[2],
                            const uint32_t heights[2], float fade);
    int recvx_title_begin(RecvxTitleFrame *frame, const uint32_t widths[2],
                          const uint32_t heights[2]);
    int recvx_title_end(void);
#ifndef RECVX_NJS_POLYGON_VTX_DEFINED
#define RECVX_NJS_POLYGON_VTX_DEFINED
    typedef struct NJS_POLYGON_VTX
    {
        float x, y, z;
        uint32_t col;
    } NJS_POLYGON_VTX;
#endif
    void njDrawPolygon(NJS_POLYGON_VTX *vertices, int count, int transparent);
    extern QUAD Qtex[16];
    void DisplayTitleBg(void);
    void DisplayPressStartPlate(float fade);
    void SetQuadPos(float x, float y, float w, float h, QUAD *q);
    void SetQuadUv2(float u, float v, float w, float h, unsigned tex, QUAD *q);
    void SetQuadUv2Ex(float u, float v, float w, float h, unsigned list, unsigned tex, QUAD *q);
    void AdvEasyDrawTexture(int tex, unsigned color, QUAD *q, float z, int transparent);
    void AdvEasyDrawTextureS(int tex, unsigned color, QUAD *q, float z, int transparent,
                             unsigned shadow_alpha);
    void AdvDwawOnePictureEx(int tex, unsigned color);
    void njTextureFilterMode(int mode);
#ifdef __cplusplus
}
#endif
#endif
