#ifndef RECVX_PS2_ACTOR_GRAPH_H
#define RECVX_PS2_ACTOR_GRAPH_H

/* Production-owned original actor graph host surface (PS2 version layer).
 * Graduated from validation on 2026-10-20 with unchanged API; the validation
 * header is a compatibility shim. Never overlay disc data onto these native
 * structures. Generated original bodies include this header through the
 * RECVX_ACTOR_SOURCE_HOST computed include. */
#include "actor_source_types.h"
#include "versions/ps2/runtime/player_resource.h"
#include "versions/ps2/runtime/player_health.h"
#include "versions/ps2/runtime/actor_graph_callbacks.h"
#include <limits.h>
#include <setjmp.h>
#include <stddef.h>
#include <stdbool.h>

/* The generated actor family is linked into production targets alongside
 * opening/game-pad source families.  Keep its private Ninja/memory helpers
 * out of the process-wide namespace; the generated bodies continue to use
 * their source names through these translation-unit-local aliases. */
#define npSetMemory recvx_actor_npSetMemory
#define njSin recvx_actor_njSin
#define njUnitMatrix recvx_actor_njUnitMatrix
#define njMultiMatrix recvx_actor_njMultiMatrix

typedef int (*RecvxActorSourceService)(void *context, BH_PWORK *actor);
struct RecvxEffectSpawn;
typedef struct RecvxActorSourceRef {
    uint64_t room_generation, slot_generation;
    unsigned slot;
} RecvxActorSourceRef;

/* Plain-data continuation for the reached type-100 item-box controller.  It
 * is owned by the room/Game scheduler; no source callback, jmp_buf, or
 * resource pointer is retained here.  The source O_WRK remains authoritative
 * for mode/ct/angle writes and this record only identifies the exact resume
 * boundary. */
enum {
    RECVX_ITEM_BOX_START = 0,
    RECVX_ITEM_BOX_WAIT_SOUND = 1,
    RECVX_ITEM_BOX_SOUND_ACCEPTED = 2,
    RECVX_ITEM_BOX_CONTROLLER_DONE = 3,
    RECVX_ITEM_BOX_SOURCE_WAITING = 1
};
typedef struct RecvxItemBoxResume {
    unsigned active, phase, object_index, loop_now, loop_count;
    unsigned scheduled_count, post_controller_stage;
    uint64_t room_generation, invocation_serial;
    uint64_t sound_session, bank_generation;
    unsigned sound_archive, sound_key;
} RecvxItemBoxResume;

/* Call-scoped borrows from the actual Monitor SYS/player services. These
 * pointers own no state: each reached source write updates the live owner and
 * the actor facade together; failed callbacks retain the accepted prefix. */
typedef struct RecvxActorUfoBorrow {
    unsigned *sp_flags, *gm_flags, *state_flags, *callback_flags;
    unsigned short *fixed_camera;
    unsigned *point_flags, *room_background;
    int *background_count;
    struct CAM_WORK *monitor_camera;
    int (*monitor_cut)(void *context, unsigned cut);
    unsigned *fade_color;
    int (*fade)(void *context, unsigned color, float frames);
    int (*stand)(void *context);
    int (*stop_sound)(void *context);
    void *context;
} RecvxActorUfoBorrow;

enum { RECVX_ACTOR_UFO_SP, RECVX_ACTOR_UFO_GM,
       RECVX_ACTOR_UFO_ST, RECVX_ACTOR_UFO_CB, RECVX_ACTOR_UFO_PT };

enum { RECVX_ZOMBIE_NORMAL, RECVX_ZOMBIE_STRONG, RECVX_ZOMBIE_AGILE };

/* Original ID1 scalar offsets remain unchanged. Native children never share
 * the 4-byte PS2 slots. Child-controller work has a different layout. */
typedef struct RecvxZombieSourceExpansion {
    union { uint64_t alignment; unsigned char bytes[0xb0]; } scalar;
    BH_PWORK *children[9];
    RecvxActorSourceRef child_refs[9];
    /* PS2 EXP0+0x70/+0x74 are four-byte pointers, never host scalar writes. */
    ATR_WORK *line_collision, *stair_collision;
    uint64_t owner_generation;
    /* Optional presentation event, never serialized into PS2 exp0. Reset by
     * the same allocation/reinitialization owner as the original scalar work. */
    uint8_t head_severed;
    /* Allocation-local combat facts, outside the original EXP0 image. */
    uint8_t impact_weapon, impact_volley, damage_weapon, damage_volley;
    uint8_t lethal_weapon, lethal_volley;
    uint8_t hard_role; /* Fixed by the authored room record, never by spawn order. */
    uint64_t death_order;
} RecvxZombieSourceExpansion;

typedef struct RecvxSteveFinish {
    RecvxActorSourceRef attacker;
    unsigned kind, age, follow, follow_roll, split_age, player, crawl_steps, grounded;
    uint32_t delayed_tasks;
    float release[2][3];
    unsigned chain_age, chain_released;
    unsigned hands_checked, hands_ready;
    unsigned landing_sound, last_stroke_sound;
    RecvxRoomGeometryVertex relaxed[2][43];
    float chain_contact[3];
    float chain[7][3], previous_chain[7][3];
    unsigned lower_count;
    RecvxRoomObjectWork lower_work[RECVX_PLAYER_APPEARANCE_JOINTS];
    RecvxRoomObjectPose lower_pose[RECVX_PLAYER_APPEARANCE_JOINTS];
    float origin[3];
    int yaw;
} RecvxSteveFinish;

typedef struct RecvxActorChildExpansion {
    /* Shared slot-owned scalar storage. The 100-byte ID15 allocation can
     * start at any offset up to 31 for its original 32-byte alignment. */
    union { uint64_t alignment; unsigned char bytes[176]; } scalar;
    size_t size;
    uint64_t owner_generation;
    /* ID12 scalar bytes +24/+32/+40..+103 contain PS2 pointers. */
    char *leg;
    RecvxActorSourceRef fire[17];
    /* ID17's separate 0x270-byte axe trajectory and exp0+64 collision. */
    NJS_POINT3 axe[52], drop_position;
    unsigned axe_dropped; /* 1 available, 2 taken by GetItem. */
    ATR_WORK *collision;
    RecvxActorSourceRef arms[2];
    unsigned down_ticks, push_mask;
    unsigned rifle_pending, rifle_heads, recoil_ticks, defeat_tick;
    int recoil_heading, heavy_recoil;
    int standing_pitch, applied_pitch;
    ATR_WORK *ceiling_wall; /* ID25 exp0 +4, owned by SYS.mwalp. */
} RecvxActorChildExpansion;

/* Cerberus (source enemy ID4) uses an 88-byte exp0 work area, aligned to 8.
 * Source pointer fields +0x3c/+0x40/+0x44 use native collision sidecars. The scalar
 * slots remain zero. Host sizeof=136; never serialize or overlay disc data.
 * The room graph binds the complete controller against this generation. */
typedef struct RecvxCerberusSourceExpansion {
    union { uint64_t alignment; unsigned char bytes[88]; } scalar;
    uint64_t owner_generation;
    ATR_WORK *wall_collision, *line_collision, *stair_collision;
    /* Combat observations live beyond the 88-byte source work and collision links. */
    uint64_t death_order;
    uint8_t impact_weapon, impact_volley, lethal_weapon, lethal_volley;
} RecvxCerberusSourceExpansion;

/* Bat PS2 exp0=68 bytes, host scalar padded to72; +0x20/+0x24 are
 * native collision sidecars. Flock allocations live until checked room retirement. */
/* PS2 scalar124 (host padded128), native references replace PS2 +0x50/+0x54. */
typedef struct RecvxGulpWormSourceExpansion {
    union { uint64_t alignment; unsigned char bytes[144]; } scalar;
    BH_PWORK *children[18];
    RecvxActorSourceRef child_refs[18];
    ATR_WORK *last_floor, *wall;
    uint64_t owner_generation;
} RecvxGulpWormSourceExpansion;

typedef struct RecvxBandersnatchSourceExpansion {
    union { uint64_t alignment; unsigned char bytes[124]; } scalar;
    ATR_WORK *wall_collision, *target_collision;
    uint64_t owner_generation;
    unsigned arm_length_undefined; /* Definedness only; scalar+0x6c remains the value owner. */
} RecvxBandersnatchSourceExpansion;

typedef struct RecvxBatSourceExpansion {
    union { uint64_t alignment; unsigned char bytes[68]; } scalar;
    ATR_WORK *collision, *previous_collision; /* PS2 +0x20/+0x24 pointer identity. */
    uint64_t owner_generation;
} RecvxBatSourceExpansion;

/* PS2 exp0=104 bytes; pointer slot0 stays outside scalar/history bytes. */
typedef struct RecvxAlfredSourceExpansion {
    union { uint64_t alignment; unsigned char bytes[104]; } scalar;
    uint64_t owner_generation;
    O_WRK *effect;
    uint64_t effect_generation;
    uint64_t effect_epoch;
    /* Derived source primitives, rebuilt once per Effect scan, never replayed by draw queries. */
    RecvxEffect3DDraw laser_draws[24];
    unsigned laser_draw_count;
} RecvxAlfredSourceExpansion;

typedef struct RecvxSpotterWork {
    /* PS2 pointer fields at 0x58 and 0x60 have separate native owners. */
    union { uint64_t alignment; unsigned char bytes[0x70]; } scalar;
    uint64_t owner_generation;
    ATR_WORK *wall;
    RecvxActorSourceRef light;
    unsigned disabled_ticks;
    RecvxEffect3DDraw draws[18];
    unsigned draw_count;
} RecvxSpotterWork;

#pragma warning(push)
#pragma warning(disable: 4324)
/* Native completion for authored tracks without geometry. No tree, model or
 * matrix is fabricated; only the original sampler's position/angle destination. */
typedef struct RecvxActorMotionTail {
    const NJS_CNK_OBJECT *geometry;
    const O_WORK *work;
    uint64_t room_generation, slot_generation;
    unsigned geometry_count;
    struct { float position[3]; int angles[3]; } pose[64];
} RecvxActorMotionTail;

/* PS2 spider pointer slots stay outside the authoritative scalar image.
 * Shared12 allocations are room-owned, independent of parent slot reuse. */
typedef struct RecvxSpiderWork {
    union { uint64_t alignment; unsigned char bytes[240]; } scalar;
    ATR_WORK *collision[2];
    BH_PWORK *children[23];
    RecvxActorSourceRef child_refs[23],leader;
    uint64_t owner_generation;
} RecvxSpiderWork;

/* ID23 uses the first 30 pointer cells for authored babies and the last two
 * for legs. The original four-byte cells live outside the scalar image. */
typedef struct RecvxGiantSpiderWork {
    union { NJS_MATRIX basis; unsigned char bytes[304]; } scalar;
    ATR_WORK *collision[3];
    BH_PWORK *children[32];
    RecvxActorSourceRef child_refs[32];
    uint64_t owner_generation;
} RecvxGiantSpiderWork;

/* Preserve scalar offsets while representing PS2 pointer cells separately. */
typedef struct RecvxHunterWork {
    union { uint64_t alignment; unsigned char bytes[132]; } scalar;
    uint64_t owner_generation;
    RecvxActorSourceRef peer, child;
    ATR_WORK *collision;
    char *foot;
} RecvxHunterWork;

/* The PS2 +0x18, +0x34 and +0x84 pointer cells do not alias x64 pointers. */
typedef struct RecvxMothWork {
    union { uint64_t alignment; unsigned char bytes[176]; } scalar;
    uint64_t owner_generation;
    ATR_WORK *collision;
    BH_PWORK *children[14];
    RecvxActorSourceRef child_refs[14], leader, shadow;
} RecvxMothWork;
typedef struct RecvxSpiderLegWork {
    union { uint64_t alignment; unsigned char bytes[212]; } scalar;
    uint64_t owner_generation;
} RecvxSpiderLegWork;
typedef struct RecvxSpiderBabyWork {
    union { uint64_t alignment; unsigned char bytes[72]; } scalar;
    uint64_t owner_generation;
} RecvxSpiderBabyWork;
typedef struct RecvxSpiderMotionOperand {
    BH_PWORK *actor; unsigned motion,channel; int frame; unsigned axis;
} RecvxSpiderMotionOperand;

typedef struct RecvxAdultAlbinoidWork {
    union { uint64_t alignment; unsigned char bytes[176]; } scalar;
    uint64_t generation;
    ATR_WORK *wall;
    RecvxActorSourceRef light_effect;
    unsigned char *material[6][40][2];
} RecvxAdultAlbinoidWork;

/* Derived ID22 quads from the source function queue, in particle order.
 * Only the first 16 of the original 77 scratch entries are spawned. */
typedef struct RecvxLinearFragmentQuad {
    float center[3], scale[2], uv[4][2];
    uint32_t color;
} RecvxLinearFragmentQuad;
typedef struct RecvxLinearFragmentDraw {
    uint64_t epoch;
    unsigned count;
    RecvxLinearFragmentQuad quads[16];
} RecvxLinearFragmentDraw;

/* Presentation only. A hit keeps its own center after the short-lived ID130
 * projectile retires. No effect slot, gameplay link or light is retained. */
enum { RECVX_FLAME_FLASH_TICKS = 7 };
typedef struct RecvxFlameFlash {
    float center[3], rise;
    unsigned tick; /* 0 inactive, 1..7 sampled on Effect updates */
} RecvxFlameFlash;

/* en13.c packs 32-bit references between the scalar fields of exp0.
 * Preserve the latter byte offsets. Pointers, including the 50 vertex
 * backups at +732, live only in this room-owned native projection. */
typedef struct RecvxAlexiaFinalWork {
    RecvxActorSourceRef owner, refs[25];
    BH_PWORK *links[25]; /* 1..10 EN18, 11..22 EN30, 23 EN14, 24 EN13B */
    union { uint64_t align; unsigned char raw[584]; } flying;
    union { uint64_t align; unsigned char raw[252]; } babies[12];
    unsigned rocket_slot;
    uint64_t rocket_epoch;
    NJS_CNK_OBJECT *roots[4];
    union { uint64_t align; unsigned char raw[992]; } body;
    union { uint64_t align; unsigned char raw[520]; } arm;
    union { uint64_t align; unsigned char raw[24]; } tentacles[10];
    NJS_CNK_OBJECT *shapes[10][3];
    ATR_WORK *walls[30]; /* Ten EN18 and twenty EN13B rows in SYS.mwalp. */
    NJS_VECTOR *vertices[50];
    unsigned vertex_count[50], cursor;
    /* RM9302 models 0/10/1/4/7. Retain one position+normal pair per vertex. */
    RecvxActorLaserPoint4 saved[1277 * 2];
} RecvxAlexiaFinalWork;

typedef struct RecvxActorSourceState {
    BH_PWORK actors[128], player;
    O_WRK objects[128], items[128], effects[512];
    /* Same512 indices as the room's native pool; no independent extra budget.
     * NULL is a standalone original-source probe with no native consumers. */
    struct RecvxEffectInstancePool *effect_pool;
    unsigned char *afterimage_arena;
    size_t afterimage_used;
    O_WRK *afterimage_queue[6];
    /* Borrow the live room texture owner only while source effect control runs. */
    const struct RecvxEffectTextureOwner *effect_palette_owner;
    /* main.h::SYS_WORK::mwalp[64], source authoritative for this room.
     * Host collision services consume checked value projections. */
    ATR_WORK dynamic_wall_storage[64];
    ATR_WORK box_misc_storage[64], box_floor_storage[64];
    struct {
        unsigned sp_flg, ewk_n, en_objn, enow, gm_mode, st_flg, pad_on;
        unsigned hard_story;
        int onow, psh_snd;
        unsigned rm_flg, gm_flg, pad_old, cb_flg;
        int ply_id;
        int pad_dx, pad_ax, pad_dy, pad_ay;
        /* Pad state snapshot consumed by bhEne_LeverCheck. */
        unsigned pad_ps;
        unsigned ef_flg, eor_ct;
        unsigned gfrm_ct;
        int wt_nbpt, wt_xp, wt_zp, wt_minx, wt_minz, wt_maxx, wt_maxz;
        float wt_px, wt_pz;
        float gas_py; /* Original SYS_WORK gas surface height. */
        unsigned char *wt_wvp;
        /* Original EF request slot consumed by bhSetEffectTb callers such as
         * zombie poison/neck effects; bounded scalar work, not a live effect. */
        EF_WORK ef;
        char stg_no, rom_no;
        BH_PWORK *en_obj[128];
        MN_WORK *rmthp, *plmthp, *emtp[128];
        O_WRK *obwp, *itwp;
        /* Original SYS_WORK crane state; shared with the future bhEff134 producer. */
        unsigned char ufo_md, ufo_flg;
        short ufo_oidx;
        NJS_POINT3 ufo_pos;
        int16_t ond_tnm, ond_ud;
        int8_t ond_cx, ond_n[3]; /* Original room-local thermometer work. */
        ML_WORK efm[450]; /* Original efm index range, including procedural352. */
        unsigned pt_flg, bl_ct;
        O_WRK *ef_trs[512], *ef_fnc[512], *ef_pol[512], *ef_mdf[512];
        unsigned ef_trsn, ef_fncn, ef_poln, ef_mdfn;
        O_WRK *ef_ntx2d[128];
        unsigned ef_ntx2dn;
        ATR_WORK *metcp;
        unsigned metc_n;
        ATR_WORK *mwalp;
        int mwal_n;
        int dla_n; /* Original temporary Dansa wall count; retired by bhCheckWallEx. */
        unsigned mg_ct;
        int32_t yk_ct; /* Independent source-only fixture; production borrows pool. */
        /* Map-wide floor triggers follow room floors in the source scan. */
        unsigned mflr_n;
        ATR_WORK *mflrp;
        /* Ground query publishes the selected room/dynamic wall here. */
        ATR_WORK *htp;
        ATR_WORK *pl_htp;
        NJS_POINT3 apos;
        ATR_WORK *ahtp;
    } system;
    struct { float grand[31]; int ene_n, obj_n, itm_n, etc_n, wal_n; float h; ATR_WORK *etcp, *walp;
        /* Room floor triggers (ATR type2) feed bhEne_EnemyAtariCheck. */
        int flr_n; ATR_WORK *flrp;
        /* Enemy route records and the count*count transition table (rutchk.c). */
        int rut_n; ATR_WORK *rutp; unsigned char *ruttp;
        ETTY_WORK *enep; /* Call-scoped decoded event record mapping. */
        LGT_WORK *lgtp; /* Effect-task scoped borrow of lights 0 and 1. */ } room;
    BH_SCEWORK task;
    unsigned char *cursor;
    RecvxActorSourceService controllers[128], mask, model, links;
    RecvxActorSourceService item_box_sound;
    void *item_box_sound_context;
    void *service_context;
    /* Derived operand only: original route reads may alias immutable RDX
     * transition bytes or camera words beyond the logical route count. */
    int (*route_arena_read)(void *context,unsigned char index,float fields[6]);
    ATR_WORK route_operand_view;
    /* Read-only admission for one original parent-joint consumption.
     * The room owner checks descriptor identity before following owP. */
    int (*model_joint)(void *context, const ML_WORK *model, unsigned node);
    int (*head_target_count)(void *context,int kind);
    int (*head_target_position)(void *context,int kind,int index,int node,NJS_POINT3 *position);
    const RecvxPlayerResource *head_texture_resource;
    MN_WORK *egg_motion; size_t egg_motion_count; /* Installed base player bank, never the grab bank. */
    int head_frame_prefix,head_frame_failed; /* Whole Game, not a local model transaction. */
    /* Reached ordinary link reads: stage0=status only; stage1=flags+joint.
     * Room-local identity is reborrowed each time, never retained as a pointer. */
    /* Original type4 fixed two-alpha-byte writes at the reached call. */
    int (*object_action)(void *context,unsigned index);
    /* Revoked by leave: old independent APIs cannot reuse prior live input. */
    RecvxEquipmentAction equipment_action;
    RecvxEquipmentWeapon equipment_weapon;
    RecvxWeaponActionEffect equipment_action_effect;
    void *equipment_action_context;
    uint8_t equipment_player_mode0, equipment_player_mode1;
    unsigned equipment_player_id;
    /* 1-based story row for authored three-character grab tables only.
     * Zero means no fallback was supplied (including standalone callers). */
    unsigned story_reaction_row;
    int (*object_change_alpha)(void *context,unsigned index,int count,unsigned char alpha);
    int (*object_offset_uv)(void *context,unsigned index,int16_t u,int16_t v);
    int (*object_water_model)(void *context,unsigned index,NJS_CNK_MODEL *model);
    int (*object_water_publish)(void *context,unsigned index,const void *vertices,size_t bytes);
    int (*object_water_uv)(void *context,unsigned index,int16_t u,int16_t v);
    unsigned char *(*object_water_allocate)(int bytes,int alignment);
    NJS_CNK_MODEL water_model;
    int32_t *water_indices;
    unsigned water_index, water_count;
    const uint32_t *object_room_flags_owner;
    uint32_t *object_path_room_flags;
    int (*object_path_position)(void *context,int index,unsigned axis,float *position,int32_t *angle);
    int (*object_path_next_angle)(void *context,unsigned index,int32_t *angle);
    /* Reached parent borrows: 0 status, 1 joint/offset, 2 flags after CalcPoint. */
    int (*object_parent)(void *context,unsigned index,unsigned stage,
        uint32_t *value,float matrix[16]);
    /* Clpn keeps O_WRK/EXP as authority; callbacks lend reached identity/pose. */
    int (*clpn_parent_is_player)(void *context,unsigned index);
    BH_PWORK *(*clpn_parent)(void *context,unsigned index);
    NJS_MATRIX *(*clpn_player_joint)(void *context,unsigned node);
    int (*clpn_player_angle)(void *context,unsigned node,unsigned axis,int *angle);
    int32_t *(*clpn_angle)(void *context,unsigned index,unsigned node,unsigned axis);
    const void *clpn_input; /* Synchronous input borrow, revoked by leave. */
    unsigned char *clpn_player_etc;
    size_t clpn_player_etc_size;
    unsigned char *(*clpn_allocate)(int bytes,int alignment);
    unsigned char *clpn_exp_witness[128][2];
    uint64_t clpn_exp_generation[128][2];
    uint8_t clpn_parent_written[128], clpn_player_written;
    /* One original geometry node, checked against the actual allocation. */
    int (*model_object)(void *context, const ML_WORK *model, unsigned node);
    /* Publish one already-written source evalflags to its exact room donor.
     * Nonzero means accepted; failure never rolls back the source write. */
    int (*model_flags_publish)(void *context, const ML_WORK *model, unsigned node);
    int model_flags_prefix_failed; /* Written source flags cannot replay after failed projection. */
    int (*model_offset_uv)(void *context,const BH_PWORK *parent,unsigned node,int16_t u,int16_t v);
    NJS_CNK_MODEL *(*core53_material)(void *context, unsigned slot, const NJS_CNK_OBJECT *root);
    /* Read-only admission for the concrete bhCalcModel destination.
     * Accept owned inline storage or an actual allocated O_WORK matrix. */
    int (*model_matrix)(void *context, const BH_PWORK *actor);
    /* Immutable relocated motion block. Logical clip length is not its byte
     * extent: original transitions may sample adjacent bytes before wrapping. */
    int (*motion_span)(void *context, const MN_WORK *motion,
        const unsigned char **data, size_t *size);
    int (*effect_allocate)(void *context, EF_WORK *request, NJS_POINT3 *offset,
        unsigned char *parent, int node);
    struct { float vx, vy, vz; int pe_ax, pe_pers, ncut; NJS_MATRIX mtx; } effect_camera;
    unsigned effect_light_count; /* Live only during the effect task borrow. */
    unsigned effect_room_case;
    int (*laser_collision)(void *context, NJS_POINT3 *first, NJS_POINT3 *last);
    void *laser_collision_context;
    /* Live Monitor SYS event flags, borrowed by the source frame/firearm seam. */
    unsigned int *player_event_flags;
    int (*system_sound)(void *context, int parameter, int number);
    void *system_sound_context;
    RecvxActorUfoBorrow ufo_borrow; /* Live SYS borrows; rebound per frame, cleared at room retirement. */
    /* Validity/projection only; actual object state stays in objects[]. */
    uint8_t ufo_object_owned[128];
    RecvxActorSourceRef ufo_object_parent[128];
    size_t player_event_flag_count;
    unsigned *player_inventory; /* Borrowed only during a firearm source call. */
    uint8_t player_inventory_check_flags;
    /* Native enhancement latches: one roll per source bullet hit, consumed by damage. */
    uint8_t critical_pending[128], critical_damage[128];
    RecvxEnemyWounds wounds[128];
    RecvxDragSegment drag[RECVX_DRAG_CAPACITY];
    unsigned drag_count, drag_next;
    uint8_t handgun_kill_pending[128], handgun_kill_hits[128];
    uint64_t handgun_test_epoch; /* Invalidates optional hit counts on a live toggle. */
    uint8_t aimed_weapon[128]; /* weapon + 1, retired at bhEne_InitDamage */
    /* Current weapon pose only. Never consulted when ranking a new raise. */
    RecvxActorSourceRef aim_primary, aim_secondary;
    int recorded_demo; /* Preserve recorded PDM combat timing. */
    int classic_auto_aim; /* Only while executing classic player firearms. */
    int gun_impact_count; /* Original bhCheckGunAtari::igct, room owner. */
    /* playpch.h PP_WORK: native pointers, owned until room retirement.
     * PS2 size=0x6b0; never overlay the five-scalar host publication. */
    PP_WORK player_pouch; /* Isolated source callers only when no arena owner. */
    PP_WORK *player_pouch_owner; /* Production room arena, borrowed until retirement. */
    int player_pouch_weapon;
    NJS_MATRIX pouch_matrices[2];
    GA_WORK pouch_shot;
    RecvxPlayerWeaponActionFlags player_weapon_action_flags;
    RecvxPlayerWeaponActionMode player_weapon_action_mode;
    RecvxPlayerWeaponActionNodeFlags player_weapon_action_node_flags;
    void *player_weapon_action_context;
    int (*player_weapon_emit)(void *context,unsigned weapon,unsigned node,unsigned hand,
        int32_t angle,const float matrix[16],const float root[16],int casing);
    int (*player_weapon_emit_borrowed)(void *context,unsigned weapon,unsigned node,unsigned hand,
        int32_t angle,int casing,RecvxWeaponEmitterMatrix matrix,void *matrix_context,
        unsigned player_id,int32_t body_yaw);
    int (*player_weapon_sound)(void *context,unsigned number,unsigned alternate,const float position[3]);
    void *player_weapon_context;
    int crossbow_triple; /* Borrowed only for the current player attack. */
    const RecvxShoulderCommand *shoulder_aim; /* firearm invocation only */
    struct CAM_WORK *player_scope_camera;
    uint32_t *player_scope_points;
    int (*player_scope_vibration)(void *context, unsigned attribute, unsigned pattern);
    int (*player_weapon_effect)(void *context,const struct RecvxEffectSpawn *request,const float offset[3],int node);
    int (*player_retire_reload_casing)(void *context, unsigned slot);
    struct RecvxEffectInstancePool *player_weapon_effects;
    struct RecvxGunSparkPool *player_weapon_sparks;
    uint64_t room_generation, slot_generation[128];
    /* Native validity receipts only; BH_PWORK.dan_ap remains authoritative.
     * Index128 is the player. Failed wall source calls retain their prefix
     * and reject reuse until the existing room/source retirement boundary. */
    uint64_t dansa_room_generation[129], dansa_slot_generation[129];
    int wall_response_pending, wall_frame_prefix;
    RecvxActorSourceRef linked_parent[128], primary_child[128];
    /* Validity only: lkwkp and scalar link fields remain authoritative. */
    uint64_t linked_object_generation[129]; /* index128 is the player */
    uint32_t linked_object_index[129];
    RecvxActorSourceRef effect_parent[512];
    uint8_t bolt_volley[512]; /* Side shots actually allocated, including for the center bolt. */
    RecvxActorSourceRef bolt_target[512]; /* Validity only; original ct1 owns target selection. */
    uint64_t effect_epoch[512]; /* Monotonic claims within the room/source owner. */
    /* Validity only: exp0 remains the authoritative effect-parent pointer.
     * slot_generation here names effect_epoch, not an enemy allocation. */
    RecvxActorSourceRef effect_effect_parent[512];
    uint64_t modifier_epoch[512]; /* Derived queue witness, retained on freeze. */
    /* Only a source type1 request authenticates inactive parent retirement.
     * Slot reuse invalidates it; no gameplay scalar is stored here. */
    uint64_t shadow_parent_generation[128];
    RecvxActorSourceRef effect_texture_actor[512];
    uint8_t effect_texture_model[512];
    uint64_t enemy_deaths; /* Source confirmation sequence shared by ID1 and ID4. */
    RecvxZombieSourceExpansion zombie[128];
    RecvxActorChildExpansion child_work[128];
    /* Only the source grab that reached 1 HP can protect its later ticks. */
    RecvxActorSourceRef hard_grab_survivor;
    RecvxSteveFinish steve_finish;
    unsigned steve_stop_bgm;
    RecvxSpiderWork spider[128];
    RecvxHunterWork hunters[128];
    unsigned hunter_prefix_failed;
    struct {
        uint64_t generation;
        uint32_t frame;
        float center[3], direction[2], floor_y, head_basis[12];
        float horizontal, vertical, roll;
        uint32_t last_frame;
        unsigned landed, resting;
        unsigned player;
        RecvxActorSourceRef hunter;
        unsigned hold_joint, carry, claw_valid;
        float last_claw[16];
        unsigned held_frames;
        unsigned landing_sound;
    } hunter_decapitation;
    RecvxMothWork moth[128];
    union { uint64_t alignment; int words[3]; } moth_shared[128];
    unsigned moth_shared_count, moth_prefix_failed;
    unsigned zombie_worm_prefix_failed, core53_prefix_failed;
    unsigned nosferatu_prefix_failed;
    unsigned char nosferatu_poison_attack_wait, nosferatu_poison_effect_wait;
    RecvxGiantSpiderWork giant_spiders[128];
    RecvxSpiderLegWork spider_legs[128];
    RecvxSpiderBabyWork spider_babies[128];
    union { uint64_t alignment; unsigned char bytes[12]; } spider_shared[128];
    unsigned spider_shared_count, spider_prefix_failed, draw_model_prefix_failed;
    RecvxCerberusSourceExpansion cerberus[128];
    RecvxAlfredSourceExpansion alfred[128];
    RecvxSpotterWork spotter[128];
    unsigned spotter_prefix_failed;
    RecvxBatSourceExpansion bat[128];
    RecvxBandersnatchSourceExpansion bandersnatch[128];
    /* PS2 exp0+0x70 is a pointer; keep it outside the scalar byte image. */
    union { uint64_t alignment; unsigned char bytes[160]; } anatomist[128];
    ATR_WORK *anatomist_collision[128];
    uint64_t anatomist_generation[128];
    FW_WORK tyrant[128]; /* Native typed exp0 owner, retired with room source. */
    uint64_t tyrant_generation[128];
    RecvxTyrantRapWork tyrant_rap[512];
    RecvxLinearFragmentDraw linear_fragments[512];
    RecvxFlameFlash flame_flashes[512];
    /* effsub3 RAP blood 309/311 typed work, owned by the same effect slot. */
    RecvxRapBloodWork rap_blood[512];
    float tyrant_camera_position[3];
    const RecvxWindState *effect_wind; /* Borrowed only during the room Effect call. */
    NJS_MATRIX tyrant_matrix;
    NJS_MATRIX rap_blood_matrix;
    RecvxGulpWormSourceExpansion worm[128];
    float *worm_camera_offset;
    int (*enemy_sound_basic)(void *,unsigned,const float *,int,int,int);
    NJS_MATRIX bandersnatch_matrix[2];
    RecvxAlexiaFinalWork alexia_final;
    NJS_MATRIX alexia_matrix[2];
    union { uint64_t alignment; unsigned char bytes[24]; } albinoid[128];
    uint64_t albinoid_generation[128];
    RecvxAdultAlbinoidWork adult_albinoid[128];
    /* The original damage-record list contains native-aligned pointers. */
    en29_freework tentacle[128];
    uint64_t tentacle_generation[128];
    uint8_t tentacle_prefix_failed;
    LGT_WORK *adult_albinoid_room_light; /* Borrowed room light 2 during Enemy. */
    uint8_t adult_albinoid_prefix_failed;
    unsigned char bat_flocks[128][8];
    unsigned bat_flock_count; /* Room-arena lifetime, independent of enemy slot reuse. */
    int cerberus_contact_flags, cerberus_collision_flags;
    void (*source_controllers[128])(BH_PWORK *actor);
    uint32_t *random_state;
    const uint32_t *thunder_owner; /* Live SYS; never a copied gameplay owner. */
    RecvxActorEnemySoundCheck enemy_sound_check;
    int (*stop_scanner)(void *context, unsigned enemy_number);
    RecvxActorEnemySoundRequest enemy_sound_request;
    void *enemy_sound_context;
    RecvxActorPlayerVoiceRequest player_voice_request;
    void *player_voice_context;
    RecvxActorExplosionSoundLight explosion_sound_light;
    void *explosion_sound_light_context;
    RecvxActorExplosionVisual explosion_visual;
    void *explosion_visual_context;
    RecvxActorVibrationRequest vibration_request;
    void *vibration_context;
    size_t motion_count[128];
    RecvxActorMotionTail motion_tail[129]; /* Player=128; retired with source room. */
    /* Exact full geometry/work origin; tails cannot borrow slices/donors. */
    int (*motion_tail_model)(void *context,const BH_PWORK *actor);
    int (*player_action_sound)(void *context,unsigned number,unsigned enabled);
    void *player_action_sound_context;
    int box_prefix_failed;
    int player_basic_prefix_failed; /* Cleared only after the entire accepted frame or room retirement. */
    int player_basic_head_position_valid,player_basic_ground_position_valid;
    int item_pulse_prefix_failed; /* A reached item source prefix is not replayable. */
    /* Borrowed for one entered item pass; stage0 alpha, stage1 model. */
    int (*item_service)(void *context,unsigned index,O_WRK *item,unsigned stage);
    void *item_service_context;
    unsigned box_sleep_count;
    int object_player_bound; /* Call-scoped type7 import receipt, never gameplay state. */
    int modern_controls; /* Current host input profile, not PS2 gameplay state. */
    int result, entered;
    BH_PWORK *model_actor;
    EXP_WORK *player_expansion;
    const struct RecvxPlayerWeaponState *material_weapons; /* Enemy scan only. */
    const struct RecvxPlayerResource *player_resource;
    size_t player_motion_count, player_previous_motion_count, room_motion_count;
    /* Call-scoped actual SYS borrows; no duplicate death/fade state owner. */
    struct {
        uint32_t *task_flags;
        uint8_t *gameover_modes;
        float *fade_alpha, *fade_red, *fade_green, *fade_blue;
    } death_borrow;
    int (*player_footstep)(void *context, unsigned type, unsigned floor);
    void *player_footstep_context;
    /* Original Ninja matrix stack: bounded host depth, explicit overflow. */
    NJS_MATRIX matrix_stack[32];
    unsigned matrix_stack_depth;
    NJS_MATRIX local_matrix, current_matrix;
    int original_model;
    const struct RecvxRoomCollisionView *collision;
    /* Structural borrows restored after a rejected source call. Scalar game
     * writes remain observable; this is not transactional gameplay rollback. */
    struct { ML_WORK *owner; ML_WORK view; } model_borrows[128];
    unsigned model_borrow_count;
    /* Last actual dispatch in this entered call. Cleared on every entry;
     * diagnostics only, never another gameplay owner. */
    int dispatch_slot;
    const char *failure;
    jmp_buf escape;
} RecvxActorSourceState;
#pragma warning(pop)

enum { RECVX_ACTOR_SOURCE_OK = 0, RECVX_ACTOR_SOURCE_INVALID = -1,
       RECVX_ACTOR_SOURCE_REQUIRED = -2 };
extern RecvxActorSourceState *recvx_actor_source_active;
int recvx_actor_source_effect_pool_bind(RecvxActorSourceState *state,
    struct RecvxEffectInstancePool *pool);
int recvx_actor_source_effect_pool_sync(RecvxActorSourceState *state);
size_t recvx_actor_effect_image_size(void);
int recvx_actor_effect_image(RecvxActorSourceState *state,void *image,size_t bytes,int operation);
int recvx_actor_source_clear_casings(RecvxActorSourceState *state);
/* Optional state is NULL only for an unbound native pool. */
int recvx_actor_source_clear_event_effects(RecvxActorSourceState *state,
    struct RecvxEffectInstancePool *pool, RecvxActorExternalEffectClear clear, void *context);
void recvx_actor_raw_delete_casings(void);
/* Clear source work and reservations while keeping the live room bound. */
int recvx_actor_source_effect_pool_clear(RecvxActorSourceState *state);
/* Room retirement also detaches the pool. */
int recvx_actor_source_effect_pool_release(RecvxActorSourceState *state);
int recvx_actor_effect_claim(O_WRK *work);
#define ene (recvx_actor_source_active->actors)
#define plp (&recvx_actor_source_active->player)
#define eff (recvx_actor_source_active->effects)
#define sys (&recvx_actor_source_active->system)
#define rom (&recvx_actor_source_active->room)
#define bhCetask (&recvx_actor_source_active->task)
#define bhScePtr (recvx_actor_source_active->cursor)

/* These aliases are local to generated actor-family translation units.  The
 * monitor includes this header to expose actor APIs, so never leak `sys`/
 * `rom` into unrelated source families where they must refer to RecvxTitleSystem. */
#if !defined(RECVX_ACTOR_SOURCE_IMPLEMENTATION)
#undef ene
#undef plp
#undef eff
#undef sys
#undef rom
#undef bhCetask
#undef bhScePtr
#endif

/* Exact source entry points, visible only inside the isolated target. */
#if defined(__cplusplus)
#define RECVX_ACTOR_NORETURN [[noreturn]]
#else
#define RECVX_ACTOR_NORETURN _Noreturn
#endif
void bhInitEnemy(void);
void bhClearEffect(void);
BH_PWORK *recvx_raw_bhSetEnemy(ETTY_WORK *entry, int unused);
BH_PWORK *bhSetEnemy(ETTY_WORK *entry, int unused);
BH_PWORK *bhEne01_SetLinkEnemy(BH_PWORK *parent, int node, short id);
BH_PWORK *recvx_raw_bhEne01_SetLinkEnemy(BH_PWORK *parent, int node, short id);
/* ID3 parent/leader and same-scan ID31/24 source family. */
void bhEne03(BH_PWORK *actor);
void bhEne27(BH_PWORK *actor);
void recvx_raw_bhEne27(BH_PWORK *actor);
MN_WORK *recvx_actor_egg_bank(BH_PWORK *actor);
ML_WORK *recvx_actor_egg_model(BH_PWORK *actor,unsigned ordinal);
void bhEne06(BH_PWORK *actor);
void bhEne06s(BH_PWORK *actor);
void recvx_raw_bhEne06(BH_PWORK *actor);
void recvx_raw_bhEne06s(BH_PWORK *actor);
unsigned char *recvx_actor_moth_allocate(BH_PWORK *actor,int bytes,int alignment);
unsigned char *recvx_actor_moth_bytes(BH_PWORK *actor,unsigned offset,unsigned bytes);
int *recvx_actor_moth_shared(BH_PWORK *actor);
BH_PWORK **recvx_actor_moth_children(BH_PWORK *actor);
void recvx_actor_moth_bind_child(BH_PWORK *actor,int index,BH_PWORK *child);
BH_PWORK *recvx_actor_moth_child(BH_PWORK *actor,int index);
void recvx_actor_moth_bind_leader(BH_PWORK *actor,BH_PWORK *leader);
BH_PWORK *recvx_actor_moth_leader(BH_PWORK *actor);
ATR_WORK **recvx_actor_moth_collision(BH_PWORK *actor);
void recvx_actor_moth_bind_shadow(BH_PWORK *actor,int index);
O_WRK *recvx_actor_moth_shadow(BH_PWORK *actor);
MN_WORK *recvx_actor_moth_player_bank(BH_PWORK *leader);
void bhEff_E00_Fire(O_WRK *effect);
void bhEff_E05_Blood(O_WRK *effect);
void bhEne05(BH_PWORK *actor);
void bhEne05s(BH_PWORK *actor);
void recvx_raw_bhEne05(BH_PWORK *actor);
void recvx_raw_bhEne05s(BH_PWORK *actor);
unsigned char *recvx_actor_hunter_allocate(BH_PWORK *actor);
BH_PWORK *recvx_actor_hunter_peer(BH_PWORK *actor);
float recvx_actor_hunter_peer_distance(BH_PWORK *actor);
void recvx_actor_hunter_set_peer(BH_PWORK *actor, BH_PWORK *peer);
void recvx_actor_hunter_bind_child(BH_PWORK *actor, BH_PWORK *child);
ATR_WORK **recvx_actor_hunter_collision(BH_PWORK *actor);
ATR_WORK *recvx_actor_hunter_trigger(BH_PWORK *actor);
ATR_WORK *recvx_actor_hunter_room_trigger(unsigned index);
char **recvx_actor_hunter_foot(BH_PWORK *actor);
int recvx_actor_hunter_frames(BH_PWORK *actor);
void recvx_actor_hunter_finisher_hit(BH_PWORK *actor, unsigned move, int prior_hp);
void recvx_raw_bhEff_E06_Rinpun(O_WRK *effect);
void recvx_actor_moth_rinpun_bind(BH_PWORK *actor,int index);
void recvx_actor_moth_rinpun_reserve(O_WRK *effect);
P_WRK *recvx_actor_moth_rinpun_work(O_WRK *effect);
void bhEne03s(BH_PWORK *actor);
void bhEne23(BH_PWORK *actor);
void recvx_raw_bhEne23(BH_PWORK *actor);
NJS_MATRIX *recvx_actor_giant_spider_basis(BH_PWORK *actor);
void recvx_actor_giant_spider_bind_baby(BH_PWORK *actor,int index,BH_PWORK *baby);
BH_PWORK *recvx_actor_giant_spider_leg(BH_PWORK *actor,int index);
void bhEne24(BH_PWORK *actor);
void bhEne25(BH_PWORK *actor);
void bhEne17(BH_PWORK *actor);
void bhEff_Sub365(O_WRK *effect);
void bhEff_Sub366(O_WRK *effect);
void bhEff_Sub369(O_WRK *effect);
RecvxActorChildExpansion *recvx_actor_steve_work(BH_PWORK *actor);
BH_PWORK *recvx_actor_steve_left(BH_PWORK *actor);
void recvx_actor_steve_validate(BH_PWORK *actor);
void recvx_steve_settle_body(BH_PWORK *actor);
void recvx_steve_end_pursuit(RecvxActorSourceState *state,unsigned slot);
int recvx_steve_control(BH_PWORK *actor);
int recvx_steve_fall(BH_PWORK *actor);
int recvx_steve_follow_contact(BH_PWORK *actor);
void recvx_steve_lethal(BH_PWORK *actor, int prior_hp);
void recvx_actor_steve_link(BH_PWORK *actor,BH_PWORK *arm,int model);
void bhEne14(BH_PWORK *actor);
void bhEne30(BH_PWORK *actor);
void bhEff_E14_Mucus(O_WRK *effect);
void bhEff_E14_Fire(O_WRK *effect);
BH_PWORK *recvx_actor_mucus_parent(O_WRK *effect);
void bhEff_E13_Fluid(O_WRK *effect);
void bhEne13(BH_PWORK *actor);
void bhEne18(BH_PWORK *actor);
void bhEne12(BH_PWORK *actor);
RecvxActorChildExpansion *recvx_actor_alexia_work(BH_PWORK *actor);
void recvx_actor_alexia_validate(BH_PWORK *actor);
void recvx_actor_alexia_angles(BH_PWORK *actor,unsigned joint,short angles[3]);
void recvx_actor_alexia_bind(BH_PWORK *actor,int index,int slot);
O_WRK *recvx_actor_alexia_link(BH_PWORK *actor,int index);
void recvx_actor_alexia_parent(int slot,RecvxActorSourceRef ref);
RecvxActorSourceRef recvx_actor_alexia_manager(O_WRK *effect);
void recvx_actor_alexia_enqueue(O_WRK *manager,O_WRK *effect);
void bhEff143(O_WRK *op);
void bhEff147(O_WRK *op);
void bhEff148(O_WRK *op);
void bhEff238(O_WRK *op);
void bhEff239(O_WRK *op);
void bhEff149(O_WRK *op);
void bhEff_E12_FireManager(O_WRK *op);
void bhEff_E12_Fire(O_WRK *op);
void bhEff_E12_FireSpark(O_WRK *op);
void bhEff_E12_FrameLiquid(O_WRK *op);
void bhEff_E12_Fire2(O_WRK *op);
void bhEff_E12_Fire3(O_WRK *op);
void bhEff_E12_BintaEffControl(O_WRK *op);
ATR_WORK *recvx_actor_ceiling_wall(BH_PWORK *actor,int allocate);
void recvx_raw_bhEne03(BH_PWORK *actor);
void recvx_raw_bhEne03s(BH_PWORK *actor);
void recvx_raw_bhEne24(BH_PWORK *actor);
void bhEff_E03_Shadow(O_WRK *effect);
unsigned char *recvx_actor_spider_bytes(BH_PWORK *actor,unsigned offset,unsigned bytes);
unsigned char *recvx_actor_spider_allocate(BH_PWORK *actor,int bytes,int alignment);
int *recvx_actor_spider_shared(BH_PWORK *actor,unsigned offset);
void recvx_actor_spider_shared_bind(BH_PWORK *actor);
unsigned char *recvx_actor_spider_shared_borrow(BH_PWORK *actor);
ATR_WORK **recvx_actor_spider_collision(BH_PWORK *actor,unsigned offset);
BH_PWORK **recvx_actor_spider_children(BH_PWORK *actor,unsigned index);
BH_PWORK *recvx_actor_spider_child_pointer(BH_PWORK *actor,BH_PWORK **pointer);
void recvx_actor_spider_child_created(BH_PWORK *actor,BH_PWORK **pointer,BH_PWORK *child);
void recvx_actor_spider_leader_created(BH_PWORK *actor,BH_PWORK *leader);
BH_PWORK *recvx_actor_spider_leader(BH_PWORK *actor);
BH_PWORK *recvx_actor_spider_parent(BH_PWORK *actor);
unsigned char *recvx_actor_spider_child_mode(BH_PWORK *actor,unsigned index,unsigned offset);
int *recvx_actor_spider_child_counter(BH_PWORK *actor,unsigned index,unsigned offset);
O_WORK *recvx_actor_spider_leg_work(BH_PWORK *actor);
O_WORK *recvx_actor_spider_model_work(BH_PWORK *actor,unsigned count);
ML_WORK *recvx_actor_spider_baby_model(BH_PWORK *actor,int ordinal);
void recvx_actor_spider_object_owner(const NJS_CNK_OBJECT *object);
void recvx_actor_spider_flags_publish(const NJS_CNK_OBJECT *object);
MN_WORK *recvx_actor_spider_motion(BH_PWORK *actor,int motion);
RecvxSpiderMotionOperand recvx_actor_spider_track(BH_PWORK *actor,int motion,unsigned channel);
float recvx_actor_spider_translation(RecvxSpiderMotionOperand *operand);
int recvx_actor_spider_angle(RecvxSpiderMotionOperand *operand);
int recvx_actor_spider_angle_at(RecvxSpiderMotionOperand operand,unsigned axis);
NJS_VECTOR *recvx_actor_spider_translation3(RecvxSpiderMotionOperand operand,NJS_VECTOR *value);
int recvx_actor_grab_profile(int profile);
unsigned recvx_actor_spider_index(int index,unsigned count);
void recvx_raw_bhEne_SetBloodstain(BH_PWORK *,int,int,NJS_POINT3 *);
void recvx_raw_bhEff301(O_WRK *effect);
void bhEff301(O_WRK *effect);
int recvx_actor_bloodstain_int(float value);
unsigned recvx_actor_bloodstain_counter(void);
unsigned char recvx_actor_bloodstain_atr_type(const unsigned char *record);
void recvx_actor_bloodstain_enqueue(O_WRK *effect);
int recvx_actor_bloodstain_camera(NJS_POINT3 *,NJS_POINT3 *,NJS_POINT3 *,float,float);
unsigned recvx_actor_bloodstain_camera_flags(void);
unsigned recvx_actor_bloodstain_gidx(O_WRK *effect);
void recvx_actor_bloodstain_enqueue2d(O_WRK *effect);
unsigned recvx_actor_mince_blood_type(BH_PWORK *actor);
void recvx_actor_mince_texture(int index,BH_PWORK *actor,unsigned model);
UV_WORK *recvx_actor_mince_uv(UV_WORK **tables,int motion,int frame);
void bhEff_E00_Mince(O_WRK *effect);
void recvx_raw_bhEff_E00_Mince(O_WRK *effect);
void recvx_actor_spider_acid_texture(int index,BH_PWORK *actor);
UV_WORK *recvx_actor_spider_acid_uv(UV_WORK **tables,int motion,int frame);
void bhEff_E03_Acid(O_WRK *effect);
void recvx_raw_bhEff_E03_Acid(O_WRK *effect);
int bhEne_CheckPlayEffectSE(int sound);
void recvx_actor_spider_shadow_id(int index);
BH_PWORK *recvx_actor_spider_shadow_parent(O_WRK *effect);
void njGetMatrix(NJS_MATRIX *destination);
float njOuterProduct(const NJS_VECTOR *a,const NJS_VECTOR *b,NJS_VECTOR *result);
void recvx_actor_spider_rotate(NJS_MATRIX *matrix,NJS_VECTOR *axis,int angle);
int recvx_actor_spider_asin(float value);

void recvx_raw_zombie_expansion_init(BH_PWORK *actor);
void recvx_raw_zombie_init(BH_PWORK *actor);
void bhEne01(BH_PWORK *actor);
void recvx_raw_bhEne04_Init(BH_PWORK *actor);
RECVX_ACTOR_NORETURN void recvx_actor_source_require(const char *reason);
RECVX_ACTOR_NORETURN void recvx_actor_source_invalid(const char *reason);
unsigned recvx_actor_cerberus_index(unsigned index, unsigned count);
void bhEne26(BH_PWORK *actor);
void recvx_raw_bhEne26(BH_PWORK *actor);
unsigned char *recvx_actor_anatomist_allocate(BH_PWORK *actor);
ATR_WORK **recvx_actor_anatomist_collision(BH_PWORK *actor);
void recvx_actor_anatomist_clear_collision(BH_PWORK *actor);
void bhEne09(BH_PWORK *actor);
void recvx_raw_bhEne09(BH_PWORK *actor);
void bhEne02(BH_PWORK *actor);
void recvx_raw_bhEne02(BH_PWORK *actor);
void bhEne02sub(BH_PWORK *actor);
void recvx_raw_bhEne02sub(BH_PWORK *actor);
unsigned char *recvx_actor_worm_allocate(BH_PWORK *actor);
BH_PWORK **recvx_actor_worm_child(BH_PWORK *actor,unsigned index);
BH_PWORK *recvx_actor_worm_spawn(BH_PWORK *actor,ETTY_WORK *entry);
ATR_WORK **recvx_actor_worm_collision(BH_PWORK *actor,unsigned offset);
ATR_WORK *recvx_actor_worm_wall_slot(void);
float *recvx_actor_worm_camera_axis(unsigned axis);
void recvx_actor_worm_trans(BH_PWORK *actor,int angle,NJS_POINT3 *track,unsigned count);
float recvx_actor_worm_shape(P_WORK *track,unsigned count,int key);
void recvx_actor_worm_event_slot(int slot);
unsigned int recvx_raw_bhMotionPosSetEnePly(void);
EXP_WORK *recvx_actor_worm_player_expansion(void);
int recvx_actor_source_motion_position_event(RecvxActorSourceState *,RecvxActorSourceRef,unsigned,const unsigned char [4]);
int recvx_actor_worm_sand_event_angle(void);
unsigned int recvx_raw_bhEffectSandSet(void);
int recvx_actor_source_worm_sand_event(RecvxActorSourceState *state,RecvxActorSourceRef target,unsigned record,const unsigned char operand[12]);
P_WRK *recvx_actor_worm_particle_work(O_WRK *effect);
int recvx_actor_effect_palette_bank(int texture);
void bhEff160(O_WRK *effect);
void bhEff161(O_WRK *effect);
void bhEff170(O_WRK *effect);
void bhEff171(O_WRK *effect);
void bhEff215(O_WRK *effect);
void bhEff216(O_WRK *effect);
void bhEff217(O_WRK *effect);
void bhEff_E02_SandDust(O_WRK *effect);
void bhEff_E02_SandParticle(O_WRK *effect);
void bhEne_CallSE_EX(BH_PWORK *actor,NJS_POINT3 *position,int sound,int fade);
void bhEne_CallEffectSE(NJS_POINT3 *position,int sound);
void bhEne_SetSEPan(BH_PWORK *actor,NJS_POINT3 *position,int sound);
void bhEne_SetBloodstain(BH_PWORK *actor,int type,int node,NJS_POINT3 *offset);
unsigned char *recvx_actor_bandersnatch_allocate(BH_PWORK *actor);
ATR_WORK **recvx_actor_bandersnatch_collision(BH_PWORK *actor,unsigned offset);
void recvx_actor_bandersnatch_clear_collision(BH_PWORK *actor);
float recvx_actor_bandersnatch_arm_length(BH_PWORK *actor);
void recvx_actor_bandersnatch_store_arm_length(BH_PWORK *actor, float value);
void recvx_actor_bandersnatch_mark_arm_length(BH_PWORK *actor, unsigned undefined);
void bhEne07(BH_PWORK *actor);
void bhEne08(BH_PWORK *actor);
void bhEne15(BH_PWORK *actor);
void recvx_raw_bhEne15(BH_PWORK *actor);
void bhEff_E15_Poison(O_WRK *effect);
void recvx_actor_nosferatu_poison_bind(int index,BH_PWORK *boss);
BH_PWORK *recvx_actor_nosferatu_poison_parent(O_WRK *effect);
void recvx_actor_nosferatu_poison_sound(O_WRK *effect);
unsigned char *recvx_actor_nosferatu_allocate(BH_PWORK *actor);
int recvx_actor_nosferatu_work_owned(const RecvxActorSourceState *state,const BH_PWORK *actor);
void recvx_actor_nosferatu_multiply_damage(BH_PWORK *actor, int factor);
unsigned recvx_actor_nosferatu_mode(unsigned mode, unsigned count);
int recvx_actor_nosferatu_motion_frames(BH_PWORK *actor);
int recvx_actor_nosferatu_player_motion_frames(void);
unsigned recvx_actor_nosferatu_reaction_motion(int motion);
void recvx_actor_nosferatu_gameover(void);
void bhEne53(BH_PWORK *actor);
void bhEne54(BH_PWORK *actor);
void bhEne55(BH_PWORK *actor);
void recvx_raw_bhEne53(BH_PWORK *actor);
NJS_CNK_MODEL *recvx_actor_core53_material(BH_PWORK *actor,const NJS_CNK_OBJECT *root);
void recvx_actor_core53_sound(BH_PWORK *actor,NJS_POINT3 *position,int number);
void bhEne56(BH_PWORK *actor);
O_WRK *recvx_actor_ufo_object(int index);
void recvx_actor_ufo_link(O_WRK *object, BH_PWORK *parent);
void recvx_actor_system_sound(int parameter, int number);
void bhEff133(O_WRK *effect);
int16_t recvx_actor_thermometer_texture(void);
void bhEff134(O_WRK *effect);
void bhEff135(O_WRK *effect);
void bhEff136(O_WRK *effect);
void recvx_actor_afterimage_arena(void);
void recvx_actor_afterimage_reserve(O_WRK *effect, BH_PWORK *actor);
BH_PWORK *recvx_actor_afterimage_parent(const O_WRK *effect);
void recvx_actor_afterimage_capture(O_WRK *effect, BH_PWORK *actor);
void recvx_actor_afterimage_enqueue(O_WRK *effect);
void bhEff137(O_WRK *effect);
void bhEff138(O_WRK *effect);
void recvx_actor_hydraulic_draw_callback(void *effect);
unsigned recvx_actor_hydraulic_background(unsigned replacement);
struct CAM_WORK *recvx_actor_monitor_camera(void);
void recvx_actor_monitor_set_cut(int cut,int forced);
void recvx_actor_monitor_draw_callback(void *effect);
void recvx_actor_ufo_draw_callback(void *effect);
unsigned recvx_actor_ufo_flags_get(unsigned field);
void recvx_actor_ufo_flags(unsigned field, unsigned clear, unsigned set);
void recvx_actor_ufo_fixed_camera(unsigned short camera);
unsigned recvx_actor_ufo_fade_color(void);
void recvx_actor_ufo_fade(unsigned color, float frames);
void recvx_actor_ufo_stand(void);
void recvx_actor_ufo_stop_sound(void);
void recvx_actor_ufo_enqueue(O_WRK *effect);
int recvx_actor_ufo_increment(int value);
void recvx_raw_bhEne07(BH_PWORK *actor);
unsigned char *recvx_actor_bat_allocate(BH_PWORK *actor,int bytes,int alignment);
ATR_WORK **recvx_actor_bat_collision_slot(BH_PWORK *actor,unsigned index);
void *recvx_actor_bat_track(BH_PWORK *actor,unsigned motion,unsigned channel);
int recvx_actor_bat_frame(BH_PWORK *actor,unsigned motion,int frame);
void njPushMatrixEx(void);
void njPopMatrixEx(void);
void bhEne16(BH_PWORK *actor);
void recvx_raw_bhEne16(BH_PWORK *actor);
unsigned char *recvx_actor_alfred_allocate(BH_PWORK *actor);
O_WRK *recvx_actor_alfred_effect(BH_PWORK *actor);
ATR_WORK *recvx_actor_alfred_wall(BH_PWORK *actor);
O_WORK *recvx_actor_alfred_player_nodes(void);
O_WORK *recvx_actor_alfred_root(BH_PWORK *actor);
int *recvx_actor_alfred_angles(BH_PWORK *actor);
void recvx_actor_alfred_effect_bind(BH_PWORK *actor, int slot);
void bhEne11(BH_PWORK *actor);
void recvx_raw_bhEne11(BH_PWORK *actor);
void bhEne11_LightControl(BH_PWORK *actor,int selector);
unsigned char *recvx_actor_spotter_allocate(BH_PWORK *actor);
ATR_WORK **recvx_actor_spotter_wall(BH_PWORK *actor);
const float *recvx_actor_wall_basis(BH_PWORK *actor,unsigned offset);
void recvx_actor_spotter_bind(BH_PWORK *actor,int slot);
O_WRK *recvx_actor_spotter_light(BH_PWORK *actor,int required);
unsigned char *recvx_actor_spotter_reserve(O_WRK *effect,O_WRK *scratch);
unsigned char *recvx_actor_spotter_workspace(O_WRK *effect);
void recvx_actor_spotter_draw_callback(void *effect);
void bhEff_E11_SearchLight(O_WRK *effect);
void recvx_raw_bhEff_E11_SearchLightDraw(O_WRK *effect);
int recvx_actor_source_spotter_light_event(RecvxActorSourceState *s,RecvxActorSourceRef ref,unsigned selector);
void bhEff_E16_LaserSight(O_WRK *effect);
void bhEff_E16_LaserSightDraw(O_WRK *effect);
void recvx_actor_alfred_draw_callback(void *effect);
void recvx_raw_bhEff_E16_LaserSightDraw(O_WRK *effect);
int bhEne16_GetEffNum(BH_PWORK *actor);
NJS_POINT3 *bhEne16_GetEffPos(BH_PWORK *actor);
void bhEne16_AddEffPos(BH_PWORK *actor,NJS_POINT3 *position);
int bhEff_E11_CheckCollisionPlayer(NJS_POINT3 *first,NJS_POINT3 *last);
int bhCollisionCheckL2PL(NJS_POINT3 *first,NJS_POINT3 *last,NJS_POINT3 *area,int count);
typedef struct RecvxActorLaserRenderState { unsigned source,destination,fog; NJS_MATRIX matrix; } RecvxActorLaserRenderState;
void recvx_actor_laser_state_get(RecvxActorLaserRenderState *state);
void recvx_actor_laser_state_set(const RecvxActorLaserRenderState *state);
void recvx_actor_laser_blend(int destination,int mode);
void recvx_actor_laser_fog(unsigned enabled);
void recvx_actor_laser_point4(NJS_MATRIX *matrix,RecvxActorLaserPoint4 *point,RecvxActorLaserPoint4 *result);
void recvx_actor_laser_line(NJS_POINT3COL *points,int count,unsigned attributes);
void recvx_actor_laser_polygon(NJS_POINT3COL *points,int count,unsigned attributes);

ATR_WORK *bhCheckFloorEnemy(int floor, float x, float z);
void bhEne04(BH_PWORK *actor);
void bhEne_HitCheckParts(BH_PWORK *actor,NJS_POINT3 *position);
void recvx_raw_bhEne04(BH_PWORK *actor);
void bhEne04_MainLoop(BH_PWORK *actor);
void recvx_raw_bhEne04_MainLoop(BH_PWORK *actor);
void bhEne04_Init(BH_PWORK *actor);
ATR_WORK *recvx_actor_cerberus_collision(BH_PWORK *actor,unsigned offset);
O_WRK *recvx_actor_cerberus_object(unsigned index);
unsigned recvx_actor_cerberus_wire_angle(unsigned angle);
O_WRK *recvx_actor_cerberus_objects(void);
unsigned char *recvx_actor_cerberus_allocate(BH_PWORK *actor);
/* Validation of the complete initializer only; not an ID4 frame controller.
 * Late rejection retains earlier source scalar writes/allocations. */
int recvx_actor_source_cerberus_init(RecvxActorSourceState *state,
    RecvxActorSourceRef actor);
/* Isolated source motion step, not a complete ID4 frame. Rejected calls
 * retain preceding scalar/effect writes; result is published on success only. */
int recvx_actor_source_cerberus_motion(RecvxActorSourceState *state,
    RecvxActorSourceRef actor, int *motion_result);
/* Original damage calculation using this actor ID's exact source tables.
 * No HP/effect, hit cleanup or full controller dispatch is implied. */
int recvx_actor_source_calc_damage(RecvxActorSourceState *state,
    RecvxActorSourceRef actor);
/* The complete source damage-mode selection; does not sample its motion. */
int recvx_actor_source_cerberus_damage_mode(RecvxActorSourceState *state,
    RecvxActorSourceRef actor);
/* Complete source HP/sound/blood/fire/acid writer. Missing consumers reject
 * at their source call site and retain preceding HP/cooldown/effect writes. */
int recvx_actor_source_cerberus_damage_add(RecvxActorSourceState *state,
    RecvxActorSourceRef actor);
void bhEne04_DamageAdd(BH_PWORK *actor);
void recvx_raw_bhEne04_DamageAdd(BH_PWORK *actor);
void bhEne04_ChgDmgMode(BH_PWORK *actor);
int bhEne04_ChgMtn(BH_PWORK *actor, unsigned no, int frame, int rate);
int bhEne04_SetMtn(BH_PWORK *actor);
int recvx_raw_bhEne04_SetMtn(BH_PWORK *actor);
void bhEne04_CheckMtnTbl(BH_PWORK *actor, int frame);
void bhEne04_SePlay(BH_PWORK *actor, int sound);
void recvx_actor_request_enemy_sound(unsigned slot, NJS_POINT3 *position, int sound);
void recvx_actor_cerberus_clear_collision(BH_PWORK *actor);
ATR_WORK **recvx_actor_cerberus_collision_slot(BH_PWORK *actor, unsigned offset);
void bhEne04_CollCheckWall(BH_PWORK *actor);
void recvx_raw_bhEne04_CollCheckWall(BH_PWORK *actor);
void bhEne04_CollisionCheck(BH_PWORK *actor);
void bhEne04_PlayerLink(BH_PWORK *player, BH_PWORK *actor);
void bhEne04_SetCollision(BH_PWORK *actor);
/* Original post-motion collision -> player link -> model -> capsule order.
 * No AI, damage or wire/countdown dispatch is implied by this isolated entry. */
int recvx_actor_source_cerberus_post_motion(RecvxActorSourceState *state,
    RecvxActorSourceRef actor);
void recvx_raw_bhEne01_Move(BH_PWORK *actor);
extern void (*bhEne01_MoveTypeW[16])(BH_PWORK *actor);
extern void (*bhEne01_MoveTypeB[16])(BH_PWORK *actor);
void recvx_raw_bhEne01(BH_PWORK *actor);
int bhEne01_SetMtn(BH_PWORK *actor);
int recvx_raw_bhEne01_SetMtn(BH_PWORK *actor);
void bhEne_Event(BH_PWORK *actor);
void recvx_raw_bhEne_Event(BH_PWORK *actor);
void bhSubpl(BH_PWORK *actor);
void recvx_raw_bhSubpl(BH_PWORK *actor);
void bhAddSpeed(BH_PWORK *actor, int angle);
/* Complete source body called only after the live actor owner facade admits
 * the BH_PWORK.  Source callers continue using bhAddSpeed above. */
void recvx_raw_bhAddSpeed(BH_PWORK *actor, int angle);
void mv00_subpl0Ex(BH_PWORK *actor);
float njSin(int angle);
float njCos(int angle);
int njArcTan2(float x, float z);
void bhEne01_LinkFireEffect(BH_PWORK *actor, int type);
void recvx_raw_bhEne01_LinkFireEffect(BH_PWORK *actor, int type);
void bhEff_Sub350(O_WRK *effect);
void bhEff_Sub351(O_WRK *effect);
void bhEff_Sub352(O_WRK *effect);
void recvx_actor_zombie_acid_record(int index, BH_PWORK *actor);
void recvx_actor_zombie_acid_sound(O_WRK *effect);
void recvx_actor_zombie_acid_hit_parts(NJS_POINT3 *position);
void bhEff_E00_Acid(O_WRK *effect);
void bhEff_E00_AcidGenerator(O_WRK *effect);
void bhEff_E00_BloodBurst(O_WRK *effect);
void bhEff_E00_Blood(O_WRK *effect);
void recvx_actor_blood_burst_validate(O_WRK *effect);
void recvx_actor_blood_sprite_validate(O_WRK *effect);
void bhEff_SetUVInfo(O_WRK *effect, UV_WORK *uv, float base_size);
void bhEff_SetBaseColor(O_WRK *effect, unsigned color);
void bhEne_SetBlood(BH_PWORK *actor, unsigned char type, BT_WORK *table);
void bhEne_QuickSort(WORK *work, int first, int last);
int bhEne_SetDFireEffect(BH_PWORK *actor, int node, BT_WORK *table, int type);
void bhEne_SetDFireEffect2(BH_PWORK *actor, int node, BT_WORK *table, int type);
int bhEne_SetSanEffect(BH_PWORK *actor, int node, BT_WORK *table);
int bhEne_SetSanEffect2(BH_PWORK *actor, int node, BT_WORK *table);
float njScalor2(NJS_VECTOR *vector);
void bhEff005(O_WRK *effect);
void bhEff302(O_WRK *effect);
void bhEff304(O_WRK *effect);
void bhEff303(O_WRK *effect);
void bhEff305(O_WRK *effect);
void bhEff306(O_WRK *effect);
void bhEff30a(O_WRK *effect);
void bhEff307(O_WRK *effect);
void bhEff30c(O_WRK *effect);
void bhEff308(O_WRK *effect);
void recvx_raw_tyrant_spark_draw(R08_WORK *work);
RecvxRoomLightView *recvx_actor_tyrant_spark_light(void *context);
void recvx_raw_tyrant_trail_draw(R07_WORK *work);
void recvx_actor_emit_tyrant_trail(const NJS_TEXTURE_VTX *vertices, int textured);
typedef struct RecvxActorTrailQuad {
    NJS_TEXTURE_VTX vertices[4];
    int textured;
    /* Relative slot inside the SYSTEM effect atlas; UINT32_MAX when the
     * caller's own texture owner selects it (the tyrant trail). */
    unsigned texture_slot;
    NJS_POINT3 billboard_center; /* RAP blood quads carry camera-local corners. */
} RecvxActorTrailQuad;
void recvx_actor_emit_rap_blood_quad(const NJS_TEXTURE_VTX *vertices,
    const NJS_POINT3 *center, unsigned texture_slot);
int recvx_actor_source_trail_quads(RecvxActorSourceState *state, unsigned slot,
    RecvxActorTrailQuad *quads, unsigned capacity, unsigned *count);
int recvx_actor_source_rap_blood_quads(RecvxActorSourceState *state, unsigned slot,
    RecvxActorTrailQuad *quads, unsigned capacity, unsigned *count);
void bhEff349(O_WRK *effect);
void njAddVector(NJS_VECTOR *destination, const NJS_VECTOR *source);
O_WRK *recvx_raw_bhSetEffParticle(BH_PWORK *, int, NJS_POINT3 *, NJS_POINT3 *, unsigned int, int);
void recvx_actor_particle_link_record(O_WRK *, BH_PWORK *);
O_WRK *recvx_raw_bhSetEffParticleMk2(BH_PWORK *, int, NJS_POINT3 *, NJS_POINT3 *, unsigned int, unsigned int, int);
int recvx_actor_source_event_blood_set(RecvxActorSourceState *s, BH_PWORK *actor,
    unsigned char type, NJS_POINT3 *offset, short angle);
int recvx_actor_source_event_blood_pool(RecvxActorSourceState *s, const unsigned char **cursor);
int recvx_actor_source_event_shadow(RecvxActorSourceState *s, RecvxActorSourceRef parent,
    float x, float y, float z);
void recvx_actor_shadow_enqueue(O_WRK *effect);
unsigned int recvx_raw_bhEffBloodPoolSet2(const unsigned char **cursor);
int recvx_actor_source_event_particle_ex(RecvxActorSourceState *state, unsigned weapon,
    const float position[3], const float direction[3], uint32_t source_color, uint32_t destination_color);
int recvx_actor_weapon_hit_effect(unsigned weapon);
int recvx_actor_particle_draw_kind(unsigned movement);
int recvx_actor_source_event_particle(RecvxActorSourceState *state, unsigned weapon,
    const float position[3], const float direction[3], uint32_t color);
typedef struct RecvxActorParticleLine {
    float position[2][3];
    uint32_t color[2];
} RecvxActorParticleLine;
void recvx_raw_bhEff_PtclLineDraw(O_WRK *effect);
void recvx_actor_emit_particle_line(NJS_POINT3COL *points, int count, unsigned attributes);
int recvx_actor_source_particle_lines(RecvxActorSourceState *state, unsigned effect,
    RecvxActorParticleLine *lines, unsigned capacity, unsigned *count);
int recvx_actor_source_fire_tick(RecvxActorSourceState *state, uint32_t point_flags,
    const float camera_direction[3]);
void bhEne01_PlayerLink(BH_PWORK *player, BH_PWORK *actor);
void recvx_actor_player_link_matrix(BH_PWORK *player);
void bhEne01_RotNeck(BH_PWORK *actor, int node, BH_PWORK *player, int player_node);
void recvx_raw_bhEne01_RotNeck(BH_PWORK *actor, int node, BH_PWORK *player, int player_node);
int recvx_raw_bhEne01_SideRotNeck(BH_PWORK *actor, int node, NJS_VECTOR *target,
    int neck_y, int neck_y_max, int angle);
int recvx_actor_neck_parent_yaw(BH_PWORK *actor);
void bhEne01_CollCheckPush(BH_PWORK *actor, BH_PWORK *first);
void recvx_raw_bhEne01_CollCheckPush(BH_PWORK *actor, BH_PWORK *first);
void bhEne01_CollCheckWall(BH_PWORK *actor);
void recvx_raw_bhEne01_CollCheckWall(BH_PWORK *actor);
ATR_WORK **recvx_actor_zombie_line_slot(BH_PWORK *actor);
ATR_WORK *bhCollisionCheckLine(NJS_VECTOR *first, NJS_VECTOR *last);
ATR_WORK *recvx_raw_bhCollisionCheckLine(NJS_VECTOR *first, NJS_VECTOR *last);
void bhCheckDansa(BH_PWORK *actor);
int bhCheckWallEx(BH_PWORK *actor,NJS_POINT3 *position,NJS_POINT3 *previous,float radius,float height);
void bhCheckWall(BH_PWORK *actor);
void recvx_actor_worm_wall_query(BH_PWORK *parent,BH_PWORK *query);
int recvx_actor_wall_query_floor(const BH_PWORK *actor);
int recvx_raw_bhCheckWallEx(BH_PWORK *actor,NJS_POINT3 *position,NJS_POINT3 *previous,float radius,float height);
void bhSetDansaLimitAtari(BH_PWORK *actor);
ATR_WORK *bhCheckDansaAtari(int floor,float x,float z);
void recvx_actor_wall_owner(void);
void recvx_actor_wall_record(const ATR_WORK *wall);
void recvx_actor_dansa_record(const ATR_WORK *record);
void recvx_actor_dansa_query(int floor,float x,float z);
void recvx_actor_dansa_query_record(const ATR_WORK *record);
void recvx_actor_dansa_actor(BH_PWORK *actor);
float recvx_actor_dansa_height(const ATR_WORK *record);
short recvx_actor_wall_push_increment(short count);
short recvx_actor_wall_push_index(int index);
float recvx_actor_wall_sqrt(float value);
int recvx_actor_wall_angle(float x,float z);
float recvx_actor_wall_floor(int floor);
void recvx_actor_wall_distance(NJS_POINT3 *point,NJS_LINE *line,NJS_POINT3 *cross);
int recvx_actor_collision_box(ATR_WORK *wall,NJS_POINT3 *position,float radius,float height,unsigned mask);
ATR_WORK *recvx_actor_dansa_previous(BH_PWORK *actor);
ATR_WORK *recvx_actor_dansa_publish(BH_PWORK *actor,ATR_WORK *record);
ATR_WORK *recvx_actor_dansa_append(void);
void recvx_actor_source_retire_dansa(RecvxActorSourceState *state);
ATR_WORK *bhCheckWallType(NJS_POINT3 *position,unsigned flags,float radius,float height);
int bhCheckInnerTriangle(ATR_WORK *wall,NJS_POINT3 *position,float radius,float height);
int recvx_raw_bhCheckInnerTriangle3(ATR_WORK *wall,NJS_POINT3 *position);
void bhEne_CalcPartsPos(BH_PWORK *actor,NJS_MATRIX *matrix,NJS_POINT3 *position,char *tree,int count,int clear);
void recvx_raw_bhEne_CalcPartsPos(BH_PWORK *actor,NJS_MATRIX *matrix,NJS_POINT3 *position,char *tree,int count,int clear,const char *tree_base,size_t tree_bytes);
/* Explicit sizeof source locals is call-scoped; no borrowed pointer persists. */
void recvx_actor_parts_position_local(BH_PWORK *actor,NJS_MATRIX *matrix,NJS_POINT3 *position,char *tree,int count,int clear,size_t tree_bytes);
void recvx_actor_parts_tree_span(const char *tree,const char **base,size_t *bytes);
/* Checked at each original tree dereference, preserving earlier matrix writes. */
void recvx_actor_parts_node(BH_PWORK *actor,const char *tree,const char *tree_base,size_t tree_bytes);
NJS_MATRIX *recvx_actor_parts_matrix(NJS_MATRIX *matrix);
/* Used only at original Common24/25/34 child operands, after prior writes. */
BH_PWORK *recvx_actor_common_child(BH_PWORK *parent);
NJS_CNK_OBJECT *recvx_actor_model_object(ML_WORK *model, int node);
void recvx_actor_model_flags_publish(ML_WORK *model, int node);
NJS_MATRIX *recvx_actor_model_joint_matrix(ML_WORK *model, int node);
ML_WORK *recvx_actor_damage_effect_model(ML_WORK *model);
O_WORK *recvx_actor_model_joint_work(ML_WORK *model,int node);
BT_WORK *recvx_actor_damage_effect_table_row(BT_WORK *base,int node);
NJS_MATRIX *recvx_actor_fix_parent_matrix(BH_PWORK *actor);
ATR_WORK *bhEne_CollisionCheckWall2(BH_PWORK *actor,NJS_POINT3 *position,NJS_POINT3 *previous,NJS_POINT3 *delta,float radius,float height);
void njGetTranslation(NJS_MATRIX *matrix,NJS_POINT3 *position);
float njInvertSqrt(float value);
float njScalor(NJS_VECTOR *vector);
float njInnerProduct(NJS_VECTOR *first,NJS_VECTOR *second);
float njDistanceP2P(NJS_POINT3 *first,NJS_POINT3 *second);
float njDistanceP2L(NJS_POINT3 *point,NJS_LINE *line,NJS_POINT3 *cross);
float njDistanceL2L(NJS_LINE *first,NJS_LINE *second,NJS_POINT3 *cross1,NJS_POINT3 *cross2);
int njCollisionCheckSS(NJS_SPHERE *first,NJS_SPHERE *second);
int njCollisionCheckSC(NJS_SPHERE *sphere,NJS_CAPSULE *capsule);
int njCollisionCheckCC(NJS_CAPSULE *first,NJS_CAPSULE *second);
int njCheckPlane4AndLine(NJS_POINT3 *p1,NJS_POINT3 *p2,NJS_POINT3 *p3,NJS_POINT3 *p4,NJS_POINT3 *normal,NJS_LINE *line);
int njCollisionCheckBC(NJS_BOX *box,NJS_CAPSULE *capsule);
int njIsParalellL2PL(NJS_LINE *line,NJS_PLANE *plane);
int recvx_raw_npCollisionCheckSC(NJS_SPHERE *sphere,NJS_CAPSULE *capsule);
int npCollisionCheckCC(NJS_CAPSULE *first,NJS_CAPSULE *second);
void recvx_actor_player_gun_validate(GA_WORK *shot);
void recvx_actor_gun_target_capsule(const BH_PWORK *target);
NJS_POINT3 recvx_actor_muzzle_offset(unsigned weapon);
void recvx_actor_shoulder_shot(GA_WORK *shot,int node);
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
void recvx_actor_trace_wall(const NJS_POINT3 *position);
#endif
int recvx_actor_player_line_wall(NJS_LINE *line, unsigned int flags, float *distance);
int recvx_actor_pickup_clear(RecvxActorSourceState *s,const float from[3],const float delta[3]);
int recvx_actor_shoulder_wall(RecvxActorSourceState *state, const float from[3],
    const float delta[3], float *fraction);
void recvx_raw_bhCheckBombAtari(NJS_POINT3 *position,float radius,int maximum,int minimum);
void bhCheckBombAtari(NJS_POINT3 *position,float radius,int maximum,int minimum);
void recvx_actor_source_explosion(NJS_POINT3 *position);
int recvx_actor_bomb_model_count(const BH_PWORK *actor);
void recvx_actor_bomb_joint(const BH_PWORK *actor,int joint);
void recvx_actor_bomb_delta(int *value,int delta);
/* bhControlPlayer publishes its capsule from evaluated nodes4/0, not the
 * movement cylinder. Call after refreshing the authoritative model work. */
void recvx_raw_player_capsule(void);
int recvx_actor_source_player_capsule(RecvxActorSourceState *state);
/* Original light101 branch; checked room projection supplies scalar work. */
void recvx_raw_explosion_light_tick(LGT_WORK *light,float color[3]);
/* Original blast writes the same player/enemy source work as their controllers.
 * Source partial writes remain observable if a later service rejects. */
int recvx_actor_source_bomb_damage(RecvxActorSourceState *state,
    const float position[3],float radius,int maximum,int minimum);
int recvx_actor_player_gun_model_count(const BH_PWORK *actor);
unsigned int *recvx_actor_player_hand_flags(void);
unsigned char *recvx_actor_player_hand_mode(void);
unsigned int *recvx_actor_player_hand_node_flags(unsigned node);
int recvx_actor_player_gun_joint(const BH_PWORK *actor,int joint);
void recvx_actor_cpcl_row(const BH_PWORK *actor,const CPCL *row);
int recvx_actor_cpcl_row_owned(const CPCL *initial,const CPCL *row);
const short *recvx_actor_gun_damage_row(const BH_PWORK *actor,const short table[31][22]);
int recvx_actor_gun_damage_weapon(int weapon);
int bhCheckC2Wall(NJS_CAPSULE *capsule);
int recvx_raw_CheckCollision4Sound(unsigned room_flags,const float camera[3],NJS_POINT3 *position);
void recvx_actor_sound_wall_owner(void);
void recvx_actor_sound_wall_record(const ATR_WORK *wall);
/* Read-only source query: no effect projection or device submission. */
int recvx_actor_source_sound_collision(RecvxActorSourceState *state,unsigned room_flags,
    const float camera[3],const float position[3],int *attenuation);
int bhCheckC2WallN(NJS_CAPSULE *capsule,unsigned flags);
int bhSearchNearEnemyB(NJS_POINT3 *position,int angle,int range,float length);
void bhCPM1_act_atk(void);
void recvx_raw_player_firearm_entry(void);
int recvx_actor_source_player_firearm(RecvxActorSourceState *state, int manual_reload, unsigned held_weapon);
void recvx_raw_bhCheckKnifeAtari(GA_WORK *shot);
void recvx_actor_knife_target_capsule(const BH_PWORK *target);
int recvx_actor_knife_target_damage(const BH_PWORK *target,int joint);
int recvx_actor_source_player_knife_contact(RecvxActorSourceState *state,
    const float tip[3],const float grip[3],int angle_x,int angle_y,int swing_sound);
int *recvx_actor_player_eye_pe_ax(void);
int *recvx_actor_player_eye_pe_pers(void);
int *recvx_actor_player_scope_perspective(void);
void recvx_actor_player_scope_reset_pitch(void);
void recvx_actor_player_scope_vibration(int attribute, int pattern);
void recvx_actor_player_scope_admit(void);
/* Select the one active PP_WORK; embedded work is isolated fallback only. */
PP_WORK *recvx_actor_player_pouch_work(RecvxActorSourceState *state);
int recvx_actor_source_player_pouch(RecvxActorSourceState *state);
void PlyPchMain(BH_PWORK *actor);
void recvx_actor_player_pouch_motion(BH_PWORK *actor, int node);
void recvx_actor_player_pouch_targets(void);
int recvx_actor_player_project_joint(RecvxActorSourceState *state,
    const struct RecvxPlayerResource *resource,unsigned node,float matrix[16]);
const NJS_MATRIX *recvx_actor_player_weapon_joint(BH_PWORK *player,int node,NJS_MATRIX *matrix);
void recvx_actor_player_emit(BH_PWORK *player,int weapon,int node,int hand,int angle,int casing);
void recvx_actor_player_spark(const float position[3],const float direction[3],unsigned first,unsigned last,int type);
int recvx_actor_source_search_near_enemy(RecvxActorSourceState *state,
    const float origin[3],int angle,int range,float length);
float njDistanceP2PL(NJS_POINT3 *point,NJS_PLANE *plane,NJS_POINT3 *cross);
float njDistanceL2PL(NJS_LINE *line,NJS_PLANE *plane,NJS_POINT3 *cross);
void njGetPlaneNormal(NJS_POINT3 *points,NJS_VECTOR *normal);
void bhCheckPlayer(BH_PWORK *actor);
/* Checked original enemy-parent status operand; no effect/player parent tag. */
const O_WRK *recvx_actor_source_link_parent(RecvxActorSourceState *s, const BH_PWORK *actor);
unsigned int recvx_actor_parent_status(const BH_PWORK *actor);
unsigned int *recvx_actor_player_event_flags(unsigned int bit);
void bhCheckEnemies(BH_PWORK *actor);
void recvx_raw_bhCheckPlayer(BH_PWORK *actor);
void recvx_raw_bhCheckEnemies(BH_PWORK *actor);
void recvx_raw_bhCalcModel(BH_PWORK *actor);
/* Reached Event model-only entry. Allocation identity is required; active
 * status is consumed by the existing tree service after original root writes. */
/* Literal bhSetMotion(plp,0,0,NULL), no model/link evaluation. */
int recvx_actor_source_player_event_motion(RecvxActorSourceState *state);
int recvx_actor_source_player_event_model(RecvxActorSourceState *state);
int recvx_actor_source_event_model(RecvxActorSourceState *state, RecvxActorSourceRef ref);
/* Reached bhDrawEnemy or bhDrawEneObject prefix before clip/model rendering. */
int recvx_actor_source_draw_model(RecvxActorSourceState *state,unsigned slot,
    unsigned state_flags,int enemy_object,int *evaluated);
/* FinishRoom borrows a root matrix and typed tree callback on its prepared
 * source session. Unlinked, ordinary roots only; no pool allocation/publication.
 * The descriptor carries no ABI overlay or dummy node/work resources. */
int recvx_actor_source_finish_model(RecvxActorSourceState *state, BH_PWORK *actor,
    RecvxActorSourceService tree, void *context);
void bhCalcTree(float (*matrix)[16], ML_WORK *model);
void njUnitMatrix(float (*matrix)[16]);
void njUnitRotPortion(float (*matrix)[16]);
void njUnitVector(NJS_VECTOR *vector);
void njSinCos(int angle, float *sine, float *cosine);
float njSqrt(float value);
ATR_WORK *bhCheckFloorEffect(int floor, float x, float z);
ATR_WORK *bhCheckWater(NJS_POINT3 *position);
void bhEne_CalcDamage(BH_PWORK *actor, COMBWEP_WORK *weapons, COMBJOINT_WORK *joints);
void recvx_raw_bhEne_CalcDamage(BH_PWORK *actor, COMBWEP_WORK *weapons, COMBJOINT_WORK *joints);
int recvx_actor_damage_tables(unsigned id, COMBWEP_WORK **weapons,
    size_t *weapon_count, COMBJOINT_WORK **joints, size_t *joint_count);
int bhEne_DirCheck(int angle, NJS_VECTOR *vector);
int bhEne_DGDirCheck(BH_PWORK *actor);
/* Complete PS2 bhArcTan2 body.  Callers keep the authored symbol and enter
 * the checked facade; this raw link is generated from zonzon1.c. */
int bhArcTan2(float y, float x);
int recvx_raw_bhArcTan2(float y, float x);
void bhEne01_DamageAdd(BH_PWORK *actor);
void bhEne01_SetBlood(BH_PWORK *actor, int hp);
void recvx_raw_bhEne01_SetBlood(BH_PWORK *actor, int hp);
void recvx_raw_bhEne01_DamageAdd(BH_PWORK *actor);
void recvx_raw_bhEne01_DmgCheckType00(BH_PWORK *actor);
void recvx_raw_bhEne01_DmgCheckType02(BH_PWORK *actor);
int bhEne01_CutLeg(BH_PWORK *actor);
int recvx_raw_bhEne01_CutLeg(BH_PWORK *actor);
void bhEne01_ExpHeadEffect2(BH_PWORK *actor, int type);
void recvx_raw_bhEne01_ExpHeadEffect2(BH_PWORK *actor, int type);
void bhEne01_CutHead(BH_PWORK *actor, int type);
void recvx_raw_bhEne01_CutHead(BH_PWORK *actor, int type);
int recvx_actor_zombie_strong(BH_PWORK *actor);
int recvx_actor_zombie_fast_walk(BH_PWORK *actor);
int recvx_actor_headshot_test(BH_PWORK *actor);
int recvx_actor_grenade_leg(BH_PWORK *actor);
int recvx_actor_handgun_damage(BH_PWORK *actor, int damage);
int recvx_actor_adult_albinoid_handgun_damage(BH_PWORK *actor);
int recvx_actor_terminal(const RecvxActorSourceState *s, const BH_PWORK *actor);
int recvx_actor_aim_dead(const RecvxActorSourceState *s, const BH_PWORK *actor);
void recvx_actor_weapon_lock(BH_PWORK *primary, BH_PWORK *secondary);
int recvx_actor_lock_yaw(BH_PWORK *player, BH_PWORK *actor, int anchored_yaw);
unsigned recvx_actor_turn_distance(int yaw, int facing);
int recvx_actor_aimed_contact(const BH_PWORK *actor);
void recvx_actor_clear_aimed_contact(const BH_PWORK *actor);
void recvx_actor_bullet_critical(BH_PWORK *actor, int damage);
void recvx_actor_normal_bolt_damage(BH_PWORK *actor, int joint, const O_WRK *bolt);
void recvx_actor_effect_link_actor(int effect, BH_PWORK *actor);
void recvx_actor_effect_texture_actor(int effect, BH_PWORK *actor);
int recvx_actor_smoke_texture(unsigned actor_id, unsigned type);
void recvx_actor_effect_texture_copy(int effect, O_WRK *parent);
void bhEne01_NikuhenEffect(BH_PWORK *actor, NJS_POINT3 *position, int count);
void bhEne01_NeckBloodEffect2(BH_PWORK *actor, int type);
void bhEff_Sub356(O_WRK *effect);
void bhEff_Sub362(O_WRK *effect);
void bhEff_Sub363(O_WRK *effect);
void bhEff_Sub370(O_WRK *effect);
void bhEff_Sub371(O_WRK *effect);
void bhEff_Sub372(O_WRK *effect);
void bhEff_Sub373(O_WRK *effect);
ATR_WORK *bhCollisionCheckLine2(NJS_POINT3 *first, NJS_POINT3 *last, unsigned flags, char floor);
ATR_WORK *recvx_raw_bhCollisionCheckLine2(NJS_POINT3 *first, NJS_POINT3 *last, unsigned flags, char floor);
void recvx_raw_bhGetHitCollisionNormal(NJS_POINT3 *normal);
void bhLinkBlood(BH_PWORK *actor, int joint, NJS_POINT3 *direction, float scale);
float recvx_actor_knife_radius(void);
int bhDGCdirCheck(NJS_VECTOR *direction, int angle);
void bhEne01_SePlay(BH_PWORK *actor, NJS_POINT3 *position, int number);
/* Checked native services at the complete original SePlay call sites. */
void recvx_actor_enemy_sound_actor(BH_PWORK *actor);
unsigned recvx_actor_zombie_sound_variant(BH_PWORK *actor);
int recvx_actor_enemy_sound_add(int number, int delta);
int recvx_actor_enemy_sound_check(unsigned slot, int number);
void recvx_actor_enemy_sound_request(unsigned slot, NJS_POINT3 *position, int number);
void recvx_actor_request_player_voice(int number);
void bhEne_GetTranslateMtn(BH_PWORK *actor, int frame, int mode);
void bhEne_GetTranslateMtn2(BH_PWORK *actor, int frame, int mode);
void recvx_raw_bhEne_GetTranslateMtn(BH_PWORK *actor, int frame, int mode);
void recvx_raw_bhEne_GetTranslateMtn2(BH_PWORK *actor, int frame, int mode);
MN_WORK *recvx_actor_translation_motion(BH_PWORK *actor);
/* Call-local address operand only, never persistent gameplay state. */
typedef struct RecvxActorTranslationFrame {
    BH_PWORK *actor;
    const MN_WORK *motion;
    int frame;
} RecvxActorTranslationFrame;
RecvxActorTranslationFrame recvx_actor_translation_frame(BH_PWORK *actor,
    const MN_WORK *motion, int frame);
float recvx_actor_translation_read(RecvxActorTranslationFrame frame, int scalar);
float recvx_actor_translation_delta(float value);
void recvx_actor_translation_round(BH_PWORK *actor);
void recvx_actor_translation_speed(BH_PWORK *actor);
void ikou(BH_PWORK *actor, NJS_POINT3 *position, int angle);
void recvx_raw_ikou(BH_PWORK *actor, NJS_POINT3 *position, int angle);
void bhEne01_KamiEffect(BH_PWORK *actor, int frame);
void bhEne01_WaterEffect(BH_PWORK *actor, int frame);
void bhCalcFixOffset(BH_PWORK *actor, char *tree, NJS_POINT3 *offset, NJS_POINT3 *result);
void recvx_raw_bhCalcFixOffset(BH_PWORK *actor,char *tree,NJS_POINT3 *offset,NJS_POINT3 *result,const char *tree_base,size_t tree_bytes);
void recvx_actor_fix_tree_span(const char *tree,const char **base,size_t *bytes);
int recvx_actor_fix_tree_read(const char *tree,const char *tree_base,size_t tree_bytes,int previous);
void bhEne_GetPartsPos(BH_PWORK *actor,char *tree,NJS_POINT3 *position);
void recvx_raw_bhEne_GetPartsPos(BH_PWORK *actor,char *tree,NJS_POINT3 *position,const char *tree_base,size_t tree_bytes);
void recvx_actor_get_parts_tree_span(const char *tree,const char **base,size_t *bytes);
int recvx_actor_get_parts_tree_read(const char *tree,const char *tree_base,size_t tree_bytes);
void bhEne_SetVibration(int action);
void recvx_raw_bhEne_SetVibration(int action);
void recvx_actor_enemy_vibration(int attribute, int pattern);
int recvx_actor_source_rand(void);
void bhEne01_GetWalkMotion(BH_PWORK *actor);
void bhEne01_CalcEnemy(BH_PWORK *actor);
int recvx_actor_source_set_motion(BH_PWORK *actor, int add, int mode, void *type);
unsigned recvx_actor_motion_flags(BH_PWORK *actor, int node, int mode);
float *recvx_actor_motion_position(BH_PWORK *actor, int node, int mode);
int *recvx_actor_motion_angles(BH_PWORK *actor, int node, int mode);
int recvx_actor_motion_remap(const void *table, const char **bytes, size_t *size);
void bhEff001(O_WRK *effect);
int bhSetShadow(char *joints, unsigned char *parent, int node, float x, float y, float z);
int recvx_raw_bhSetShadow(char *joints, unsigned char *parent, int node, float x, float y, float z);
void recvx_actor_player_material(unsigned part,unsigned color);
void npSetAllMatColor(NJS_CNK_OBJECT *objects, int count, unsigned color);
void recvx_raw_npSetAllMatColor(NJS_CNK_OBJECT *objects, int count, unsigned color);
void bhClrUseKaidanFlag(BH_PWORK *actor);
void recvx_raw_bhClrUseKaidanFlag(BH_PWORK *actor);
void npSetMemoryL(void *destination, size_t words, int value);
void recvx_raw_npSetMemoryL(unsigned int *destination, unsigned int words, int value);
void njCalcPoint(const float (*matrix)[16], const NJS_POINT3 *source, NJS_POINT3 *destination);
int bhEne01_FastCheck(BH_PWORK *actor);
unsigned char *recvx_actor_zombie_allocate(BH_PWORK *actor);
unsigned char *recvx_actor_zombie_stair_record(BH_PWORK *actor);
void recvx_actor_zombie_set_stair_record(BH_PWORK *actor, ATR_WORK *record);
BH_PWORK **recvx_actor_zombie_child_slot(BH_PWORK *actor, unsigned index);
void recvx_actor_zombie_clear_children(BH_PWORK *actor);
void bhEne_SetCallFunc(void (*callback)(BH_PWORK *), unsigned id);
void bhEne01Head(BH_PWORK *actor);
void bhEne01Arm(BH_PWORK *actor);
void bhEne01Leg(BH_PWORK *actor);
void bhEne01Cap(BH_PWORK *actor);
void bhEne01Worm(BH_PWORK *actor);
void bhEne01Bom(BH_PWORK *actor);
void bhEne01Scope(BH_PWORK *actor);
void bhEne01Parent(BH_PWORK *actor);
void recvx_raw_bhEne01Cap_Damage(BH_PWORK *actor);
ATR_WORK *recvx_raw_bhCheckWallRefAngle(NJS_POINT3 *p,unsigned flags,float radius,float height,int *angle);
ATR_WORK *bhCheckWallRefAngle(NJS_POINT3 *p,unsigned flags,float radius,float height,int *angle);
void recvx_raw_bhEne01Head(BH_PWORK *actor);
void recvx_raw_bhEne01Worm(BH_PWORK *actor);
void recvx_raw_bhEne01Arm(BH_PWORK *actor);
void recvx_raw_bhEne01Leg(BH_PWORK *actor);
void recvx_raw_bhEne01Cap(BH_PWORK *actor);
int recvx_actor_source_motion_pause(RecvxActorSourceState *state, RecvxActorSourceRef ref, unsigned selector);
unsigned recvx_raw_bhMotionPauseSet(void);
BH_PWORK *recvx_actor_motion_pause_child(BH_PWORK *actor);
void recvx_raw_bhEne01Bom(BH_PWORK *actor);
void recvx_raw_bhEne01Scope(BH_PWORK *actor);
void bhEne01Scope_Effect(BH_PWORK *actor);
void recvx_raw_bhEne01Scope_Effect(BH_PWORK *actor);
void bhEff_Sub355(O_WRK *effect);
void recvx_raw_bhEne01Parent(BH_PWORK *actor);
void bhEne01Parent_NearestCheck(void);
void bhEne01Parent_NoKaidanCheck(void);
unsigned char *recvx_actor_child_allocate(BH_PWORK *actor, int bytes, int alignment);
void bhCheckEneWorkNum(void);
void bhControlEnemy(void);
void bhSetFloorNum(BH_PWORK *actor);
/* Same complete body with an explicit ground operand. The source name remains
 * a scoped wrapper; isolated initial-state calls need no synthetic actor pool. */
void recvx_raw_bhSetFloorNum(BH_PWORK *actor, const float ground[31]);
void bhEne_InitDamage(BH_PWORK *actor);
void bhControlMask(BH_PWORK *actor);
void bhCalcModel(BH_PWORK *actor);
void bhCalcLinkModel(BH_PWORK *actor);
void recvx_raw_bhCalcLinkModel(BH_PWORK *actor);
/* Checked at the selected original scan branch, before its first dereference. */
void recvx_actor_link_enemy_owner(BH_PWORK *actor);
void recvx_actor_link_effect_owner(O_WRK *effect);
/* Partial original bhDrawMdfEffect placement; no camera/scale in O_WRK.mtx. */
NJS_MATRIX *recvx_actor_modifier_parent_matrix(O_WRK *effect);
void recvx_raw_modifier_matrix(O_WRK *effect);
int recvx_actor_source_modifier_matrix(RecvxActorSourceState *state, unsigned slot);
void njSetMatrix(float (*destination)[16], const float (*source)[16]);
void njMultiMatrix(float (*destination)[16], const float (*source)[16]);
void njPushMatrixEx(void);
void njPopMatrixEx(void);
void njSubVector(NJS_VECTOR *a, const NJS_VECTOR *b);
void njTranslate(float (*matrix)[16], float x, float y, float z);
void njRotateXYZ(float (*matrix)[16], int x, int y, int z);
void njRotateX(float (*matrix)[16], int angle);
void njRotateZ(float (*matrix)[16], int angle);
int bhSetMotion(BH_PWORK *actor, int add, int mode, void *type);
void recvx_raw_actor_common24(void);
void recvx_room_overhauser_spline(const float *points, float answer[3], float frame);
void recvx_raw_actor_common25(void);
void recvx_raw_actor_common34(void);
void npSetMemory(unsigned char *destination, size_t size, int value);
void recvx_actor_source_dispatch(BH_PWORK *actor);
void bhEne19(BH_PWORK *actor);
/* Move/Nage/Damage/Die leaf services: explicit REQUIRED host boundaries. */
typedef struct BP_WORK BP_WORK;
typedef struct EF_WORK EF_WORK;
int bhCdirCheck(int my_ang, int trg_ang);
int bhCheckFloorNum(float py);
int recvx_raw_bhCheckFloorNum(float py);
void recvx_raw_bhSetUseKaidanFlag(BH_PWORK *actor, ATR_WORK *record, int index);
int bhCheckFloorSound(BH_PWORK *actor, int floor, float x, float z);
int recvx_raw_bhCheckFloorSound(BH_PWORK *actor, int floor, float x, float z);
void bhGetObjMotion(BH_PWORK *actor, int node, float *position, int *angles);
void recvx_raw_bhGetObjMotion(BH_PWORK *actor, int node, float *position, int *angles);
void CallPlayerFootStepSe(int floor, int type, int enabled);
void bhCPM2_act_kdu(void);
void bhCPM2_act_kdd(void);
void bhKaidanPlayerMotion(int down, int index);
void bhFixPositionXYZ(BH_PWORK *actor, char *route);
void bhFixPosition(BH_PWORK *actor, char *route);
void recvx_raw_player_stair_interaction(BH_PWORK *actor, ATR_WORK *record, int index);
void recvx_raw_player_stair_motion(void);
void pl_smove08(void);
int recvx_actor_script_empty_stand(const RecvxActorSourceState *state, unsigned target);
void recvx_raw_player_script_control(void);
void recvx_raw_player_script_turn(void);
void recvx_raw_player_script_probe(void);
void recvx_raw_player_script_collision(void);
int recvx_actor_source_player_script_motion(RecvxActorSourceState *state);
void recvx_raw_player_script_floor_effect(void);
void recvx_raw_player_script_ground(void);
int recvx_actor_source_player_script_tail(RecvxActorSourceState *state,int after_model);
void recvx_raw_player_cylinder_effect(BH_PWORK *pw, ATR_WORK *hp, float px, float pz);
void bhCPM0_damage(void);
void bhCPM0_die(void);
void bhCPM0_nage(void);
void bhCPM0_enedam(void);
void bhCPM0_enedie(void);
int recvx_actor_source_player_non_action(RecvxActorSourceState *state);
void recvx_raw_player_death_entry(void);
int recvx_actor_source_player_death(RecvxActorSourceState *state);
int recvx_actor_source_player_damage(RecvxActorSourceState *state);
void recvx_actor_begin_player_grab(void);
int recvx_actor_contact_hp(int before, int after, BH_PWORK *grab);
int recvx_actor_player_invincible(void);
int recvx_actor_infinite_ammo(void);
int recvx_actor_source_cylinder_effect(RecvxActorSourceState *state, ATR_WORK *wall, float dx, float dz);
void recvx_raw_player_stair_rate(void);
void recvx_raw_player_stair_release(void);
/* Ordinary stair and climb up/down phases plus original motion/anchor tail.
 * begin: 0 continuous tick, 1 interaction (UINT32_MAX: edge descent),
 * 2 scripted stairs. Static/dynamic indices share authored order. Partial writes
 * remain on rejection; caller must stop rather than replay this call. */
void CallPlayerActionSe(int number,int enabled);
void recvx_actor_push_vibration(int attribute,int pattern);
O_WRK *recvx_raw_bhSetObject(ETTY_WORK *entry,int index,unsigned char *parent,O_WRK *destination);
O_WRK *recvx_raw_bhSetItem(ETTY_WORK *entry,int index,unsigned char *parent,O_WRK *destination);
void bhObjClpn(O_WRK *object);
void recvx_raw_clpn_calc_hair(O_WRK *object,BH_PWORK *parent);
int recvx_actor_clpn_parent_is_player(O_WRK *object);
BH_PWORK *recvx_actor_clpn_parent(O_WRK *object);
unsigned char *recvx_actor_clpn_player_exp(O_WRK *object,unsigned which);
unsigned char *recvx_actor_clpn_allocate(O_WRK *object,int bytes,int alignment);
unsigned char *recvx_actor_clpn_exp(O_WRK *object,unsigned which,size_t required);
NJS_MATRIX *recvx_actor_clpn_root(O_WRK *object);
NJS_MATRIX *recvx_actor_clpn_joint(BH_PWORK *parent,unsigned node);
int recvx_actor_clpn_parent_angle(BH_PWORK *parent,unsigned node,unsigned axis);
int32_t *recvx_actor_clpn_angle(O_WRK *object,unsigned node,unsigned axis);
int recvx_actor_clpn_cursor(O_WRK *object);
int16_t recvx_actor_clpn_short(int64_t value);
int16_t recvx_actor_clpn_float(float value);
void bhObjDmy(void);
void bhObjWssg(void);
void bhObj002(O_WRK *object);
void bhObj003(O_WRK *object);
void bhObj004(O_WRK *object);
void bhObj010(O_WRK *object);
void bhObj009(O_WRK *object);
float recvx_actor_object_path_position(int index,unsigned axis);
int recvx_actor_object_path_angle(int index);
int recvx_actor_object_path_next_angle(O_WRK *object);
int recvx_actor_object_path_lerp(int angle,int target);
void recvx_actor_object_path_clear31(void);
int recvx_actor_object_room_flag31(void);
void recvx_actor_object_offset_uv(O_WRK *object,int16_t u,int16_t v);
void bhObj005(O_WRK *object);
NJS_CNK_MODEL *recvx_actor_object_water_model(O_WRK *object);
unsigned char *recvx_actor_object_water_allocate(int bytes,int alignment);
void recvx_actor_object_water_map(O_WRK *object,int vertex,const void *point,const float *cell);
void recvx_actor_object_water_wave(O_WRK *object,int count,int parity);
void recvx_actor_object_water_decay(O_WRK *object);
void recvx_actor_object_water_publish(O_WRK *object);
void recvx_actor_object_water_uv(O_WRK *object,int16_t u,int16_t v);
int recvx_actor_object_water_flag(void);
void recvx_actor_object_water_flag_set(void);
void recvx_actor_object_water_clear(void);
int recvx_actor_object_water_int(float value);
int recvx_actor_object_water_index(int x,int z);
void recvx_actor_object_water_extent(int x,int z);
void recvx_actor_object_change_alpha(O_WRK *object,unsigned char alpha);
unsigned char recvx_actor_object_thunder(void);
void bhObj011(O_WRK *object);
void bhObj012(O_WRK *object);
int recvx_actor_source_scalar_object_index(RecvxActorSourceState *state,unsigned index);
/* Actual source backup/link/ActionWeapon boundary; no controller or tail. */
int recvx_actor_source_object_prefix_index(RecvxActorSourceState *state,unsigned index);
void bhObj001(O_WRK *object);
void bhObj007(O_WRK *object);
MN_WORK *recvx_actor_rotating_push_bank(void);
int recvx_actor_rotating_push_last_frame(void);
void bhCPM2_act_rpsh(void);
void bhObj008(O_WRK *object);
void bhCPM2_act_psh(void);
void bhCPM2_act_dnu(void);
void bhCPM2_act_dnd(void);
ATR_WORK *recvx_raw_bhCheckWater(NJS_POINT3 *position);
ATR_WORK *recvx_raw_bhCheckFloorEffect(int floor, float x, float z);
void recvx_raw_player_climb_interaction(BH_PWORK *player, ATR_WORK *record);
void recvx_raw_player_climb_descent(BH_PWORK *player);
void recvx_raw_player_push_entry(void);
void recvx_raw_player_push_collision(void);
void bhObjItmBox(O_WRK *object);
void recvx_actor_item_box_sound(void);
int recvx_actor_item_box_sound_try(void);
void recvx_raw_player_item_box(BH_PWORK *player, ATR_WORK *record);
int recvx_actor_raw_item_box_resumable(O_WRK *object, unsigned *phase);
int recvx_actor_source_item_box(RecvxActorSourceState *state, int begin, unsigned record);
int recvx_actor_source_item_box_resume(RecvxActorSourceState *state,
    RecvxItemBoxResume *resume, uint64_t invocation_serial,
    unsigned loop_now, unsigned loop_count);
int recvx_actor_source_item_box_index_resume(RecvxActorSourceState *state,
    RecvxItemBoxResume *resume,uint64_t invocation_serial,
    unsigned loop_now,unsigned loop_count,unsigned index);
int recvx_actor_source_box_index(RecvxActorSourceState *state,unsigned index);
int recvx_actor_source_boxes(RecvxActorSourceState *state);
/* Existing bhControlObjItm item-aspd slice on the actual source.items owner. */
void recvx_actor_raw_item_pulse(O_WRK *item);
int recvx_actor_item_pulse_add(int value,int increment);
int recvx_actor_source_item_pulses(RecvxActorSourceState *state);
/* Entered item subloop only; caller owns sp4/cb40000000 scheduling. */
void recvx_actor_raw_items_ordered(void);
void recvx_actor_item_service(O_WRK *item,unsigned stage);
int recvx_actor_source_items_ordered(RecvxActorSourceState *state);
int recvx_actor_source_push(RecvxActorSourceState *state,int action);
/* Complete ordinary action on the same player; caller acknowledges whole-frame success. */
void recvx_raw_player_basic_action(void);
void recvx_raw_player_head(void);
void bhLookNearEnemy(void);
void bhSetHeadRotation(short ax,short ay);
int bhSearchNearEnemy2(BH_PWORK *player,int *angle,float *height,int *id);
short recvx_head_short(int64_t value);
int recvx_actor_head_target_count(int kind);
void recvx_actor_head_target_position(int kind,int index,int node,NJS_POINT3 *position);
NJS_TEXLIST *recvx_actor_head_texture(unsigned model);
int recvx_actor_source_player_head(RecvxActorSourceState *state);
void recvx_raw_player_basic_ground_position(void);
int recvx_actor_source_player_basic_pose(RecvxActorSourceState *state,int after_model);
NJS_POINT3 *recvx_actor_player_head_position(void);
float recvx_actor_player_ground_x(void);
int recvx_actor_source_player_basic_action(RecvxActorSourceState *state);
int recvx_actor_source_player_stair(RecvxActorSourceState *state,
    int begin, unsigned index, unsigned down);
/* First authored segment/water hit; miss leaves caller position untouched. */
ATR_WORK *bhCheckL2Water(NJS_LINE *lp, NJS_POINT3 *pos);
ATR_WORK *recvx_raw_bhCheckL2Water(NJS_LINE *lp, NJS_POINT3 *pos);
void recvx_actor_water_floor(const ATR_WORK *floor);
/* Original callers which discard the hit cannot consume a missing position. */
void recvx_actor_water_position_required(NJS_LINE *line, NJS_POINT3 *position);
unsigned char bhCheckRoute(NJS_POINT3 *ps0, NJS_POINT3 *ps1, NJS_POINT3 *ps2);
unsigned char bhCheckRouteID(NJS_POINT3 *ps);
/* Entered source only: preserve the table-byte read before validating its record. */
ATR_WORK *recvx_actor_route_record(unsigned char now,unsigned char from,unsigned char destination);
float recvx_actor_route_axis(float origin,float extent);
ATR_WORK *bhEne_CheckDirWall(BH_PWORK *actor, int ang, float step);
int bhEne_CheckSideWall(BH_PWORK *actor, float step, int both);
int bhEne_ChgMtn(BH_PWORK *actor, unsigned int motion, int frame, int rate);
ATR_WORK *bhEne_EnemyAtariCheck(NJS_POINT3 *pos, int flr_no, unsigned char id, unsigned char type);
int bhEne_LeverCheck(void);
void bhEne_SetBlood2(BH_PWORK *actor, unsigned char type, NJS_POINT3 *ofp, short ry);
void bhEne_SetBlood3(BH_PWORK *actor, int lnk_obj, NJS_POINT3 *ofs, NJS_POINT3 *dv, int n, int tex_id, int type, int wcnt);
void bhEne_SetBlood4(BH_PWORK *actor, int lnk_obj, NJS_POINT3 *ofs, int tex_id, int type);
void bhEne_SetNikuhenEffect2(BH_PWORK *actor, int type, NJS_POINT3 *pos, int n, int tex_id);
RecvxPlayerTransZView recvx_actor_player_trans_z_track(int track);
float recvx_actor_player_trans_z_sample(RecvxPlayerTransZView track, int frame);
int bhGetFrameNum(unsigned int fnm_old, unsigned int fnm_new, int fno_now);
float bhGetGroundPosition(NJS_POINT3 *pos);
float recvx_raw_bhGetGroundPosition(NJS_POINT3 *pos);
/* Checked source read seams; htp reset/earlier selections precede rejection. */
void recvx_actor_source_ground_owner(const NJS_POINT3 *position);
void recvx_actor_source_ground_wall(const ATR_WORK *wall);
float recvx_actor_source_ground_search_required(NJS_POINT3 *position);
void bhGetHitCollisionNormal(NJS_POINT3 *n);
ATR_WORK *bhKaidanAtrCheck(BH_PWORK *actor, float len, int *idx);
int bhSearchPlayer(BH_PWORK *pp, int r);
int bhSetBloodPoolLnk(BH_PWORK *ewP, NJS_POINT3 *posP, int ay, BP_WORK *tabP, int pal_bnk);
int recvx_raw_bhSetBloodPoolLnk(BH_PWORK *ewP, NJS_POINT3 *posP, int ay, BP_WORK *tabP, int pal_bnk);
void bhEff300(O_WRK *effect);
O_WRK *bhSetEffParticle(BH_PWORK *ewP, int lnk_no, NJS_POINT3 *offP, NJS_POINT3 *dirP, unsigned int color, int typ_no);
int bhSetEffectTb(EF_WORK *efp, NJS_POINT3 *off, unsigned char *lkp, int lkono);
int recvx_raw_bhSetEffectTb(EF_WORK *efp, NJS_POINT3 *off, unsigned char *lkp, int lkono);
int njInvertMatrix(float (*matrix)[16]);
void bhSetUseKaidanFlag(BH_PWORK *pp, ATR_WORK *exp, int idx);
void njRotateY(NJS_MATRIX *m, int ang);
void njCalcVector(const float (*matrix)[16], const NJS_VECTOR *source, NJS_VECTOR *destination);
int npCollisionCheckSC(NJS_SPHERE *sa, NJS_CAPSULE *cpb);
void npCutSkin(BH_PWORK *actor, int prm1, int prm2, int prm3, float prm4, float prm5, float prm6);
int ikou3(BH_PWORK *actor, NJS_POINT3 *pos, int add_dir);
int NitenDir_ck(float hontai_x, float hontai_z, float target_x, float target_z);
int bhEne_AngleCheck(NJS_VECTOR *vec, int rot, int chk_ang);
void bhEne_SetNikuhenEffect(BH_PWORK *actor, int type, NJS_POINT3 *pos, NJS_POINT3 *v, int tex_id);
int bhSetEffect(int effno, POINT *pnt, unsigned char *lkp, int lkono);
int recvx_raw_bhSetEffect(int effno,POINT *point,unsigned char *parent,int node);
void recvx_raw_bhCheckWall(BH_PWORK *actor);
void bhEne29(BH_PWORK *actor);
void recvx_raw_bhEne29(BH_PWORK *actor);
unsigned char *recvx_actor_tentacle_allocate(BH_PWORK *actor);
unsigned recvx_actor_tentacle_take_handgun_hit(BH_PWORK *proxy);
void recvx_actor_tentacle_import_handgun_hit(BH_PWORK *actor, unsigned hit);
void bhEne21(BH_PWORK *actor);
void bhEne22(BH_PWORK *actor);
void bhEne10(BH_PWORK *actor);
void bhEne20(BH_PWORK *actor);
void bhEne71(BH_PWORK *actor);
void recvx_raw_bhEne10(BH_PWORK *actor);
void recvx_raw_bhEne20(BH_PWORK *actor);
void recvx_raw_bhEne71(BH_PWORK *actor);
unsigned char *recvx_actor_ant_allocate(BH_PWORK *actor,int bytes,int alignment);
int recvx_actor_ant_motion_frames(BH_PWORK *actor);
void recvx_raw_bhEne22(BH_PWORK *actor);
unsigned char *recvx_actor_adult_albinoid_allocate(BH_PWORK *actor);
void recvx_actor_adult_albinoid_reset_refs(BH_PWORK *actor);
ATR_WORK **recvx_actor_adult_albinoid_wall(BH_PWORK *actor);
LGT_WORK *recvx_actor_adult_albinoid_light(BH_PWORK *actor);
int recvx_actor_adult_albinoid_frames(BH_PWORK *actor);
void recvx_actor_adult_albinoid_record_effect(BH_PWORK *actor,O_WRK *effect);
void recvx_actor_adult_albinoid_fade_effect(BH_PWORK *actor);
unsigned char **recvx_actor_adult_albinoid_material_slot(BH_PWORK *actor,int model,int index);
void recvx_actor_adult_albinoid_color(unsigned char *address,unsigned int argb);
short *recvx_actor_adult_albinoid_plist(NJS_CNK_OBJECT *object,int index);
void recvx_actor_adult_albinoid_texture(int index,BH_PWORK *actor);
void recvx_actor_adult_albinoid_sprite(void *effect);
void bhEff_Sub353(O_WRK *effect);
void bhEff_Sub354(O_WRK *effect);
void bhEff_Sub364(O_WRK *effect);
void recvx_actor_adult_albinoid_model(void *effect);
int recvx_actor_source_effect364_matrix(RecvxActorSourceState *state, unsigned slot);
void recvx_raw_bhEne21(BH_PWORK *actor);
unsigned char *recvx_actor_albinoid_allocate(BH_PWORK *actor);
unsigned char *recvx_actor_albinoid_work(BH_PWORK *actor);
void bhEff_E21_Mark(O_WRK *effect);
void bhEff_E21_Spark(O_WRK *effect);
void bhEff013(O_WRK *effect);
void bhEff019(O_WRK *effect);
const UV_WORK *recvx_actor_flame_flash_uv(unsigned tick);
void bhEff018(O_WRK *effect);
void bhEff130(O_WRK *effect);
void bhEff131(O_WRK *effect);
void bhEff132(O_WRK *effect);
void bhEff022(O_WRK *effect);
void bhDraw022(void *effect);
unsigned char *recvx_actor_linear_fragment_reserve(O_WRK *effect, O_WRK *scratch);
void recvx_actor_linear_fragment_quad(const NJS_TEXTURE_VTX vertices[4],
    const NJS_POINT3 *center, const NJS_VECTOR *scale);
void recvx_actor_grenade_overlay_enqueue(O_WRK *effect);
void bhEffDmy(O_WRK *effect);
int bhSearchNearEnemy(BH_PWORK *,int *,float *,int *);
void recvx_actor_bolt_link(O_WRK *effect);
void recvx_actor_bolt_validate(O_WRK *effect);
int recvx_actor_bolt_fire(EF_WORK *request,NJS_POINT3 *velocity,int rounds);
void recvx_actor_bolt_target(O_WRK *effect,int publish);
void bhEff016(O_WRK *effect);
void bhEff017(O_WRK *effect);
void bhEff029(O_WRK *effect);
/* Original ID0 barrel controller extracted from eneset.c.  Its dynamic wall
 * and effect17 writes remain source-owned; explosion production keeps its
 * explicit required boundary until the complete producer is attached. */
void bhEne00(BH_PWORK *actor);
/* Effect16 uses node as its source delay; effect17 borrows a generation-checked
 * barrel. A successful exhausted allocation returns slot=-1. */
/* Transfer a fresh room table slot to its original controller; refusal keeps
 * allocator writes/reservations and requires room retirement before replay. */
int recvx_actor_source_adopt_table(RecvxActorSourceState *state,
    struct RecvxEffectInstancePool *pool,unsigned slot,const struct RecvxEffectSpawn *spawn,int node,
    RecvxActorSourceRef parent,const float offset[3]);
void bhEff224(O_WRK *effect);
void bhEff225(O_WRK *effect);
int recvx_actor_source_set_effect(RecvxActorSourceState *state,unsigned id,
    const POINT *point,RecvxActorSourceRef parent,int node,int *slot);
void bhEff108(O_WRK *effect);
void bhEff120(O_WRK *effect);
void bhEff127(O_WRK *effect);
void bhEff128(O_WRK *effect);
float recvx_actor_gas_player_height(void);
void bhEff190(O_WRK *effect);
void bhEff191(O_WRK *effect);
void bhEff202(O_WRK *effect);
void bhEff203(O_WRK *effect);
void bhEff206(O_WRK *effect);
void bhEff207(O_WRK *effect);
void recvx_actor_jet_parent_set(int child,O_WRK *parent);
O_WRK *recvx_actor_jet_parent(O_WRK *child);
int recvx_actor_jet_increment(int value);
int recvx_actor_jet_lifetime(float numerator,float scale);
unsigned recvx_actor_jet_uv(unsigned index);
short recvx_actor_jet_damp(int angle,float scale);
uint32_t recvx_actor_jet_color(int elapsed,int duration);
int recvx_actor_sensya_angle(BH_PWORK *parent);
short recvx_actor_sensya_delta(int angle,int previous);
int recvx_actor_sensya_negate(int value);
int recvx_actor_sensya_add(int first,int second);
void recvx_actor_sensya_offset_uv(BH_PWORK *parent,unsigned node,int offset);
int recvx_actor_ripple_int(float value);
float *recvx_actor_ripple_cell(int x,int z);
void recvx_raw_bhSetWaterSplash(BH_PWORK *,int,int,float,float,float);
void recvx_raw_bhSetWaterSplash2(BH_PWORK *,NJS_POINT3 *,int,float,float,float);
void recvx_raw_bhSetWaterSplash3(NJS_POINT3 *,int,int,float,float,float);
void bhSetWaterSplash2(BH_PWORK *pp, NJS_POINT3 *pos, int type, float sx, float sy, float sz);

/* State must initially be zeroed. Clear invalidates every borrowed reference;
 * controllers/resources are borrowed and their storage remains caller-owned. */
int recvx_actor_source_clear(RecvxActorSourceState *state);
/* Actual bhInitEnemy after bhInitPlayer preserves the already live player.
 * The ordinary clear entry retains its independent reset contract. */
int recvx_actor_source_prepare_enemy(RecvxActorSourceState *state);
/* Complete startup initializer without binding a production pool early. Live
 * operands are borrowed synchronously; checked refusal retains source writes. */
int recvx_raw_bhInitEffect(const RecvxActorEffectInitialization *initialization);
int recvx_actor_source_startup_effect(RecvxActorSourceState *state,
    const RecvxActorEffectInitialization *initialization);
/* Monitor startup bhInitEnemy only: preserve earlier effect/SYS/player writes.
 * Independent clear/prepare and original bhInitReadRDT retain full contracts. */
int recvx_actor_source_startup_enemy(RecvxActorSourceState *state);
/* Complete request scheduler: live flags -> checked system/camera -> original
 * enemy/room/effect. Derived room projection cannot reenter source services.
 * The room graph caller owns attempted-prefix replay protection. */
int recvx_actor_source_initialize_room(RecvxActorSourceState *state, int preserve_player,
    const RecvxActorRoomInitialization *initialization);
/* Generated complete bhInitReadRDT uses these shared native bookkeeping seams.
 * Only begin enters source; projection refusal leaves the accepted prefix. */
int recvx_raw_bhInitReadRDT(RecvxActorSourceState *state, int preserve_player,
    const RecvxActorRoomInitialization *initialization);
int recvx_actor_room_begin(RecvxActorSourceState *state);
void recvx_actor_room_enemy_project(RecvxActorSourceState *state);
int recvx_actor_room_project(RecvxActorSourceState *state,
    RecvxActorRoomProjection project_room, void *context);
void recvx_actor_room_effect_project(RecvxActorSourceState *state, int preserve_player);
int recvx_actor_room_end(RecvxActorSourceState *state);
void bhInitRoom(void);
/* Original yk_ct lvalue; bound production source writes the shared pool
 * immediately, including source prefixes before a later refusal. */
int32_t *recvx_actor_casing_cursor(void);
unsigned *recvx_actor_magazine_cursor(void);
void recvx_actor_retire_reload_casing(unsigned slot);
/* Complete existing bhSetFloorNum on the live player; caller retains any
 * placement writes made before this checked service rejects malformed ground. */
int recvx_actor_source_player_floor(RecvxActorSourceState *state, const float ground[31]);
struct RecvxRoomCollisionRecord;
int recvx_actor_source_dynamic_walls(const RecvxActorSourceState *state,
    struct RecvxRoomCollisionRecord *records, size_t capacity, size_t *count);
int recvx_actor_source_allocate(RecvxActorSourceState *state, const ETTY_WORK *entry,
    RecvxActorSourceRef *output);
int recvx_actor_source_link(RecvxActorSourceState *state, RecvxActorSourceRef parent,
    int node, short id, RecvxActorSourceRef *output);
/* ID1 additionally binds the original zombie-init exp1 assignment; other IDs
 * return a linked pool member without inventing expansion-work offsets. */
BH_PWORK *recvx_actor_source_resolve(RecvxActorSourceState *state, RecvxActorSourceRef ref);
int recvx_actor_source_frame(RecvxActorSourceState *state);
/* Only the verified original expansion allocation/reinit prefix. Does not
 * initialize HP/type/shadows/collision/motion or implement zombie control.
 * Failure preserves earlier source writes and allocations, without rollback. */
int recvx_actor_source_zombie_expansion_init(RecvxActorSourceState *state,
    RecvxActorSourceRef actor);
/* Complete original initializer; caller supplies actual model/material/motion,
 * shared RNG and model service. Shadow allocation runs original effect code;
 * this does not execute or render shadow effects or general zombie AI.
 * bhEne01 additionally exposes the adapted mode5/6 Event frame family and the
 * original Move/Nage/Damage/Die dispatch spine (16 real dispatch tables with
 * brain/action bodies); route, contact, sound, blood/effect and skin leaf
 * services remain explicitly REQUIRED. */
int recvx_actor_source_zombie_init(RecvxActorSourceState *state, RecvxActorSourceRef actor);
/* Full original enemy/object/item/effect scan, with native pointer identity.
 * The model callback remains a real, potentially REQUIRED consumer. */
int recvx_actor_source_link_models(void *state, BH_PWORK *parent);
/* Common24/34 controls0..3; Common25 control1. Other selectors remain REQUIRED.
 * Original statements execute on the real parent and linked child work objects.
 * Missing services stop execution; earlier source writes are not rolled back. */
unsigned int recvx_raw_bhEneLifeSetM(void);
unsigned int recvx_raw_bhEnemyHpUp(void);
unsigned int recvx_raw_enemy_saved_hp(void);
int recvx_actor_source_enemy_hp_event(RecvxActorSourceState *state,
    RecvxActorSourceRef target, unsigned record, const unsigned char instruction[4]);
int recvx_actor_source_common(RecvxActorSourceState *state, RecvxActorSourceRef target,
    const unsigned char *instruction, size_t size, uint32_t task_motion_mode,
    int32_t task_interpolation_rate, size_t *consumed);

#endif
