#ifndef RECVX_WEAPON_FIRE_H
#define RECVX_WEAPON_FIRE_H
#include "versions/ps2/runtime/room_resource.h"
#include "versions/ps2/runtime/gun_spark.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct RecvxWeaponFireState RecvxWeaponFireState;
struct RecvxPlayerResource;
/* Call-scoped source matrix borrow. Return 0, -1 REQUIRED or -2 INVALID;
 * never unwind across the emitter's resource owner. No pointer is retained. */
typedef int (*RecvxWeaponEmitterMatrix)(void *context,unsigned node,const float **matrix);
/* bhControlObjItm type6 continuous pose/event-light owner. */
int recvx_room_spotlights_tick(RecvxRoomRuntimeView *room, uint32_t callback_flags,
    int sleep_count, const float camera_position[3]);
/* Controller-only production pass; the caller owns the ordered model tail. */
int recvx_room_spotlight_controllers_tick(RecvxRoomRuntimeView *room, uint32_t callback_flags,
    int sleep_count, const float camera_position[3]);
int recvx_room_spotlight_controller_index(RecvxRoomRuntimeView *room,uint32_t callback_flags,
    int sleep_count,const float camera_position[3],unsigned index);
/* Original item aspd pulse; caller owns the sp_flg/cb_flg control gates. */
int recvx_room_item_highlights_tick(RecvxRoomRuntimeView *room,uint32_t *random_state);
/* Per-draw replacement for Ninja multi-light slot1, never a room light. */
int recvx_room_item_highlight_light(const RecvxRoomEntityState *item,
    float direction[3],float rgb[3]);
RecvxWeaponFireState *recvx_weapon_fire_create(void);
void recvx_weapon_fire_destroy(RecvxWeaponFireState *state);
size_t recvx_weapon_effect_image_size(void);
int recvx_weapon_effect_image(RecvxWeaponFireState *state,void *image,size_t bytes,int operation);
/* Source-table lookup; a zero sound is an authored absence. */
int recvx_weapon_fire_sound(unsigned weapon, unsigned *sound);
/* Original bhSetGunFire acceptance: evidenced event weapons4/7/8/21/22.
 * Other nonempty effect families remain required; no generic flash fallback.
 * Callers stop on failure: original accepted prefixes are not rolled back. */
int recvx_weapon_fire_submit(RecvxWeaponFireState *state, RecvxEffectInstancePool *pool,
    RecvxRoomRuntimeView *room, RecvxGunSparkPool *sparks, uint64_t generation,
    uint32_t system_state_flags, unsigned camera_cut, unsigned enemy_slot,
    unsigned node, unsigned weapon, unsigned hand, int32_t angle,
    const float node_matrix[16]);
/* Player sentinel is UINT32_MAX. Feedback and RNG remain host services;
 * the original emitter determines whether and when they are requested. */
int recvx_weapon_fire_submit_ex(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    RecvxRoomRuntimeView *room,RecvxGunSparkPool *sparks,uint64_t generation,
    uint32_t system_state_flags,unsigned camera_cut,unsigned enemy_slot,
    unsigned node,unsigned weapon,unsigned hand,int32_t angle,const float node_matrix[16],
    unsigned player_id, int32_t body_yaw, int (*vibration)(void *,unsigned,unsigned),void *context,uint32_t *random_state);
int recvx_weapon_casing_submit(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    uint64_t generation,unsigned enemy,unsigned node,unsigned weapon,unsigned hand,int32_t angle,
    const float node_matrix[16],const float root_matrix[16]);
/* Production source player path resolves each original matrix operand lazily.
 * Explicit snapshot submission APIs above retain their independent contract. */
int recvx_weapon_emitter_submit(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    RecvxRoomRuntimeView *room,RecvxGunSparkPool *sparks,uint64_t generation,
    uint32_t system_state_flags,unsigned camera_cut,unsigned node,unsigned weapon,unsigned hand,
    int32_t angle,int casing,RecvxWeaponEmitterMatrix matrix,void *matrix_context,
    unsigned player_id, int32_t body_yaw, int (*vibration)(void *,unsigned,unsigned),void *context,uint32_t *random_state);
typedef int (*RecvxWeaponCaseSound)(void *context,unsigned number,const float position[3]);
/* bhDeleteYakkyou: retire active id0/id7 only, preserving the casing cursor.
 * Shared instance flags/ids are borrowed; only source-cleared flags publish. */
int recvx_weapon_casings_clear(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    uint64_t generation);
/* A single reached ID0 retirement in the original reload scan. */
int recvx_weapon_retire_reload_casing(RecvxWeaponFireState *state, RecvxEffectInstancePool *pool,
    uint64_t generation, unsigned slot);
/* bhClrEff_YT already cleared the parent flag. Retire its expansion at
 * the original write point before any other owner can allocate the slot. */
int recvx_weapon_clear_effect_expansion(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    uint64_t generation,unsigned slot);
/* Return original pool slot/-1 exhausted, -2 malformed/unsupported. */
/* bhActionWeapon's unlinked id2/type9/model1 allocation; no controller tick. */
int recvx_weapon_action_submit(RecvxWeaponFireState *state, RecvxEffectInstancePool *pool,
    uint64_t generation, const RecvxEffectSpawn *request);
int recvx_weapon_impact_submit(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    uint64_t generation,const RecvxEffectSpawn *request,const float offset[3],int node);
/* bhHEffectSet -> bhSetEffectEvt, source effect113/types0..2.
 * The original emitter/children own continuous control and retirement. */
int recvx_weapon_event_effect(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    uint64_t generation,unsigned id,unsigned type,const float position[3],const float offset[3],
    int32_t angle_x,int32_t angle_y);
/* Original visual explosion producer and its complete 23/24/25 consumers.
 * Allocation exhaustion keeps the original accepted prefix and RNG writes.
 * This does not substitute for bhSetExplosion's light/sound/damage owners. */
int recvx_weapon_explosion_submit(RecvxWeaponFireState *state,RecvxEffectInstancePool *pool,
    uint64_t generation,const float position[3],const float camera_direction[3],uint32_t *random_state);
int recvx_weapon_fire_tick(RecvxWeaponFireState *state, RecvxEffectInstancePool *pool,
    const RecvxRoomRuntimeView *room, uint64_t generation, uint32_t special_flags,
    uint32_t effect_flags, uint32_t *random_state,
    const RecvxRoomObjectWork *player_work, unsigned player_count,
    const struct RecvxPlayerResource *appearance,uint32_t system_flags,
    uint32_t game_flags,uint32_t callback_flags,unsigned stage,unsigned room_number,const float camera_direction[3],
    const int32_t *effect_slow,RecvxWeaponCaseSound sound,
    int (*weapon_sound)(void *,unsigned,unsigned,const float[3]),
    uint32_t *(*hand_node_flags)(void *,unsigned),void *sound_context);
unsigned recvx_weapon_fire_draws(const RecvxWeaponFireState *state,
    RecvxEffect3DDraw *draws, unsigned capacity);
#ifdef __cplusplus
}
#endif
#endif
