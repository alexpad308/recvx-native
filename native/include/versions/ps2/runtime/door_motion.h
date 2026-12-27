#ifndef RECVX_DOOR_MOTION_H
#define RECVX_DOOR_MOTION_H
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Complete pinned door.c comparators, shared by source and host procedure paths.
 * Caller must admit compare_type in [-2,2] before any procedure mutation. */
int recvx_door_compare_float(float value_a,int compare_type,float value_b);
int recvx_door_compare_sint32(int value_a,int compare_type,int value_b);
/* Explicit adopted motion projection; no PS2 pointer/struct overlay. */
enum { RECVX_DOOR_MOTION_NODES = 51 };
typedef struct RecvxDoorMotion {
    uint32_t status;
    int32_t mode, wait, sound_wait, extra_sound_wait, speed;
    int32_t angles[RECVX_DOOR_MOTION_NODES][3];
    /* Model eval flags on the same staged door owner; no PS2 object overlay. */
    uint32_t eval_flags[RECVX_DOOR_MOTION_NODES];
    /* Original model-pointer writes as indices in this same resource owner. */
    uint32_t model_source[RECVX_DOOR_MOTION_NODES];
    float positions[RECVX_DOOR_MOTION_NODES][3], slide_speed, linkage_radius;
    int32_t slide_yaw, slide_pitch;
} RecvxDoorMotion;
/* Complete pinned DoorProc1 with checked signed arithmetic on the same owner.
   params are the 20 little-endian decoded DOORPROC1_WORK signed words.
   Returns -1 on malformed state/parameters; output is atomic on rejection. */
int recvx_door_motion_tick(const int32_t params[20], RecvxDoorMotion *state);
/* Original DoorProc7: checked selected leaf/knob indices, same frame owner. */
int recvx_door_motion7_tick(const int32_t params[20], RecvxDoorMotion *state, unsigned count);
int recvx_door_motion5_tick(const int32_t params[20], RecvxDoorMotion *state, unsigned count);
int recvx_door_motion3_tick(const int32_t params[20], RecvxDoorMotion *state, unsigned count);
/* Original DoorProc2 seven groups of base plus six rods; seven disk words. */
int recvx_door_motion2_tick(const int32_t params[20], RecvxDoorMotion *state, unsigned count);
typedef struct RecvxDoorFadeParams {
    int32_t wait0;
    uint32_t color0;
    float rate0, speed0, goal0;
    int32_t compare0, wait1;
    uint32_t color1;
    float rate1, speed1, goal1;
    int32_t compare1, wait2;
} RecvxDoorFadeParams;
typedef struct RecvxDoorFade {
    uint32_t status, color;
    int32_t mode, wait;
    float rate;
} RecvxDoorFade;
/* Original ryExcuteFade output, held by one staged door frame. Zero request
 * means source alpha-zero skipped both blending commands and polygon draw. */
typedef struct RecvxDoorFadeDraw {
    uint32_t requested,vertex_count,attribute,blend_source,blend_destination;
    float priority,points[4][2];
    uint32_t colors[4];
} RecvxDoorFadeDraw;
int recvx_door_fade_draw_prepare(uint32_t color,float rate,RecvxDoorFadeDraw *output);
/* Complete pinned FadeProc1 on the same door-local owner, with checked
 * scalar admission and atomic result publication; no SYS_WORK screen fade. */
int recvx_door_fade_tick(const RecvxDoorFadeParams *params, RecvxDoorFade *state);
typedef struct RecvxDoorViewParams {
    int32_t wait_push;
    float push[3];
    int32_t wait_pull;
    float pull[3];
    int32_t angles[3], yaw, pitch;
    float speed, acceleration, goal_z;
    int32_t compare_z, goal_yaw, speed_yaw, compare_yaw;
} RecvxDoorViewParams;
/* Explicit VIEWPROC2_WORK disk projection (0x5c); low/high stay separate.
 * The source pitxh_high spelling maps only to the decoded pitch_high field. */
typedef struct RecvxDoorView2Params {
    float pos_low[3], tgt_low[3];
    int32_t roll_low, yaw_low, pitch_low;
    float speed_low, accel_low;
    float pos_high[3], tgt_high[3];
    int32_t roll_high, yaw_high, pitch_high;
    float speed_high, accel_high;
    int32_t wait;
} RecvxDoorView2Params;

typedef struct RecvxDoorView {
    uint32_t status;
    int32_t mode, wait, angles[3], yaw, pitch;
    float position[3], speed;
} RecvxDoorView;
typedef struct RecvxDoorViewChainEntry {
    uint32_t number;
    uint32_t offset;
    uint32_t change_view;
} RecvxDoorViewChainEntry;
typedef struct RecvxDoorLightProfile {
    float ambient[3];
    uint32_t light_count;
    struct {
        uint32_t mode;
        float color[3], position[3], near_range, far_range;
    } lights[3];
} RecvxDoorLightProfile;
typedef struct RecvxDoorPuruParams {
    int32_t wait_time, loop_time, sound_number, vibration_number, vibration_wait;
} RecvxDoorPuruParams;
typedef struct RecvxDoorView4Params {
    float pos_low[3], pos_high[3];
    int32_t ang_low[3], ang_high[3];
    int32_t wait, change_view;
} RecvxDoorView4Params;
typedef struct RecvxDoorView6Params {
    float dst_pos_low[3], dst_pos_high[3];
    int32_t dst_ang_low[3], dst_ang_high[3];
    int32_t wait_pos, wait_ang;
    float pos_rate[3], ang_rate[3];
    int32_t total_time, change_view;
} RecvxDoorView6Params;
typedef struct RecvxDoorView5Params {
    float pos_low[3]; int32_t ang_low[3];
    float pos_high[3]; int32_t ang_high[3];
    int32_t wait0; float rate0, speed0, goal0; int32_t compare0;
    int32_t wait1; float rate1, speed1, goal1; int32_t compare1, change_view;
} RecvxDoorView5Params;
typedef struct RecvxDoorView3Params {
    float pos_low[3], pos_high[3];
    int32_t ang_low[3], ang_high[3];
    int32_t dst_ang_low[3], dst_ang_high[3];
    float ang_rate_low, ang_rate_high;
    int32_t yaw_low, pitch_low;
    float speed_low, accel_low;
    int32_t speed_dx_low, accel_dx_low, loop_wait_low;
    int32_t yaw_high, pitch_high;
    float speed_high, accel_high;
    int32_t speed_dx_high, accel_dx_high, loop_wait_high;
    int32_t pos_wait, ang_wait, slope_ax;
} RecvxDoorView3Params;
typedef struct RecvxDoorStaircaseState {
    uint32_t status, phase;
    int32_t view_mode;
    int32_t wait, wait_ang, total_time, loop_wait;
    float position[3], backup[3], speed, fade_rate;
    float adjust_position, adjust_angle, adjust_position_add, adjust_angle_add;
    int32_t angles[3], yaw, pitch, angle_speed;
} RecvxDoorStaircaseState;
/* Original ViewProc1 with an explicit scalar owner and Ninja movement seam. */
int recvx_door_view_tick(const RecvxDoorViewParams *params, RecvxDoorView *state);
/* Original ViewProc2, sharing the accepted view owner with checked look-at. */
int recvx_door_view2_tick(const RecvxDoorView2Params *params, RecvxDoorView *state);
/* Source BgmSet masks and sentinel, owned with the accepted door frame. */
typedef struct RecvxDoorSoundTiming {
    int32_t flags[11];
} RecvxDoorSoundTiming;
/* Original lgt_mode plus captured Ninja light values. Enabled point slots
 * persist until the door owner retires; a shorter profile does not clear them. */
typedef struct RecvxDoorLight {
    int32_t mode;
    uint32_t enabled_mask;
    float ambient[3];
    struct {
        float position[3], color[3], near_squared, far_squared;
    } points[3];
} RecvxDoorLight;
/* Original negative njClipZ inputs, fixed once at bhSetDoor setup. */
typedef struct RecvxDoorClip {
    float near_z,far_z;
} RecvxDoorClip;
/* sdfunc.c SoundAfsPatDef MRY entry -> MountSoundAfs sys->dor_partid. */
enum { RECVX_DOOR_MRY_PARTITION = 5 };
typedef struct RecvxDoorProcedures {
    uint32_t status;
    RecvxDoorClip clip;
    int32_t time;
    RecvxDoorSoundTiming sound_timing;
    RecvxDoorLight light;
    RecvxDoorFade fade;
    RecvxDoorView view;
    RecvxDoorMotion door;
    RecvxDoorStaircaseState staircase;
    struct {
        int32_t mode,puru_reg,puru_tim;
        uint32_t puru_mode,sound_requests,vibration_requests;
        float point_rate[3],ambient_offset[3];
    } modulation;
} RecvxDoorProcedures;
/* bhSetDoor clip-selection and attribute/status/sound ranges on a fresh
 * admitted MPAC owner. initial_view is the checked selected PMB case's view,
 * before continuous ViewProc changes. Aspect/texture/device spans remain open. */
int recvx_door_procedures_init(unsigned type,int32_t partition,unsigned initial_view,
    uint32_t attributes,unsigned object_count,RecvxDoorProcedures *state);
typedef struct RecvxDoorParameters {
    uint32_t attributes;
    RecvxDoorFadeParams fade;
    RecvxDoorViewParams view;
    RecvxDoorView2Params view2;
    int32_t door[20];
    uint32_t selected_case;
    uint32_t view_number, light_number, puru_number, door_number;
    uint32_t view_chain_count;
    RecvxDoorViewChainEntry view_chain[4];
    RecvxDoorView4Params view4;
    RecvxDoorView5Params view5;
    RecvxDoorView5Params view5_next; /* Optional second contiguous View5 record. */
    RecvxDoorView6Params view6;
    RecvxDoorView3Params view3;
    /* LIGHTPROC_WORK disk size 0x7c; LGT_WRK disk stride 0x24. */
    uint32_t light_profile_count;
    RecvxDoorLightProfile light_profiles[2];
    RecvxDoorPuruParams puru;
} RecvxDoorParameters;
/* View4/6/3, View4/5/1, View4/6/5/1, or direct View3/Light1 ladder;
 * Puru is dispatched by the shared source loop. */
int recvx_door_staircase_tick(const RecvxDoorParameters *params,
    RecvxDoorStaircaseState *state);
/* Contiguous original bhControlDoor procedural loop at source speed1.
 * Existing leaf adapters share this staged owner; failed results are not
 * published. Drawing/sound/device suffixes remain separate host boundaries. */
int recvx_door_control_pass(const RecvxDoorParameters *params,unsigned object_count,
    RecvxDoorProcedures *state);
/* Fade1/View1/Door1/Light1, View2/Door6/Light1 (parameterless Door6),
   double-door View4/5/1 with Light1,
   and staircase View3 or View4/6/3 with Light2,
   optionally Puru1. Decodes PMB bytes explicitly; output is unchanged on rejection.
   Other profiles remain required at their concrete procedure owner. */
int recvx_door_parameters_decode(const unsigned char *data, size_t size,
    uint32_t attributes, RecvxDoorParameters *output);
typedef struct RecvxDoorSoundRequest {
    uint32_t value;
    uint8_t command; /* 0=CallDoorSe list, 1=SendSoundCommand number. */
} RecvxDoorSoundRequest;
/* The sink must accept the entire ordered batch atomically. Returning nonzero
   preserves flags/timing. Source drawing occurs between immediate sound and
   timing dispatch; call this only after fallible frame publication is staged.
   entry_status is the status at bhControlDoor entry: completion raised during
   this frame must not suppress its immediate sound. This boundary does not
   implement an audio sink or advance motion. */
typedef int (*RecvxDoorSoundSink)(void *context,
    const RecvxDoorSoundRequest *requests, unsigned count);
/* Read original closing priority on isolated work. Does not consume caller
 * status/timing or submit a device request. Zero means no authored cue. */
int recvx_door_sound_close_select(uint32_t status,uint32_t *list);
void recvx_door_sound_timing_init(RecvxDoorSoundTiming *timing);
int recvx_door_sound_deliver(uint32_t entry_status, uint32_t *status, RecvxDoorSoundTiming *timing,
    RecvxDoorSoundSink sink, void *context);
#ifdef __cplusplus
}
#endif
#endif
