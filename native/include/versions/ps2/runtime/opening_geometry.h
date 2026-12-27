#pragma once
#include "versions/ps2/ninja/title_draw.h"
typedef struct NJS_CNK_OBJECT NJS_CNK_OBJECT;
typedef struct NJS_TEXLIST NJS_TEXLIST;
#ifndef RECVX_NJS_POINT3_DEFINED
#define RECVX_NJS_POINT3_DEFINED
typedef struct { float x, y, z; } NJS_POINT3;
#endif
#ifndef RECVX_NJS_SPHERE_DEFINED
#define RECVX_NJS_SPHERE_DEFINED
typedef struct { NJS_POINT3 c; float r; } NJS_SPHERE;
#endif
#ifndef RECVX_NJS_TEXTURE_VTX_DEFINED
#define RECVX_NJS_TEXTURE_VTX_DEFINED
typedef struct { float x, y, z, u, v; uint32_t col; } NJS_TEXTURE_VTX;
#endif
typedef struct
{
    float dist, w, h, cx, cy;
} NJS_SCREEN;
typedef float NJS_MATRIX[16];
typedef float Float;
typedef uint32_t Uint32;
