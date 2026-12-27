#ifndef RECVX_PS2_ACTOR_GRAPH_CALLBACKS_H
#define RECVX_PS2_ACTOR_GRAPH_CALLBACKS_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Immutable while a model pass consumes the current room. Positions only,
 * no borrowed animation or device resources in the game owner. */
enum { RECVX_DRAG_CAPACITY = 512 };
typedef struct RecvxDragSegment {
    float ends[2][3], side[2];
} RecvxDragSegment;
typedef struct RecvxLegCut {
    float ground[3], direction[2];
    unsigned age, active, acid;
} RecvxLegCut;
typedef struct RecvxEnemyWounds {
    RecvxLegCut legs[2]; /* knees 3, 6 */
    float last[3], last_root[2];
    unsigned tracking, dog_head, acid_head, head_age;
} RecvxEnemyWounds;

/* Returns nonzero when room-derived views accept the original clear prefix.
 * Runs inside the source room initializer and must not reenter source work. */
typedef int (*RecvxActorRoomProjection)(void *context);

/* Synchronous request operands; callbacks return nonzero on acceptance.
 * system/camera run before source entry, project_room runs after bhInitRoom
 * while the same actor source owner is entered. Never retained or serialized. */
typedef struct RecvxActorRoomInitialization {
    uint32_t *game_flags;
    RecvxActorRoomProjection system, camera, project_room;
    void *context;
} RecvxActorRoomInitialization;

/* Native live operands for complete bhInitEffect; never a PS2 SYS overlay.
 * All callbacks are synchronous and must not reenter actor source work.
 * Nonzero accepts a reached service; refusal retains prior source writes. */
struct RecvxEffectTextureOwner;
struct RecvxEffectInstancePool;
typedef int (*RecvxActorExternalEffectClear)(void *context,
    struct RecvxEffectInstancePool *pool, unsigned slot);
typedef struct RecvxActorEffectInitialization {
    struct RecvxEffectTextureOwner *textures;
    int32_t *casing_cursor, *effect_task_count;
    uint32_t *system_flags;
    unsigned char **cursor, *input;
    void *context;
    int (*model_size)(void *context, const unsigned char *data, int *size);
    int (*model_publish)(void *context, unsigned effect, const unsigned char *data, int size);
    int (*list_begin)(void *context);
    int (*register_textures)(void *context, const unsigned char *data, int32_t *count);
    int (*work_begin)(void *context, unsigned char *data, int count, const int effects[16]);
    int (*keep_work)(void *context, unsigned effect);
    int (*select_textures)(void *context);
    int (*set_bank)(void *context, unsigned slot, uint32_t bank);
    int (*read_bank)(void *context, unsigned slot, uint8_t *bank);
} RecvxActorEffectInitialization;

/* Shared by source work and the opaque room API. Keep these independent of
 * generated actor/Ninja types so every caller sees the same service contract. */
typedef int (*RecvxActorEnemySoundCheck)(void *context, unsigned enemy_number,
    int sound_number);
typedef int (*RecvxActorEnemySoundRequest)(void *context, unsigned enemy_number,
    const float position[3], int sound_number);
typedef int (*RecvxActorPlayerVoiceRequest)(void *context, unsigned sound_number);
typedef int (*RecvxActorExplosionSoundLight)(void *context,
    const float position[3]);
typedef int (*RecvxActorExplosionVisual)(void *context,
    const float position[3], const float camera_direction[3], uint32_t *random_state);
typedef int (*RecvxActorVibrationRequest)(void *context, unsigned attribute,
    unsigned pattern);

#ifdef __cplusplus
}
#endif

#endif
