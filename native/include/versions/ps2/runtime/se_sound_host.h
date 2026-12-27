#pragma once
#include "game_sound_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* These source structures contain no pointers. The output voices and port
 * registrations are owned separately by system_sound.cpp, never by disk data. */
extern EnemySlot EnemySlotInfo[6];
extern SDS_INFO SeInfo[20];
extern short DefEne[6];
void StopSe(unsigned int slot);
void SetFxLevelSe(unsigned int slot, char level);
int StopEnemySe(int slot);
void RequestSeFadeFunction(int slot, int function, short timer);
int AllStopEnemySe(void);

#ifdef __cplusplus
}
#endif
