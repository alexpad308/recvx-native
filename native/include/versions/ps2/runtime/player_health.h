#pragma once

/* Values 0 and 1 also preserve the original boolean setting. */
typedef enum RecvxHpProtection {
    RECVX_HP_OFF, RECVX_HP_FULL, RECVX_HP_CAUTION, RECVX_HP_ONE
} RecvxHpProtection;

enum { RECVX_HP_ORANGE_MIN = 30, RECVX_POISON_MASK = 0x280000 };

static inline int recvx_player_max_hp(int game_mode)
{
    return game_mode == 2 ? 320 : 160;
}

#ifdef __cplusplus
extern "C" {
#endif
int recvx_actor_player_protected(void);
int recvx_actor_player_full_hp(void);
int recvx_actor_player_health(int hp, int game_mode);
int recvx_actor_player_damage_hp(int before, int after, int game_mode);
#ifdef __cplusplus
}
#endif
