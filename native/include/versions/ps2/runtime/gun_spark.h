#pragma once
#include "versions/ps2/runtime/effect_runtime.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Eff308PRM_WORK and PMB_WORK are each 0x24 PS2 bytes, pointer-free.
 * These fields are host-owned and never overlaid onto OR_WORK/free4. */
typedef struct RecvxGunSparkParameters {
    int32_t count;
    float speed, acceleration, scale;
    int32_t time;
    float angle_random, speed_random;
    int32_t time_random;
    float gravity;
} RecvxGunSparkParameters;
typedef struct RecvxGunSparkCreation {
    RecvxGunSparkParameters parameters;
    float position[3], direction[3];
    uint32_t source_color, destination_color;
    float ground_height;
    uint32_t slot;
} RecvxGunSparkCreation;
enum { RECVX_GUN_SPARK_MAX_PARTICLES = 12 };
/* Independent R08_WORK host owner. No pointers into OR_WORK/free4. */
typedef struct RecvxGunSparkWork {
    RecvxGunSparkCreation creation;
    float velocity[RECVX_GUN_SPARK_MAX_PARTICLES][3];
    float vertices[RECVX_GUN_SPARK_MAX_PARTICLES][2][3];
    uint32_t colors[RECVX_GUN_SPARK_MAX_PARTICLES][2];
    uint32_t color_add[RECVX_GUN_SPARK_MAX_PARTICLES];
    uint32_t color_sub[RECVX_GUN_SPARK_MAX_PARTICLES];
    int32_t time[RECVX_GUN_SPARK_MAX_PARTICLES];
    float wind_speed, wind_acceleration;
    uint8_t active, initialized, draw_count;
} RecvxGunSparkWork;
typedef struct RecvxGunSparkPool {
    RecvxGunSparkWork slots[RECVX_EFFECT_INSTANCE_CAPACITY];
} RecvxGunSparkPool;
/* bhEff308, including mode0 fallthrough and the source zero-timer draw gate.
 * Failure preserves workspace, instance and shared CRT state. Host trig is
 * bounded; PS2 rasterization/math parity remains unverified. */
int recvx_gun_spark_tick(RecvxGunSparkWork *work, RecvxEffectInstance *instance,
    uint32_t *random_state, float wind_strength, int32_t wind_angle);
/* Shared AllocOworkOne slot order, bhSetRapEff308 and bhSetEffGunSpark payload.
 * -1 is source allocation exhaustion, -2 malformed; both preserve pool/output.
 * Creation only: caller owns retained particle workspace, update and draw.
 * No RNG, normalization, device or render publication occurs here. */
int recvx_gun_spark_create(RecvxEffectInstancePool *pool, const float position[3],
    const float direction[3], uint32_t source_color, uint32_t destination_color,
    unsigned type, RecvxGunSparkCreation *creation);
#ifdef __cplusplus
}
#endif
