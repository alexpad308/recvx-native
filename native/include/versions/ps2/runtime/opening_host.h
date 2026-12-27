#pragma once
#include "versions/ps2/runtime/title_state_host.h"
#include "opening_types.h"
#include "versions/ps2/runtime/opening.h"
extern unsigned char *keepmem;
extern float BHD_ASPECT_X, BHD_ASPECT_Y;
extern NJS_SCREEN _nj_screen_;
extern NJS_MATRIX NaViewScreenMatrix;
extern CAM_WORK cam;
extern NJS_MATRIX cmmat[2];
void bhInitCamera(void);
extern float fNaViwAspectW, fNaViwAspectH, fNaViwOffsetX, fNaViwOffsetY;
extern float fNaViwHalfW, fNaViwHalfH, ClipDispW, ClipDispH;
void bhFirstGameStart(void);
void bhInitObjItm(void);
void TypewriterKeepMemory(void);
void InitGameSoundSystem(void);
void recvx_opening_sound_initialize(void);
void npSetMemory(unsigned char *destination, unsigned int bytes, char value);
void njWaitVSync(void);
void njSetPaletteMode(Uint32 mode);
void njSetScreen(NJS_SCREEN *screen);
void njSetAspect(Float x, Float y);
void njViewScreenMatrix(NJS_MATRIX *matrix);
void njUnitMatrix(NJS_MATRIX *matrix);
void Ps2CalcScreenCone(void);
void vu1SetScreenProjection(float distance);
void vu1SetScreenOffset(float x, float y);
void vu1SetScreenAspect(float x, float y);

/* Original Ninja clip owner; VU fields below are derived backend registers. */
extern float fNaViwClipNear, fNaViwClipFar, _fNaViwClipNear, _fNaViwClipFar;
extern float Ps2_zbuff_a, Ps2_zbuff_b;
extern float fVu1NearClip, fVu1FarClip, fVu1InvNearClip;
void njClipZ(Float near_z, Float far_z);
void CalcPs2ZbuffAB(void);
void vu1SetNearFarClip(float near_z, float far_z);
