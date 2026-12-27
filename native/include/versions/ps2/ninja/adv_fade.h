#pragma once
#include "adv_types.h"
#include "versions/ps2/ninja/title_draw.h"
#ifdef __cplusplus
extern "C"
{
#endif
    /* Native runtime layout; pointer fields grow on x64. Never cast disc data
     * to this structure. Callers must constrain type 0..3 and rates 0..1. */
    extern ADV_WORK AdvWork;
    float GetSamurai(int time);
    void RequestAdvFade(int type, float speed);
    int CheckAdvFade(void);
    void AdvDrawFadePolygon(int type, float rate, unsigned int color);
    void ExecuteAdvFadeEx(int type);
    void ExecuteAdvFade(void);
    void StopAdvScreenSaver(int flag);
    void ExecuteAdvScreenSaver(void);
#ifdef __cplusplus
}
#endif
