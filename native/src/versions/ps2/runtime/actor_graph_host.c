#include "versions/ps2/runtime/actor_graph.h"
#include "opening_types.h"
#include "versions/ps2/runtime/actor_graph_room_api.h"
#include "versions/ps2/runtime/player_control.h"
#include "versions/ps2/runtime/player_collision.h"
#include "versions/ps2/runtime/player_resource.h"
#include "versions/ps2/runtime/gun_spark.h"
#include "versions/ps2/runtime/inventory_combine.h"
#include "versions/ps2/runtime/inventory_navigation.h"
#include "versions/ps2/runtime/item_tables.h"
#include <float.h>
#include "versions/ps2/runtime/handgun_kills.h"
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>


_Static_assert(sizeof(int) == 4 && sizeof(void *) == 8, "x64 source family ABI");
/* PS2 ROM_WORK is 0x3ec; this 0xe0 field view is neither disk nor save ABI. */
_Static_assert(sizeof(((RecvxActorSourceState *)0)->room) == 0xe0,
    "native room field view clear extent");
_Static_assert(sizeof(float) == 4 && sizeof(NJS_POINT3) == 12, "motion translation scalar ABI");
_Static_assert(sizeof(ETTY_WORK) == 0x24, "source scalar placement work");
_Static_assert(sizeof(O_WORK) == 0x50 && sizeof(ML_WORK) == 0x28, "native model work");
_Static_assert(sizeof(MN_WORK) == 0x28 && sizeof(BH_SCEWORK) == 0x170, "native motion/task work");
/* Native child/sibling links add 0x10 to each embedded pouch object. */
_Static_assert(sizeof(NJS_CNK_OBJECT)==0x38 &&
    offsetof(NJS_CNK_OBJECT,child)==0x28 && offsetof(NJS_CNK_OBJECT,sibling)==0x30,
    "native model topology field view");
_Static_assert(sizeof(PP_WORK)==0xad0 && offsetof(PP_WORK,endPP)==0xa0 &&
    offsetof(PP_WORK,ang_tmp)==0x80, "native pouch work is not PS2 0x6b0 storage");
_Static_assert(sizeof(BH_PWORK) == 0x790 && offsetof(BH_PWORK,exp1) == 0x4c8,
    "native actor layout must be reviewed on source drift");
_Static_assert(offsetof(BH_PWORK, mode3) == offsetof(BH_PWORK, mode0) + 3, "source mode bytes");
_Static_assert(offsetof(BH_PWORK, mode0) == 0xc, "source push child mode0 byte");
_Static_assert(sizeof(((BH_PWORK *)0)->mtxbuf) == 64, "source inline matrix bytes");
_Static_assert(offsetof(O_WRK,mlwP)==offsetof(BH_PWORK,mlwP) &&
    offsetof(O_WRK,mtx)==offsetof(BH_PWORK,mtx) &&
    offsetof(O_WRK,mtxbuf)==offsetof(BH_PWORK,mtxbuf) &&
    offsetof(O_WRK,stflg)==offsetof(BH_PWORK,stflg),"source link service common prefix");
#define BOX_PREFIX(field) _Static_assert(offsetof(O_WRK,field)==offsetof(BH_PWORK,field),"box collision common prefix " #field)
BOX_PREFIX(flg);BOX_PREFIX(stflg);BOX_PREFIX(px);BOX_PREFIX(py);BOX_PREFIX(pz);
BOX_PREFIX(pxb);BOX_PREFIX(pzb);BOX_PREFIX(aw);BOX_PREFIX(ah);BOX_PREFIX(ad);BOX_PREFIX(idx_ct);
#undef BOX_PREFIX
_Static_assert(sizeof(((RecvxZombieSourceExpansion *)0)->scalar)==0xb0,
    "original zombie scalar extent");
_Static_assert(sizeof(((RecvxCerberusSourceExpansion *)0)->scalar)==88 &&
    _Alignof(RecvxCerberusSourceExpansion)>=8 &&
    offsetof(RecvxCerberusSourceExpansion,owner_generation)==88,
    "original Cerberus exp0 extent/alignment; native generation is separate");
_Static_assert(offsetof(RecvxCerberusSourceExpansion,death_order)==120 &&
    sizeof(RecvxCerberusSourceExpansion)==136,
    "Cerberus native generation, collision pointers and combat observations");
_Static_assert(sizeof(COMBWEP_WORK)==24 && sizeof(COMBJOINT_WORK)==8 && sizeof(WPNDAMAGE_WORK)==20,
    "original pointer-free damage table layouts");
_Static_assert(sizeof(BT_WORK)==32 && sizeof(WORK)==8,
    "original pointer-free blood mapping and distance-sort records");
_Static_assert(sizeof(((RecvxZombieSourceExpansion *)0)->children)==9*8,
    "native child slots must retain full pointer width");
_Static_assert(sizeof(ATR_WORK)==0x24 && offsetof(ATR_WORK,prm3)==0x23,
    "original scalar collision work layout");
_Static_assert(offsetof(ATR_WORK,d)-offsetof(ATR_WORK,px)==20,
    "route operand view preserves six contiguous source scalars");
_Static_assert(sizeof(((RecvxActorSourceState *)0)->dynamic_wall_storage)==0x900,
    "original SYS_WORK mwalp[64] scalar storage extent");

_Static_assert(sizeof(unsigned int) == 4 && sizeof(O_WRK) % 4 == 0 &&
    offsetof(O_WRK, flg) == 0 && _Alignof(O_WRK) >= _Alignof(unsigned int),
    "source word writer covers aligned native O_WRK from its first field");
_Static_assert(sizeof(((RecvxActorSourceState *)0)->effects) % 4 == 0 &&
    sizeof(((RecvxActorSourceState *)0)->effects) / 4 <= UINT_MAX,
    "source word count covers the complete native effect array without truncation");

RecvxActorSourceState *recvx_actor_source_active;
static int enter(RecvxActorSourceState *s);
static int leave(RecvxActorSourceState *s);
static int borrow_model_views(RecvxActorSourceState *s);
static int effect_workspace_slot(const RecvxActorSourceState *s, const unsigned char *pointer);
static O_WRK *linear_fragment_workspace(RecvxActorSourceState *s, const O_WRK *effect);
static int parent_joint_owned(RecvxActorSourceState *s, const BH_PWORK *parent, int node);
static int model_descriptor_owned(const RecvxActorSourceState *s, const ML_WORK *model);
static void check_motion_read(const BH_PWORK *actor, const unsigned char *data,
    size_t size, const void *channel, unsigned frame, size_t stride);
static void check_motion_read_for(const BH_PWORK *actor, const unsigned char *data,
    size_t size, const void *channel, unsigned frame, size_t stride, const char *caller);
static int handgun_kill_all=1, head_gore_enabled=1, random_headshots_enabled=1;
static int hunter_decapitation_enabled=1;
/* Process settings, sampled on the game thread. Never written to SYS or inventory. */
static int player_invincible, player_lock_hp, player_infinite_ammo, player_infinite_healing;
void recvx_actor_set_player_tests(int invincible, int lock_hp, int infinite_ammo, int infinite_healing)
{
    player_invincible=invincible!=0;
    player_lock_hp=lock_hp>=RECVX_HP_OFF && lock_hp<=RECVX_HP_ONE ? lock_hp : RECVX_HP_OFF;
    player_infinite_ammo=infinite_ammo!=0;
    player_infinite_healing=infinite_healing!=0;
    fprintf(stderr,"Native player tests: invincible=%d lock_hp=%d infinite_ammo=%d infinite_healing=%d\n",
        player_invincible,player_lock_hp,player_infinite_ammo,player_infinite_healing);
}
int recvx_actor_player_protected(void) { return player_invincible || player_lock_hp; }
int recvx_actor_player_full_hp(void) { return player_lock_hp==RECVX_HP_FULL; }

/* Apply to the live player only. A committed death is never a heal target. */
int recvx_actor_player_health(int hp, int game_mode)
{
    if(hp<0)return hp;
    switch(player_lock_hp) {
    case RECVX_HP_FULL: return recvx_player_max_hp(game_mode);
    case RECVX_HP_CAUTION: return hp<RECVX_HP_ORANGE_MIN ? RECVX_HP_ORANGE_MIN : hp;
    case RECVX_HP_ONE: return hp<1 ? 1 : hp;
    default: return hp;
    }
}

int recvx_actor_player_damage_hp(int before, int after, int game_mode)
{
    if(player_invincible)return before;
    if(before<0 || player_lock_hp==RECVX_HP_OFF)return after;
    return recvx_actor_player_health(after<0 ? 0 : after,game_mode);
}
int recvx_actor_player_invincible(void) { return player_invincible; }
int recvx_actor_infinite_healing(void) { return player_infinite_healing; }
int recvx_actor_infinite_ammo(void) { return player_infinite_ammo; }
static unsigned handgun_kill_enemies=0;
static uint64_t handgun_test_epoch=1;
void recvx_actor_set_random_headshots(int enabled) { random_headshots_enabled=enabled!=0; }
void recvx_actor_set_handgun_kills(int all, unsigned enemies) {
    enemies&=RECVX_HANDGUN_ENEMY_MASK;
    if(handgun_kill_all!=(all!=0) || handgun_kill_enemies!=enemies)++handgun_test_epoch;
    handgun_kill_all=all!=0;handgun_kill_enemies=enemies;
}
static unsigned handgun_kill_limit(unsigned id)
{
    switch(id) {
#define RECVX_HANDGUN_LIMIT(name, enemy_id, three_hits) \
    case enemy_id: return (handgun_kill_all || (handgun_kill_enemies&(1u<<enemy_id))) ? ((three_hits)?3u:1u) : 0u;
        RECVX_HANDGUN_ENEMIES(RECVX_HANDGUN_LIMIT)
#undef RECVX_HANDGUN_LIMIT
    default:return 0;
    }
}
static void handgun_test_sync(RecvxActorSourceState *s)
{
    if(s->handgun_test_epoch==handgun_test_epoch)return;
    memset(s->critical_pending,0,sizeof(s->critical_pending));
    memset(s->critical_damage,0,sizeof(s->critical_damage));
    memset(s->handgun_kill_pending,0,sizeof(s->handgun_kill_pending));
    memset(s->handgun_kill_hits,0,sizeof(s->handgun_kill_hits));
    s->handgun_test_epoch=handgun_test_epoch;
}
int recvx_actor_handgun_kills_all(void) { return handgun_kill_all; }
void recvx_actor_set_head_gore(int enabled) { head_gore_enabled=enabled!=0; }
int recvx_actor_head_gore_enabled(void) { return head_gore_enabled; }
void recvx_actor_set_hunter_decapitation(int enabled) { hunter_decapitation_enabled=enabled!=0; }
int recvx_actor_hunter_decapitation_enabled(void) { return hunter_decapitation_enabled; }

_Noreturn static void stop(int result, const char *failure)
{
    recvx_actor_source_active->result = result;
    recvx_actor_source_active->failure = failure;
    longjmp(recvx_actor_source_active->escape, 1);
}

_Noreturn void recvx_actor_source_require(const char *reason)
{ stop(RECVX_ACTOR_SOURCE_REQUIRED,reason); }

_Noreturn void recvx_actor_source_invalid(const char *reason)
{ stop(RECVX_ACTOR_SOURCE_INVALID,reason); }

/* The EE saturates an overflowing center even when two transition
 * words both encode the negative extreme. Only borrowed operands use this. */
float recvx_actor_route_axis(float origin,float extent)
{
    const float half=0.5f*extent;
    const double sum=(double)origin+(fabsf(half)<FLT_MIN ? copysign(0.0,(double)half) : (double)half);
    if(sum>(double)FLT_MAX)return FLT_MAX;
    if(sum<-(double)FLT_MAX)return -FLT_MAX;
    return fabs(sum)<FLT_MIN ? copysignf(0.0f,(float)sum) : (float)sum;
}

ATR_WORK *recvx_actor_route_record(unsigned char now,unsigned char from,unsigned char destination)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->entered || s->room.rut_n<=0 || !s->room.rutp)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"actor.route.record-owner");
    if((unsigned)now>=(unsigned)s->room.rut_n) {
        float fields[6];
        if(s->route_arena_read && s->route_arena_read(s->service_context,now,fields)) {
            memcpy(&s->route_operand_view.px,fields,sizeof(fields));
#ifndef RECVX_DISTRIBUTION
            fprintf(stderr,"Native source arena borrow: caller=bhCheckRoute stage=%u room=%u generation=%llu slot=%d count=%d from=%u destination=%u transition=%u fields=%.9g/%.9g/%.9g/%.9g/%.9g/%.9g\n",
                (unsigned)(unsigned char)s->system.stg_no,(unsigned)(unsigned char)s->system.rom_no,
                (unsigned long long)s->room_generation,s->dispatch_slot,s->room.rut_n,
                (unsigned)from,(unsigned)destination,(unsigned)now,
                (double)fields[0],(double)fields[1],(double)fields[2],
                (double)fields[3],(double)fields[4],(double)fields[5]);
#endif
            return &s->route_operand_view;
        }
        fprintf(stderr,"Native boundary failure: boundary=actor.route.transition-record-owner caller=bhCheckRoute stage=%u room=%u generation=%llu slot=%d count=%d from=%u destination=%u transition=%u output=unwritten source_prefix=retained\n",
            (unsigned)(unsigned char)s->system.stg_no,(unsigned)(unsigned char)s->system.rom_no,
            (unsigned long long)s->room_generation,s->dispatch_slot,s->room.rut_n,
            (unsigned)from,(unsigned)destination,(unsigned)now);
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"actor.route.transition-record-owner");
    }
    return &s->room.rutp[now];
}

unsigned recvx_actor_cerberus_index(unsigned index,unsigned count)
{
    if(index>=count) stop(RECVX_ACTOR_SOURCE_INVALID,"cerberus scalar table index invalid");
    return index;
}


#include "versions/ps2/runtime/effect_work_image.h"
typedef struct RecvxActorEffectImage {
    const RecvxActorSourceState *owner;
    uint64_t generation;
    O_WRK effects[512];
    RecvxTyrantRapWork tyrant_rap[512];
    RecvxLinearFragmentDraw linear_fragments[512];
    RecvxFlameFlash flame_flashes[512];
    RecvxActorSourceRef parent[512],target[512],texture_actor[512],effect_parent[512];
    uint8_t texture_model[512],volley[512];
    uint64_t epoch[512],modifier_epoch[512];
    O_WRK *trs[512],*fnc[512],*pol[512],*mdf[512],*ntx2d[128];
    unsigned trsn,fncn,poln,mdfn,ntx2dn;
} RecvxActorEffectImage;
size_t recvx_actor_effect_image_size(void){return sizeof(RecvxActorEffectImage);}
int recvx_actor_effect_image(RecvxActorSourceState *s,void *image,size_t bytes,int operation)
{
    if(!s || !image || bytes!=sizeof(RecvxActorEffectImage) || s->entered ||
       recvx_actor_source_active || !s->room_generation || !s->effect_pool ||
       s->effect_pool->actor_slot_owner!=s ||
       s->effect_pool->actor_slot_generation!=s->room_generation)return -1;
    RecvxActorEffectImage *v=image;
    if(operation==RECVX_EFFECT_IMAGE_SAVE_WORK) {
        v->owner=s;v->generation=s->room_generation;
        memcpy(v->effects,s->effects,sizeof(v->effects));
        memcpy(v->tyrant_rap,s->tyrant_rap,sizeof(v->tyrant_rap));
        memcpy(v->flame_flashes,s->flame_flashes,sizeof(v->flame_flashes));
        memcpy(v->parent,s->effect_parent,sizeof(v->parent));
        memcpy(v->target,s->bolt_target,sizeof(v->target));
        memcpy(v->volley,s->bolt_volley,sizeof(v->volley));
        memcpy(v->texture_actor,s->effect_texture_actor,sizeof(v->texture_actor));
        memcpy(v->texture_model,s->effect_texture_model,sizeof(v->texture_model));
        memcpy(v->epoch,s->effect_epoch,sizeof(v->epoch));
        memcpy(v->effect_parent,s->effect_effect_parent,sizeof(v->effect_parent));
        return 0;
    }
    if(v->owner!=s || v->generation!=s->room_generation ||
       memcmp(v->epoch,s->effect_epoch,sizeof(v->epoch)))return -1;
    switch(operation) {
    case RECVX_EFFECT_IMAGE_CHECK:return 0;
    case RECVX_EFFECT_IMAGE_SAVE_QUEUES:
        memcpy(v->trs,s->system.ef_trs,sizeof(v->trs));
        memcpy(v->fnc,s->system.ef_fnc,sizeof(v->fnc));
        memcpy(v->linear_fragments,s->linear_fragments,sizeof(v->linear_fragments));
        memcpy(v->pol,s->system.ef_pol,sizeof(v->pol));
        memcpy(v->mdf,s->system.ef_mdf,sizeof(v->mdf));
        memcpy(v->modifier_epoch,s->modifier_epoch,sizeof(v->modifier_epoch));
        v->trsn=s->system.ef_trsn;v->fncn=s->system.ef_fncn;
        v->poln=s->system.ef_poln;v->mdfn=s->system.ef_mdfn;
        memcpy(v->ntx2d,s->system.ef_ntx2d,sizeof(v->ntx2d));
        v->ntx2dn=s->system.ef_ntx2dn;return 0;
    case RECVX_EFFECT_IMAGE_RESTORE_WORK:
        memcpy(s->effects,v->effects,sizeof(v->effects));
        memcpy(s->tyrant_rap,v->tyrant_rap,sizeof(v->tyrant_rap));
        memcpy(s->flame_flashes,v->flame_flashes,sizeof(v->flame_flashes));
        memcpy(s->effect_parent,v->parent,sizeof(v->parent));
        memcpy(s->bolt_target,v->target,sizeof(v->target));
        memcpy(s->bolt_volley,v->volley,sizeof(v->volley));
        memcpy(s->effect_texture_actor,v->texture_actor,sizeof(v->texture_actor));
        memcpy(s->effect_texture_model,v->texture_model,sizeof(v->texture_model));
        memcpy(s->effect_effect_parent,v->effect_parent,sizeof(v->effect_parent));return 0;
    case RECVX_EFFECT_IMAGE_RESTORE_QUEUES:
        memcpy(s->system.ef_trs,v->trs,sizeof(v->trs));
        memcpy(s->system.ef_fnc,v->fnc,sizeof(v->fnc));
        memcpy(s->linear_fragments,v->linear_fragments,sizeof(v->linear_fragments));
        memcpy(s->system.ef_pol,v->pol,sizeof(v->pol));
        memcpy(s->system.ef_mdf,v->mdf,sizeof(v->mdf));
        memcpy(s->modifier_epoch,v->modifier_epoch,sizeof(v->modifier_epoch));
        s->system.ef_trsn=v->trsn;s->system.ef_fncn=v->fncn;
        s->system.ef_poln=v->poln;s->system.ef_mdfn=v->mdfn;
        memcpy(s->system.ef_ntx2d,v->ntx2d,sizeof(v->ntx2d));
        s->system.ef_ntx2dn=v->ntx2dn;return 0;
    default:return -1;
    }
}

static int actor_effect_owner(unsigned owner)
{
    return owner==RECVX_EFFECT_NATIVE_OWNER_ACTOR || owner==RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE;
}

static int effect_pool_project(RecvxActorSourceState *s,RecvxEffectInstancePool *pool,int adopt)
{
    /* Preflight all identities before publishing any reservations. Work flags
     * remain source-owned, including scratch flags and partial failure writes. */
    for(unsigned i=0;i<512;++i) {
        const O_WRK *work=&s->effects[i];
        const RecvxEffectInstance *view=&pool->instances[i];
        const int owned=actor_effect_owner(view->native_owner);
        if((work->flg&3u) && !owned && (!adopt || (view->flags&3u))) {
            fprintf(stderr,"Native boundary failure: boundary=effect.pool.slot-owner caller=effect_pool_project "
                "generation=%llu slot=%u id=%u flags=0x%x owner=%u status=0x%x\n",
                (unsigned long long)s->room_generation,i,(unsigned)work->id,work->flg,
                (unsigned)view->native_owner,view->flags);
            s->failure="effect.pool.slot-owner";return RECVX_ACTOR_SOURCE_REQUIRED;
        }
        if((work->flg&3u) && owned && !(view->flags&3u)) {
            s->failure="effect.pool.lost-reservation";return RECVX_ACTOR_SOURCE_REQUIRED;
        }
        if(owned && (view->native_owner==RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE) &&
            (work->flg&3u) && work->id!=352u) {
            s->failure="effect.pool.fire-identity";return RECVX_ACTOR_SOURCE_REQUIRED;
        }
    }
    for(unsigned i=0;i<512;++i) {
        const O_WRK *work=&s->effects[i];RecvxEffectInstance *view=&pool->instances[i];
        if(work->flg&3u) {
            if(view->native_owner==RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE)continue;
            if(view->native_owner==RECVX_EFFECT_NATIVE_OWNER_ACTOR && view->flags==2u &&
                view->id==work->id)continue;
            memset(view,0,sizeof(*view));
            /* Reservation only. Actor controller/draw queues retain all behavior;
             * bit1 excludes this projection from native effect dispatch. */
            view->flags=2;view->native_owner=RECVX_EFFECT_NATIVE_OWNER_ACTOR;
            view->id=work->id;
        } else if(actor_effect_owner(view->native_owner))memset(view,0,sizeof(*view));
    }
    return RECVX_ACTOR_SOURCE_OK;
}

int recvx_actor_source_effect_pool_sync(RecvxActorSourceState *s)
{
    if(!s)return RECVX_ACTOR_SOURCE_INVALID;
    RecvxEffectInstancePool *pool=s->effect_pool;
    if(!pool)return RECVX_ACTOR_SOURCE_OK;
    if(pool->actor_slot_owner!=s || pool->actor_slot_generation!=s->room_generation) {
        s->failure="effect.pool.generation";return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    return effect_pool_project(s,pool,0);
}

int recvx_actor_source_effect_pool_bind(RecvxActorSourceState *s,RecvxEffectInstancePool *pool)
{
    if(!s || !pool || !s->room_generation)return RECVX_ACTOR_SOURCE_INVALID;
    if(s->effect_pool)return s->effect_pool==pool?recvx_actor_source_effect_pool_sync(s):RECVX_ACTOR_SOURCE_REQUIRED;
    if(pool->actor_slot_owner || pool->actor_slot_generation) {
        s->failure="effect.pool.foreign-room-owner";return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    for(unsigned i=0;i<512;++i)if(actor_effect_owner(pool->instances[i].native_owner)) {
        s->failure="effect.pool.orphan-slot";return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    const int result=effect_pool_project(s,pool,1);
    if(result)return result;
    pool->actor_slot_owner=s;pool->actor_slot_generation=s->room_generation;s->effect_pool=pool;
    return RECVX_ACTOR_SOURCE_OK;
}

struct EF_WORK *recvx_actor_effect_request_borrow(const RecvxEffectInstancePool *pool,
    uint64_t generation)
{
    /* release clears this identity before retiring the source/room arena.
     * Nested original player/actor producers may already have entered s. */
    if(!pool || !generation || !pool->actor_slot_owner ||
       pool->actor_slot_generation!=generation)return NULL;
    RecvxActorSourceState *s=(RecvxActorSourceState *)pool->actor_slot_owner;
    if(s->room_generation!=generation || s->effect_pool!=pool)return NULL;
    return &s->system.ef;
}

int recvx_actor_source_effect_pool_clear(RecvxActorSourceState *s)
{
    if(!s || s->entered || recvx_actor_source_active)return RECVX_ACTOR_SOURCE_INVALID;
    if(!s->effect_pool || !s->room_generation || s->effect_pool->actor_slot_owner!=s ||
       s->effect_pool->actor_slot_generation!=s->room_generation)return RECVX_ACTOR_SOURCE_REQUIRED;
    /* Source work clears first; leave projects the same-owner reservations.
     * Foreign native slots survive. Reject before detaching any borrowed pool. */
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape))bhClearEffect();
    const int result=leave(s);
    if(result)return result;
    memset(s->flame_flashes,0,sizeof(s->flame_flashes));
    memset(s->effect_parent,0,sizeof(s->effect_parent));
    memset(s->bolt_target,0,sizeof(s->bolt_target));
    memset(s->bolt_volley,0,sizeof(s->bolt_volley));
    memset(s->effect_texture_actor,0,sizeof(s->effect_texture_actor));
    memset(s->effect_texture_model,0,sizeof(s->effect_texture_model));
    memset(s->effect_effect_parent,0,sizeof(s->effect_effect_parent));
    s->system.ef_trsn=s->system.ef_fncn=s->system.ef_poln=s->system.ef_mdfn=s->system.ef_ntx2dn=0;
    memset(s->system.ef_trs,0,sizeof(s->system.ef_trs));
    memset(s->system.ef_fnc,0,sizeof(s->system.ef_fnc));
    memset(s->system.ef_pol,0,sizeof(s->system.ef_pol));
    memset(s->system.ef_ntx2d,0,sizeof(s->system.ef_ntx2d));
    memset(s->system.ef_mdf,0,sizeof(s->system.ef_mdf));
    memset(s->modifier_epoch,0,sizeof(s->modifier_epoch));
    free(s->afterimage_arena);
    s->afterimage_arena=NULL;s->afterimage_used=0;
    memset(s->afterimage_queue,0,sizeof(s->afterimage_queue));
    /* Keep the room binding and monotonically increasing slot epochs. */
    return RECVX_ACTOR_SOURCE_OK;
}

int recvx_actor_source_effect_pool_release(RecvxActorSourceState *s)
{
    if(!s || s->entered || recvx_actor_source_active)return RECVX_ACTOR_SOURCE_INVALID;
    RecvxEffectInstancePool *pool=s->effect_pool;
    if(!pool) {
        free(s->afterimage_arena);
        memset(s->flame_flashes,0,sizeof(s->flame_flashes));
        s->afterimage_arena=NULL;s->afterimage_used=0;
        memset(s->afterimage_queue,0,sizeof(s->afterimage_queue));
        return RECVX_ACTOR_SOURCE_OK;
    }
    const int result=recvx_actor_source_effect_pool_clear(s);
    if(result)return result;
    /* Inactive type 1 shadow parents retain their actor identity until room release or slot reuse. */
    memset(s->shadow_parent_generation,0,sizeof(s->shadow_parent_generation));
    pool->actor_slot_owner=NULL;pool->actor_slot_generation=0;s->effect_pool=NULL;
    return RECVX_ACTOR_SOURCE_OK;
}

int recvx_actor_effect_claim(O_WRK *work)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const uintptr_t address=(uintptr_t)work,base=(uintptr_t)s->effects;
    if(address<base || address-base>=sizeof(s->effects) || (address-base)%sizeof(*work))
        stop(RECVX_ACTOR_SOURCE_INVALID,"effect.pool.work-index");
    if(work->flg&3u)return 0;
    const unsigned slot=(unsigned)((address-base)/sizeof(*work));
    s->effect_parent[slot]=(RecvxActorSourceRef){0};
    s->effect_effect_parent[slot]=(RecvxActorSourceRef){0};
    s->bolt_target[slot]=(RecvxActorSourceRef){0};
    s->bolt_volley[slot]=0;
    s->effect_texture_actor[slot]=(RecvxActorSourceRef){0};
    s->effect_texture_model[slot]=0;
    if(!s->effect_pool) {
        if(s->effect_epoch[slot]==UINT64_MAX)
            stop(RECVX_ACTOR_SOURCE_INVALID,"effect.pool.claim-generation-exhausted");
        ++s->effect_epoch[slot];
        return 1;
    }
    RecvxEffectInstancePool *pool=s->effect_pool;
    if(pool->actor_slot_owner!=s || pool->actor_slot_generation!=s->room_generation)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.pool.generation");
    RecvxEffectInstance *view=&pool->instances[slot];
    if(!actor_effect_owner(view->native_owner) && (view->flags&3u))return 0;
    if(s->effect_epoch[slot]==UINT64_MAX)
        stop(RECVX_ACTOR_SOURCE_INVALID,"effect.pool.claim-generation-exhausted");
    ++s->effect_epoch[slot];
    memset(view,0,sizeof(*view));view->flags=2;view->native_owner=RECVX_EFFECT_NATIVE_OWNER_ACTOR;
    return 1;
}

static int enter(RecvxActorSourceState *s)
{
    if (!s || s->entered || recvx_actor_source_active) return RECVX_ACTOR_SOURCE_INVALID;
    recvx_actor_source_active = s;
    s->entered = 1; s->result = 0; s->failure = NULL; s->dispatch_slot = -1;
    return 0;
}

static int leave(RecvxActorSourceState *s)
{
    int result = s->result;
    const char *failure=s->failure;
    const int projection=recvx_actor_source_effect_pool_sync(s);
    if(result)s->failure=failure;else if(projection)result=projection;
    if(result && !s->hunter_prefix_failed && !s->moth_prefix_failed && !s->spider_prefix_failed && !s->draw_model_prefix_failed &&
       !s->zombie_worm_prefix_failed && !s->core53_prefix_failed && !s->nosferatu_prefix_failed &&
       !s->spotter_prefix_failed)for(unsigned i=0;i<s->model_borrow_count;++i)
        *s->model_borrows[i].owner=s->model_borrows[i].view;
    s->model_borrow_count=0;
    s->object_player_bound=0;
    s->equipment_action=NULL;s->equipment_weapon=NULL;s->equipment_action_effect=NULL;
    s->equipment_action_context=NULL;
    s->entered = 0; recvx_actor_source_active = NULL;
    s->model_actor=NULL;
    s->clpn_input=NULL;s->clpn_allocate=NULL;s->clpn_player_etc=NULL;s->clpn_player_etc_size=0;
    return result;
}

typedef struct RecvxEffectClearView {
    uint32_t *flags;
    uint16_t id;
    unsigned char *exp0, *exp1;
    int source_owned;
    unsigned slot, native_owner;
} RecvxEffectClearView;

typedef struct RecvxEffectClearServices {
    RecvxActorExternalEffectClear clear;
    void *context;
} RecvxEffectClearServices;

static int effect_clear_view(RecvxActorSourceState *s, RecvxEffectInstancePool *pool,
    unsigned slot, RecvxEffectClearView *view)
{
    RecvxEffectInstance *native=&pool->instances[slot];
    memset(view,0,sizeof(*view));
    view->slot=slot;
    view->native_owner=native->native_owner;
    if(actor_effect_owner(native->native_owner)) {
        if(!s)return RECVX_ACTOR_SOURCE_REQUIRED;
        O_WRK *work=&s->effects[slot];
        view->flags=&work->flg;view->id=work->id;
        view->exp0=work->exp0;view->exp1=work->exp1;view->source_owned=1;
    } else {
        /* The native view owns this flag prefix. The external controller
         * clears expansions through its own validated slot when reached. */
        view->flags=&native->flags;view->id=native->id;
    }
    return RECVX_ACTOR_SOURCE_OK;
}

static int effect_clear_expansion(RecvxActorSourceState *s, RecvxEffectInstancePool *pool,
    const RecvxEffectClearServices *services, const RecvxEffectClearView *view, int second)
{
    if(!view->source_owned && view->native_owner==RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE &&
        !second && (view->id==24u || view->id==25u || view->id==27u))
        return services->clear?services->clear(services->context,pool,view->slot):RECVX_ACTOR_SOURCE_REQUIRED;
    if(s && view->source_owned && view->id==22u && !second) {
        O_WRK *scratch=linear_fragment_workspace(s,&s->effects[view->slot]);
        if(!scratch)return RECVX_ACTOR_SOURCE_REQUIRED;
        scratch->flg=0;
        return RECVX_ACTOR_SOURCE_OK;
    }
    /* Current admitted expansion owners are the source particle's two extra
     * O_WRK slots. Never dereference a foreign pointer or clear a native view
     * without its expansion owner. The check is at the original write point. */
    if(!s || !view->source_owned || (view->id!=302u &&
       (second || (view->id!=254u && view->id!=262u && view->id!=264u &&
                   view->id!=365u && view->id!=366u))))return RECVX_ACTOR_SOURCE_REQUIRED;
    const uintptr_t address=(uintptr_t)(second?view->exp1:view->exp0);
    const uintptr_t base=(uintptr_t)s->effects;
    if(address<base || address-base>=sizeof(s->effects) ||
       (address-base)%sizeof(O_WRK))return RECVX_ACTOR_SOURCE_REQUIRED;
    const size_t slot=(address-base)/sizeof(O_WRK);
    if(!(s->effects[slot].flg&2u) ||
       !actor_effect_owner(s->effect_pool->instances[slot].native_owner))
        return RECVX_ACTOR_SOURCE_REQUIRED;
    s->effects[slot].flg=0;
    return RECVX_ACTOR_SOURCE_OK;
}

#include "event_effect_clear.inc"

int recvx_actor_source_clear_event_effects(RecvxActorSourceState *s,
    RecvxEffectInstancePool *pool, RecvxActorExternalEffectClear clear, void *context)
{
    if(!pool || (s && (s->entered || recvx_actor_source_active || s->effect_pool!=pool ||
       pool->actor_slot_owner!=s || pool->actor_slot_generation!=s->room_generation)) ||
       (!s && (pool->actor_slot_owner || pool->actor_slot_generation)))
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(s && recvx_actor_source_effect_pool_sync(s))return RECVX_ACTOR_SOURCE_REQUIRED;
    const RecvxEffectClearServices services={clear,context};
    const int result=source_bhClearEventEffect(s,pool,&services);
    /* Publish partial clears even on a later unsupported expansion. */
    const int projection=s?recvx_actor_source_effect_pool_sync(s):0;
    return result?result:projection;
}

int recvx_actor_source_clear_casings(RecvxActorSourceState *s)
{
    int result=enter(s);
    if(result)return result;
    result=recvx_actor_source_effect_pool_sync(s);
    if(!result)recvx_actor_raw_delete_casings();
    s->result=result;
    return leave(s);
}

static int slot_of(const RecvxActorSourceState *s, const BH_PWORK *actor)
{
    /* Integer range checking avoids subtracting unrelated pointers. */
    const uintptr_t a = (uintptr_t)actor, base = (uintptr_t)s->actors;
    if (a < base || a - base >= sizeof(s->actors) || (a - base) % sizeof(*actor)) return -1;
    return (int)((a - base) / sizeof(*actor));
}

/* Original link consumers read the common O_WRK prefix. An ordinary room
 * object has no actor-slot generation; its exact address/index is witnessed
 * by the current room generation. No model or active flag is read here. */
const O_WRK *recvx_actor_source_link_parent(RecvxActorSourceState *s, const BH_PWORK *actor)
{
    const int slot=s && actor?(actor==&s->player?128:slot_of(s,actor)):-1;
    if(slot<0)return NULL;
    const BH_PWORK *parent=slot<128?recvx_actor_source_resolve(s,s->linked_parent[slot]):NULL;
    if(parent && actor->lkwkp==(const unsigned char *)parent)return (const O_WRK *)parent;
    /* ID35 keeps the zombie as the model and motion donor while the original
     * grab links its transform and parent status to the current player. */
    if(parent && actor->id==0x23u && parent->id==1u &&
       actor->exp1==(const unsigned char *)parent && (s->player.flg&1u) &&
       actor->lkwkp==(const unsigned char *)&s->player)
        return (const O_WRK *)&s->player;
    if(slot<128 && actor->id==27u && (s->player.flg&1u) &&
       actor->lkwkp==(const unsigned char *)&s->player && s->head_texture_resource &&
       (actor->mlwP==&s->player.mdl[6] || actor->mlwP==&s->player.mdl[7]))
        return (const O_WRK *)&s->player;
    const unsigned index=s->linked_object_index[slot];
    if(s->linked_object_generation[slot]!=s->room_generation || !s->room_generation ||
       s->room.obj_n<0 || index>=(unsigned)s->room.obj_n || index>=128u ||
       actor->lkwkp!=(const unsigned char *)&s->objects[index])return NULL;
    return &s->objects[index];
}

/* This operand is also used for inactive children: bhControlEnemy checks
 * child active only after the source parent-status expression. */
unsigned int recvx_actor_parent_status(const BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=s && actor?slot_of(s,actor):-1;
    if(slot<0)stop(RECVX_ACTOR_SOURCE_INVALID,"actor.parent-status.child-slot");
    const O_WRK *parent=recvx_actor_source_link_parent(s,actor);
    if(!parent)stop(RECVX_ACTOR_SOURCE_REQUIRED,"actor.parent-status.parent-generation");
    return parent->stflg;
}

void bhAddSpeed(BH_PWORK *actor, int angle)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    const int slot = s && actor ? slot_of(s, actor) : -1;
    if (!s || !actor || (actor != &s->player && slot < 0) ||
        (actor != &s->player && !(actor->flg & 1u)))
        stop(RECVX_ACTOR_SOURCE_INVALID, "actor.speed.owner required");
    const int64_t combined = (int64_t)actor->ay + angle;
    if (combined < INT_MIN || combined > INT_MAX)
        stop(RECVX_ACTOR_SOURCE_INVALID, "actor.speed angle overflow");
    if (!isfinite(actor->px) || !isfinite(actor->pz) || !isfinite(actor->spd))
        stop(RECVX_ACTOR_SOURCE_INVALID, "actor.speed input invalid");
    /* bhAddSpeed only consumes the wrapped heading and writes px before pz;
     * retain that source order and do not roll back a partial write. */
    recvx_raw_bhAddSpeed(actor, angle);
}

PP_WORK *recvx_actor_player_pouch_work(RecvxActorSourceState *s)
{
    return s ? (s->player_pouch_owner ? s->player_pouch_owner : &s->player_pouch) : NULL;
}

/* Admission occurs at the original flag operand, after authored short circuits.
 * This borrows SYS storage directly; no success-only shadow commit is needed. */
unsigned int *recvx_actor_player_event_flags(unsigned int bit)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s->player_event_flags || bit/32u>=s->player_event_flag_count)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.firearm.event-flag-owner");
    return s->player_event_flags;
}

unsigned int *recvx_actor_player_hand_flags(void)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    uint32_t *value = s && s->entered && s->player_weapon_action_flags ?
        s->player_weapon_action_flags(s->player_weapon_action_context) : NULL;
    if (!value) recvx_actor_source_require("equipment.hands.player-action-flags");
    return value;
}

unsigned char *recvx_actor_player_hand_mode(void)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    uint8_t *value = s && s->entered && s->player_weapon_action_mode ?
        s->player_weapon_action_mode(s->player_weapon_action_context) : NULL;
    if (!value) recvx_actor_source_require("equipment.hands.player-action-mode");
    return value;
}

unsigned int *recvx_actor_player_hand_node_flags(unsigned node)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    uint32_t *value = s && s->entered && s->player_weapon_action_node_flags ?
        s->player_weapon_action_node_flags(s->player_weapon_action_context, node) : NULL;
    if (!value) recvx_actor_source_require("equipment.hands.player-action-node-flags");
    return value;
}

void recvx_actor_player_scope_admit(void)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    if (!s->player_scope_camera || !s->player_scope_points ||
        s->player.exp0 != (unsigned char *)s->player_expansion ||
        s->player.mode3 > 3u || (s->player.wpnr_no != 13 && s->player.wpnr_no != 18))
        recvx_actor_source_require("player.firearm.scope-state");
}

static CAM_WORK *player_eye_camera(void)
{
    CAM_WORK *camera = recvx_actor_source_active->player_scope_camera;
    if (!camera) recvx_actor_source_require("player.firearm.eye-camera-owner");
    return camera;
}

int *recvx_actor_player_eye_pe_ax(void)
{
    return &player_eye_camera()->pe_ax;
}

int *recvx_actor_player_eye_pe_pers(void)
{
    return &player_eye_camera()->pe_pers;
}

int *recvx_actor_player_scope_perspective(void)
{
    return &recvx_actor_source_active->player_scope_camera->ppers;
}

void recvx_actor_player_scope_reset_pitch(void)
{
    CAM_WORK *camera = recvx_actor_source_active->player_scope_camera;
    camera->ax = camera->axp = camera->pe_ax = 0;
}

void recvx_actor_player_scope_vibration(int attribute, int pattern)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    if (attribute != 0 || pattern < 0 ||
        !s->player_scope_vibration || s->player_scope_vibration(NULL, (unsigned)attribute, (unsigned)pattern))
        recvx_actor_source_require("player.firearm.scope-vibration");
}

static void check_weapon_lock(RecvxActorSourceState *s,unsigned weapon_flags);

int recvx_actor_source_player_firearm(RecvxActorSourceState *s, int manual_reload, unsigned held_weapon)
{
    if (!s || !s->player_expansion || !s->player.exp1 || !s->player.exp2 ||
        !s->player.mlwP || s->player.mlwP->obj_num <= 21 || !s->player.mnwP ||
        s->player.wpnr_no < 2 || s->player.wpnr_no >= 23)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    if (!setjmp(s->escape)) {
        if(!s->player_inventory || s->player_inventory[0]<1 || s->player_inventory[0]>=12)
            recvx_actor_source_require("player.firearm.inventory-owner");
        unsigned weapon_flags=0;
        if(recvx_player_weapon_flags((unsigned)s->player.wpnr_no,&weapon_flags))
            recvx_actor_source_invalid("player.firearm.weapon-table");
        const MN_WORK *motions=s->player.mnwP;
        if(s->player.wpnr_no==2) {
            static const unsigned knife_clips[]={100u,101u,103u,104u,106u,108u,109u,111u,113u,114u};
            for(unsigned i=0;i<sizeof(knife_clips)/sizeof(knife_clips[0]);++i) {
                const unsigned clip=knife_clips[i];
                if(clip>=s->player_motion_count || !motions[clip].datP ||
                   !motions[clip].frm_num || motions[clip].frm_num>32767u)
                    recvx_actor_source_require("player.knife.action-motion");
            }
        }
        if(s->player_motion_count<=104u || !motions[100].datP || motions[100].frm_num<4u ||
           !motions[104].datP || !motions[104].frm_num)
            recvx_actor_source_require("player.firearm.forward-aim-motion");
        /* bhCPM2_act_suw and bhCPM2_act_wpn select modes 66/67 only
         * when the weapon table permits off-axis aim. */
        if(!(weapon_flags&1u) && (s->player_motion_count<=114u ||
           !motions[109].datP || !motions[109].frm_num ||
           !motions[114].datP || !motions[114].frm_num))
            recvx_actor_source_require("player.firearm.directional-aim-motion");
        if((weapon_flags&0x800u) && s->player.exp2!=(unsigned char *)recvx_actor_player_pouch_work(s))
            recvx_actor_source_require("player.firearm.pouch-work-owner");
        s->player.mtn_md = 0;
        recvx_raw_player_firearm_entry();
        if (s->player.mode1 != 1) recvx_actor_source_require("player.firearm.action-owner");
        check_weapon_lock(s,weapon_flags);
        if(s->player.wpnr_no==2) {
            const BH_PWORK *player=&s->player;
            const unsigned direction=player->at_flg&14u;
            if((player->mode2<64u || (player->mode2>69u && player->mode2!=72u)) ||
               player->mode3>1u || player->frm_no<0 ||
               ((player->mode2==69u || player->mode2==72u) &&
                direction!=2u && direction!=4u && direction!=8u) ||
               (player->mode3 && (player->mtn_no>=s->player_motion_count ||
                !motions[player->mtn_no].datP || !motions[player->mtn_no].frm_num)))
                recvx_actor_source_invalid("player.knife.action-cursor");
        }
        /* An explicit request shares the source bhSearchBullet/Combi_99
         * owner. The search consumes and sorts in place. Never probe it
         * twice or retry the inventory prefix after a motion refusal. */
        /* act_rld restores 65/66/67 from the original direction bits.
         * Scope has its own steady cursor and returns through mode 71. */
        const unsigned ready_mode=s->player.mode2;
        const unsigned aim_bits=s->player.at_flg&0xeu;
        const int ready_pose=(weapon_flags&0x20u) ?
            (ready_mode==71u && s->player.ct0>5 && aim_bits==2u) :
            ((ready_mode==65u && aim_bits==2u) || (ready_mode==66u && aim_bits==4u) ||
             (ready_mode==67u && aim_bits==8u));
        /* Scope case 3 stops checking release on the recoil return tick.
         * Case 1 only clears frm_mode, so also retire the trigger latch
         * when the player releases there, including a staged reload. */
        if((weapon_flags&0x20u) && ready_mode==71u && s->player.mode3==1u &&
           (s->system.pad_on&0x110u)==0x10u)
            s->player.at_flg&=~0x40u;
        /* Only release the source trigger latch. Let act_atk finish the
         * entire slash, burst or delayed left shot before act_wpn runs
         * again. Scope owns its recoil and six-tick settling interval.
         * Empty clicks and reload searches still require a real edge. */
        if(!manual_reload && held_weapon==(unsigned)s->player.wpnr_no &&
           s->player.mode0==1u && ready_pose && s->player.mode3<=1u &&
           (ready_mode!=71u || s->player.mode3==1u) &&
           (s->system.pad_on&0x110u)==0x110u && (s->player.at_flg&0x40u) &&
           recvx_inventory_weapon_matches(s->player_inventory,held_weapon))
            s->player.at_flg&=~0x40u;
        if(manual_reload && ready_pose && s->player.wpnr_no>=3 &&
           recvx_inventory_weapon_matches(s->player_inventory,(unsigned)s->player.wpnr_no) &&
           (s->system.pad_on&0x10u) && s->player.mode3==1u &&
           !(s->player.at_flg&0x40000040u)) {
            const uint32_t word=s->player_inventory[s->player_inventory[0]];
            const unsigned item=(word>>16)&255u;
            const unsigned difficulty=(unsigned)s->system.gm_mode;
            if(!item || item>=156u || difficulty>=4u)
                recvx_actor_source_invalid("player.shoulder.reload-item");
            if(!(word&0x08000000u) && !recvx_actor_infinite_ammo() &&
               (word&65535u)<recvx_source_getbulletmax[item][difficulty]) {
                RecvxInventoryReloadWork reload={s->player_inventory,16,(uint8_t)difficulty,
                    (uint8_t)((s->system.gm_flg&0x8000000u)?10u:8u),0,0,
                    s->system.gm_flg,s->system.st_flg,s->player_inventory_check_flags};
                if(s->player.wpnr_no==8 && item!=34u)
                    recvx_actor_source_invalid("player.shoulder.reload-item");
                if(s->player.wpnr_no!=8 &&
                   (s->player_motion_count<=116u || !motions[116].datP || !motions[116].frm_num))
                    recvx_actor_source_require("player.shoulder.reload-motion");
                if(recvx_ps2_inventory_reload_search(&reload))
                    recvx_actor_source_require("player.shoulder.reload-search");
                if(reload.result) {
                    s->system.gm_flg&=~0x40000u;
                    s->player.mode2=70;
                    s->player.mode3=0;
                }
            }
        }
        /* Item 34 takes ammo 38, but all four weapon 8 packages leave
         * clip 116 empty. Never play a previous weapon's retained clip.
         * Both the shortcut and the empty-trigger search have committed
         * the bag before mode 70. Resume at bhCPM2_act_rld's aim exit. */
        if(s->player.wpnr_no==8 && s->player.mode2==70u) {
            if(s->player.mode3 || ((s->player_inventory[s->player_inventory[0]]>>16)&255u)!=34u)
                recvx_actor_source_invalid("player.firearm.dual-reload-state");
            switch(aim_bits) {
            case 2u: s->player.mode2=65; s->player.hokan_count=2; break;
            case 4u: s->player.mode2=66; s->player.hokan_count=12; break;
            case 8u: s->player.mode2=67; s->player.hokan_count=12; break;
            default: recvx_actor_source_invalid("player.firearm.dual-reload-direction");
            }
        }
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
        const int trace_raise=s->classic_auto_aim && !s->player.mode3 &&
            (s->player.mode2==64u || s->player.mode2==164u);
#endif
        bhCPM1_act_atk();
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
        if(trace_raise && !s->aim_primary.slot_generation)
            fprintf(stderr,"Classic weapon empty: room=%d/%d generation=%llu weapon=%d yaw=%d pool=%u\n",
                s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,
                s->player.wpnr_no,s->player.ay,(unsigned)s->system.ewk_n);
#endif
        if (s->player.mtn_no >= s->player_motion_count ||
            !s->player.mnwP[s->player.mtn_no].frm_num)
            recvx_actor_source_require("player.firearm.motion-owner");
    }
    return leave(s);
}

/* Run inside the current source dispatch. A weapon change may complete
 * between the last ordinary action and a grab or death update. */
static void player_pouch_step(RecvxActorSourceState *s, unsigned current_flags)
{
    BH_PWORK *p = &s->player;
    unsigned previous_flags = 0;
    if (recvx_player_weapon_flags((unsigned)s->player_pouch_weapon, &previous_flags))
        recvx_actor_source_invalid("player.firearm.pouch-weapon");
    if (((previous_flags | current_flags) & 0x800u) &&
        (p->exp2 != (unsigned char *)recvx_actor_player_pouch_work(s) || p->mlwP->obj_num <= 11u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "player.normal-death.pouch-owner");
    /* The outgoing paired weapon owns the arm and head masks. Run its
     * inactive branch before the new weapon can apply its own masks. */
    if ((previous_flags & 0x800u) && !(current_flags & 0x800u)) {
        const int weapon = p->wpnr_no;
        const unsigned char mode = p->mode0;
        p->wpnr_no = s->player_pouch_weapon;
        p->mode0 = 0;
        PlyPchMain(p);
        p->wpnr_no = weapon;
        p->mode0 = mode;
    }
    PlyPchMain(p);
    s->player_pouch_weapon = p->wpnr_no;
}

int recvx_actor_source_player_pouch(RecvxActorSourceState *s)
{
    if(!s || !s->player_expansion || !s->player.exp1 ||
       s->player.exp2!=(unsigned char *)recvx_actor_player_pouch_work(s) || !s->player.mlwP ||
       !s->player.mlwP->objP || !s->player.mlwP->owP || s->player.mlwP->obj_num<=11u ||
       s->player.wpnr_no<0 || s->player.wpnr_no>=23)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        unsigned current_flags=0;
        if(recvx_player_weapon_flags((unsigned)s->player.wpnr_no,&current_flags))
            recvx_actor_source_invalid("player.firearm.pouch-weapon");
        player_pouch_step(s, current_flags);
    }
    return leave(s);
}

void recvx_actor_player_pouch_targets(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(s->system.ewk_n>128u)recvx_actor_source_invalid("player.firearm.pouch-enemy-pool");
    for(unsigned i=0;i<s->system.ewk_n;++i) {
        BH_PWORK *p=&s->actors[i];
        if((p->flg&0x21u)!=0x21u || (p->flg&2u) || recvx_actor_aim_dead(s,p) || (p->flg2&0x10u) ||
           (p->stflg&0x41000000u))continue;
        if(p->flg&0x80u) {
            const O_WRK *parent=recvx_actor_source_link_parent(s,p);
            if(!parent)
                recvx_actor_source_require("player.firearm.pouch-target-parent");
            if(parent->stflg&0x1000000u)continue;
        }
        const float *cap=(const float *)&p->watr;
        for(unsigned n=0;n<7u;++n)if(!isfinite(cap[n]))
            recvx_actor_source_invalid("player.firearm.pouch-target-capsule");
    }
}

static void firearm_target_id(RecvxActorSourceState *s,const BH_PWORK *actor,int slot)
{
    if(actor->id<31u)return;
    if(actor->id==31u || actor->id==32u) {
        const RecvxActorSourceRef ref=s->linked_parent[slot];
        const BH_PWORK *donor=recvx_actor_source_resolve(s,ref);
        if(donor && donor->id==17u && actor->lkwkp==(const unsigned char *)donor &&
           (actor->flg&0x80u) && actor->mlwP==&actor->mdl[0] &&
           actor->mlwP->owP==donor->mdl[35u-actor->id].owP &&
           s->child_work[ref.slot].owner_generation==ref.slot_generation &&
           recvx_actor_source_resolve(s,s->child_work[ref.slot].arms[actor->id-31u])==actor)return;
    }
    if(actor->id!=36u)
        recvx_actor_source_invalid("player.firearm.target-layout");
    const BH_PWORK *parent=recvx_actor_source_resolve(s,s->linked_parent[slot]);
    if(!parent || parent->id!=1u || (parent->mdlver!=40u && parent->mdlver!=41u) ||
       !(actor->flg&0x80u) || actor->lkwkp!=(const unsigned char *)parent ||
       actor->mlwP!=&actor->mdl[0])
        recvx_actor_source_require("player.firearm.bomb-target-owner");
}

extern const short EneDamNear[31][22],EneDamMid[31][22],EneDamFar[31][22];

const short *recvx_actor_gun_damage_row(const BH_PWORK *actor,const short table[31][22])
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=s && actor ? slot_of(s,actor) : -1;
    if(slot<0)
        recvx_actor_source_require("player.firearm.damage-table-target-owner");
    firearm_target_id(s,actor,slot);
    if(actor->id<31u)return table[actor->id];
    if(actor->id==31u || actor->id==32u) {
        /* ID17 arms carry the target bit. Same 44-byte retail stride as
         * ID36 below. SLUS file offsets 259950, 259eb0, 25a410 (hex). */
        static const short zero[22]={0};
        static const short arm_near[22]={0,0,0,0,0,0,0,0,0,15,15,15,220,20,4,17,12,30,8,80,50,120};
        static const short arm_mid[22]={0,0,0,0,0,0,0,0,0,12,12,12,200,15,4,15,12,10,8,80,0,0};
        if(table==EneDamNear)return actor->id==31u?zero:arm_near;
        if(table==EneDamMid)return actor->id==31u?zero:arm_mid;
        if(table==EneDamFar)return zero;
        recvx_actor_source_require("steve.arm-damage-table-owner");
    }

    /* SLUS_201.84 reads a signed halfword at base + 44 * enemy ID +
     * 2 * weapon. The retail ID36 lanes outlive the declared PS2 tables.
     * Represent those file-backed lanes explicitly so x64 never reads past
     * a C array, or depends on the linker's placement of neighboring data. */
    static const short bomb_near[22]={140,30,999,150,999,0,0,0,0,10,10,10,220,18,3,8,12,30,4,70,50,140};
    static const short bomb_mid[22]={3,1,999,150,999,0,0,0,0,8,8,8,200,15,3,8,12,10,4,80,0,0};
    static const short bomb_far[22]={-5097,0,546,0,0,0,0,0,0,0,4551,0,1092,0,0,0,0,0,0,0,0,0};
    if(table==EneDamNear)return bomb_near;
    if(table==EneDamMid)return bomb_mid;
    if(table==EneDamFar)return bomb_far;
    recvx_actor_source_require("player.firearm.damage-table-owner");
}

void recvx_actor_knife_target_capsule(const BH_PWORK *target)
{
    const float *capsule=(const float *)&target->watr;
    for(unsigned i=0;i<7u;++i)
        if(!isfinite(capsule[i]))recvx_actor_source_invalid("player.knife.target-capsule");
    if(target->watr.r<0)recvx_actor_source_invalid("player.knife.target-radius");
}

int recvx_actor_knife_target_damage(const BH_PWORK *target,int joint)
{
    const int amount=recvx_actor_gun_damage_row(target,EneDamNear)[2];
    if(joint<0 || joint>=64 || (int64_t)target->dam[joint]+amount>INT_MAX ||
       (int64_t)target->dam[joint]+amount<INT_MIN)
        recvx_actor_source_invalid("player.knife.target-damage");
    return amount;
}

int recvx_actor_gun_damage_weapon(int weapon)
{
    if(weapon<0 || weapon>=22)
        recvx_actor_source_require("player.firearm.damage-table-weapon");
    return weapon;
}

/* CPCL rows belong to original static arrays, independently of enemy ID.
 * Check each consumed capsule/offset row; never scan ahead to a sentinel. */
void recvx_actor_cpcl_row(const BH_PWORK *actor,const CPCL *row)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !actor || (actor!=&s->player && slot_of(s,actor)<0))
        recvx_actor_source_require("player.firearm.cpcl-target-owner");
    if(!recvx_actor_cpcl_row_owned(actor->cpcl,row))
        recvx_actor_source_require("player.firearm.cpcl-row-owner");
}

static void require_gun_target_model(RecvxActorSourceState *s,const BH_PWORK *actor,int joint)
{
    const int slot = s && actor ? slot_of(s,actor) : -1;
    if(!s || !actor || (actor!=&s->player && slot<0))
        recvx_actor_source_require("player.firearm.target-model-owner");
    if(model_descriptor_owned(s,actor->mlwP))return;
    fprintf(stderr,"Native firearm target model required: room=%d/%d generation=%llu game_frame=%u "
        "slot=%d epoch=%llu id=%u type=%u flags=0x%08x status=0x%08x descriptor=%s joint=%d\n",
        s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,s->system.gfrm_ct,
        slot,(unsigned long long)(slot<0 ? 0u : s->slot_generation[slot]),
        (unsigned)actor->id,(unsigned)actor->type,actor->flg,actor->stflg,
        actor->mlwP ? "foreign" : "absent",joint);
    recvx_actor_source_require("player.firearm.target-model-owner");
}

int recvx_actor_player_gun_model_count(const BH_PWORK *actor)
{
    require_gun_target_model(recvx_actor_source_active,actor,-1);
    if(!actor->mlwP->owP || !actor->mlwP->obj_num || actor->mlwP->obj_num>64u)
        recvx_actor_source_invalid("player.firearm.target-layout");
    return (int)actor->mlwP->obj_num;
}

int recvx_actor_player_gun_joint(const BH_PWORK *actor,int joint)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    require_gun_target_model(s,actor,joint);
    if(!actor->mlwP->owP || joint<0 || joint>=64 ||
       (unsigned)joint>=actor->mlwP->obj_num)
        recvx_actor_source_invalid("player.firearm.target-joint-layout");
    if(!parent_joint_owned(s,actor,joint))
        recvx_actor_source_require("player.firearm.target-joint-owner");
    return joint;
}

#include "shoulder_aim.inc"

void recvx_actor_player_gun_validate(GA_WORK *shot)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!shot || shot->wpn_no<0 || shot->wpn_no>=23 || s->system.ewk_n>128u)
        recvx_actor_source_invalid("player.firearm.hit-layout");
    /* act_scp emits from joint 5 directly, outside act_atk's normal ray
     * adapter. Only an unscoped MR-7 has a live shoulder command here. */
    if(shot->wpn_no==13 && s->player.mode2==71u && s->shoulder_aim)
        recvx_actor_shoulder_shot(shot,9);
}

// 触手的受击槽在首次姿态计算后才借用本体模型。碰撞只读胶囊，
// 命中后仍由原关节遍历和伤害表入口分别核验模型、关节和目标身份。
void recvx_actor_gun_target_capsule(const BH_PWORK *target)
{
    const NJS_CAPSULE *body=&target->watr;
    if(!isfinite(body->c1.x) || !isfinite(body->c1.y) || !isfinite(body->c1.z) ||
       !isfinite(body->c2.x) || !isfinite(body->c2.y) || !isfinite(body->c2.z) ||
       !isfinite(body->r) || body->r<0.0f)
        recvx_actor_source_invalid("player.firearm.target-capsule");
}

/* Read the authoritative pre-action pose at the original source use. Copy
 * matrices into a typed view because O_WORK and RecvxRoomObjectWork differ. */
int recvx_actor_player_project_joint(RecvxActorSourceState *s,
    const RecvxPlayerResource *resource,unsigned node,float matrix[16])
{
    const BH_PWORK *player=&s->player;
    if(!parent_joint_owned(s,player,(int)node))return RECVX_ACTOR_SOURCE_REQUIRED;
    if(!resource || !resource->appearance_data || !node) {
        memcpy(matrix,player->mlwP->owP[node].mtx,sizeof(NJS_MATRIX));
        return RECVX_ACTOR_SOURCE_OK;
    }
    if(player->mlwP!=&player->mdl[0] || player->mlwP->obj_num!=RECVX_PLAYER_BODY_JOINTS ||
       !parent_joint_owned(s,player,RECVX_PLAYER_BODY_JOINTS-1))
        return RECVX_ACTOR_SOURCE_REQUIRED;
    RecvxRoomObjectWork source[RECVX_PLAYER_BODY_JOINTS]={0};
    for(unsigned i=0;i<RECVX_PLAYER_BODY_JOINTS;++i)
        memcpy(source[i].matrix,player->mlwP->owP[i].mtx,sizeof(source[i].matrix));
    return recvx_player_appearance_joint(resource,source,RECVX_PLAYER_BODY_JOINTS,node,matrix)?
        RECVX_ACTOR_SOURCE_INVALID:RECVX_ACTOR_SOURCE_OK;
}

const NJS_MATRIX *recvx_actor_player_weapon_joint(BH_PWORK *player,int node,NJS_MATRIX *matrix)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || player!=&s->player || (node!=9 && node!=13))
        recvx_actor_source_invalid("player.firearm.appearance-joint-layout");
    if(!s->player_resource || !s->player_resource->appearance_data)
        return recvx_actor_model_joint_matrix(player->mlwP,node);
    const int result=recvx_actor_player_project_joint(s,s->player_resource,(unsigned)node,*matrix);
    if(result)stop(result,"player.firearm.appearance-joint");
    return matrix;
}

typedef struct ActorEmitterBorrow {
    RecvxActorSourceState *state;
    BH_PWORK *actor;
    int result;
    const char *reason;
    NJS_MATRIX wrist_matrix;
} ActorEmitterBorrow;

static int actor_emitter_matrix(void *context,unsigned node,const float **matrix)
{
    ActorEmitterBorrow *borrow=(ActorEmitterBorrow *)context;
    RecvxActorSourceState *s=borrow->state;
    BH_PWORK *p=borrow->actor;
    int result=RECVX_ACTOR_SOURCE_REQUIRED;
    const char *reason="player.firearm.emitter-model-owner";
    if(s!=recvx_actor_source_active || p!=&s->player ||
       !model_descriptor_owned(s,p->mlwP))goto rejected;
    if(node>=256u || node>=p->mlwP->obj_num) {
        result=RECVX_ACTOR_SOURCE_INVALID;
        reason="player.firearm.emitter-layout";goto rejected;
    }
    reason="player.firearm.emitter-joint-owner";
    if(!parent_joint_owned(s,p,(int)node))goto rejected;
    const float *source=p->mlwP->owP[node].mtx;
    for(unsigned i=0;i<16u;++i)if(!isfinite(source[i])) {
        result=RECVX_ACTOR_SOURCE_INVALID;
        reason="player.firearm.emitter-joint";goto rejected;
    }
    if((node==9u || node==13u) && s->player_resource && s->player_resource->appearance_data) {
        result=recvx_actor_player_project_joint(s,s->player_resource,node,borrow->wrist_matrix);
        if(result){reason="player.firearm.appearance-emitter-joint";goto rejected;}
        source=borrow->wrist_matrix;
    }
    *matrix=source;return 0;
rejected:
    borrow->result=result;borrow->reason=reason;
    return result==RECVX_ACTOR_SOURCE_INVALID?-2:-1;
}

void recvx_actor_player_emit(BH_PWORK *p,int weapon,int node,int hand,int angle,int casing)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(p!=&s->player || node<0 || node>=256 || weapon<2 || weapon>=23 || hand<0 || hand>1 ||
       (weapon==2 && casing))
        recvx_actor_source_invalid("player.firearm.emitter-layout");
    if(recvx_actor_source_effect_pool_sync(s))recvx_actor_source_require("effect.pool.weapon-emitter");
    if(s->player_weapon_emit_borrowed) {
        ActorEmitterBorrow borrow={0};
        borrow.state=s;borrow.actor=p;
        const int result=s->player_weapon_emit_borrowed(s->player_weapon_context,
            (unsigned)weapon,(unsigned)node,(unsigned)hand,angle,casing,actor_emitter_matrix,&borrow,
            (unsigned)s->system.ply_id,p->ay);
        if(borrow.reason)stop(borrow.result,borrow.reason);
        if(result)recvx_actor_source_require(casing?"player.firearm.casing":"player.firearm.fire-request");
        return;
    }
    /* Independent snapshot services still request both operands at entry. */
    ActorEmitterBorrow borrow={0};
    borrow.state=s;borrow.actor=p;
    const float *matrix=NULL,*root=NULL;
    if(actor_emitter_matrix(&borrow,(unsigned)node,&matrix) ||
       actor_emitter_matrix(&borrow,0u,&root))stop(borrow.result,borrow.reason);
    if(!s->player_weapon_emit || s->player_weapon_emit(s->player_weapon_context,
        (unsigned)weapon,(unsigned)node,(unsigned)hand,angle,matrix,root,casing))
        recvx_actor_source_require(casing?"player.firearm.casing":"player.firearm.fire-request");
}

/* Bomb consumes these operands after its player damage and current enemy
 * hit prefix. Keep model refusal REQUIRED and check only the actual node. */
int recvx_actor_bomb_model_count(const BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !actor || slot_of(s,actor)<0 ||
       !model_descriptor_owned(s,actor->mlwP) || !actor->mlwP->owP ||
       !actor->mlwP->obj_num || actor->mlwP->obj_num>64u)
        recvx_actor_source_require("explosion.damage.target-model");
    return (int)actor->mlwP->obj_num;
}

void recvx_actor_bomb_joint(const BH_PWORK *actor,int joint)
{
    const int count=recvx_actor_bomb_model_count(actor);
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(joint<0 || joint>=count || !parent_joint_owned(s,actor,joint))
        recvx_actor_source_require("explosion.damage.target-joint-owner");
    for(unsigned axis=12;axis<15;++axis)
        if(!isfinite(actor->mlwP->owP[joint].mtx[axis]))
            recvx_actor_source_invalid("explosion.damage.target-joint");
}

void recvx_actor_bomb_delta(int *value,int delta)
{
    const int64_t next=(int64_t)*value+delta;
    if(next<INT_MIN || next>INT_MAX)recvx_actor_source_invalid("explosion.damage.arithmetic");
    *value=(int)next;
}

/* PS2 LGT_WORK=0xe0. This native-only view retains pointer alignment; no
 * room/save bytes are overlaid with it and no device pointer is imported. */
_Static_assert(sizeof(LGT_WORK)==240 && offsetof(LGT_WORK,lkwkp)==216,
    "native light work ABI changed");

int recvx_room_light101_source(RecvxRoomLightView *light)
{
    if(!light || light->type!=101u)return RECVX_ROOM_BAD_ARGUMENT;
    if((light->flags&3u)!=3u)return RECVX_ROOM_OK;
    if(light->aspect_speed<0 || light->aspect_speed>INT_MAX/256 ||
        (int64_t)light->ct0+(int64_t)light->aspect_speed*256>INT_MAX ||
        !isfinite(light->r) || !isfinite(light->g) || !isfinite(light->b))
        return RECVX_ROOM_BAD_MODEL;
    LGT_WORK source={0};
    source.flg=light->flags;source.type=light->type;
    source.aspd=light->aspect_speed;source.ct0=light->ct0;
    source.r=light->r;source.g=light->g;source.b=light->b;
    float color[3];
    recvx_raw_explosion_light_tick(&source,color);
    /* The original color switch writes these before its retained RGB tail. */
    light->flags=source.flg;light->ct0=source.ct0;
    for(unsigned i=0;i<3;++i)if(!isfinite(color[i]))return RECVX_ROOM_BAD_MODEL;
    memcpy(light->work_color,color,sizeof(color));
    return RECVX_ROOM_OK;
}

/* Original weapon.c::bhSetExplosion producer used by eneset.c::bhEne00.
 * Services own delivery and room light projection; source effect16 and its
 * later damage tick remain owned by this actor source state. */
void recvx_actor_source_explosion(NJS_POINT3 *position)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    if (!s || !position || !isfinite(position->x) || !isfinite(position->y) ||
        !isfinite(position->z) || !s->random_state)
        recvx_actor_source_invalid("enemy.explosion.operands");
    if (!s->explosion_sound_light || !s->explosion_visual)
        recvx_actor_source_require("enemy.explosion-producer");
    if (s->explosion_sound_light(s->explosion_sound_light_context,
            (const float *)position))
        recvx_actor_source_require("enemy.explosion.sound-light");
    POINT point = { position->x, position->y, position->z, 0, 0, 0 };
    if (bhSetEffect(16, &point, NULL, 16) < 0)
        recvx_actor_source_require("enemy.explosion.effect16");
    const float direction[3] = {
        s->effect_camera.vx, s->effect_camera.vy, s->effect_camera.vz
    };
    if (s->explosion_visual(s->explosion_visual_context,
            (const float *)position, direction, s->random_state))
        recvx_actor_source_require("enemy.explosion.visual");
}

int recvx_actor_source_player_capsule(RecvxActorSourceState *s)
{
    if(!s || !s->room_generation || enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        const ML_WORK *model=s->player.mlwP;
        if(!parent_joint_owned(s,&s->player,4) || model->obj_num<5u || model->obj_num>256u)
            recvx_actor_source_require("player.capsule.model-owner");
        for(unsigned n=0;n<2;++n)for(unsigned axis=12;axis<15;++axis)
            if(!isfinite(model->owP[n?4:0].mtx[axis]))
                recvx_actor_source_invalid("player.capsule.joint-position");
        recvx_raw_player_capsule();
    }
    return leave(s);
}

void bhCheckBombAtari(NJS_POINT3 *position,float radius,int maximum,int minimum)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!position || !isfinite(position->x) || !isfinite(position->y) || !isfinite(position->z) ||
        !isfinite(radius) || radius<=0 || maximum<0 || minimum<0 || s->system.ewk_n>128u ||
        s->room.wal_n<0 || s->room.wal_n>65536 || (s->room.wal_n && !s->room.walp) || !isfinite(s->room.h))
        recvx_actor_source_invalid("explosion.damage.operands");
    RecvxRoomCollisionRecord walls[64];size_t wall_count=0;
    if(recvx_actor_source_dynamic_walls(s,walls,64,&wall_count))
        recvx_actor_source_invalid("explosion.damage.wall-owner");
    for(unsigned i=0;i<=s->system.ewk_n;++i) {
        const int is_player=i==s->system.ewk_n;
        const BH_PWORK *p=is_player?&s->player:&s->actors[i];
        if(!(p->flg&1u) || (p->flg&2u) || (p->stflg&0x1000000u) ||
            (!is_player && (!(p->flg&0x20u) || recvx_actor_terminal(s,p))))continue;
        if(!is_player && (p->flg&0x80u)) {
            const O_WRK *parent=recvx_actor_source_link_parent(s,p);
            if(!parent)
                recvx_actor_source_require("explosion.damage.target-parent");
            if(parent->stflg&0x1000000u)continue;
        }
        const float *capsule=(const float *)&p->watr;
        for(unsigned n=0;n<7;++n)if(!isfinite(capsule[n]))
            recvx_actor_source_invalid("explosion.damage.target-capsule");
        if(p->watr.r<0 || !isfinite(p->px) || !isfinite(p->py) || !isfinite(p->pz))
            recvx_actor_source_invalid("explosion.damage.target-position");
    }
    recvx_raw_bhCheckBombAtari(position,radius,maximum,minimum);
}

int recvx_actor_source_bomb_damage(RecvxActorSourceState *s,
    const float position[3],float radius,int maximum,int minimum)
{
    if(!s || !s->room_generation || !position || enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        NJS_POINT3 point={position[0],position[1],position[2]};
        bhCheckBombAtari(&point,radius,maximum,minimum);
    }
    return leave(s);
}

void recvx_actor_player_spark(const float p[3],const float v[3],unsigned first,unsigned last,int type)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s->player_weapon_effects || !s->player_weapon_sparks || type<0)
        recvx_actor_source_require("player.firearm.impact-owner");
    if(s->effect_pool && s->effect_pool!=s->player_weapon_effects)
        recvx_actor_source_require("effect.pool.gun-spark-owner");
    /* Publish earlier source claims before the shared native first-free scan. */
    if(recvx_actor_source_effect_pool_sync(s))
        recvx_actor_source_require("effect.pool.gun-spark-sync");
    RecvxGunSparkCreation creation;
    const int slot=recvx_gun_spark_create(s->player_weapon_effects,p,v,first,last,(unsigned)type,&creation);
    if(slot==-2)recvx_actor_source_invalid("player.firearm.impact-layout");
    if(slot>=0) {
        RecvxGunSparkWork *w=&s->player_weapon_sparks->slots[slot];
        memset(w,0,sizeof(*w));w->creation=creation;w->active=1;
    }
}

int recvx_actor_source_player_knife_contact(RecvxActorSourceState *s,
    const float tip[3],const float grip[3],int angle_x,int angle_y,int swing_sound)
{
    if(!s || !tip || !grip || s->player.wpnr_no!=2 || !s->player_weapon_sound ||
       s->system.ewk_n>128u)return RECVX_ACTOR_SOURCE_REQUIRED;
    GA_WORK shot={0};
    shot.wpn_no=2;shot.r=recvx_actor_knife_radius()+0.28f;shot.at_flg=s->player.at_flg;
    shot.ax=angle_x;shot.ay=angle_y;
    memcpy(&shot.px,tip,12);memcpy(&shot.gx,grip,12);
    shot.vx=tip[0]-grip[0];shot.vy=tip[1]-grip[1];shot.vz=tip[2]-grip[2];
    const float length_squared=shot.vx*shot.vx+shot.vy*shot.vy+shot.vz*shot.vz;
    if(!isfinite(length_squared) || length_squared<=0)return RECVX_ACTOR_SOURCE_INVALID;
    /* Include the wrist without changing the tip or bypassing wall checks. */
    const float back=fminf(0.45f,0.85f/sqrtf(length_squared));
    shot.gx-=shot.vx*back;shot.gy-=shot.vy*back;shot.gz-=shot.vz*back;
    shot.vx=shot.px-shot.gx;shot.vy=shot.py-shot.gy;shot.vz=shot.pz-shot.gz;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        recvx_actor_wall_owner();
        recvx_raw_bhCheckKnifeAtari(&shot);
        if(swing_sound && s->player_weapon_sound(s->player_weapon_context,276u,0u,tip))
            recvx_actor_source_require("player.knife.swing-sound");
    }
    return leave(s);
}

static RecvxActorSourceRef reference(RecvxActorSourceState *s, BH_PWORK *actor)
{
    const unsigned slot = (unsigned)slot_of(s, actor);
    return (RecvxActorSourceRef){s->room_generation, s->slot_generation[slot], slot};
}

/* These four Nage controllers claim the player in case 0. A new claim,
 * even by the same attacker, always starts a separate attack. */
void recvx_actor_begin_player_grab(void)
{
    recvx_actor_source_active->hard_grab_survivor=(RecvxActorSourceRef){0};
}

int recvx_actor_contact_hp(int before, int after, BH_PWORK *grab)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int hp=recvx_actor_player_damage_hp(before,after,(int)s->system.gm_mode);
    if(!s->system.hard_story || recvx_actor_player_protected() || before<=0 || hp>1)
        return hp;

    /* Zero is still live in most PS2 controllers. Normalize an exact hit
     * too, so one HP always separates survival from the next lethal hit. */
    if(before>1) {
        if(grab) {
            if(slot_of(s,grab)<0)recvx_actor_source_invalid("player.grab.attacker");
            s->hard_grab_survivor=reference(s,grab);
        }
        if(hp<=0)
            fprintf(stderr,"Hard survival: room=%d/%d generation=%llu frame=%u hp=%d after=%d grab=%d\n",
                s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,
                s->system.gfrm_ct,before,hp,grab ? slot_of(s,grab) : -1);
        return 1;
    }
    if(grab && recvx_actor_source_resolve(s,s->hard_grab_survivor)==grab)return 1;
    return hp==0 ? -1 : hp;
}

/* Effects can link to the one source-owned player as well as enemy slots.
 * Keep this tag private to effect_parent: enemy references still admit only
 * slots0..127. The player's lifetime is this room generation, not an enemy's. */
static RecvxActorSourceRef effect_parent_reference(RecvxActorSourceState *s,BH_PWORK *actor)
{
    if (actor==&s->player && (actor->flg&1u))
        return (RecvxActorSourceRef){s->room_generation,1u,128u};
    return slot_of(s,actor)>=0 && (actor->flg&1u) ? reference(s,actor) : (RecvxActorSourceRef){0};
}
/* Record the generation at the original Mk2 linked-parent assignment. This
 * also covers enemy/player blood callers that use the raw particle producer. */
void recvx_actor_particle_link_record(O_WRK *effect, BH_PWORK *parent)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const uintptr_t address=(uintptr_t)effect,base=(uintptr_t)s->effects;
    if(address<base || address-base>=sizeof(s->effects) || (address-base)%sizeof(*effect))
        stop(RECVX_ACTOR_SOURCE_INVALID,"particle.link.effect-owner");
    s->effect_parent[(address-base)/sizeof(*effect)]=effect_parent_reference(s,parent);
}
static BH_PWORK *effect_parent_resolve(RecvxActorSourceState *s,RecvxActorSourceRef ref)
{
    if (ref.slot==128u)
        return s->room_generation && ref.room_generation==s->room_generation &&
            ref.slot_generation==1u && (s->player.flg&1u) ? &s->player : NULL;
    return recvx_actor_source_resolve(s,ref);
}

void recvx_actor_sound_wall_owner(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->room_generation || s->wall_response_pending || !s->collision ||
       s->room.wal_n<0 || s->room.wal_n>65536 || s->system.mwal_n<0 || s->system.mwal_n>64 ||
       (unsigned)s->room.wal_n!=s->collision->counts[0] ||
       (s->room.wal_n && (!s->room.walp || !s->collision->records[0])) ||
       s->system.mwalp!=s->dynamic_wall_storage)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"sound.collision.wall-owner");
}

void recvx_actor_sound_wall_record(const ATR_WORK *wall)
{
    recvx_actor_dansa_record(wall);
    const float height=wall->h ? wall->h : recvx_actor_source_active->room.h;
    if(!isfinite(height) || !isfinite(wall->py+height))
        stop(RECVX_ACTOR_SOURCE_INVALID,"sound.collision.wall-height");
}

int recvx_actor_source_sound_collision(RecvxActorSourceState *s,unsigned room_flags,
    const float camera[3],const float position[3],int *attenuation)
{
    if(!s || !s->room_generation || !camera || !position || !attenuation ||
       s->model_borrow_count)return RECVX_ACTOR_SOURCE_INVALID;
    if(room_flags&2u)for(unsigned axis=0;axis<3;++axis)
        if(!isfinite(camera[axis]) || !isfinite(position[axis]))return RECVX_ACTOR_SOURCE_INVALID;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    int value=0;
    if(!setjmp(s->escape)) {
        NJS_POINT3 point={position[0],position[1],position[2]};
        value=recvx_raw_CheckCollision4Sound(room_flags,camera,&point);
    }
    const int result=s->result;
    /* The complete query and its math leaves only read collision operands.
     * leave() additionally projects effects; a query owns no such submission. */
    s->entered=0;recvx_actor_source_active=NULL;
    if(!result)*attenuation=value;
    return result;
}

int recvx_actor_source_search_near_enemy(RecvxActorSourceState *s,
    const float origin[3],int angle,int range,float length)
{
    if(!s || !origin || !isfinite(length) || length<0 || s->system.ewk_n>128u ||
        s->room.wal_n<0 || s->system.mwal_n<0 || s->system.mwal_n>64 ||
        (s->room.wal_n && !s->room.walp) || (s->system.mwal_n && !s->system.mwalp))
        return RECVX_ACTOR_SOURCE_INVALID;
    RecvxRoomCollisionRecord dynamic_walls[64]; size_t dynamic_count = 0;
    if (recvx_actor_source_dynamic_walls(s, dynamic_walls, 64, &dynamic_count))
        return RECVX_ACTOR_SOURCE_INVALID;
    for(unsigned axis=0;axis<3;++axis)if(!isfinite(origin[axis]))return RECVX_ACTOR_SOURCE_INVALID;
    for(unsigned i=0;i<s->system.ewk_n;++i) {
        BH_PWORK *a=&s->actors[i];
        if((a->flg&0x21u)!=0x21u || (a->flg&0x8002u) || recvx_actor_terminal(s,a) || (a->flg2&0x10u) ||
            (a->stflg&0x41000000u))continue;
        if(a->flg&0x80u) {
            const O_WRK *parent=recvx_actor_source_link_parent(s,a);
            if(!parent)return RECVX_ACTOR_SOURCE_REQUIRED;
        }
        const float *capsule=(const float *)&a->watr;
        for(unsigned n=0;n<7;++n)if(!isfinite(capsule[n]))return RECVX_ACTOR_SOURCE_INVALID;
    }
    NJS_MATRIX saved;
    memcpy(saved,s->current_matrix,sizeof(saved));
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    int found=0;
    if(!setjmp(s->escape)) {
        NJS_POINT3 pos={origin[0],origin[1],origin[2]};
        found=bhSearchNearEnemyB(&pos,angle,range,length);
    }
    memcpy(s->current_matrix,saved,sizeof(saved));
    const int result=leave(s);
    return result ? result : found;
}

BH_PWORK *recvx_actor_source_resolve(RecvxActorSourceState *s, RecvxActorSourceRef ref)
{
    if (!s || !s->room_generation || ref.slot >= 128 ||
        ref.room_generation != s->room_generation || !ref.slot_generation ||
        ref.slot_generation != s->slot_generation[ref.slot] || !(s->actors[ref.slot].flg & 1)) return NULL;
    return &s->actors[ref.slot];
}

void npSetMemory(unsigned char *destination, size_t size, int value)
{
    memset(destination, value, size);
}

BH_PWORK *bhSetEnemy(ETTY_WORK *entry, int unused)
{
    for (unsigned i=0;i<128;++i) if (!(recvx_actor_source_active->actors[i].flg&1)) {
        if (recvx_actor_source_active->slot_generation[i]==UINT64_MAX)
            stop(RECVX_ACTOR_SOURCE_INVALID,"actor slot generation exhausted");
        break;
    }
    BH_PWORK *actor = recvx_raw_bhSetEnemy(entry, unused);
    if (actor) {
        const int slot = slot_of(recvx_actor_source_active, actor);
        if (slot < 0 || recvx_actor_source_active->slot_generation[slot] == UINT64_MAX)
            stop(RECVX_ACTOR_SOURCE_INVALID, "actor slot generation exhausted");
        ++recvx_actor_source_active->slot_generation[slot];
        recvx_actor_source_active->shadow_parent_generation[slot]=0;
        memset(&recvx_actor_source_active->spider[slot],0,sizeof(recvx_actor_source_active->spider[slot]));
        memset(&recvx_actor_source_active->giant_spiders[slot],0,sizeof(recvx_actor_source_active->giant_spiders[slot]));
        memset(&recvx_actor_source_active->hunters[slot],0,sizeof(recvx_actor_source_active->hunters[slot]));
        memset(&recvx_actor_source_active->moth[slot],0,sizeof(recvx_actor_source_active->moth[slot]));
        memset(&recvx_actor_source_active->spider_legs[slot],0,sizeof(recvx_actor_source_active->spider_legs[slot]));
        memset(&recvx_actor_source_active->spider_babies[slot],0,sizeof(recvx_actor_source_active->spider_babies[slot]));
        memset(&recvx_actor_source_active->motion_tail[slot],0,
            sizeof(recvx_actor_source_active->motion_tail[slot]));
        recvx_actor_source_active->dansa_room_generation[slot]=0;
        recvx_actor_source_active->dansa_slot_generation[slot]=0;
        memset(&recvx_actor_source_active->wounds[slot],0,sizeof(recvx_actor_source_active->wounds[slot]));
        recvx_actor_source_active->aimed_weapon[slot]=0;
        recvx_actor_source_active->critical_pending[slot]=0;
        recvx_actor_source_active->critical_damage[slot]=0;
        recvx_actor_source_active->handgun_kill_pending[slot]=0;
        recvx_actor_source_active->handgun_kill_hits[slot]=0;
        recvx_actor_source_active->linked_parent[slot] = (RecvxActorSourceRef){0};
        recvx_actor_source_active->linked_object_generation[slot]=0;
        recvx_actor_source_active->linked_object_index[slot]=0;
        recvx_actor_source_active->primary_child[slot] = (RecvxActorSourceRef){0};
        memset(&recvx_actor_source_active->zombie[slot], 0,
            sizeof(recvx_actor_source_active->zombie[slot]));
        memset(&recvx_actor_source_active->child_work[slot], 0,
            sizeof(recvx_actor_source_active->child_work[slot]));
        memset(&recvx_actor_source_active->cerberus[slot], 0,
            sizeof(recvx_actor_source_active->cerberus[slot]));
        memset(&recvx_actor_source_active->bat[slot],0,sizeof(recvx_actor_source_active->bat[slot]));
        memset(&recvx_actor_source_active->bandersnatch[slot],0,sizeof(recvx_actor_source_active->bandersnatch[slot]));
        memset(&recvx_actor_source_active->tyrant[slot],0,sizeof(recvx_actor_source_active->tyrant[slot]));
        recvx_actor_source_active->tyrant_generation[slot]=0;
        memset(&recvx_actor_source_active->worm[slot],0,sizeof(recvx_actor_source_active->worm[slot]));
        memset(&recvx_actor_source_active->albinoid[slot],0,sizeof(recvx_actor_source_active->albinoid[slot]));
        recvx_actor_source_active->albinoid_generation[slot]=0;
        memset(&recvx_actor_source_active->adult_albinoid[slot],0,
            sizeof(recvx_actor_source_active->adult_albinoid[slot]));
        memset(&recvx_actor_source_active->anatomist[slot],0,sizeof(recvx_actor_source_active->anatomist[slot]));
        recvx_actor_source_active->anatomist_generation[slot]=0;
        recvx_actor_source_active->anatomist_collision[slot]=NULL;
        memset(&recvx_actor_source_active->tentacle[slot],0,
            sizeof(recvx_actor_source_active->tentacle[slot]));
        recvx_actor_source_active->tentacle_generation[slot]=0;
        memset(&recvx_actor_source_active->spotter[slot],0,sizeof(recvx_actor_source_active->spotter[slot]));
        memset(&recvx_actor_source_active->alfred[slot],0,
            sizeof(recvx_actor_source_active->alfred[slot]));
    }
    return actor;
}

int recvx_actor_room_begin(RecvxActorSourceState *s)
{
    if (!s || s->entered || s->room_generation == UINT64_MAX || recvx_actor_source_active)
        return RECVX_ACTOR_SOURCE_INVALID;
    if (recvx_actor_source_effect_pool_release(s)) return RECVX_ACTOR_SOURCE_REQUIRED;
    return enter(s);
}

void recvx_actor_room_enemy_project(RecvxActorSourceState *s)
{
    ++s->room_generation;
    recvx_actor_source_retire_dansa(s);
    memset(s->slot_generation, 0, sizeof(s->slot_generation));
    memset(s->critical_pending,0,sizeof(s->critical_pending));
    memset(s->critical_damage,0,sizeof(s->critical_damage));
    memset(s->handgun_kill_pending,0,sizeof(s->handgun_kill_pending));
    memset(s->handgun_kill_hits,0,sizeof(s->handgun_kill_hits));
    memset(s->linked_parent, 0, sizeof(s->linked_parent));
    memset(s->primary_child, 0, sizeof(s->primary_child));
    s->hard_grab_survivor=(RecvxActorSourceRef){0};
    memset(s->zombie, 0, sizeof(s->zombie));
    s->enemy_deaths=0;
    memset(s->wounds,0,sizeof(s->wounds));
    s->drag_count=s->drag_next=0;
    memset(s->child_work, 0, sizeof(s->child_work));
    memset(&s->steve_finish,0,sizeof(s->steve_finish));
    memset(s->spider,0,sizeof(s->spider));
    memset(s->hunters,0,sizeof(s->hunters));s->hunter_prefix_failed=0;
    memset(&s->hunter_decapitation,0,sizeof(s->hunter_decapitation));
    memset(s->spotter,0,sizeof(s->spotter));s->spotter_prefix_failed=0;
    memset(s->moth,0,sizeof(s->moth));
    memset(s->moth_shared,0,sizeof(s->moth_shared));
    s->moth_shared_count=0;
    s->moth_prefix_failed=0;
    s->zombie_worm_prefix_failed=0;
    s->core53_prefix_failed=0;
    s->nosferatu_prefix_failed=0;
    s->nosferatu_poison_attack_wait=s->nosferatu_poison_effect_wait=0;
    memset(s->giant_spiders,0,sizeof(s->giant_spiders));
    memset(s->spider_legs,0,sizeof(s->spider_legs));
    memset(s->spider_babies,0,sizeof(s->spider_babies));
    memset(s->spider_shared,0,sizeof(s->spider_shared));s->spider_shared_count=0;s->spider_prefix_failed=0;s->draw_model_prefix_failed=0;
    memset(s->cerberus, 0, sizeof(s->cerberus));
    memset(s->alfred,0,sizeof(s->alfred));
    memset(s->bat,0,sizeof(s->bat));
    memset(s->bandersnatch,0,sizeof(s->bandersnatch));
    memset(s->tyrant,0,sizeof(s->tyrant));
    memset(s->tyrant_generation,0,sizeof(s->tyrant_generation));
    memset(s->tyrant_rap,0,sizeof(s->tyrant_rap));
    memset(s->aimed_weapon,0,sizeof(s->aimed_weapon));
    s->aim_primary=s->aim_secondary=(RecvxActorSourceRef){0};
    memset(s->tyrant_camera_position,0,sizeof(s->tyrant_camera_position));
    memset(s->tyrant_matrix,0,sizeof(s->tyrant_matrix));
    memset(s->worm,0,sizeof(s->worm));
    s->worm_camera_offset=NULL;s->enemy_sound_basic=NULL;
    memset(s->albinoid,0,sizeof(s->albinoid));
    memset(s->albinoid_generation,0,sizeof(s->albinoid_generation));
    memset(s->adult_albinoid,0,sizeof(s->adult_albinoid));
    s->adult_albinoid_room_light=NULL;
    s->adult_albinoid_prefix_failed=0;
    memset(s->anatomist,0,sizeof(s->anatomist));
    memset(s->anatomist_generation,0,sizeof(s->anatomist_generation));
    memset(s->anatomist_collision,0,sizeof(s->anatomist_collision));
    memset(s->tentacle,0,sizeof(s->tentacle));
    memset(s->tentacle_generation,0,sizeof(s->tentacle_generation));
    s->tentacle_prefix_failed=0;
    memset(s->bat_flocks,0,sizeof(s->bat_flocks));s->bat_flock_count=0;
    s->cerberus_contact_flags = s->cerberus_collision_flags = 0;
    memset(&s->alexia_final,0,sizeof(s->alexia_final));
    memset(s->source_controllers, 0, sizeof(s->source_controllers));
    /* bhInitEnemy clears ene only. Keep the accepted RoomChangeSystem SYS
     * prefix, including checked dynamic collision storage bindings. */
    memset(s->dynamic_wall_storage, 0, sizeof(s->dynamic_wall_storage));
    s->system.mwalp = s->dynamic_wall_storage;
}

int recvx_actor_room_project(RecvxActorSourceState *s,
    RecvxActorRoomProjection project_room, void *context)
{
    memset(s->objects,0,sizeof(s->objects));
    memset(s->items,0,sizeof(s->items));
    s->item_pulse_prefix_failed=0;
    s->item_service=NULL;s->item_service_context=NULL;
    memset(s->clpn_exp_witness,0,sizeof(s->clpn_exp_witness));
    memset(s->clpn_exp_generation,0,sizeof(s->clpn_exp_generation));
    memset(s->clpn_parent_written,0,sizeof(s->clpn_parent_written));s->clpn_player_written=0;
    s->clpn_player_etc=NULL;s->clpn_player_etc_size=0;s->clpn_allocate=NULL;
    s->clpn_parent_is_player=NULL;s->clpn_parent=NULL;s->clpn_angle=NULL;
    s->clpn_player_joint=NULL;s->clpn_player_angle=NULL;
    memset(s->ufo_object_owned,0,sizeof(s->ufo_object_owned));
    memset(s->ufo_object_parent,0,sizeof(s->ufo_object_parent));
    if (project_room && !project_room(context)) {
        s->result = RECVX_ACTOR_SOURCE_REQUIRED;
        s->failure = "room initialization projection required; source prefix retained";
        return 0;
    }
    return 1;
}

void recvx_actor_room_effect_project(RecvxActorSourceState *s, int preserve_player)
{
    memset(s->flame_flashes,0,sizeof(s->flame_flashes));
    memset(s->effect_parent,0,sizeof(s->effect_parent));
    memset(s->bolt_volley,0,sizeof(s->bolt_volley));
    memset(s->effect_texture_actor,0,sizeof(s->effect_texture_actor));
    memset(s->effect_texture_model,0,sizeof(s->effect_texture_model));
    memset(s->effect_effect_parent,0,sizeof(s->effect_effect_parent));
    s->system.ef_mdfn=s->system.ef_ntx2dn=0;
    memset(s->system.ef_mdf,0,sizeof(s->system.ef_mdf));
    memset(s->modifier_epoch,0,sizeof(s->modifier_epoch));
    memset(s->shadow_parent_generation,0,sizeof(s->shadow_parent_generation));
    s->system.obwp=s->objects;s->system.itwp=s->items;
    if (!preserve_player) memset(&s->player, 0, sizeof(s->player));
    s->player_pouch_owner = NULL;
    memset(&s->task, 0, sizeof(s->task));
    memset(s->controllers, 0, sizeof(s->controllers));
    s->mask = s->model = s->links = NULL;
    s->service_context = NULL; s->motion_span = NULL;
    s->object_action=NULL;s->equipment_action=NULL;s->equipment_weapon=NULL;s->equipment_action_effect=NULL;
    s->equipment_action_context=NULL;
    s->model_joint = NULL; s->model_object = NULL; s->model_flags_publish = NULL;
    s->model_flags_prefix_failed = 0;
    s->model_matrix = NULL; s->cursor = NULL;
    s->random_state=NULL;s->thunder_owner=NULL;s->object_room_flags_owner=NULL;s->object_path_room_flags=NULL;
    s->player_event_flags=NULL;s->player_event_flag_count=0;
    s->system_sound=NULL;s->system_sound_context=NULL;
    memset(&s->ufo_borrow,0,sizeof(s->ufo_borrow));
    if (!preserve_player) s->player_expansion=NULL;
    s->player_motion_count=s->player_previous_motion_count=0;
    memset(&s->death_borrow,0,sizeof(s->death_borrow));
    s->player_footstep=NULL;s->player_footstep_context=NULL;
    s->player_basic_prefix_failed=0;
    s->head_frame_prefix=s->head_frame_failed=0;
    s->head_texture_resource=NULL;s->head_target_count=NULL;s->head_target_position=NULL;
    s->player_basic_head_position_valid=s->player_basic_ground_position_valid=0;
    s->collision=NULL;s->original_model=0;
    memset(s->motion_count,0,sizeof(s->motion_count));
    memset(s->motion_tail,0,sizeof(s->motion_tail));
    s->motion_tail_model=NULL;
}

int recvx_actor_room_end(RecvxActorSourceState *s)
{
    return leave(s);
}

static int actor_source_clear(RecvxActorSourceState *s, int preserve_player,
    RecvxActorRoomProjection project_room, void *context)
{
    const int begun = recvx_actor_room_begin(s);
    if (begun) return begun;
    bhInitEnemy();
    /* Standalone clear/prepare owns a full fixture reset. The production
     * request initializer preserves its earlier source SYS writes instead. */
    memset(&s->system, 0, sizeof(s->system));
    recvx_actor_room_enemy_project(s);
    bhInitRoom();
    if (!recvx_actor_room_project(s, project_room, context)) return recvx_actor_room_end(s);
    bhClearEffect();
    recvx_actor_room_effect_project(s, preserve_player);
    return recvx_actor_room_end(s);
}

int recvx_actor_source_clear(RecvxActorSourceState *s)
{
    return actor_source_clear(s, 0, NULL, NULL);
}

int recvx_actor_source_prepare_enemy(RecvxActorSourceState *s)
{
    if (!s || !s->player.exp0 || !s->player.exp1 || !s->player.exp3 ||
        s->player.exp0 != (unsigned char *)s->player_expansion ||
        s->player.exp2 || s->player_pouch_owner)
        return RECVX_ACTOR_SOURCE_INVALID;
    return actor_source_clear(s, 1, NULL, NULL);
}

int recvx_actor_source_startup_effect(RecvxActorSourceState *s,
    const RecvxActorEffectInitialization *initialization)
{
    if (!s || !initialization || !initialization->textures ||
        !initialization->casing_cursor || !initialization->effect_task_count ||
        !initialization->system_flags || !initialization->cursor || !initialization->input ||
        !initialization->model_size || !initialization->model_publish ||
        !initialization->list_begin || !initialization->register_textures ||
        !initialization->work_begin || !initialization->keep_work ||
        !initialization->select_textures || !initialization->set_bank ||
        !initialization->read_bank || s->entered || recvx_actor_source_active ||
        s->effect_pool || s->room_generation)
        return RECVX_ACTOR_SOURCE_INVALID;
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    if (!setjmp(s->escape)) s->result = recvx_raw_bhInitEffect(initialization);
    return leave(s);
}

int recvx_actor_source_startup_enemy(RecvxActorSourceState *s)
{
    if (!s || s->entered || recvx_actor_source_active || s->effect_pool ||
        s->room_generation == UINT64_MAX ||
        !s->player.exp0 || !s->player.exp1 || !s->player.exp3 ||
        s->player.exp0 != (unsigned char *)s->player_expansion ||
        s->player.exp2 || s->player_pouch_owner)
        return RECVX_ACTOR_SOURCE_INVALID;
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    if (!setjmp(s->escape)) {
        bhInitEnemy();
        recvx_actor_room_enemy_project(s);
        /* Derived pointers only; no second room/effect/SYS reset here. */
        s->system.obwp = s->objects;
        s->system.itwp = s->items;
    }
    return leave(s);
}

int recvx_actor_source_initialize_room(RecvxActorSourceState *s, int preserve_player,
    const RecvxActorRoomInitialization *initialization)
{
    if (!s || s->entered || recvx_actor_source_active || s->room_generation == UINT64_MAX ||
        !initialization || !initialization->game_flags || !initialization->system ||
        !initialization->camera || !initialization->project_room ||
        (preserve_player && (!s->player.exp0 || !s->player.exp1 || !s->player.exp3 ||
        s->player.exp0 != (unsigned char *)s->player_expansion ||
        s->player.exp2 || s->player_pouch_owner)))
        return RECVX_ACTOR_SOURCE_INVALID;
    return recvx_raw_bhInitReadRDT(s, preserve_player, initialization);
}

/* Preserve all existing original callers while the full body accepts its
 * only room operand explicitly. No second floor-selection implementation. */
void bhSetFloorNum(BH_PWORK *actor)
{
    recvx_raw_bhSetFloorNum(actor, recvx_actor_source_active->room.grand);
}

int recvx_actor_source_player_floor(RecvxActorSourceState *s, const float ground[31])
{
    if (!s || !ground || s->entered || recvx_actor_source_active || !isfinite(s->player.py))
        return RECVX_ACTOR_SOURCE_INVALID;
    for (unsigned i = 0; i < 31u; ++i)
        if (!isfinite(ground[i])) return RECVX_ACTOR_SOURCE_INVALID;
    memcpy(s->room.grand, ground, 31u * sizeof(*ground));
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    bhSetFloorNum(&s->player);
    return leave(s);
}

int recvx_actor_source_allocate(RecvxActorSourceState *s, const ETTY_WORK *entry,
    RecvxActorSourceRef *output)
{
    if (!s || !s->room_generation || !entry || !output || !(entry->flg & 1) ||
        entry->id >= 128 || !isfinite(entry->px) || !isfinite(entry->py) || !isfinite(entry->pz))
        return RECVX_ACTOR_SOURCE_INVALID;
    for (unsigned i = 0; i < 31; ++i) if (!isfinite(s->room.grand[i])) return RECVX_ACTOR_SOURCE_INVALID;
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    if (!setjmp(s->escape)) {
        ETTY_WORK copy = *entry;
        BH_PWORK *actor = bhSetEnemy(&copy, s->room.ene_n);
        if (actor) *output = reference(s, actor);
        else s->result = RECVX_ACTOR_SOURCE_REQUIRED;
    }
    return leave(s);
}

int recvx_actor_source_link(RecvxActorSourceState *s, RecvxActorSourceRef parent,
    int node, short id, RecvxActorSourceRef *output)
{
    BH_PWORK *actor = recvx_actor_source_resolve(s, parent);
    if (!actor || !output || node < 0 || node >= 64 || id < 0 || id >= 128)
        return RECVX_ACTOR_SOURCE_INVALID;
    if (!actor->mdl[0].objP || !actor->mdl[0].owP || !actor->mnwP ||
        (unsigned)node >= actor->mdl[0].obj_num || (id==1 && actor->exp1)) return RECVX_ACTOR_SOURCE_REQUIRED;
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    if (!setjmp(s->escape)) {
        BH_PWORK *child = bhEne01_SetLinkEnemy(actor, node, id);
        if (child) {
            const RecvxActorSourceRef ref = reference(s, child);
            s->linked_parent[ref.slot] = parent;
            if (id == 1) {
                actor->exp1 = (unsigned char *)child;
                s->primary_child[parent.slot] = ref;
            }
            *output = ref;
        }
        else s->result = RECVX_ACTOR_SOURCE_REQUIRED;
    }
    return leave(s);
}

BH_PWORK *bhEne01_SetLinkEnemy(BH_PWORK *parent, int node, short id)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int parent_slot=slot_of(s,parent);
    if(parent_slot<0 || !(parent->flg&1))
        stop(RECVX_ACTOR_SOURCE_INVALID,"zombie link parent required");
    BH_PWORK *child=recvx_raw_bhEne01_SetLinkEnemy(parent,node,id);
    if(!child)stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie child pool exhausted");
    const RecvxActorSourceRef child_ref=reference(s,child);
    s->linked_parent[child_ref.slot]=reference(s,parent);
    if(id==1)s->primary_child[parent_slot]=child_ref;
    return child;
}

static RecvxZombieSourceExpansion *zombie_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=1 || !(actor->flg&1))
        stop(RECVX_ACTOR_SOURCE_INVALID,"zombie expansion actor required");
    RecvxZombieSourceExpansion *work=&s->zombie[slot];
    if(work->owner_generation!=s->slot_generation[slot] || actor->exp0!=work->scalar.bytes)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie expansion owner required");
    return work;
}

static RecvxSpotterWork *spotter_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=11u || !(actor->flg&1u) || !s->slot_generation[slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spotter.actor-owner");
    RecvxSpotterWork *work=&s->spotter[slot];
    if(actor->exp0!=NULL && (actor->exp0!=work->scalar.bytes ||
       work->owner_generation!=s->slot_generation[slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spotter.work-generation");
    return work;
}

unsigned char *recvx_actor_spotter_allocate(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    RecvxSpotterWork *work=spotter_work(actor);
    if(actor->exp0 || work->owner_generation)
        stop(RECVX_ACTOR_SOURCE_INVALID,"spotter.work-allocation");
    work->owner_generation=s->slot_generation[slot_of(s,actor)];
    return work->scalar.bytes;
}

ATR_WORK **recvx_actor_spotter_wall(BH_PWORK *actor)
{
    return &spotter_work(actor)->wall;
}

const float *recvx_actor_wall_basis(BH_PWORK *actor,unsigned offset)
{
    if(offset!=0x10u && offset!=0x14u && offset!=0x18u)
        stop(RECVX_ACTOR_SOURCE_INVALID,"enemy.wall-basis.offset");
    if(actor->id!=11u)
        return (const float *)recvx_actor_spider_bytes(actor,offset,sizeof(float));
    const RecvxSpotterWork *work=spotter_work(actor);
    if(!actor->exp0)stop(RECVX_ACTOR_SOURCE_REQUIRED,"spotter.wall-basis.work");
    return (const float *)(work->scalar.bytes+offset);
}

O_WRK *recvx_actor_spotter_light(BH_PWORK *actor,int required)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const RecvxActorSourceRef ref=spotter_work(actor)->light;
    if(!ref.slot_generation && !required)return NULL;
    if(!ref.slot_generation || ref.room_generation!=s->room_generation || ref.slot>=512u ||
       ref.slot_generation!=s->effect_epoch[ref.slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spotter.searchlight-generation");
    O_WRK *light=&s->effects[ref.slot];
    if(!(light->flg&1u) || light->id!=261u || light->lkwkp!=(unsigned char *)actor ||
       recvx_actor_source_resolve(s,s->effect_parent[ref.slot])!=actor)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spotter.searchlight-parent");
    return light;
}

void recvx_actor_spotter_bind(BH_PWORK *actor,int slot)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(slot<0 || slot>=512 || !s->effect_epoch[slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spotter.searchlight-allocation");
    spotter_work(actor)->light=(RecvxActorSourceRef){s->room_generation,s->effect_epoch[slot],(unsigned)slot};
    (void)recvx_actor_spotter_light(actor,1);
}

void bhEne11(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    (void)spotter_work(actor);
    if(actor->type>4u || actor->mode0>=6u || (actor->mode0==1u && actor->mode2>=10u))
        stop(RECVX_ACTOR_SOURCE_INVALID,"spotter.controller-mode");
    if(actor->mode0!=0u && !actor->exp0)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spotter.work-missing");
    RecvxSpotterWork *scanner=spotter_work(actor);
    if(actor->mode0 && ((actor->flg&4u) || scanner->disabled_ticks)) {
        if(!scanner->disabled_ticks) {
            if(scanner->light.slot_generation)bhEne11_LightControl(actor,2);
            const int slot=slot_of(s,actor);
            if(slot<0 || !s->stop_scanner || s->stop_scanner(s->enemy_sound_context,(unsigned)slot))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"spotter.scan-sound-retire");
        }
        if(scanner->disabled_ticks<UINT_MAX)++scanner->disabled_ticks;
        actor->flg&=~0x24u;
        scanner->draw_count=0;
        return;
    }
    s->spotter_prefix_failed=1;
    const unsigned alarm_before=s->system.rm_flg&1u;
    recvx_raw_bhEne11(actor);
    if((actor->flg&1u) && actor->mode0 && actor->exp0) {
        /* Same hit bit and actor capsule consumed by Gun, Knife and Fly.
         * The original E11 damage row is zero; use the contact itself. */
        actor->watr.c1=(NJS_POINT3){actor->px,actor->py-0.65f,actor->pz};
        actor->watr.c2=(NJS_POINT3){actor->px,actor->py+0.65f,actor->pz};
        actor->watr.r=1.55f;
        actor->flg|=0x20u;
    }
    s->spotter_prefix_failed=0;
    if(!alarm_before && (s->system.rm_flg&1u)) {
        const RecvxActorSourceRef source=reference(s,actor);
        fprintf(stderr,"Spotter alarm: caller=bhEne11_BR00 stage=%u room=%u frame=%u "
            "generation=%llu slot=%u actor_generation=%llu room_flags=0x%x\n",
            (unsigned)(unsigned char)s->system.stg_no,(unsigned)(unsigned char)s->system.rom_no,
            s->system.gfrm_ct,(unsigned long long)source.room_generation,source.slot,
            (unsigned long long)source.slot_generation,s->system.rm_flg);
    }
}

static RecvxAlfredSourceExpansion *alfred_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=16u || !(actor->flg&1u))
        stop(RECVX_ACTOR_SOURCE_INVALID,"alfred identity invalid");
    RecvxAlfredSourceExpansion *work=&s->alfred[slot];
    if(actor->exp0 && (actor->exp0!=work->scalar.bytes ||
        work->owner_generation!=s->slot_generation[slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alfred expansion generation required");
    return work;
}
unsigned char *recvx_actor_alfred_allocate(BH_PWORK *actor)
{
    RecvxAlfredSourceExpansion *work=alfred_work(actor);
    if(actor->exp0 || work->owner_generation)
        stop(RECVX_ACTOR_SOURCE_INVALID,"alfred expansion allocation invalid");
    memset(work,0,sizeof(*work));
    work->owner_generation=recvx_actor_source_active->slot_generation[slot_of(recvx_actor_source_active,actor)];
    return work->scalar.bytes;
}
void recvx_actor_alfred_effect_bind(BH_PWORK *actor,int slot)
{
    RecvxAlfredSourceExpansion *work=alfred_work(actor);
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(slot<0 || slot>=512 || s->effects[slot].id!=270u ||
        s->effects[slot].lkwkp!=(unsigned char *)actor)
        stop(RECVX_ACTOR_SOURCE_INVALID,"alfred effect binding invalid");
    work->effect=&s->effects[slot];
    work->effect_generation=s->room_generation;
    work->effect_epoch=s->effect_epoch[slot];
}
O_WRK *recvx_actor_alfred_effect(BH_PWORK *actor)
{
    RecvxAlfredSourceExpansion *work=alfred_work(actor);
    if(!actor->exp0)stop(RECVX_ACTOR_SOURCE_INVALID,"alfred expansion absent");
    O_WRK *effect=work->effect;
    if(effect && (work->effect_generation!=recvx_actor_source_active->room_generation ||
        !(effect->flg&1u) || effect->id!=270u || effect->lkwkp!=(unsigned char *)actor ||
        work->effect_epoch!=recvx_actor_source_active->effect_epoch[effect-recvx_actor_source_active->effects]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alfred effect generation required");
    return effect;
}

static int effect_workspace_slot(const RecvxActorSourceState *s, const unsigned char *pointer);
ATR_WORK *recvx_actor_alfred_wall(BH_PWORK *actor)
{
    O_WRK *effect=recvx_actor_alfred_effect(actor);
    if(!effect)stop(RECVX_ACTOR_SOURCE_REQUIRED,"alfred.shot.laser-owner");
    RecvxActorSourceState *s=recvx_actor_source_active;
    const uintptr_t p=(uintptr_t)effect->exp0,b=(uintptr_t)s->room.walp;
    const uintptr_t d=(uintptr_t)s->dynamic_wall_storage;
    if(!p)return NULL;
    if(s->room.wal_n<0 || s->system.mwal_n<0 ||
       !((b && p>=b && p-b<(size_t)s->room.wal_n*sizeof(ATR_WORK) && (p-b)%sizeof(ATR_WORK)==0) ||
         (p>=d && p-d<(size_t)s->system.mwal_n*sizeof(ATR_WORK) && (p-d)%sizeof(ATR_WORK)==0)))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alfred.shot.wall-owner");
    return (ATR_WORK *)effect->exp0;
}
O_WORK *recvx_actor_alfred_player_nodes(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!parent_joint_owned(s,&s->player,3))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alfred.shot.player-joint3-owner");
    return s->player.mlwP->owP;
}
O_WORK *recvx_actor_alfred_root(BH_PWORK *actor)
{
    if(!parent_joint_owned(recvx_actor_source_active,actor,0))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alfred.shot.root-owner");
    return actor->mlwP->owP;
}
int *recvx_actor_alfred_angles(BH_PWORK *actor)
{
    (void)recvx_actor_alfred_root(actor);
    return recvx_actor_model_object(actor->mlwP,0)->ang;
}
static RecvxGulpWormSourceExpansion *worm_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=2u || !(actor->flg&1u))stop(RECVX_ACTOR_SOURCE_INVALID,"worm.identity");
    RecvxGulpWormSourceExpansion *w=&s->worm[slot];
    if(actor->exp0 && (actor->exp0!=w->scalar.bytes || w->owner_generation!=s->slot_generation[slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"worm.expansion-generation");
    return w;
}
unsigned char *recvx_actor_worm_allocate(BH_PWORK *actor)
{
    RecvxGulpWormSourceExpansion *w=worm_work(actor);
    if(actor->exp0 || w->owner_generation)stop(RECVX_ACTOR_SOURCE_INVALID,"worm.allocation");
    memset(w,0,sizeof(*w));w->owner_generation=recvx_actor_source_active->slot_generation[slot_of(recvx_actor_source_active,actor)];
    return w->scalar.bytes;
}
BH_PWORK **recvx_actor_worm_child(BH_PWORK *actor,unsigned index)
{
    RecvxActorSourceState *s=recvx_actor_source_active;RecvxGulpWormSourceExpansion *w=worm_work(actor);
    if(index>=18u || !actor->exp0)stop(RECVX_ACTOR_SOURCE_INVALID,"worm.child-index");
    if(w->children[index] && recvx_actor_source_resolve(s,w->child_refs[index])!=w->children[index])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"worm.child-generation");
    return &w->children[index];
}
BH_PWORK *recvx_actor_worm_spawn(BH_PWORK *actor,ETTY_WORK *entry)
{
    RecvxActorSourceState *s=recvx_actor_source_active;RecvxGulpWormSourceExpansion *w=worm_work(actor);
    unsigned index=0;while(index<18u && w->children[index])++index;
    if(index==18u)stop(RECVX_ACTOR_SOURCE_INVALID,"worm.child-capacity");
    BH_PWORK *child=bhSetEnemy(entry,s->room.ene_n);
    if(!child)stop(RECVX_ACTOR_SOURCE_REQUIRED,"worm.child-allocation");
    const unsigned slot=(unsigned)slot_of(s,child);
    w->child_refs[index]=reference(s,child);s->linked_parent[slot]=reference(s,actor);
    return child;
}
ATR_WORK **recvx_actor_worm_collision(BH_PWORK *actor,unsigned offset)
{
    RecvxGulpWormSourceExpansion *w=worm_work(actor);
    if(!actor->exp0)stop(RECVX_ACTOR_SOURCE_REQUIRED,"worm.expansion");
    if(offset==116u)return &w->last_floor;
    if(offset==124u)return &w->wall;
    stop(RECVX_ACTOR_SOURCE_INVALID,"worm.collision-offset");
}
ATR_WORK *recvx_actor_worm_wall_slot(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s->system.mwalp || s->system.mwal_n<0 || s->system.mwal_n>=64)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"worm.dynamic-wall-capacity");
    return &s->system.mwalp[s->system.mwal_n];
}
float *recvx_actor_worm_camera_axis(unsigned axis)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(axis>=3u || !s->worm_camera_offset)stop(RECVX_ACTOR_SOURCE_REQUIRED,"worm.camera-offset-owner");
    return s->worm_camera_offset+axis;
}
void recvx_actor_worm_trans(BH_PWORK *actor,int angle,NJS_POINT3 *track,unsigned count)
{
    if(actor!=&recvx_actor_source_active->player || !track || actor->frm_no<0 || (unsigned)(actor->frm_no/65536)>=count)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"worm.player-translation-frame");
    NJS_VECTOR v;njUnitMatrix(NULL);njRotateY(NULL,angle);
    njCalcVector(NULL,&track[actor->frm_no/65536],&v);actor->px+=v.x;actor->pz+=v.z;
}
float recvx_actor_worm_shape(P_WORK *track,unsigned count,int key)
{
    if(!track || count<2u || key<track[0].key)stop(RECVX_ACTOR_SOURCE_INVALID,"worm.shape-key");
    unsigned i=0;while(i<count && key>track[i].key)++i;
    if(i==count)stop(RECVX_ACTOR_SOURCE_REQUIRED,"worm.shape-end");
    if(key==track[i].key)return track[i].cnt;
    return track[i-1].cnt+(track[i].cnt-track[i-1].cnt)*(key-track[i-1].key)/(track[i].key-track[i-1].key);
}
void recvx_actor_worm_event_slot(int slot)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(slot<0 || (unsigned)slot>=s->system.ewk_n || s->actors[slot].id!=2u || !(s->actors[slot].flg&1u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"worm.event-slot");
}
void bhEne02(BH_PWORK *actor)
{
    (void)worm_work(actor);
    if(!actor->mlwP || !actor->mlwP->objP || !actor->mlwP->owP || actor->mlwP->obj_num!=24u ||
       !actor->mnwP || (actor->mode0 && !actor->exp0))stop(RECVX_ACTOR_SOURCE_REQUIRED,"worm.model-motion");
    recvx_raw_bhEne02(actor);
    if(!(actor->flg&4u))
        recvx_actor_source_active->handgun_kill_pending[slot_of(recvx_actor_source_active,actor)]=0;
}
void bhEne02sub(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=31u || !(actor->flg&1u))stop(RECVX_ACTOR_SOURCE_INVALID,"worm.child-identity");
    BH_PWORK *parent=recvx_actor_source_resolve(s,s->linked_parent[slot]);
    if(!parent || parent->id!=2u || actor->lkwkp!=(unsigned char *)parent)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"worm.child-parent");
    recvx_raw_bhEne02sub(actor);
}
static void worm_sound(unsigned slot,NJS_POINT3 *position,int sound,int flag,int fade)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!position || slot>=128u || sound<0 || fade<0 || !isfinite(position->x) || !isfinite(position->y) || !isfinite(position->z))
        stop(RECVX_ACTOR_SOURCE_INVALID,"worm.sound-input");
    if(!s->enemy_sound_basic || s->enemy_sound_basic(s->enemy_sound_context,slot,(const float *)position,sound,flag,fade))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"worm.sound-service");
}
void bhEne_CallSE_EX(BH_PWORK *actor,NJS_POINT3 *position,int sound,int fade)
{
    if(!(actor->flg&0x10000u))worm_sound(recvx_actor_source_active->system.enow,position,sound,1,fade);
}
void bhEne_CallEffectSE(NJS_POINT3 *position,int sound){worm_sound(127u,position,sound,1,0);}
void bhEne_SetSEPan(BH_PWORK *actor,NJS_POINT3 *position,int sound)
{
    (void)actor;worm_sound(recvx_actor_source_active->system.enow,position,sound,0,0);
}
/* Original producer owns its four independent claims and SYS prefix. */
void bhEne_SetBloodstain(BH_PWORK *actor,int type,int node,NJS_POINT3 *offset)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(slot_of(s,actor)<0 || (actor->id!=2u && actor->id!=3u && actor->id!=6u && actor->id!=18u && actor->id!=30u && actor->id!=23u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"bloodstain301.original-caller-family");
    recvx_raw_bhEne_SetBloodstain(actor,type,node,offset);
}
int recvx_actor_bloodstain_int(float value)
{
    if(!isfinite(value) || (double)value<INT32_MIN || (double)value>=2147483648.0)
        stop(RECVX_ACTOR_SOURCE_INVALID,"bloodstain301.integer-conversion");
    return (int)value;
}
unsigned recvx_actor_bloodstain_counter(void)
{
    const unsigned value=recvx_actor_source_active->system.bl_ct;
    if(value>511u)stop(RECVX_ACTOR_SOURCE_INVALID,"bloodstain301.layer-counter");
    return value;
}
unsigned char recvx_actor_bloodstain_atr_type(const unsigned char *record)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const ATR_WORK *groups[6]={s->room.walp,s->room.etcp,s->room.flrp,
        s->system.mwalp,s->system.metcp,s->system.mflrp};
    const int64_t counts[6]={s->room.wal_n,s->room.etc_n,s->room.flr_n,
        s->system.mwal_n,s->system.metc_n,s->system.mflr_n};
    const uintptr_t at=(uintptr_t)record;
    for(unsigned group=0;group<6u;++group) {
        const uintptr_t base=(uintptr_t)groups[group];
        if(base && counts[group]>0 && counts[group]<=(group<3u?65536:64) && at>=base &&
           at-base<(size_t)counts[group]*sizeof(ATR_WORK) && (at-base)%sizeof(ATR_WORK)==0)
            return record[1]; /* Source exp1 is &ATR.flg; exactly one type byte. */
    }
    stop(RECVX_ACTOR_SOURCE_REQUIRED,"bloodstain301.ATR-byte-owner");
}
void recvx_actor_bloodstain_enqueue(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(s->system.ef_trsn>=512u)stop(RECVX_ACTOR_SOURCE_REQUIRED,"bloodstain301.TRS-capacity");
    s->system.ef_trs[s->system.ef_trsn++]=effect;
}
int recvx_actor_bloodstain_camera(NJS_POINT3 *origin,NJS_POINT3 *direction,NJS_POINT3 *hit,float width,float height)
{
    (void)origin;(void)direction;(void)hit;(void)width;(void)height;
    stop(RECVX_ACTOR_SOURCE_REQUIRED,"bloodstain301.camera2D-owner");
}
unsigned recvx_actor_bloodstain_camera_flags(void)
{
    stop(RECVX_ACTOR_SOURCE_REQUIRED,"bloodstain301.camera2D-flags-owner");
}
unsigned recvx_actor_bloodstain_gidx(O_WRK *effect)
{
    (void)effect;stop(RECVX_ACTOR_SOURCE_REQUIRED,"bloodstain301.screen-texture-owner");
}
void recvx_actor_bloodstain_enqueue2d(O_WRK *effect)
{
    (void)effect;stop(RECVX_ACTOR_SOURCE_REQUIRED,"bloodstain301.screen-queue-owner");
}
void bhEff301(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    if(slot<0 || effect->id!=301u || !s->effect_epoch[slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"bloodstain301.source-allocation");
    /* The source gm_flg retirement precedes every mode/pointer demand. */
    if(!(s->system.gm_flg&0x2000000u)) {
        if(effect->mlwP!=&s->system.efm[301] || effect->tvp!=effect->tv || effect->pvp!=effect->pv ||
           effect->mtx!=(NJS_MATRIX *)effect->mtxbuf || effect->pn!=4)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"bloodstain301.source-storage");
        switch(effect->mode0) {
        case 0:case 1:case 4:case 5:case 6:case 8:case 9:case 10:
        case 12:case 13:case 14:case 16:case 17:case 24:case 25:break;
        default:stop(RECVX_ACTOR_SOURCE_INVALID,"bloodstain301.source-mode");
        }
    }
    s->spider_prefix_failed=1;
    recvx_raw_bhEff301(effect);
    s->spider_prefix_failed=0;
}
P_WRK *recvx_actor_worm_particle_work(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,effect->exp0);
    if(slot<0 || &s->effects[slot]==effect || s->effects[slot].flg!=2u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"worm.particle-workspace");
    P_WRK *work=(P_WRK *)effect->exp0;
    if(work->num<0 || work->num>48)stop(RECVX_ACTOR_SOURCE_INVALID,"worm.particle-count");
    return work;
}

static unsigned char *anatomist_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=26u || !(actor->flg&1u))
        stop(RECVX_ACTOR_SOURCE_INVALID,"anatomist identity invalid");
    if(actor->exp0 && (actor->exp0!=s->anatomist[slot].bytes ||
       s->anatomist_generation[slot]!=s->slot_generation[slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"anatomist expansion generation required");
    return s->anatomist[slot].bytes;
}
unsigned char *recvx_actor_anatomist_allocate(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    unsigned char *bytes=anatomist_work(actor);
    const int slot=slot_of(s,actor);
    if(actor->exp0 || s->anatomist_generation[slot])
        stop(RECVX_ACTOR_SOURCE_INVALID,"anatomist allocation invalid");
    memset(bytes,0,160u);s->anatomist_collision[slot]=NULL;
    s->anatomist_generation[slot]=s->slot_generation[slot];
    return bytes;
}
ATR_WORK **recvx_actor_anatomist_collision(BH_PWORK *actor)
{
    (void)anatomist_work(actor);
    if(!actor->exp0)stop(RECVX_ACTOR_SOURCE_REQUIRED,"anatomist expansion required");
    return &recvx_actor_source_active->anatomist_collision[slot_of(recvx_actor_source_active,actor)];
}
void recvx_actor_anatomist_clear_collision(BH_PWORK *actor)
{
    *recvx_actor_anatomist_collision(actor)=NULL;
}
void bhEne26(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    (void)anatomist_work(actor);
    if(!actor->mlwP || !actor->mlwP->objP || !actor->mlwP->owP ||
       actor->mlwP->obj_num!=20u || !actor->mbp[0] || !actor->mbp[1] ||
       !actor->mnwP || ((actor->mode0 || (actor->flg&4u)) && !actor->exp0))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"anatomist model/motion/work required");
    if(!s->player.mlwP || !s->player.mlwP->owP || s->player.mlwP->obj_num<6u || !s->player.exp1)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"anatomist player owner required");
    recvx_raw_bhEne26(actor);
    if(!(actor->flg&4u))s->handgun_kill_pending[slot_of(s,actor)]=0;
}

static RecvxBandersnatchSourceExpansion *bandersnatch_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=9u || !(actor->flg&1u))stop(RECVX_ACTOR_SOURCE_INVALID,"bandersnatch identity invalid");
    RecvxBandersnatchSourceExpansion *w=&s->bandersnatch[slot];
    if(actor->exp0 && (actor->exp0!=w->scalar.bytes || w->owner_generation!=s->slot_generation[slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"bandersnatch expansion generation required");
    return w;
}
unsigned char *recvx_actor_bandersnatch_allocate(BH_PWORK *actor)
{
    RecvxBandersnatchSourceExpansion *w=bandersnatch_work(actor);
    if(actor->exp0 || w->owner_generation)stop(RECVX_ACTOR_SOURCE_INVALID,"bandersnatch allocation invalid");
    memset(w,0,sizeof(*w));
    w->owner_generation=recvx_actor_source_active->slot_generation[slot_of(recvx_actor_source_active,actor)];
    return w->scalar.bytes;
}
ATR_WORK **recvx_actor_bandersnatch_collision(BH_PWORK *actor,unsigned offset)
{
    RecvxBandersnatchSourceExpansion *w=bandersnatch_work(actor);
    if(!actor->exp0)stop(RECVX_ACTOR_SOURCE_REQUIRED,"bandersnatch expansion required");
    if(offset==0x50u)return &w->wall_collision;
    if(offset==0x54u)return &w->target_collision;
    stop(RECVX_ACTOR_SOURCE_INVALID,"bandersnatch pointer offset invalid");
}
void recvx_actor_bandersnatch_clear_collision(BH_PWORK *actor)
{
    RecvxBandersnatchSourceExpansion *w=bandersnatch_work(actor);
    w->wall_collision=w->target_collision=NULL;
}
float recvx_actor_bandersnatch_arm_length(BH_PWORK *actor)
{
    RecvxBandersnatchSourceExpansion *w=bandersnatch_work(actor);
    if(!actor->exp0)stop(RECVX_ACTOR_SOURCE_REQUIRED,"bandersnatch expansion required");
    if(w->arm_length_undefined)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"en09 undefined arm length consumer required");
    float value;memcpy(&value,w->scalar.bytes+0x6c,sizeof(value));
    return value;
}
void recvx_actor_bandersnatch_store_arm_length(BH_PWORK *actor, float value)
{
    RecvxBandersnatchSourceExpansion *w=bandersnatch_work(actor);
    if(!actor->exp0)stop(RECVX_ACTOR_SOURCE_REQUIRED,"bandersnatch expansion required");
    memcpy(w->scalar.bytes+0x6c,&value,sizeof(value));
    w->arm_length_undefined=0;
}
void recvx_actor_bandersnatch_mark_arm_length(BH_PWORK *actor, unsigned undefined)
{
    RecvxBandersnatchSourceExpansion *w=bandersnatch_work(actor);
    if(!actor->exp0)stop(RECVX_ACTOR_SOURCE_REQUIRED,"bandersnatch expansion required");
    w->arm_length_undefined=undefined;
}

/* Source ID3 owns240 scalar bytes; pointers live only in typed sidecars. */
static RecvxSpiderWork *spider_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=3u || !s->slot_generation[slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.parent.allocation");
    RecvxSpiderWork *work=&s->spider[slot];
    if(actor->exp0 && (actor->exp0!=work->scalar.bytes || work->owner_generation!=s->slot_generation[slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.parent.expansion-generation");
    return work;
}
/* Only the bat, giant spider and Gulp Worm have no fourth reaction row.
 * Keep their motion, translation and frame checks on the same authored row.
 * The caller's original bounds check still handles missing/invalid owners. */
int recvx_actor_grab_profile(int profile)
{
    const RecvxActorSourceState *s = recvx_actor_source_active;
    if (profile == 3 && s && s->story_reaction_row && s->story_reaction_row <= 3u)
        return (int)s->story_reaction_row - 1;
    return profile;
}

unsigned recvx_actor_spider_index(int index,unsigned count)
{
    if(index<0 || (unsigned)index>=count)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.source-index");
    return (unsigned)index;
}
static RecvxGiantSpiderWork *giant_spider_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=23u || !s->slot_generation[slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"giant-spider.actor");
    RecvxGiantSpiderWork *work=&s->giant_spiders[slot];
    if(actor->exp0 && (actor->exp0!=work->scalar.bytes || work->owner_generation!=s->slot_generation[slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"giant-spider.work-generation");
    return work;
}

NJS_MATRIX *recvx_actor_giant_spider_basis(BH_PWORK *actor)
{
    RecvxGiantSpiderWork *work=giant_spider_work(actor);
    if(!actor->exp0)stop(RECVX_ACTOR_SOURCE_REQUIRED,"giant-spider.basis");
    return &work->scalar.basis;
}

unsigned char *recvx_actor_spider_bytes(BH_PWORK *actor,unsigned offset,unsigned bytes)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const int slot=slot_of(s,actor);
    if(slot<0 || !bytes)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.scalar.actor");
    unsigned size=0;unsigned char *base=NULL;uint64_t generation=0;
    if(actor->id==3u) { RecvxSpiderWork *w=spider_work(actor);size=240;base=w->scalar.bytes;generation=w->owner_generation; }
    else if(actor->id==23u) {
        RecvxGiantSpiderWork *work=giant_spider_work(actor);
        size=sizeof(work->scalar.bytes);base=work->scalar.bytes;generation=work->owner_generation;
    }
    else if(actor->id==31u) {size=212;base=s->spider_legs[slot].scalar.bytes;generation=s->spider_legs[slot].owner_generation;}
    else if(actor->id==24u) {size=72;base=s->spider_babies[slot].scalar.bytes;generation=s->spider_babies[slot].owner_generation;}
    if(!base || actor->exp0!=base || generation!=s->slot_generation[slot] || offset>size || bytes>size-offset)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.scalar.extent-generation");
    if(bytes>1u && offset%bytes)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.scalar.alignment");
    return base+offset;
}
unsigned char *recvx_actor_spider_allocate(BH_PWORK *actor,int bytes,int alignment)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const int slot=slot_of(s,actor);
    if(slot<0 || alignment!=8)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.allocate.identity");
    if(actor->id==3u && bytes==12) {
        (void)spider_work(actor);
        if(!actor->exp0 || actor->exp1 || s->spider_shared_count>=128u)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.shared.allocate");
        unsigned char *p=s->spider_shared[s->spider_shared_count++].bytes;
        memset(p,0,12);return p;
    }
    if(actor->exp0)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.allocate.repeated");
    if(actor->id==3u && bytes==240) {
        RecvxSpiderWork *w=spider_work(actor);
        if(w->owner_generation)stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.allocate.prefix");
        memset(w,0,sizeof(*w));w->owner_generation=s->slot_generation[slot];return w->scalar.bytes;
    }
    if(actor->id==23u && bytes==304) {
        RecvxGiantSpiderWork *work=giant_spider_work(actor);
        if(work->owner_generation)stop(RECVX_ACTOR_SOURCE_REQUIRED,"giant-spider.allocate-prefix");
        memset(work,0,sizeof(*work));work->owner_generation=s->slot_generation[slot];
        return work->scalar.bytes;
    }
    if(actor->id==31u && bytes==212 && s->source_controllers[31]==bhEne03s) {
        RecvxSpiderLegWork *w=&s->spider_legs[slot];
        if(w->owner_generation)stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.leg.allocate.prefix");
        memset(w,0,sizeof(*w));w->owner_generation=s->slot_generation[slot];return w->scalar.bytes;
    }
    if(actor->id==24u && bytes==72) {
        RecvxSpiderBabyWork *w=&s->spider_babies[slot];
        if(w->owner_generation)stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.baby.allocate.prefix");
        memset(w,0,sizeof(*w));w->owner_generation=s->slot_generation[slot];return w->scalar.bytes;
    }
    stop(RECVX_ACTOR_SOURCE_INVALID,"spider.allocate.layout");
}
unsigned char *recvx_actor_spider_shared_borrow(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(slot_of(s,actor)<0 || actor->id!=3u)stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.shared.actor");
    for(unsigned i=0;i<s->spider_shared_count;++i)
        if(actor->exp1==s->spider_shared[i].bytes)return actor->exp1;
    stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.shared.room-owner");
}
void recvx_actor_spider_shared_bind(BH_PWORK *actor)
{
    (void)recvx_actor_spider_shared_borrow(actor);
}
int *recvx_actor_spider_shared(BH_PWORK *actor,unsigned offset)
{
    if(offset!=0u && offset!=8u)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.shared.offset");
    return (int *)(recvx_actor_spider_shared_borrow(actor)+offset);
}
ATR_WORK **recvx_actor_spider_collision(BH_PWORK *actor,unsigned offset)
{
    if(actor->id==23u) {
        RecvxGiantSpiderWork *work=giant_spider_work(actor);
        if(!actor->exp0 || (offset!=96u && offset!=100u && offset!=260u))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"giant-spider.collision-slot");
        return &work->collision[offset==260u?2u:(offset-96u)/4u];
    }
    RecvxSpiderWork *w=spider_work(actor);
    if(!actor->exp0 || (offset!=96u && offset!=100u))stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.collision.slot");
    return &w->collision[(offset-96u)/4u];
}
BH_PWORK **recvx_actor_spider_children(BH_PWORK *actor,unsigned index)
{
    if(actor->id==23u) {
        RecvxGiantSpiderWork *work=giant_spider_work(actor);
        if(!actor->exp0 || (index!=0u && index!=30u))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"giant-spider.children-base");
        return work->children+index;
    }
    RecvxSpiderWork *w=spider_work(actor);
    if(!actor->exp0 || (index!=0u && index!=8u))stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.children.base");
    return w->children+index;
}
static unsigned spider_child_index(BH_PWORK *actor,BH_PWORK **pointer)
{
    BH_PWORK **children=recvx_actor_spider_children(actor,0);
    const uintptr_t at=(uintptr_t)pointer,base=(uintptr_t)children;
    const size_t bytes=(actor->id==23u?32u:23u)*sizeof(*pointer);
    if(at<base || at-base>=bytes || (at-base)%sizeof(*pointer))
        stop(RECVX_ACTOR_SOURCE_INVALID,"spider.child.sidecar");
    return (unsigned)((at-base)/sizeof(*pointer));
}
void recvx_actor_spider_child_created(BH_PWORK *actor,BH_PWORK **pointer,BH_PWORK *child)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const unsigned i=spider_child_index(actor,pointer);
    const int slot=slot_of(s,child);
    /* Original stores the allocation result before its first dereference. */
    const unsigned id=actor->id==23u?(i<30u?24u:31u):(i<8u?31u:24u);
    if(slot<0 || child->id!=id || !s->slot_generation[slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.child.allocation");
    RecvxActorSourceRef *refs=actor->id==23u?giant_spider_work(actor)->child_refs:spider_work(actor)->child_refs;
    refs[i]=reference(s,child);
    s->linked_parent[slot]=reference(s,actor);
}
BH_PWORK *recvx_actor_spider_child_pointer(BH_PWORK *actor,BH_PWORK **pointer)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const unsigned i=spider_child_index(actor,pointer);
    const RecvxActorSourceRef *refs=actor->id==23u?giant_spider_work(actor)->child_refs:spider_work(actor)->child_refs;
    const RecvxActorSourceRef r=refs[i];
    if(r.room_generation!=s->room_generation || r.slot>=128u || !r.slot_generation ||
       r.slot_generation!=s->slot_generation[r.slot] || *pointer!=&s->actors[r.slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.child.generation");
    return *pointer;
}

void recvx_actor_giant_spider_bind_baby(BH_PWORK *actor,int index,BH_PWORK *baby)
{
    BH_PWORK **children=recvx_actor_spider_children(actor,0);
    BH_PWORK **child=&children[recvx_actor_spider_index(index,30)];
    *child=baby;
    recvx_actor_spider_child_created(actor,child,baby);
}

BH_PWORK *recvx_actor_giant_spider_leg(BH_PWORK *actor,int index)
{
    return recvx_actor_spider_child_pointer(actor,recvx_actor_spider_children(actor,30)+
        recvx_actor_spider_index(index,2));
}

void recvx_actor_spider_leader_created(BH_PWORK *actor,BH_PWORK *leader)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const int slot=slot_of(s,leader);
    if(slot<0 || leader->id!=3u || !(leader->flg&0x4000000u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.leader.allocation");
    spider_work(actor)->leader=reference(s,leader);
}
BH_PWORK *recvx_actor_spider_leader(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;RecvxSpiderWork *w=spider_work(actor);
    const RecvxActorSourceRef r=w->leader;
    if(r.room_generation!=s->room_generation || r.slot>=128u || !r.slot_generation ||
       r.slot_generation!=s->slot_generation[r.slot] || actor->exp2!=(unsigned char *)&s->actors[r.slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.leader.generation");
    return &s->actors[r.slot];
}
BH_PWORK *recvx_actor_spider_parent(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const int slot=slot_of(s,actor);
    if(slot<0)stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.child.identity");
    const RecvxActorSourceRef r=s->linked_parent[slot];
    if(r.room_generation!=s->room_generation || r.slot>=128u || !r.slot_generation ||
       r.slot_generation!=s->slot_generation[r.slot] || actor->lkwkp!=(unsigned char *)&s->actors[r.slot] ||
       (s->actors[r.slot].id!=3u && s->actors[r.slot].id!=23u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.child.parent-generation");
    return &s->actors[r.slot];
}
unsigned char *recvx_actor_spider_child_mode(BH_PWORK *actor,unsigned index,unsigned offset)
{
    if(index>=8u || (offset!=12u && offset!=14u && offset!=15u))stop(RECVX_ACTOR_SOURCE_INVALID,"spider.child.mode-offset");
    BH_PWORK *child=recvx_actor_spider_child_pointer(actor,&spider_work(actor)->children[index]);
    return offset==12u?&child->mode0:offset==14u?&child->mode2:&child->mode3;
}
int *recvx_actor_spider_child_counter(BH_PWORK *actor,unsigned index,unsigned offset)
{
    if(index>=8u || offset!=980u)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.child.counter-offset");
    return &recvx_actor_spider_child_pointer(actor,&spider_work(actor)->children[index])->ct2;
}
O_WORK *recvx_actor_spider_leg_work(BH_PWORK *actor)
{
    BH_PWORK *parent=recvx_actor_spider_parent(actor);
    if(parent->id==23u) {
        for(unsigned i=0;i<2u;++i) {
            if(recvx_actor_giant_spider_leg(parent,(int)i)!=actor)continue;
            const unsigned node=*recvx_actor_spider_bytes(parent,256u+i,1);
            O_WORK *first=recvx_actor_model_joint_work(parent->mlwP,(int)node);
            (void)recvx_actor_model_joint_work(parent->mlwP,(int)node+1);
            (void)recvx_actor_model_joint_work(parent->mlwP,(int)node+2);
            if(actor->exp1!=(unsigned char *)first || actor->mtx!=&first->mtx)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"giant-spider.leg-work");
            return first;
        }
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"giant-spider.leg-identity");
    }
    RecvxSpiderWork *w=spider_work(parent);
    for(unsigned i=0;i<8u;++i)if(w->children[i]==actor) {
        static const unsigned nodes[8]={10,16,22,28,7,13,19,25};
        const unsigned n=nodes[i];
        O_WORK *first=recvx_actor_model_joint_work(parent->mlwP,(int)n);
        (void)recvx_actor_model_joint_work(parent->mlwP,(int)n+1);
        (void)recvx_actor_model_joint_work(parent->mlwP,(int)n+2);
        if(actor->exp1!=(unsigned char *)first || actor->mtx!=&first->mtx)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.leg.work-alias");
        return first;
    }
    stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.leg.parent-child");
}
O_WORK *recvx_actor_spider_model_work(BH_PWORK *actor,unsigned count)
{
    if(!count)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.model.work-count");
    (void)recvx_actor_model_joint_work(actor->mlwP,(int)count-1);
    return recvx_actor_model_joint_work(actor->mlwP,0);
}
ML_WORK *recvx_actor_spider_baby_model(BH_PWORK *actor,int ordinal)
{
    BH_PWORK *parent=recvx_actor_spider_parent(actor);
    if(ordinal<2 || ordinal>=6)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.baby.model-index");
    ML_WORK *model=&parent->mdl[ordinal];
    /* No fabricated later MDL. Actual source read still requires real tree. */
    (void)recvx_actor_model_object(model,0);return model;
}
static int spider_object_node(const NJS_CNK_OBJECT *object,ML_WORK **model,unsigned *node)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const uintptr_t at=(uintptr_t)object;
    for(unsigned i=0;i<128u;++i)for(unsigned m=0;m<16u;++m) {
        ML_WORK *view=&s->actors[i].mdl[m];const uintptr_t base=(uintptr_t)view->objP;
        if(!base || at<base || at-base>=(size_t)view->obj_num*sizeof(*object) || (at-base)%sizeof(*object))continue;
        *node=(unsigned)((at-base)/sizeof(*object));*model=view;
        return recvx_actor_model_object(view,(int)*node)==object;
    }
    return 0;
}
void recvx_actor_spider_object_owner(const NJS_CNK_OBJECT *object)
{
    ML_WORK *model=NULL;unsigned node;
    if(!spider_object_node(object,&model,&node))stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.geometry.owner");
}
void recvx_actor_spider_flags_publish(const NJS_CNK_OBJECT *object)
{
    ML_WORK *model=NULL;unsigned node;
    if(!spider_object_node(object,&model,&node))stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.geometry.publish-owner");
    recvx_actor_model_flags_publish(model,node);
}
MN_WORK *recvx_actor_spider_motion(BH_PWORK *actor,int motion)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!actor || !actor->mnwP || motion<0)stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.motion.bank");
    size_t count=0;
    if(actor==&s->player)count=s->player_motion_count;
    if(actor->id==27u && actor->mnwP==s->egg_motion) {
        count=s->egg_motion_count;
    } else if(actor->mnwP==s->system.rmthp) count=s->room_motion_count;
    else for(unsigned i=0;i<128u;++i)
        if(s->actors[i].mnwP==actor->mnwP && s->motion_count[i]) {count=s->motion_count[i];break;}
    if((size_t)motion>=count)stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.motion.logical-slot");
    MN_WORK *result=&actor->mnwP[motion];const unsigned char *data=NULL;size_t bytes=0;
    if(!s->motion_span || !s->motion_span(s->service_context,result,&data,&bytes))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.motion.immutable-owner");
    return result;
}
RecvxSpiderMotionOperand recvx_actor_spider_track(BH_PWORK *actor,int motion,unsigned channel)
{
    if(channel>1u)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.motion.channel");
    (void)recvx_actor_spider_motion(actor,motion);
    const RecvxSpiderMotionOperand value={actor,(unsigned)motion,channel,0,0};return value;
}
static const unsigned char *spider_motion_read(RecvxSpiderMotionOperand value,unsigned axis)
{
    RecvxActorSourceState *s=recvx_actor_source_active;MN_WORK *m=recvx_actor_spider_motion(value.actor,(int)value.motion);
    if(value.frame<0 || axis>2u || !m->md2P || !m->obj_num || value.channel>1u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.motion.operand");
    const unsigned char *data=NULL;size_t bytes=0;
    if(!s->motion_span(s->service_context,m,&data,&bytes) || !data || !bytes)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.motion.payload");
    const unsigned char *p=m->md2P[0].p[value.channel];const size_t stride=value.channel?6u:12u;
    check_motion_read_for(value.actor,data,bytes,p,(unsigned)value.frame,stride,"bhEne03 source operand");
    return p+(size_t)value.frame*stride+axis*(value.channel?2u:4u);
}
float recvx_actor_spider_translation(RecvxSpiderMotionOperand *value)
{
    if(!value || value->channel)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.motion.translation-kind");
    float f;memcpy(&f,spider_motion_read(*value,value->axis),4);
    if(!isfinite(f))stop(RECVX_ACTOR_SOURCE_INVALID,"spider.motion.translation-nonfinite");
    ++value->axis;return f;
}
int recvx_actor_spider_angle_at(RecvxSpiderMotionOperand value,unsigned axis)
{
    if(value.channel!=1u)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.motion.angle-kind");
    unsigned short angle;memcpy(&angle,spider_motion_read(value,axis),2);return angle;
}
int recvx_actor_spider_angle(RecvxSpiderMotionOperand *value)
{
    if(!value)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.motion.angle-operand");
    const int angle=recvx_actor_spider_angle_at(*value,value->axis);++value->axis;return angle;
}
NJS_VECTOR *recvx_actor_spider_translation3(RecvxSpiderMotionOperand value,NJS_VECTOR *out)
{
    if(!out)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.motion.translation-output");
    value.axis=0;out->x=recvx_actor_spider_translation(&value);
    out->y=recvx_actor_spider_translation(&value);out->z=recvx_actor_spider_translation(&value);return out;
}
unsigned recvx_actor_mince_blood_type(BH_PWORK *actor)
{
    const RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if((slot<0 && actor!=&s->player) || actor->id>=31u)
        stop(RECVX_ACTOR_SOURCE_INVALID,"mince.blood-type-index");
    return actor->id;
}
void recvx_actor_moth_rinpun_bind(BH_PWORK *actor,int index)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(index<0 || index>=512 || slot<0 || actor->id!=6u || !s->slot_generation[slot] ||
       !s->effect_epoch[index] || s->effects[index].id!=260u ||
       !actor->mdl[1].texP || s->effects[index].txp[0]!=actor->mdl[1].texP)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.rinpun.texture-owner");
    s->effect_texture_actor[index]=reference(s,actor);
    s->effect_texture_model[index]=1u;
}

void recvx_actor_moth_rinpun_reserve(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    const int work=effect_workspace_slot(s,effect->exp0);
    if(slot<0 || work<0 || slot==work || s->effects[work].flg!=2u || !s->effect_epoch[work])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.rinpun.workspace-reservation");
    s->effect_effect_parent[slot]=(RecvxActorSourceRef){s->room_generation,s->effect_epoch[work],(unsigned)work};
}

P_WRK *recvx_actor_moth_rinpun_work(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    if(slot<0)stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.rinpun.effect-slot");
    const RecvxActorSourceRef ref=s->effect_effect_parent[slot];
    if(ref.room_generation!=s->room_generation || ref.slot>=512u || !ref.slot_generation ||
       ref.slot_generation!=s->effect_epoch[ref.slot] || effect->exp0!=(unsigned char *)&s->effects[ref.slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.rinpun.workspace-generation");
    P_WRK *work=recvx_actor_worm_particle_work(effect);
    if(work->num!=32)stop(RECVX_ACTOR_SOURCE_INVALID,"moth.rinpun.particle-count");
    return work;
}

void recvx_actor_mince_texture(int index,BH_PWORK *actor,unsigned model)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const int slot=slot_of(s,actor);
    if(index<0 || index>=512 || slot<0 || !s->slot_generation[slot] || model>=16u ||
       !s->effect_epoch[index] || s->effects[index].id!=250u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"mince.texture-allocation");
    if(!actor->mdl[model].texP || s->effects[index].txp[0]!=actor->mdl[model].texP)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"mince.source-model-texture");
    s->effect_texture_actor[index]=reference(s,actor);s->effect_texture_model[index]=(uint8_t)model;
}
UV_WORK *recvx_actor_mince_uv(UV_WORK **tables,int motion,int frame)
{
    if(!tables || motion<0 || motion>=4 || frame<0 || frame>=9 || !tables[motion])
        stop(RECVX_ACTOR_SOURCE_INVALID,"mince.uv-source-index");
    return &tables[motion][frame];
}
void bhEff_E00_Mince(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    if(slot<0 || effect->id!=250u || !s->effect_epoch[slot] ||
       effect->mlwP!=&s->system.efm[250] || effect->tvp!=effect->tv || effect->pvp!=effect->pv ||
       effect->mtx!=(NJS_MATRIX *)effect->mtxbuf || effect->pn!=4)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"mince.source-allocation");
    if(effect->mode0>2u || (effect->mode0 && effect->ct0<0))
        stop(RECVX_ACTOR_SOURCE_INVALID,"mince.source-mode-counter");
    /* Mode1 can retire/reset ct0 before either increment. Refuse overflow
     * only on the branch that reaches the original increment, before writes. */
    if((effect->mode0==1u && effect->ct0!=effect->ct3 && effect->ct2 &&
        (effect->ct0==INT_MAX || effect->frm_no==INT_MAX)) ||
       (effect->mode0==2u && effect->ct0==INT_MAX))
        stop(RECVX_ACTOR_SOURCE_INVALID,"mince.source-increment-range");
    s->spider_prefix_failed=1;
    recvx_raw_bhEff_E00_Mince(effect);
    s->spider_prefix_failed=0;
}

void recvx_actor_spider_acid_texture(int index,BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const int slot=slot_of(s,actor);
    if(index<0 || index>=512 || slot<0 || (actor->id!=3u && actor->id!=12u && actor->id!=14u && actor->id!=23u) ||
       !s->slot_generation[slot] || !s->effect_epoch[index] || s->effects[index].id!=256u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.acid.texture-allocation");
    const unsigned ordinal=actor->id==23u?6u:(actor->id==12u || actor->id==14u)?2u:1u;
    if(!actor->mdl[ordinal].texP || s->effects[index].txp[0]!=actor->mdl[ordinal].texP)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.acid.model-texture");
    s->effect_texture_actor[index]=reference(s,actor);
    s->effect_texture_model[index]=(uint8_t)ordinal;
}
UV_WORK *recvx_actor_spider_acid_uv(UV_WORK **tables,int motion,int frame)
{
    static const unsigned sizes[3]={7,7,9};
    if(!tables || motion<0 || motion>=3 || frame<0 || (unsigned)frame>=sizes[motion] || !tables[motion])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.acid.uv-operand");
    return &tables[motion][frame];
}
int bhEne_CheckPlayEffectSE(int sound)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    /* Original effect channel127 is independent of enemy scan enow. */
    if(sound<0)stop(RECVX_ACTOR_SOURCE_INVALID,"effect.sound127.number");
    if(!s->enemy_sound_check)stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.sound127.check-owner");
    const int result=s->enemy_sound_check(s->enemy_sound_context,127u,sound);
    if(result<0)stop(result==-2?RECVX_ACTOR_SOURCE_INVALID:RECVX_ACTOR_SOURCE_REQUIRED,
        "effect.sound127.check-rejected");
    return result;
}
void bhEff_E03_Acid(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    if(slot<0 || effect->id!=256u || !s->effect_epoch[slot] ||
       effect->mlwP!=&s->system.efm[256] || effect->tvp!=effect->tv || effect->pvp!=effect->pv)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.acid.effect-allocation");
    if(effect->mode0>3u || effect->type>6u || (effect->mode0==2u && effect->ct0==INT_MIN))
        stop(RECVX_ACTOR_SOURCE_INVALID,"spider.acid.malformed-state");
    const RecvxActorSourceRef emitter=s->effect_texture_actor[slot];
    if(effect->type==2u && (emitter.room_generation!=s->room_generation || emitter.slot>=128u ||
       !emitter.slot_generation || emitter.slot_generation!=s->slot_generation[emitter.slot] ||
       s->actors[emitter.slot].id!=23u || s->effect_texture_model[slot]!=6u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"giant-spider.acid-emitter");
    if(effect->type==3u && (emitter.room_generation!=s->room_generation || emitter.slot>=128u ||
       !emitter.slot_generation || emitter.slot_generation!=s->slot_generation[emitter.slot] ||
       s->actors[emitter.slot].id!=12u || s->effect_texture_model[slot]!=2u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.acid-emitter");
    if((effect->type==4u || effect->type==6u) &&
       (emitter.room_generation!=s->room_generation || emitter.slot>=128u ||
        !emitter.slot_generation || emitter.slot_generation!=s->slot_generation[emitter.slot] ||
        s->actors[emitter.slot].id!=14u || s->effect_texture_model[slot]!=2u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.final.acid-emitter");
    if((effect->type!=1u && effect->type!=2u && effect->type!=3u && effect->type!=4u && effect->type!=5u && effect->type!=6u) || effect->mtx!=(NJS_MATRIX *)effect->mtxbuf ||
       (effect->flg&0x80u) || effect->pn!=4)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.acid.control-owner-or-type");
    if(!s->player_expansion || s->player.exp0!=(unsigned char *)s->player_expansion)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.acid.current-player");
    s->spider_prefix_failed=1;
    recvx_raw_bhEff_E03_Acid(effect);
    s->spider_prefix_failed=0;
}

void recvx_actor_spider_shadow_id(int index)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(index<0 || index>=512 || s->effects[index].id!=1u || !s->effect_epoch[index])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.shadow.allocation");
    s->effects[index].id=258;
}
BH_PWORK *recvx_actor_spider_shadow_parent(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    if(slot<0)stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.shadow.effect");
    const RecvxActorSourceRef r=s->effect_parent[slot];
    if(r.room_generation!=s->room_generation || r.slot>=128u || !r.slot_generation ||
       r.slot_generation!=s->slot_generation[r.slot] || effect->lkwkp!=(unsigned char *)&s->actors[r.slot] ||
       (s->actors[r.slot].id!=3u && s->actors[r.slot].id!=23u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.shadow.parent-generation");
    return &s->actors[r.slot];
}
void bhEne03(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    (void)spider_work(actor);
    if(actor->flg&0x4000000u) { (void)recvx_actor_spider_shared_borrow(actor);s->spider_prefix_failed=1;
        recvx_raw_bhEne03(actor);s->spider_prefix_failed=0;return; }
    if(actor->mode0>5u)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.parent.mode");
    if(actor->mode0) (void)recvx_actor_spider_bytes(actor,0,4);
    s->spider_prefix_failed=1;
    recvx_raw_bhEne03(actor);
    s->spider_prefix_failed=0;
    if(!(actor->flg&4u))s->handgun_kill_pending[slot_of(s,actor)]=0;
}
void bhEne03s(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(slot_of(s,actor)<0 || actor->id!=31u || s->source_controllers[31]!=bhEne03s)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.leg.callback-owner");
    if(actor->mode0>2u)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.leg.mode");
    if(actor->mode0==1u && actor->mode2)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.leg.move-mode");
    if(actor->mode0==1u)(void)recvx_actor_spider_leg_work(actor);
    s->spider_prefix_failed=1;recvx_raw_bhEne03s(actor);s->spider_prefix_failed=0;
}
void bhEne23(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    (void)giant_spider_work(actor);
    if(actor->mode0) (void)recvx_actor_giant_spider_basis(actor);
    s->spider_prefix_failed=1;
    recvx_raw_bhEne23(actor);
    s->spider_prefix_failed=0;
}

void bhEne24(BH_PWORK *actor)
{
    if(slot_of(recvx_actor_source_active,actor)<0 || actor->id!=24u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.baby.identity");
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(actor->mode0>6u)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.baby.mode");
    s->spider_prefix_failed=1;recvx_raw_bhEne24(actor);s->spider_prefix_failed=0;
}
static RecvxMothWork *moth_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=6u || (actor->flg&0x1000000u) || !s->slot_generation[slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.parent.allocation");
    RecvxMothWork *work=&s->moth[slot];
    if(actor->exp0 && (actor->exp0!=work->scalar.bytes || work->owner_generation!=s->slot_generation[slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.parent.expansion-generation");
    return work;
}

int *recvx_actor_moth_shared(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(slot_of(s,actor)>=0 && actor->id==6u)
        for(unsigned i=0;i<s->moth_shared_count;++i)
            if(actor->exp1==(unsigned char *)s->moth_shared[i].words)return s->moth_shared[i].words;
    stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.shared.room-owner");
}

unsigned char *recvx_actor_moth_allocate(BH_PWORK *actor,int bytes,int alignment)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || alignment!=8)stop(RECVX_ACTOR_SOURCE_INVALID,"moth.expansion.layout");
    if(actor->id==6u) {
        RecvxMothWork *work=moth_work(actor);
        if(bytes==12 && actor->exp0 && !actor->exp1 && s->moth_shared_count<128u)
            return (unsigned char *)s->moth_shared[s->moth_shared_count++].words;
        if(bytes==176 && !actor->exp0 && !work->owner_generation) {
            work->owner_generation=s->slot_generation[slot];
            return work->scalar.bytes;
        }
    } else if(actor->id==31u && bytes==68 && s->source_controllers[31]==bhEne06s &&
              !actor->exp0 && !s->child_work[slot].owner_generation) {
        RecvxActorChildExpansion *work=&s->child_work[slot];
        work->size=68u;
        work->owner_generation=s->slot_generation[slot];
        return work->scalar.bytes;
    }
    stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.expansion.allocation");
}

unsigned char *recvx_actor_moth_bytes(BH_PWORK *actor,unsigned offset,unsigned bytes)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || !bytes || offset%bytes)stop(RECVX_ACTOR_SOURCE_INVALID,"moth.scalar.operand");
    unsigned size=0;
    unsigned char *base=NULL;
    if(actor->id==6u) {
        base=moth_work(actor)->scalar.bytes;
        size=176u;
    } else if(actor->id==31u && s->source_controllers[31]==bhEne06s &&
              s->child_work[slot].size==68u && s->child_work[slot].owner_generation==s->slot_generation[slot]) {
        base=s->child_work[slot].scalar.bytes;
        size=68u;
    }
    if(!base || actor->exp0!=base || offset>size || bytes>size-offset)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.scalar.extent-generation");
    return base+offset;
}

BH_PWORK **recvx_actor_moth_children(BH_PWORK *actor)
{
    (void)recvx_actor_moth_bytes(actor,0,1);
    return moth_work(actor)->children;
}

void recvx_actor_moth_bind_child(BH_PWORK *actor,int index,BH_PWORK *child)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,child);
    RecvxMothWork *work=moth_work(actor);
    if(index<0 || index>=14 || slot<0 || child->id!=31u || !(child->flg&1u) ||
       work->children[index]!=child || !s->slot_generation[slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.child.allocation");
    work->child_refs[index]=reference(s,child);
    s->linked_parent[slot]=reference(s,actor);
}

BH_PWORK *recvx_actor_moth_child(BH_PWORK *actor,int index)
{
    RecvxMothWork *work=moth_work(actor);
    if(index<0 || index>=12)stop(RECVX_ACTOR_SOURCE_INVALID,"moth.child.active-index");
    BH_PWORK *child=recvx_actor_source_resolve(recvx_actor_source_active,work->child_refs[index]);
    if(!child || child!=work->children[index] || child->id!=31u ||
       child->lkwkp!=(unsigned char *)actor || child->lkono!=index)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.child.generation");
    return child;
}

void recvx_actor_moth_bind_leader(BH_PWORK *actor,BH_PWORK *leader)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,leader);
    if(slot<0 || leader->id!=6u || (leader->flg&0x1000001u)!=0x1000001u || !s->slot_generation[slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.leader.allocation");
    moth_work(actor)->leader=reference(s,leader);
}

BH_PWORK *recvx_actor_moth_leader(BH_PWORK *actor)
{
    BH_PWORK *leader=recvx_actor_source_resolve(recvx_actor_source_active,moth_work(actor)->leader);
    if(!leader || actor->exp2!=(unsigned char *)leader || leader->id!=6u || !(leader->flg&0x1000000u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.leader.generation");
    return leader;
}

ATR_WORK **recvx_actor_moth_collision(BH_PWORK *actor)
{
    (void)recvx_actor_moth_bytes(actor,0,1);
    return &moth_work(actor)->collision;
}

void recvx_actor_moth_bind_shadow(BH_PWORK *actor,int index)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(index<0 || index>=512 || s->effects[index].id!=1u || !s->effect_epoch[index] ||
       s->effects[index].lkwkp!=(unsigned char *)actor)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.shadow.allocation");
    moth_work(actor)->shadow=(RecvxActorSourceRef){s->room_generation,s->effect_epoch[index],(unsigned)index};
}

O_WRK *recvx_actor_moth_shadow(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const RecvxActorSourceRef ref=moth_work(actor)->shadow;
    if(ref.room_generation!=s->room_generation || ref.slot>=512u || !ref.slot_generation ||
       ref.slot_generation!=s->effect_epoch[ref.slot] || !(s->effects[ref.slot].flg&1u) ||
       s->effects[ref.slot].id!=1u || s->effects[ref.slot].lkwkp!=(unsigned char *)actor)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.shadow.generation");
    return &s->effects[ref.slot];
}

MN_WORK *recvx_actor_moth_player_bank(BH_PWORK *leader)
{
    (void)recvx_actor_spider_motion(leader,20);
    return leader->mnwP;
}

MN_WORK *recvx_actor_egg_bank(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(slot_of(s,actor)<0 || actor->id!=27u || !s->egg_motion || s->egg_motion_count<98u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.egg.player-motion-bank");
    return s->egg_motion;
}
ML_WORK *recvx_actor_egg_model(BH_PWORK *actor,unsigned ordinal)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(slot_of(s,actor)<0 || actor->id!=27u || (ordinal!=6u && ordinal!=7u) ||
       !s->head_texture_resource || ordinal>=s->head_texture_resource->model_count)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.egg.player-model");
    ML_WORK *model=&s->player.mdl[ordinal];
    if(!model->objP || !model->owP || !model->obj_num || model->obj_num>64u ||
       !s->model_object || !s->model_object(s->service_context,model,0u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.egg.player-model-storage");
    return model;
}
void bhEne27(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot = slot_of(s,actor);
    if(slot<0 || actor->id!=27u || actor->type>2u || actor->mode0>5u ||
       (actor->mode0==1u && (actor->mode1>1u || actor->mode2>2u || actor->mode3>3u)))
        stop(RECVX_ACTOR_SOURCE_INVALID,"moth.egg.identity-mode");
    const unsigned mode0 = actor->mode0, mode2 = actor->mode2, mode3 = actor->mode3;
    s->moth_prefix_failed=1;
    recvx_raw_bhEne27(actor);
    s->moth_prefix_failed=0;
    if (actor->mode0 != mode0 || actor->mode2 != mode2 || actor->mode3 != mode3 ||
        !(actor->flg & 1u))
        fprintf(stderr,"Native moth egg control: room=%u/%u generation=%llu frame=%u "
            "slot=%d slot_generation=%llu type=%u mode=%u/%u/%u->%u/%u/%u "
            "count=%d/%d/%d active=%u player_motion=%u hp=%d status=0x%08x\n",
            (unsigned)s->system.stg_no,(unsigned)s->system.rom_no,
            (unsigned long long)s->room_generation,s->system.gfrm_ct,slot,
            (unsigned long long)s->slot_generation[slot],(unsigned)actor->type,
            mode0,mode2,mode3,(unsigned)actor->mode0,(unsigned)actor->mode2,(unsigned)actor->mode3,
            actor->ct0,actor->ct1,actor->ct2,actor->flg & 1u,
            (unsigned)s->player.mtn_no,s->player.hp,s->player.stflg);
}

void bhEne06(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(actor->flg&0x1000000u) (void)recvx_actor_moth_shared(actor);
    else {
        (void)moth_work(actor);
        if(actor->mode0) (void)recvx_actor_moth_bytes(actor,0,1);
    }
    s->moth_prefix_failed=1;
    recvx_raw_bhEne06(actor);
    s->moth_prefix_failed=0;
}

static RecvxHunterWork *hunter_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    const int slot = slot_of(s, actor);
    if (slot < 0 || actor->id != 5u || !s->slot_generation[slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "hunter.actor-generation");
    RecvxHunterWork *work = &s->hunters[slot];
    if (actor->exp0 && (actor->exp0 != work->scalar.bytes ||
        work->owner_generation != s->slot_generation[slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "hunter.expansion-generation");
    return work;
}

unsigned char *recvx_actor_hunter_allocate(BH_PWORK *actor)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    RecvxHunterWork *work = hunter_work(actor);
    if (actor->exp0 || work->owner_generation)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "hunter.expansion-allocation");
    work->owner_generation = s->slot_generation[slot_of(s, actor)];
    return work->scalar.bytes;
}

BH_PWORK *recvx_actor_hunter_peer(BH_PWORK *actor)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    return recvx_actor_source_resolve(s, hunter_work(actor)->peer);
}

float recvx_actor_hunter_peer_distance(BH_PWORK *actor)
{
    BH_PWORK *peer = recvx_actor_hunter_peer(actor);
    if (!peer || !peer->exp0)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "hunter.peer-expansion");
    return *(float *)hunter_work(peer)->scalar.bytes;
}

void recvx_actor_hunter_set_peer(BH_PWORK *actor, BH_PWORK *peer)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    if (peer && (slot_of(s, peer) < 0 || peer->id != 5u || !(peer->flg & 1u)))
        stop(RECVX_ACTOR_SOURCE_INVALID, "hunter.peer-identity");
    hunter_work(actor)->peer = peer ? reference(s, peer) : (RecvxActorSourceRef){0};
}

void recvx_actor_hunter_bind_child(BH_PWORK *actor, BH_PWORK *child)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    const int slot = slot_of(s, child);
    RecvxHunterWork *work = hunter_work(actor);
    if (slot < 0 || child->id != 31u || work->child.slot_generation)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "hunter.child-allocation");
    work->child = reference(s, child);
    s->linked_parent[slot] = reference(s, actor);
}

ATR_WORK **recvx_actor_hunter_collision(BH_PWORK *actor)
{
    return &hunter_work(actor)->collision;
}

ATR_WORK *recvx_actor_hunter_room_trigger(unsigned index)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    if (!s->room.etcp || s->room.etc_n <= 0 || index >= (unsigned)s->room.etc_n)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "hunter.trigger-index");
    return &s->room.etcp[index];
}

ATR_WORK *recvx_actor_hunter_trigger(BH_PWORK *actor)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    ATR_WORK *trigger = hunter_work(actor)->collision;
    const uintptr_t address = (uintptr_t)trigger;
    const ATR_WORK *const groups[] = {s->room.flrp, s->system.mflrp};
    const int64_t counts[] = {s->room.flr_n, s->system.mflr_n};
    for (unsigned group = 0; group < 2; ++group) {
        const uintptr_t base = (uintptr_t)groups[group];
        if (trigger && base && counts[group] > 0 && address >= base &&
            (address - base) % sizeof(*trigger) == 0 &&
            (address - base) / sizeof(*trigger) < (uint64_t)counts[group])
            return trigger;
    }
    stop(RECVX_ACTOR_SOURCE_REQUIRED, "hunter.trigger-owner");
}

char **recvx_actor_hunter_foot(BH_PWORK *actor)
{
    return &hunter_work(actor)->foot;
}

int recvx_actor_hunter_frames(BH_PWORK *actor)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    const int slot = slot_of(s, actor);
    if (slot < 0 || !actor->mnwP || actor->mtn_no >= s->motion_count[slot] ||
        !actor->mnwP[actor->mtn_no].datP || actor->mnwP[actor->mtn_no].frm_num > INT_MAX)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "hunter.motion-bank");
    return (int)actor->mnwP[actor->mtn_no].frm_num;
}

/* All five original hits already emit 297. The two leap/finisher hits
 * additionally own PlayerControl's particle/259 trail and the original SE. */
void recvx_actor_hunter_finisher_hit(BH_PWORK *actor, unsigned move, int prior_hp)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(prior_hp<0 || s->player.hp>=0 || recvx_actor_player_protected() ||
       !hunter_decapitation_enabled || !parent_joint_owned(s,&s->player,5))return;
    const int slot=slot_of(s,actor);
    float head[16];
    const int result=recvx_actor_player_project_joint(s,s->player_resource,5u,head);
    if(result)stop(result,"hunter.decapitation.appearance-joint");
    if(slot<0 || !isfinite(s->player.py))stop(RECVX_ACTOR_SOURCE_INVALID,"hunter.decapitation.owner");
    for(unsigned i=0;i<15u;++i)
        if(!isfinite(head[i]))stop(RECVX_ACTOR_SOURCE_INVALID,"hunter.decapitation.head-matrix");
    memset(&s->hunter_decapitation,0,sizeof(s->hunter_decapitation));
    s->hunter_decapitation.generation=s->room_generation;
    s->hunter_decapitation.frame=s->system.gfrm_ct;
    s->hunter_decapitation.player=(unsigned)s->system.ply_id;
    s->hunter_decapitation.last_frame=s->system.gfrm_ct;
    s->hunter_decapitation.horizontal=0.32f;
    s->hunter_decapitation.vertical=0.12f;
    for(unsigned i=0;i<3u;++i)
        s->hunter_decapitation.center[i]=head[12u+i]+RECVX_HUNTER_HEAD_RADIUS*head[4u+i];
    memcpy(s->hunter_decapitation.head_basis,head,sizeof(s->hunter_decapitation.head_basis));
    s->hunter_decapitation.floor_y=s->player.py;
    /* en05 moves forward along negative local Z. */
    s->hunter_decapitation.direction[0]=-njSin(actor->ay);
    s->hunter_decapitation.direction[1]=-njCos(actor->ay);
    s->hunter_decapitation.hunter=reference(s,actor);
    s->hunter_decapitation.hold_joint=8u; /* joint_tree[3] attack tip */
    s->hunter_decapitation.carry=(move==5u || move==6u);
    if(s->hunter_decapitation.carry) {
        memcpy(s->hunter_decapitation.last_claw,actor->mlwP->owP[8].mtx,sizeof(s->hunter_decapitation.last_claw));
        s->hunter_decapitation.claw_valid=1u;
    }
    fprintf(stderr, "Hunter finisher accepted: caller=bhEne05_MV%02u room=%d/%d generation=%llu "
            "frame=%u slot=%d slot_generation=%llu player=%d motion=%u attack_frame=%d hp=%d death_direction=%u\n",
            move, s->system.stg_no, s->system.rom_no, (unsigned long long)s->room_generation,
            s->system.gfrm_ct, slot, (unsigned long long)s->slot_generation[slot],
            s->system.ply_id, actor->mtn_no,
            actor->frm_no / 65536, s->player.hp, (unsigned)s->player.mode1);
}

void bhEne05(BH_PWORK *actor)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    (void)hunter_work(actor);
    if (actor->mode0 > 5u || actor->type >= 8u || actor->mdlver > 1u)
        stop(RECVX_ACTOR_SOURCE_INVALID, "hunter.controller-state");
    if ((actor->mode0 && !actor->exp0) || !actor->mnwP ||
        !parent_joint_owned(s, actor, 27) || actor->mlwP->obj_num != 28u ||
        !s->model_object || !s->model_object(s->service_context, actor->mlwP, 27) ||
        !(s->player.flg & 1u) || s->player.mdl_no != 0u ||
        !parent_joint_owned(s, &s->player, 5) || !s->player_expansion ||
        s->player.exp0 != (unsigned char *)s->player_expansion ||
        !s->player.exp1 || !s->player.txp[2] || s->system.ply_id < 0 || s->system.ply_id >= 4)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "hunter.model-player-owner");
    const unsigned prior_mode=actor->mode2, prior_state=actor->mode0;
    const int prior_hp=s->player.hp;
    s->hunter_prefix_failed = 1;
    recvx_raw_bhEne05(actor);
    s->hunter_prefix_failed = 0;
    if (actor->mode0==1u && (actor->mode2==3u || actor->mode2==15u || actor->mode2==17u) &&
        (prior_mode!=actor->mode2 || prior_state!=actor->mode0 || prior_hp!=s->player.hp)) {
        const int slot=slot_of(s,actor);
        int cooldown=0;
        if(actor->exp0)memcpy(&cooldown,hunter_work(actor)->scalar.bytes+0x78,sizeof(cooldown));
        fprintf(stderr,"Hunter claw: room=%d/%d generation=%llu slot=%d owner=%llu frame=%u modern=%u "
            "move=%u->%u motion=%u cursor=%d cooldown=%d hunter_hp=%d player_hp=%d->%d\n",
            s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,
            slot,(unsigned long long)s->slot_generation[slot],s->system.gfrm_ct,(unsigned)s->modern_controls,
            prior_mode,(unsigned)actor->mode2,actor->mtn_no,actor->frm_no/65536,cooldown,
            actor->hp,prior_hp,s->player.hp);
    }
}

void bhEne05s(BH_PWORK *actor)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    const int slot = slot_of(s, actor);
    if (slot < 0 || actor->id != 31u || s->source_controllers[31] != bhEne05s ||
        actor->mode0 > 1u || actor->mode2 > 2u)
        stop(RECVX_ACTOR_SOURCE_INVALID, "hunter.child-controller-state");
    BH_PWORK *parent = recvx_actor_source_resolve(s, s->linked_parent[slot]);
    if (!parent || actor->lkwkp != (unsigned char *)parent)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "hunter.child-parent-generation");
    if (parent->id == 5u) {
        const RecvxActorSourceRef ref = hunter_work(parent)->child;
        if (recvx_actor_source_resolve(s, ref) != actor ||
            !parent_joint_owned(s, &s->player, 4) || actor->mtx != &s->player.mlwP->owP[4].mtx)
            stop(RECVX_ACTOR_SOURCE_REQUIRED, "hunter.child-borrowed-matrix");
    }
    const RecvxActorChildExpansion *work = &s->child_work[slot];
    if (!actor->mtx || (actor->exp0 && (actor->exp0 != work->scalar.bytes ||
        work->size < 96u || work->owner_generation != s->slot_generation[slot])) ||
        (!actor->exp0 && actor->mode0 != 0))
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "hunter.child-expansion");
    s->hunter_prefix_failed = 1;
    recvx_raw_bhEne05s(actor);
    s->hunter_prefix_failed = 0;
}
void bhEne06s(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=31u || s->source_controllers[31]!=bhEne06s)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.child.callback-owner");
    const RecvxActorSourceRef parent_ref=s->linked_parent[slot];
    if(parent_ref.room_generation && (parent_ref.room_generation!=s->room_generation ||
       parent_ref.slot>=128u || !parent_ref.slot_generation ||
       parent_ref.slot_generation!=s->slot_generation[parent_ref.slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.child.parent-generation");
    BH_PWORK *parent=parent_ref.room_generation?&s->actors[parent_ref.slot]:NULL;
    if(parent && parent->id==6u && !(parent->flg&0x1000000u)) {
        const int index=actor->lkono;
        RecvxMothWork *work=moth_work(parent);
        if(actor->lkwkp!=(unsigned char *)parent || index<0 || index>=14 ||
           work->children[index]!=actor || work->child_refs[index].slot!=(unsigned)slot ||
           work->child_refs[index].slot_generation!=s->slot_generation[slot])
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.child.generation");
        if(actor->mode0==1u || (actor->flg&0x10u)) {
            if(index>=12 || actor->mtx!=&recvx_actor_model_joint_work(parent->mlwP,11+index)->mtx)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.child.borrowed-matrix");
        }
    }
    /* Original bhJumpEnemy[31] is last-write-wins: once a moth Init registers
     * bhEne06s, every linked ID31 child of another family (zombie head) is
     * dispatched here and runs the original fragment code with its own 68-byte
     * work. Only moth-bound children take the strict parent path above. */
    if(actor->exp0 && (actor->mode0 || (actor->flg&0x10u)))(void)recvx_actor_moth_bytes(actor,0,1);
    s->moth_prefix_failed=1;
    recvx_raw_bhEne06s(actor);
    s->moth_prefix_failed=0;
}

NJS_CNK_MODEL *recvx_actor_core53_material(BH_PWORK *actor,const NJS_CNK_OBJECT *root)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    NJS_CNK_MODEL *model=NULL;
    if(slot>=0 && s->dispatch_slot==slot && s->core53_material)
        model=s->core53_material(s->service_context,(unsigned)slot,root);
    if(!model)stop(RECVX_ACTOR_SOURCE_REQUIRED,"core53.material.child-owner");
    return model;
}

void recvx_actor_core53_sound(BH_PWORK *actor,NJS_POINT3 *position,int number)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || s->dispatch_slot!=slot || !(actor->flg&1u) || actor->id!=53u ||
       (uint32_t)number!=0x8000020au || !position ||
       !isfinite(position->x) || !isfinite(position->y) || !isfinite(position->z))
        stop(RECVX_ACTOR_SOURCE_INVALID,"core53.sound.request");
    if(!s->enemy_sound_request || s->enemy_sound_request(s->enemy_sound_context,
       (unsigned)slot,(const float *)position,number))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"core53.sound.owner");
}

/* Keep the 32-byte source allocation contract with an ordinary heap owner. */
static const unsigned char *nosferatu_bytes(const RecvxActorChildExpansion *work)
{
    const size_t offset = (size_t)((0u - (uintptr_t)work->scalar.bytes) & 31u);
    return work->scalar.bytes + offset;
}

unsigned char *recvx_actor_nosferatu_allocate(BH_PWORK *actor)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    const int slot = slot_of(s, actor);
    if (slot < 0 || s->dispatch_slot != slot || actor->id != 15u ||
        actor->mode0 != 0u || actor->exp0 || !s->slot_generation[slot] ||
        s->child_work[slot].owner_generation)
        stop(RECVX_ACTOR_SOURCE_INVALID, "nosferatu.exp0.allocation");
    RecvxActorChildExpansion *work = &s->child_work[slot];
    work->size = 100u;
    work->owner_generation = s->slot_generation[slot];
    return (unsigned char *)nosferatu_bytes(work);
}

int recvx_actor_nosferatu_work_owned(const RecvxActorSourceState *s,const BH_PWORK *actor)
{
    if(!s || !actor)return 0;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=15u || !s->slot_generation[slot])return 0;
    const RecvxActorChildExpansion *work=&s->child_work[slot];
    return actor->exp0==nosferatu_bytes(work) && work->size==100u &&
        work->owner_generation==s->slot_generation[slot];
}

void recvx_actor_nosferatu_multiply_damage(BH_PWORK *actor, int factor)
{
    const int64_t damage = (int64_t)actor->total_dam * factor;
    if (damage < INT_MIN || damage > INT_MAX)
        stop(RECVX_ACTOR_SOURCE_INVALID, "nosferatu.damage.multiplier-overflow");
    actor->total_dam = (int)damage;
}

unsigned recvx_actor_nosferatu_mode(unsigned mode, unsigned count)
{
    if (mode >= count)
        stop(RECVX_ACTOR_SOURCE_INVALID, "nosferatu.dispatch.mode");
    return mode;
}

int recvx_actor_nosferatu_motion_frames(BH_PWORK *actor)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    const int slot = slot_of(s, actor);
    if (slot < 0 || s->dispatch_slot != slot || !actor->mnwP)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "nosferatu.motion.bank");
    const size_t count = actor->mnwP == s->system.rmthp ?
        s->room_motion_count : s->motion_count[slot];
    if ((actor->mnwP != s->system.rmthp && actor->mnwP != s->system.emtp[15]) ||
        actor->mtn_no >= count)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "nosferatu.motion.relay");
    const unsigned frames=actor->mnwP[actor->mtn_no].frm_num;
    if (!frames || frames > 32767u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "nosferatu.motion.clip");
    return (int)frames;
}

int recvx_actor_nosferatu_player_motion_frames(void)
{
    const RecvxActorSourceState *s=recvx_actor_source_active;
    const BH_PWORK *player=&s->player;
    const int slot=s->dispatch_slot;
    if (slot<0 || (unsigned)slot>=s->system.ewk_n || !s->slot_generation[slot] ||
        s->actors[slot].id!=15u || !player->mnwP || player->mnwP!=s->actors[slot].mnwP)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "nosferatu.player.motion-bank");
    const size_t count=player->mnwP==s->system.rmthp ? s->room_motion_count :
        s->motion_count[slot];
    if (player->mtn_no>=count || !player->mnwP[player->mtn_no].datP)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "nosferatu.player.motion-clip");
    const unsigned frames=player->mnwP[player->mtn_no].frm_num;
    if (!frames || frames > 32767u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "nosferatu.player.motion-clip");
    return (int)frames;
}

unsigned recvx_actor_nosferatu_reaction_motion(int motion)
{
    if (motion < 14 || motion > 28)
        stop(RECVX_ACTOR_SOURCE_INVALID, "nosferatu.player.reaction-motion");
    return (unsigned)motion;
}

void recvx_actor_nosferatu_gameover(void)
{
    uint32_t *flags=recvx_actor_source_active->death_borrow.task_flags;
    if (!flags) stop(RECVX_ACTOR_SOURCE_REQUIRED, "nosferatu.player.gameover-task-owner");
    *flags |= 0x4000u;
}

/* exp0 is an unlinked, room-lifetime reference to the original ID15 work.
 * A retired boss may retain its expansion until room or slot retirement. */
void recvx_actor_nosferatu_poison_bind(int index,BH_PWORK *boss)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,boss);
    if(index<0 || index>=512 || slot<0 || !s->slot_generation[slot] ||
       boss->id!=15u || !s->effect_epoch[index] || s->effects[index].id!=397u ||
       s->effects[index].exp0!=(unsigned char *)boss || boss->mlwP!=&boss->mdl[0] ||
       !boss->mdl[0].texP || s->effects[index].txp[0]!=boss->mdl[0].texP)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"nosferatu.poison.emitter-bind");
    s->effect_parent[index]=reference(s,boss);
    recvx_actor_effect_texture_actor(index,boss);
}

BH_PWORK *recvx_actor_nosferatu_poison_parent(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int index=effect_workspace_slot(s,(const unsigned char *)effect);
    if(index<0 || effect->id!=397u || !s->effect_epoch[index])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"nosferatu.poison.effect-slot");
    const RecvxActorSourceRef ref=s->effect_parent[index];
    if(ref.room_generation!=s->room_generation || ref.slot>=128u ||
       !ref.slot_generation || ref.slot_generation!=s->slot_generation[ref.slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"nosferatu.poison.emitter-generation");
    BH_PWORK *boss=&s->actors[ref.slot];
    RecvxActorChildExpansion *work=&s->child_work[ref.slot];
    if(boss->id!=15u || effect->exp0!=(unsigned char *)boss ||
       !boss->exp0 || boss->exp0!=nosferatu_bytes(work) ||
       work->size!=100u || work->owner_generation!=ref.slot_generation)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"nosferatu.poison.emitter-work");
    return boss;
}

void recvx_actor_nosferatu_poison_sound(O_WRK *effect)
{
    BH_PWORK *boss=recvx_actor_nosferatu_poison_parent(effect);
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned slot=(unsigned)slot_of(s,boss);
    /* Original GetLocalEneNo uses the retained allocation, including
     * when the boss is inactive. The sound owner consumes the same lane. */
    if(slot>=s->system.ewk_n || slot>=128u ||
       !isfinite(effect->px) || !isfinite(effect->py) || !isfinite(effect->pz))
        stop(RECVX_ACTOR_SOURCE_INVALID,"nosferatu.poison.sound-input");
    if(!s->enemy_sound_request ||
       s->enemy_sound_request(s->enemy_sound_context,slot,&effect->px,74505))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"nosferatu.poison.sound-owner");
}

void bhEne15(BH_PWORK *actor)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    const int slot = slot_of(s, actor);
    if (slot < 0 || s->dispatch_slot != slot || !s->slot_generation[slot] ||
        actor->id != 15u || !(actor->flg & 1u) || actor->mlwP != &actor->mdl[0] ||
        actor->mdl_n != 1 || actor->mlwP->obj_num != 24u || !actor->mbp[0])
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "nosferatu.actor.model-owner");
    if (actor->exp0 ? !recvx_actor_nosferatu_work_owned(s,actor) :
            (actor->mode0 != 0u || s->child_work[slot].owner_generation))
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "nosferatu.exp0.owner");
    s->nosferatu_prefix_failed = 1;
    recvx_raw_bhEne15(actor);
    s->nosferatu_prefix_failed = 0;
}

void bhEne53(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || s->dispatch_slot!=slot || !s->slot_generation[slot] || actor->id!=53u ||
       actor->mlwP!=&actor->mdl[0] || actor->mdl_n<3)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"core53.actor.model-owner");
    if(!isfinite(actor->shp_ct) ||
       ((actor->mode0==1u || actor->mode0==3u) && actor->mode1==2u && actor->ct0==INT_MAX) ||
       (actor->mode0==3u && actor->mode2==1u && actor->mode3 &&
        (actor->ct1<0 || actor->ct1>INT_MAX-2)) ||
       (actor->mode0==3u && actor->mode2==2u && actor->mode3 &&
        (actor->ct2<0 || actor->ct2>178)))
        stop(RECVX_ACTOR_SOURCE_INVALID,"core53.actor.counter");
    s->core53_prefix_failed=1;
    recvx_raw_bhEne53(actor);
    s->core53_prefix_failed=0;
}

void njGetMatrix(NJS_MATRIX *destination)
{
    if(!destination)stop(RECVX_ACTOR_SOURCE_INVALID,"matrix.get.destination");
    memmove(destination,&recvx_actor_source_active->current_matrix,64);
}
float njOuterProduct(const NJS_VECTOR *a,const NJS_VECTOR *b,NJS_VECTOR *result)
{
    if(!a || !b || !result)stop(RECVX_ACTOR_SOURCE_INVALID,"matrix.cross.operand");
    const float x=a->y*b->z-a->z*b->y,y=a->z*b->x-a->x*b->z,z=a->x*b->y-a->y*b->x;
    result->x=x;result->y=y;result->z=z;return sqrtf(x*x+y*y+z*z);
}
void recvx_actor_spider_rotate(NJS_MATRIX *matrix,NJS_VECTOR *axis,int angle)
{
    if(!matrix)matrix=&recvx_actor_source_active->current_matrix;
    if(!axis)stop(RECVX_ACTOR_SOURCE_INVALID,"matrix.axis.operand");
    const float length=sqrtf(axis->x*axis->x+axis->y*axis->y+axis->z*axis->z);
    if(!isfinite(length))stop(RECVX_ACTOR_SOURCE_REQUIRED,"matrix.axis.nonfinite");
    if(length==0.0f) {
        /* EE RSQRT zero saturates Q. Zero axis times finite Q stays zero;
         * retain the resulting cos(half)^2 diagonal, not an invented axis. */
        const float cosine=njCos((int)(((unsigned)angle&0xffffu)/2u));
        const float scale=cosine*cosine;
        for(unsigned column=0;column<3u;++column)for(unsigned row=0;row<3u;++row)
            (*matrix)[column*4u+row]*=scale;
        return;
    }
    float sine,cosine;recvx_player_sincos((int)(((unsigned)angle&0xffffu)/2u),&sine,&cosine);
    const float x=axis->x*(sine/length),y=axis->y*(sine/length),z=axis->z*(sine/length),w=cosine;
    const float q[3][3]={{w*w+x*x-y*y-z*z,2*(x*y+w*z),2*(x*z-w*y)},
        {2*(x*y-w*z),w*w-x*x+y*y-z*z,2*(y*z+w*x)},
        {2*(x*z+w*y),2*(y*z-w*x),w*w-x*x-y*y+z*z}};
    float before[16];memcpy(before,*matrix,64);
    for(unsigned column=0;column<3u;++column)for(unsigned row=0;row<3u;++row)
        (*matrix)[column*4u+row]=before[row]*q[column][0]+before[4u+row]*q[column][1]+before[8u+row]*q[column][2];
}
int recvx_actor_spider_asin(float value)
{
    if(!isfinite(value) || value< -1.0f || value>1.0f)stop(RECVX_ACTOR_SOURCE_REQUIRED,"matrix.asin.domain");
    return (int)(asinf(value)*(65536.0f/(3.141592f*2.0f)));
}

void bhEne09(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    RecvxBandersnatchSourceExpansion *w=bandersnatch_work(actor);
    if(!actor->mlwP || !actor->mlwP->objP || !actor->mlwP->owP || actor->mlwP->obj_num!=24u ||
       !actor->mbp[0] || !actor->mbp[1] || !actor->mnwP || (actor->mode0 && !w->owner_generation))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"bandersnatch model/motion/work required");
    if(!s->player.mlwP || !s->player.mlwP->owP || s->player.mlwP->obj_num<6u || !s->player.exp1)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"bandersnatch player owner required");
    recvx_raw_bhEne09(actor);
    if(!(actor->flg&4u))s->handgun_kill_pending[slot_of(s,actor)]=0;
}

unsigned char *recvx_actor_albinoid_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=21u || !(actor->flg&1u))stop(RECVX_ACTOR_SOURCE_INVALID,"albinoid.identity");
    if(actor->exp0 && (actor->exp0!=s->albinoid[slot].bytes || s->albinoid_generation[slot]!=s->slot_generation[slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid.expansion-generation");
    return s->albinoid[slot].bytes;
}
unsigned char *recvx_actor_albinoid_allocate(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    unsigned char *work=recvx_actor_albinoid_work(actor);const int slot=slot_of(s,actor);
    if(actor->exp0 || s->albinoid_generation[slot])stop(RECVX_ACTOR_SOURCE_INVALID,"albinoid.allocation");
    memset(work,0,24);s->albinoid_generation[slot]=s->slot_generation[slot];return work;
}
void bhEne21(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    (void)recvx_actor_albinoid_work(actor);
    if(actor->mode0>=6u || (actor->mode0==1u && actor->mode2>=9u) ||
       ((actor->mode0==2u || actor->mode0==4u) && actor->mode2) ||
       !actor->mlwP || !actor->mlwP->objP || !actor->mlwP->owP || actor->mlwP->obj_num<15u ||
       !actor->mnwP || (actor->mode0 && !actor->exp0))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid.model-motion-state");
    if(!s->player.mlwP || !s->player.mlwP->owP || s->player.mlwP->obj_num<22u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid.player-model");
    recvx_raw_bhEne21(actor);
    if(!(actor->flg&4u))s->handgun_kill_pending[slot_of(s,actor)]=0;
}
static RecvxAdultAlbinoidWork *adult_albinoid_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=22u || !(actor->flg&1u))
        stop(RECVX_ACTOR_SOURCE_INVALID,"albinoid22.actor");
    RecvxAdultAlbinoidWork *work=&s->adult_albinoid[slot];
    if((actor->exp0 || work->generation) &&
       (actor->exp0!=work->scalar.bytes || work->generation!=s->slot_generation[slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.expansion-owner");
    return work;
}

unsigned char *recvx_actor_adult_albinoid_allocate(BH_PWORK *actor)
{
    RecvxAdultAlbinoidWork *work=adult_albinoid_work(actor);
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(actor->exp0 || work->generation)
        stop(RECVX_ACTOR_SOURCE_INVALID,"albinoid22.allocation");
    memset(work,0,sizeof(*work));
    work->generation=s->slot_generation[slot_of(s,actor)];
    return work->scalar.bytes;
}

void recvx_actor_adult_albinoid_reset_refs(BH_PWORK *actor)
{
    RecvxAdultAlbinoidWork *work=adult_albinoid_work(actor);
    work->wall=NULL;
    work->light_effect=(RecvxActorSourceRef){0};
    memset(work->material,0,sizeof(work->material));
}

ATR_WORK **recvx_actor_adult_albinoid_wall(BH_PWORK *actor)
{
    return &adult_albinoid_work(actor)->wall;
}

LGT_WORK *recvx_actor_adult_albinoid_light(BH_PWORK *actor)
{
    if(actor->id==17u)(void)recvx_actor_steve_work(actor);
    else (void)adult_albinoid_work(actor);
    if(!recvx_actor_source_active->adult_albinoid_room_light)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.room-light2");
    return recvx_actor_source_active->adult_albinoid_room_light;
}

int recvx_actor_adult_albinoid_frames(BH_PWORK *actor)
{
    (void)adult_albinoid_work(actor);
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    const size_t count=actor->mnwP==s->system.rmthp?s->room_motion_count:s->motion_count[slot];
    if(!actor->mnwP || actor->mtn_no>=count || !actor->mnwP[actor->mtn_no].datP ||
       !actor->mnwP[actor->mtn_no].frm_num || actor->mnwP[actor->mtn_no].frm_num>INT_MAX)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.motion-frame-owner");
    return (int)actor->mnwP[actor->mtn_no].frm_num;
}

void recvx_actor_adult_albinoid_record_effect(BH_PWORK *actor,O_WRK *effect)
{
    RecvxAdultAlbinoidWork *work=adult_albinoid_work(actor);
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!effect) {
        work->light_effect=(RecvxActorSourceRef){0};
        return;
    }
    const ptrdiff_t index=effect-s->effects;
    if(index<0 || index>=512 || !s->effect_epoch[index] || effect->id!=353u ||
       effect->lkwkp!=(unsigned char *)actor)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.light-effect-owner");
    work->light_effect=(RecvxActorSourceRef){s->room_generation,s->effect_epoch[index],(unsigned)index};
}

void recvx_actor_adult_albinoid_fade_effect(BH_PWORK *actor)
{
    const RecvxActorSourceRef ref=adult_albinoid_work(actor)->light_effect;
    RecvxActorSourceState *s=recvx_actor_source_active;
    /* A full pool leaves a NULL source handle. An expired/reused slot has no
     * live light of this actor to fade. Room light retirement still follows. */
    if(!ref.slot_generation || ref.room_generation!=s->room_generation ||
       ref.slot>=512u || s->effect_epoch[ref.slot]!=ref.slot_generation) return;
    O_WRK *effect=&s->effects[ref.slot];
    if(effect->flg && effect->id==353u && effect->lkwkp==(unsigned char *)actor)
        effect->mode0=4;
}

unsigned char **recvx_actor_adult_albinoid_material_slot(BH_PWORK *actor,int model,int index)
{
    if(model<0 || model>=6 || index<0 || index>=40)
        stop(RECVX_ACTOR_SOURCE_INVALID,"albinoid22.material-cache-index");
    return adult_albinoid_work(actor)->material[model][index];
}

void recvx_actor_adult_albinoid_color(unsigned char *address,unsigned int argb)
{
    if(!address)stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.material-cache-owner");
    memcpy(address,&argb,sizeof(argb)); /* CNK colors may be 16-bit aligned. */
}

void recvx_actor_adult_albinoid_texture(int index,BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int emitter=s->dispatch_slot;
    const int slot=slot_of(s,actor);
    if(index<0 || index>=512 || emitter<0 || emitter>=128 ||
       (s->actors[emitter].id!=22u && !(s->actors[emitter].id==17u && s->effects[index].id==364u)) ||
       (actor!=&s->player && slot!=emitter) || !actor->mlwP || !actor->mlwP->texP)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.texture-owner");
    O_WRK *effect=&s->effects[index];
    ML_WORK *model=effect->id==364u?effect->mlwP:actor->mlwP;
    if(!model || !model->texP)stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.texture-list");
    effect->txp[0]=model->texP;
    if(actor==&s->player)return; /* The outer original call replaces this donor. */
    if(effect->id==364u) {
        unsigned ordinal=1;
        while(ordinal<=6u && model!=&actor->mdl[ordinal])++ordinal;
        if(ordinal>6u)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.effect-model");
        (void)recvx_actor_model_object(model,1);
        s->effect_texture_actor[index]=reference(s,actor);
        s->effect_texture_model[index]=(uint8_t)ordinal;
    } else recvx_actor_effect_texture_actor(index,actor);
}

static unsigned char *tentacle_work(const BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=29u || !(actor->flg&1u))
        stop(RECVX_ACTOR_SOURCE_INVALID,"tentacle identity invalid");
    if(actor->exp0 && (actor->exp0!=(unsigned char *)&s->tentacle[slot] ||
       s->tentacle_generation[slot]!=s->slot_generation[slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"tentacle expansion generation required");
    return (unsigned char *)&s->tentacle[slot];
}
unsigned char *recvx_actor_tentacle_allocate(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    unsigned char *bytes=tentacle_work(actor);
    const int slot=slot_of(s,actor);
    if(actor->exp0 || s->tentacle_generation[slot])
        stop(RECVX_ACTOR_SOURCE_INVALID,"tentacle allocation invalid");
    memset(bytes,0,sizeof(s->tentacle[slot]));
    s->tentacle_generation[slot]=s->slot_generation[slot];
    return bytes;
}

void bhEne29(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    (void)tentacle_work(actor);
    /* type 8 is the original damage-record child (En29DmgDat); bhEne29 has no
     * body for it. It is created by SetDmgEne and dispatched every frame. */
    if(actor->type==8u) {
        recvx_raw_bhEne29(actor);
        return;
    }
    /* bhEne29_Mode0 has no entry for mode0 4 or beyond 5; type selects
     * BrainType[0..3]. Refuse before the original dispatch reads past it. */
    if(s->tentacle_prefix_failed || actor->type>3u || actor->mode0==4u ||
       actor->mode0>=6u || (actor->mode0 && !actor->exp0) ||
       !actor->mlwP || !actor->mlwP->owP || !actor->mnwP)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"tentacle.actor-mode-owner");
    const int initializing=actor->mode0==0u;
    const int slot=slot_of(s,actor);
    const int creating_proxies=initializing && !actor->exp0;
    s->tentacle_prefix_failed=1;
    recvx_raw_bhEne29(actor);
    s->tentacle_prefix_failed=0;
    /* SetDmgEne reserves DmgWrk[0] as the sentinel. Bind the five
     * segments (no lkwkp) once, never on reinitialization or slot reuse. */
    if(creating_proxies) {
        for(unsigned i=1;i<=5u;++i) {
            const BH_PWORK *segment=s->tentacle[slot].DmgWrk[i].ewP;
            const int child=slot_of(s,segment);
            if(child>=0 && segment->id==29u && segment->type==8u)
                s->linked_parent[child]=reference(s,actor);
        }
    }
    if(!(actor->flg&4u))s->handgun_kill_pending[slot]=0;
    if(initializing)
        fprintf(stderr,"Native Tentacle source init: caller=bhEne29 generation=%llu slot=%d "
            "type=%u mode=%u/%u/%u/%u motion=%u hp=%d\n",
            (unsigned long long)s->room_generation,slot,(unsigned)actor->type,
            (unsigned)actor->mode0,(unsigned)actor->mode1,(unsigned)actor->mode2,
            (unsigned)actor->mode3,actor->mtn_no,actor->hp);
}

void bhEne22(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    (void)adult_albinoid_work(actor);
    if(s->adult_albinoid_prefix_failed || actor->type ||
       (actor->mode0!=0u && !actor->exp0) || actor->mode0>=6u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.actor-mode-owner");
    const int initializing=actor->mode0==0u;
    const int slot=slot_of(s,actor);
    s->adult_albinoid_prefix_failed=1;
    recvx_raw_bhEne22(actor);
    s->adult_albinoid_prefix_failed=0;
    /* The source discards hits received during the discharge immunity window. */
    if(!(actor->flg&4u))s->handgun_kill_pending[slot]=0;
    if(initializing)
        fprintf(stderr,"Native Albinoid source init: caller=bhEne22 generation=%llu slot=%d mode=%u/%u/%u/%u motion=%u\n",
            (unsigned long long)s->room_generation,slot_of(s,actor),
            (unsigned)actor->mode0,(unsigned)actor->mode1,(unsigned)actor->mode2,
            (unsigned)actor->mode3,actor->mtn_no);
}

static RecvxBatSourceExpansion *bat_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=7u || !(actor->flg&1u))stop(RECVX_ACTOR_SOURCE_INVALID,"bat actor invalid");
    RecvxBatSourceExpansion *w=&s->bat[slot];
    if(actor->exp0 && (actor->exp0!=w->scalar.bytes || w->owner_generation!=s->slot_generation[slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"bat expansion generation required");
    return w;
}
unsigned char *recvx_actor_bat_allocate(BH_PWORK *actor,int bytes,int alignment)
{
    RecvxBatSourceExpansion *w=bat_work(actor);
    if(alignment!=8)stop(RECVX_ACTOR_SOURCE_INVALID,"bat alignment invalid");
    if(bytes==68 && !actor->exp0 && !w->owner_generation) {
        memset(w,0,sizeof(*w));w->owner_generation=recvx_actor_source_active->slot_generation[slot_of(recvx_actor_source_active,actor)];
        return w->scalar.bytes;
    }
    if(bytes==8 && actor->exp0==w->scalar.bytes && !actor->exp1) {
        RecvxActorSourceState *s=recvx_actor_source_active;
        if(s->bat_flock_count>=128u)stop(RECVX_ACTOR_SOURCE_REQUIRED,"bat room flock capacity required");
        return s->bat_flocks[s->bat_flock_count++];
    }
    stop(RECVX_ACTOR_SOURCE_INVALID,"bat allocation invalid");
}
ATR_WORK **recvx_actor_bat_collision_slot(BH_PWORK *actor,unsigned index)
{
    if(index==7u)return &bat_work(actor)->collision;
    if(index==8u)return &bat_work(actor)->previous_collision;
    stop(RECVX_ACTOR_SOURCE_INVALID,"bat collision offset invalid");
}
void *recvx_actor_bat_track(BH_PWORK *actor,unsigned motion,unsigned channel)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const int slot=slot_of(s,actor);
    if(slot<0 || channel>1u || motion>=s->motion_count[slot] || !actor->mnwP || !s->motion_span)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"bat motion track owner required");
    const MN_WORK *m=&actor->mnwP[motion];const unsigned char *base=NULL;size_t size=0;
    if(!m->md2P || m->obj_num<=0 || m->frm_num<=0 ||
       !s->motion_span(s->service_context,m,&base,&size))stop(RECVX_ACTOR_SOURCE_REQUIRED,"bat motion span required");
    void *p=m->md2P->p[channel];const uintptr_t begin=(uintptr_t)base,address=(uintptr_t)p;
    const size_t bytes=(size_t)m->frm_num*(channel?6u:12u);
    if(address<begin || address-begin>size || bytes>size-(address-begin))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"bat motion raw track required");
    return p;
}
int recvx_actor_bat_frame(BH_PWORK *actor,unsigned motion,int frame)
{
    const int slot=slot_of(recvx_actor_source_active,actor);
    if(slot<0 || motion>=recvx_actor_source_active->motion_count[slot] || !actor->mnwP ||
       frame<0 || (unsigned)frame>=actor->mnwP[motion].frm_num)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"bat motion frame required");
    return frame;
}
void bhEne07(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;RecvxBatSourceExpansion *w=bat_work(actor);
    if(actor->mode0>=6u || (actor->mode0==1u && (actor->type>1u || actor->mode2>=9u)) ||
       (actor->mode0==2u && actor->mode2>=2u) || (actor->mode0==4u && actor->mode2>=7u) ||
       actor->mode3>8u || !actor->mlwP || !actor->mlwP->objP || !actor->mlwP->owP || actor->mlwP->obj_num<14u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"bat phase/model required");
    if(!s->player.mlwP || !s->player.mlwP->owP || s->player.mlwP->obj_num<14u || !s->player.exp1)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"bat player model/work required");
    if(actor->mode0 && (!actor->exp0 || !actor->exp1 || !w->owner_generation))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"bat initialized work required");
    if(actor->exp1) {
        int valid=0;
        for(unsigned i=0;i<s->bat_flock_count;++i)
            if(actor->exp1==s->bat_flocks[i])valid=1;
        if(!valid)stop(RECVX_ACTOR_SOURCE_REQUIRED,"bat shared flock retired");
    }
    recvx_raw_bhEne07(actor);
    if(!(actor->flg&4u))s->handgun_kill_pending[slot_of(s,actor)]=0;
}

void bhEne16(BH_PWORK *actor)
{
    (void)alfred_work(actor);
    if(actor->mode0!=0u && actor->mode0!=1u && actor->mode0!=5u)
        stop(RECVX_ACTOR_SOURCE_INVALID,"alfred mode invalid");
    if(actor->mode0!=0u && !actor->exp0)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alfred initialized expansion required");
    if(actor->mode0==1u && actor->mode2>2u)
        stop(RECVX_ACTOR_SOURCE_INVALID,"alfred move mode invalid");
    recvx_raw_bhEne16(actor);
}
/* Both searchlights emit the same untextured additive primitives. */
static struct {
    RecvxEffect3DDraw *draws;
    unsigned *count, capacity, id;
} laser_output;
static RecvxActorLaserRenderState laser_state;
void recvx_actor_laser_state_get(RecvxActorLaserRenderState *state)
{
    *state=laser_state;
    memcpy(state->matrix,recvx_actor_source_active->current_matrix,sizeof(state->matrix));
}
void recvx_actor_laser_state_set(const RecvxActorLaserRenderState *state)
{
    laser_state=*state;
    memcpy(recvx_actor_source_active->current_matrix,state->matrix,sizeof(state->matrix));
}
void recvx_actor_laser_blend(int destination,int mode)
{
    if(destination==0)laser_state.source=(unsigned)mode;
    else if(destination==1)laser_state.destination=(unsigned)mode;
    else stop(RECVX_ACTOR_SOURCE_INVALID,"alfred.laser.blend-target");
}
void recvx_actor_laser_fog(unsigned enabled) { laser_state.fog=enabled; }
void recvx_actor_laser_point4(NJS_MATRIX *matrix,RecvxActorLaserPoint4 *point,RecvxActorLaserPoint4 *result)
{
    /* Original njCalcPoint4 uses XYZ and implicit vf0.w=1, not input w. */
    njCalcPoint(matrix,(NJS_POINT3 *)point,(NJS_POINT3 *)result);result->w=1;
}
static RecvxEffect3DDraw *laser_primitive(NJS_POINT3COL *points,unsigned vertices)
{
    if(!laser_output.draws || !points || !points->p || !points->col || points->tex ||
       points->num!=(int)vertices || laser_state.source!=8 || laser_state.destination!=10 || laser_state.fog)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alfred.laser.primitive-state");
    if(*laser_output.count>=laser_output.capacity)
        stop(RECVX_ACTOR_SOURCE_INVALID,"effect.searchlight.primitive-capacity");
    RecvxEffect3DDraw *draw=&laser_output.draws[(*laser_output.count)++];
    memset(draw,0,sizeof(*draw));draw->id=(uint16_t)laser_output.id;draw->draw_enabled=1;
    draw->world_space=1;draw->vertex_colors=1;draw->color=0xffffffffu;
    draw->blend_source=8;draw->blend_destination=10;
    draw->scale[0]=draw->scale[1]=draw->scale[2]=1;
    for(unsigned i=0;i<vertices;++i) {
        const float *v=&points->p[i].x;
        for(unsigned axis=0;axis<3;++axis) {
            if(!isfinite(v[axis]))stop(RECVX_ACTOR_SOURCE_INVALID,"alfred.laser.vertex-finite");
            draw->local_position[i][axis]=v[axis];
        }
        draw->corner_color[i]=points->col[i].color;
    }
    return draw;
}
void recvx_actor_laser_line(NJS_POINT3COL *points,int count,unsigned attributes)
{
    if(count!=1 || attributes!=0x40u)stop(RECVX_ACTOR_SOURCE_REQUIRED,"alfred.laser.line-format");
    laser_primitive(points,2)->line=1;
}
void recvx_actor_laser_polygon(NJS_POINT3COL *points,int count,unsigned attributes)
{
    if(count!=3 || attributes!=0x60u)stop(RECVX_ACTOR_SOURCE_REQUIRED,"alfred.laser.polygon-format");
    laser_primitive(points,3)->triangle=1;
}
int bhEff_E11_CheckCollisionPlayer(NJS_POINT3 *first,NJS_POINT3 *last)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s->laser_collision)stop(RECVX_ACTOR_SOURCE_REQUIRED,"alfred.laser.hit-model-owner");
    const int result=s->laser_collision(s->laser_collision_context,first,last);
    if(result < -1)stop(RECVX_ACTOR_SOURCE_REQUIRED,"alfred.laser.hit-model-format");
    return result;
}
void bhEff_E16_LaserSightDraw(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const size_t slot=(size_t)(effect-s->effects);
    BH_PWORK *parent=slot<512u?recvx_actor_source_resolve(s,s->effect_parent[slot]):NULL;
    if(!parent || parent!=(BH_PWORK *)effect->lkwkp || !parent_joint_owned(s,parent,effect->lkono) ||
       recvx_actor_alfred_effect(parent)!=effect)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alfred.laser.parent-generation");
    RecvxAlfredSourceExpansion *work=alfred_work(parent);
    const int history=*(int *)(work->scalar.bytes+100);
    if(history<0 || history>7)stop(RECVX_ACTOR_SOURCE_INVALID,"alfred.laser.history-range");
    work->laser_draw_count=0;
    laser_output.draws=work->laser_draws;
    laser_output.count=&work->laser_draw_count;
    laser_output.capacity=24u;
    laser_output.id=270u;
    recvx_raw_bhEff_E16_LaserSightDraw(effect);
    laser_output.draws=NULL;
}
void recvx_actor_alfred_draw_callback(void *effect)
{
    bhEff_E16_LaserSightDraw((O_WRK *)effect);
}

static BH_PWORK *spotter_light_parent(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    if(slot<0 || !s->effect_epoch[slot] || effect->id!=261u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spotter.effect-slot");
    BH_PWORK *parent=recvx_actor_source_resolve(s,s->effect_parent[slot]);
    if(!parent || parent!=(BH_PWORK *)effect->lkwkp || effect->lkono!=0 ||
       recvx_actor_spotter_light(parent,1)!=effect)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spotter.effect-link-generation");
    return parent;
}

unsigned char *recvx_actor_spotter_reserve(O_WRK *effect,O_WRK *scratch)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    const int work=effect_workspace_slot(s,(const unsigned char *)scratch);
    if(!scratch)return NULL; /* The original allocator can exhaust the pool. */
    if(slot<0 || work<0 || slot==work || scratch->flg!=2u || !s->effect_epoch[work])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spotter.searchlight-scratch-owner");
    s->effect_effect_parent[slot]=(RecvxActorSourceRef){s->room_generation,s->effect_epoch[work],(unsigned)work};
    return (unsigned char *)scratch;
}

unsigned char *recvx_actor_spotter_workspace(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    if(slot<0)stop(RECVX_ACTOR_SOURCE_REQUIRED,"spotter.searchlight-scratch-slot");
    const RecvxActorSourceRef ref=s->effect_effect_parent[slot];
    if(!ref.slot_generation || ref.room_generation!=s->room_generation || ref.slot>=512u ||
       ref.slot_generation!=s->effect_epoch[ref.slot] || s->effects[ref.slot].flg!=2u ||
       effect->exp0!=(unsigned char *)&s->effects[ref.slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"spotter.searchlight-scratch-generation");
    /* Original workspace begins with the reservation flags, followed by 16 endpoints. */
    _Static_assert(sizeof(O_WRK)>=sizeof(uint32_t)+16u*sizeof(NJS_POINT3),
        "Spotter searchlight workspace size");
    return effect->exp0+sizeof(uint32_t);
}

void recvx_actor_spotter_draw_callback(void *pointer)
{
    O_WRK *effect=pointer;
    RecvxActorSourceState *s=recvx_actor_source_active;
    BH_PWORK *parent=spotter_light_parent(effect);
    RecvxSpotterWork *work=spotter_work(parent);
    work->draw_count=0;
    laser_output.draws=work->draws;
    laser_output.count=&work->draw_count;
    laser_output.capacity=18u;
    laser_output.id=261u;
    s->spotter_prefix_failed=1;
    recvx_raw_bhEff_E11_SearchLightDraw(effect);
    s->spotter_prefix_failed=0;
    laser_output.draws=NULL;
}

/* bhEff134 stores this callback identity in O_WRK before the source queue is
 * consumed.  Keep the marker with the actor owner library so static-link
 * extraction cannot leave actor_graph_room with an unresolved callback from
 * the effect-runtime archive.  The actual custom draw is invoked by the
 * effect queue owner; this callback never mutates gameplay state. */
struct CAM_WORK *recvx_actor_monitor_camera(void)
{
    CAM_WORK *camera=recvx_actor_source_active->ufo_borrow.monitor_camera;
    if(!camera)stop(RECVX_ACTOR_SOURCE_REQUIRED,"monitor137.camera-owner");
    return camera;
}
void recvx_actor_monitor_set_cut(int cut,int forced)
{
    RecvxActorUfoBorrow *borrow=&recvx_actor_source_active->ufo_borrow;
    if(cut<0 || forced!=1 || !borrow->monitor_cut ||
       borrow->monitor_cut(borrow->context,(unsigned)cut))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"monitor137.cut-owner");
}
void recvx_actor_monitor_draw_callback(void *effect) { (void)effect; }
void recvx_actor_hydraulic_draw_callback(void *effect) { (void)effect; }
void recvx_actor_ufo_draw_callback(void *effect)
{
    (void)effect;
}

unsigned char *recvx_actor_cerberus_allocate(BH_PWORK *actor)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    const int slot = slot_of(s, actor);
    if (slot < 0 || actor->id != 4u || !(actor->flg & 1u) || actor->exp0 ||
        s->cerberus[slot].owner_generation)
        stop(RECVX_ACTOR_SOURCE_INVALID, "cerberus expansion allocation invalid");
    RecvxCerberusSourceExpansion *work = &s->cerberus[slot];
    memset(work, 0, sizeof(*work));
    work->owner_generation = s->slot_generation[slot];
    return work->scalar.bytes;
}

int recvx_actor_source_cerberus_init(RecvxActorSourceState *s,
    RecvxActorSourceRef ref)
{
    BH_PWORK *actor = recvx_actor_source_resolve(s, ref);
    if (!actor || actor->id != 4u) return RECVX_ACTOR_SOURCE_INVALID;
    /* en04's capsule and shadow joint tables address node18. The original
     * initializer mutates materials but performs no motion/model evaluation. */
    if (!actor->mlwP || !actor->mlwP->objP || !actor->mlwP->owP ||
        actor->mlwP->obj_num < 19u || actor->mlwP->obj_num > 64u || !s->random_state)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    const RecvxCerberusSourceExpansion *work = &s->cerberus[ref.slot];
    if ((actor->exp0 && (actor->exp0 != work->scalar.bytes ||
            work->owner_generation != ref.slot_generation)) ||
        (!actor->exp0 && work->owner_generation))
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    if (!setjmp(s->escape)) recvx_raw_bhEne04_Init(actor);
    return leave(s);
}

static RecvxCerberusSourceExpansion *cerberus_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=4 || !(actor->flg&1u))
        stop(RECVX_ACTOR_SOURCE_INVALID,"cerberus actor invalid");
    RecvxCerberusSourceExpansion *work=&s->cerberus[slot];
    if(actor->exp0!=work->scalar.bytes || work->owner_generation!=s->slot_generation[slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"cerberus expansion owner required");
    return work;
}

void recvx_actor_cerberus_clear_collision(BH_PWORK *actor)
{
    RecvxCerberusSourceExpansion *work=cerberus_work(actor);
    work->wall_collision=work->line_collision=work->stair_collision=NULL;
    /* bhEne04_Init also reuses exp0 on the same allocation. Reset combat
     * observations at the same point as its source bytes and wound state. */
    work->impact_weapon=work->impact_volley=0;
    work->lethal_weapon=work->lethal_volley=0;
    work->death_order=0;
    RecvxActorSourceState *s=recvx_actor_source_active;
    memset(&s->wounds[slot_of(s,actor)],0,sizeof(RecvxEnemyWounds));
}

ATR_WORK **recvx_actor_cerberus_collision_slot(BH_PWORK *actor,unsigned offset)
{
    RecvxCerberusSourceExpansion *work=cerberus_work(actor);
    if(offset==0x3c) return &work->wall_collision;
    if(offset==0x44) return &work->line_collision;
    if(offset==0x40) return &work->stair_collision;
    stop(RECVX_ACTOR_SOURCE_INVALID,"cerberus collision pointer slot invalid");
}

ATR_WORK *recvx_actor_cerberus_collision(BH_PWORK *actor,unsigned offset)
{
    ATR_WORK *p=*recvx_actor_cerberus_collision_slot(actor,offset);
    if(!p) stop(RECVX_ACTOR_SOURCE_REQUIRED,"cerberus collision pointer required");
    return p;
}
unsigned recvx_actor_cerberus_wire_angle(unsigned angle)
{
    if(angle>=4) stop(RECVX_ACTOR_SOURCE_INVALID,"cerberus wire angle invalid");
    return angle;
}
/* Crane operands use the same room object owner as the source scan. Marking
 * touched work only admits its derived publication; no behavior is mirrored. */
O_WRK *recvx_actor_ufo_object(int index)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(s->system.obwp!=s->objects || s->room.obj_n<0 || s->room.obj_n>128)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"crane.room-object-owner");
    if(index<0 || index>=s->room.obj_n)
        stop(RECVX_ACTOR_SOURCE_INVALID,"crane.room-object-index");
    s->ufo_object_owned[index]=1;
    return &s->objects[index];
}

void recvx_actor_ufo_link(O_WRK *object,BH_PWORK *parent)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const uintptr_t p=(uintptr_t)object,base=(uintptr_t)s->objects;
    const int slot=slot_of(s,parent);
    if(p<base || p-base>=sizeof(s->objects) || (p-base)%sizeof(*object) || slot<0 ||
       object->lkwkp!=(unsigned char *)parent || parent->id!=56u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"crane.object-link-parent");
    const unsigned index=(unsigned)((p-base)/sizeof(*object));
    if(index>=(unsigned)s->room.obj_n)
        stop(RECVX_ACTOR_SOURCE_INVALID,"crane.object-link-index");
    s->ufo_object_parent[index]=reference(s,parent);
}

void recvx_actor_system_sound(int parameter,int number)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s->system_sound || s->system_sound(s->system_sound_context,parameter,number))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"actor.system-sound");
}

/* The Monitor SYS fields remain authoritative. Reading or changing one
 * field is admitted only where the original controller reaches that operand. */
static unsigned *ufo_flag_owner(RecvxActorSourceState *s,unsigned field,unsigned **facade)
{
    unsigned *owner=NULL;
    switch(field) {
    case RECVX_ACTOR_UFO_SP: owner=s->ufo_borrow.sp_flags;*facade=&s->system.sp_flg;break;
    case RECVX_ACTOR_UFO_GM: owner=s->ufo_borrow.gm_flags;*facade=&s->system.gm_flg;break;
    case RECVX_ACTOR_UFO_ST: owner=s->ufo_borrow.state_flags;*facade=&s->system.st_flg;break;
    case RECVX_ACTOR_UFO_CB: owner=s->ufo_borrow.callback_flags;*facade=&s->system.cb_flg;break;
    case RECVX_ACTOR_UFO_PT: owner=s->ufo_borrow.point_flags;*facade=&s->system.pt_flg;break;
    default: stop(RECVX_ACTOR_SOURCE_INVALID,"crane.system-field");
    }
    if(!owner)stop(RECVX_ACTOR_SOURCE_REQUIRED,"crane.live-system-owner");
    return owner;
}

unsigned recvx_actor_ufo_flags_get(unsigned field)
{
    unsigned *facade=NULL;
    unsigned *owner=ufo_flag_owner(recvx_actor_source_active,field,&facade);
    *facade=*owner;
    return *owner;
}

void recvx_actor_ufo_flags(unsigned field,unsigned clear,unsigned set)
{
    unsigned *facade=NULL;
    unsigned *owner=ufo_flag_owner(recvx_actor_source_active,field,&facade);
    *owner=(*owner&~clear)|set;
    *facade=*owner;
}

unsigned recvx_actor_hydraulic_background(unsigned replacement)
{
    RecvxActorUfoBorrow *borrow=&recvx_actor_source_active->ufo_borrow;
    if(!borrow->room_background || !borrow->background_count)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"hydraulic.background-owner");
    const unsigned previous=*borrow->room_background;
    *borrow->room_background=replacement;
    *borrow->background_count=0;
    return previous;
}

void recvx_actor_ufo_fixed_camera(unsigned short camera)
{
    unsigned short *owner=recvx_actor_source_active->ufo_borrow.fixed_camera;
    if(!owner)stop(RECVX_ACTOR_SOURCE_REQUIRED,"crane.fixed-camera-owner");
    *owner=camera;
}

unsigned recvx_actor_ufo_fade_color(void)
{
    const unsigned *owner=recvx_actor_source_active->ufo_borrow.fade_color;
    if(!owner)stop(RECVX_ACTOR_SOURCE_REQUIRED,"crane.fade-color-owner");
    return *owner;
}

void recvx_actor_ufo_fade(unsigned color,float frames)
{
    RecvxActorUfoBorrow *borrow=&recvx_actor_source_active->ufo_borrow;
    if(!borrow->fade || borrow->fade(borrow->context,color,frames))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"crane.screen-fade");
}

void recvx_actor_ufo_stand(void)
{
    RecvxActorUfoBorrow *borrow=&recvx_actor_source_active->ufo_borrow;
    if(!borrow->stand || borrow->stand(borrow->context))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"crane.player-stand");
}

void recvx_actor_ufo_stop_sound(void)
{
    RecvxActorUfoBorrow *borrow=&recvx_actor_source_active->ufo_borrow;
    if(!borrow->stop_sound || borrow->stop_sound(borrow->context))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"crane.stop-system-sound");
}

void recvx_actor_ufo_enqueue(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const uintptr_t address=(uintptr_t)effect,base=(uintptr_t)s->effects;
    if(address<base || address-base>=sizeof(s->effects) ||
       (address-base)%sizeof(*effect) ||
       !((effect->id==134u && effect->func==recvx_actor_ufo_draw_callback) ||
         (effect->id==137u && effect->func==recvx_actor_monitor_draw_callback) ||
         (effect->id==138u && effect->func==recvx_actor_hydraulic_draw_callback)))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"crane.custom-draw-owner");
    if(s->system.ef_fncn>=512u)
        stop(RECVX_ACTOR_SOURCE_INVALID,"crane.custom-draw-capacity");
    s->system.ef_fnc[s->system.ef_fncn++]=effect;
}

int recvx_actor_ufo_increment(int value)
{
    if(value==INT_MAX)stop(RECVX_ACTOR_SOURCE_INVALID,"crane.counter-overflow");
    return value+1;
}

O_WRK *recvx_actor_cerberus_objects(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s->system.obwp || s->room.obj_n<0 || s->room.obj_n>128)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"cerberus room object owner required");
    return s->system.obwp;
}
O_WRK *recvx_actor_cerberus_object(unsigned index)
{
    O_WRK *objects=recvx_actor_cerberus_objects();
    if(index>=(unsigned)recvx_actor_source_active->room.obj_n)
        stop(RECVX_ACTOR_SOURCE_INVALID,"cerberus room object index invalid");
    if(objects[index].id!=52u) stop(RECVX_ACTOR_SOURCE_REQUIRED,"cerberus linked object source family required");
    return &objects[index];
}
void bhEne04_Init(BH_PWORK *actor)
{
    if(actor->exp0) (void)cerberus_work(actor);
    recvx_raw_bhEne04_Init(actor);
}
void bhEne04_MainLoop(BH_PWORK *actor)
{
    const unsigned capacity[6]={1,13,2,3,1,1};
    if(actor->mode0>=6 || actor->type>=3 ||
        (actor->mode0>0 && actor->mode0<5 && actor->mode2>=capacity[actor->mode0]) ||
        ((*(unsigned *)(actor->exp0+0x10)&0x40000u) &&
         (recvx_actor_source_active->player.mode0==4 || recvx_actor_source_active->player.mode0==6) &&
         recvx_actor_source_active->player.mode1>=2))
        stop(RECVX_ACTOR_SOURCE_INVALID,"cerberus dispatch index invalid");
    recvx_raw_bhEne04_MainLoop(actor);
}
void bhEne04(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=4 || !(actor->flg&1u))
        stop(RECVX_ACTOR_SOURCE_INVALID,"cerberus controller identity invalid");
    RecvxCerberusSourceExpansion *fact=cerberus_work(actor);
    if(!actor->mlwP || !actor->mlwP->objP || !actor->mlwP->owP || actor->mlwP->obj_num<19 ||
        !s->player.mlwP || !s->player.mlwP->owP || s->player.mlwP->obj_num<2 ||
        !s->player.exp0 || !s->player.exp1)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"cerberus controller model/player owner required");
    RecvxEnemyWounds *wound=&s->wounds[slot];
    if(wound->dog_head && wound->head_age<64u)++wound->head_age;
    recvx_raw_bhEne04(actor);
    if(recvx_actor_terminal(s,actor))actor->stflg&=~0x800u;
    /* DG00 and DG01 finish the hit motion before entering Die. */
    if(!fact->death_order && actor->hp<0 && actor->mode0==4u &&
        fact->owner_generation==s->slot_generation[slot] && s->enemy_deaths!=UINT64_MAX)
        fact->death_order=++s->enemy_deaths;
    /* Source discarded/consumed this impact; never carry enhancement into a later hit. */
    if(!(actor->flg&4u)) {
        fact->impact_weapon=fact->impact_volley=0;
        s->critical_pending[slot]=s->critical_damage[slot]=0;
        s->handgun_kill_pending[slot]=0;
    }
}

int bhEne04_SetMtn(BH_PWORK *actor)
{
    (void)cerberus_work(actor);
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(!actor->mlwP || !actor->mlwP->objP || !actor->mlwP->owP ||
        actor->mlwP->obj_num<19 || actor->mlwP->obj_num>64 || !actor->mnwP ||
        (actor->mnwP!=s->system.emtp[4] && actor->mnwP!=s->system.rmthp) ||
        actor->mtn_no>=s->motion_count[slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"cerberus motion/model owner required");
    const MN_WORK *motion=&actor->mnwP[actor->mtn_no];
    if(actor->frm_no<0 || (motion->datP && (unsigned)(actor->frm_no>>16)>=motion->frm_num))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"cerberus motion frame required");
    if((*(unsigned*)(actor->exp0+0x10)&0x40000000u) &&
        (!motion->datP || !motion->md2P || !motion->obj_num || !motion->md2P[0].p[0]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"cerberus root translation owner required");
    return recvx_raw_bhEne04_SetMtn(actor);
}

int recvx_actor_source_cerberus_motion(RecvxActorSourceState *s,
    RecvxActorSourceRef ref,int *motion_result)
{
    BH_PWORK *actor=recvx_actor_source_resolve(s,ref);
    if(!actor || actor->id!=4 || !motion_result) return RECVX_ACTOR_SOURCE_INVALID;
    if(enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    const unsigned previous=s->system.enow;
    s->system.enow=ref.slot;
    if(!setjmp(s->escape)) *motion_result=bhEne04_SetMtn(actor);
    s->system.enow=previous;
    return leave(s);
}

int recvx_actor_source_cerberus_damage_mode(RecvxActorSourceState *s,
    RecvxActorSourceRef ref)
{
    BH_PWORK *actor=recvx_actor_source_resolve(s,ref);
    if(!actor || actor->id!=4) return RECVX_ACTOR_SOURCE_INVALID;
    if(actor->wpnr_no<0 || actor->wpnr_no>=22) return RECVX_ACTOR_SOURCE_INVALID;
    if(enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        (void)cerberus_work(actor);
        bhEne04_ChgDmgMode(actor);
    }
    return leave(s);
}

void bhEne04_DamageAdd(BH_PWORK *actor)
{
    RecvxCerberusSourceExpansion *fact=cerberus_work(actor);
    if (!actor->mlwP || !actor->mlwP->objP || !actor->mlwP->owP ||
        actor->mlwP->obj_num != 19u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"cerberus damage model owner required");
    if (actor->djnt_no < 0 || actor->djnt_no >= 19 || actor->wpnr_no < 0 ||
        actor->wpnr_no >= 22 || (actor->hp >= 0 && (actor->comb_wep < 0 || actor->comb_wep >= 22)))
        stop(RECVX_ACTOR_SOURCE_INVALID,"cerberus damage index invalid");
    const int64_t hp=(int64_t)actor->hp-actor->total_dam;
    if (actor->hp >= 0 && (hp < INT_MIN || hp > INT_MAX))
        stop(RECVX_ACTOR_SOURCE_INVALID,"cerberus damage HP overflow");
    const float *direction=&actor->dvx,*position=&actor->dpx;
    for (unsigned axis=0;axis<3;++axis)
        if (!isfinite(direction[axis]) || !isfinite(position[axis]))
            stop(RECVX_ACTOR_SOURCE_INVALID,"cerberus damage vector invalid");
    for (unsigned joint=0;joint<19;++joint)
        for (unsigned n=0;n<16;++n)
            if (!isfinite(actor->mlwP->owP[joint].mtx[n]))
                stop(RECVX_ACTOR_SOURCE_INVALID,"cerberus damage joint matrix invalid");
    const int was_alive=actor->hp>=0;
    const int critical=recvx_actor_headshot_test(actor);
    recvx_raw_bhEne04_DamageAdd(actor);
    if(was_alive && actor->hp<0 && actor->total_dam>0 && fact->impact_weapon==actor->wpnr_no) {
        fact->lethal_weapon=fact->impact_weapon;
        fact->lethal_volley=fact->impact_volley;
    }
    if(was_alive && actor->hp<0 && (critical || actor->wpnr_no==15)) {
        RecvxActorSourceState *s=recvx_actor_source_active;
        RecvxEnemyWounds *wound=&s->wounds[slot_of(s,actor)];
        wound->dog_head=1;
        wound->acid_head=actor->wpnr_no==15?1u:0u;
        wound->head_age=0;
    }
}

int recvx_actor_source_cerberus_damage_add(RecvxActorSourceState *s,RecvxActorSourceRef ref)
{
    BH_PWORK *actor=recvx_actor_source_resolve(s,ref);
    if (!actor || actor->id!=4) return RECVX_ACTOR_SOURCE_INVALID;
    NJS_MATRIX saved;memcpy(saved,s->current_matrix,sizeof(saved));
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    const unsigned previous=s->system.enow;s->system.enow=ref.slot;
    if (!setjmp(s->escape)) bhEne04_DamageAdd(actor);
    s->system.enow=previous;
    memcpy(s->current_matrix,saved,sizeof(saved));
    return leave(s);
}

int recvx_actor_source_calc_damage(RecvxActorSourceState *s,RecvxActorSourceRef ref)
{
    BH_PWORK *actor=recvx_actor_source_resolve(s,ref);
    if(!actor || (actor->id!=1 && actor->id!=4)) return RECVX_ACTOR_SOURCE_INVALID;
    NJS_MATRIX previous;
    memcpy(previous,s->current_matrix,sizeof(previous));
    if(enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        COMBWEP_WORK *weapons=NULL;COMBJOINT_WORK *joints=NULL;
        size_t weapon_count=0,joint_count=0;
        if(recvx_actor_damage_tables(actor->id,&weapons,&weapon_count,&joints,&joint_count))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"damage tables required");
        bhEne_CalcDamage(actor,weapons,joints);
    }
    memcpy(s->current_matrix,previous,sizeof(previous));
    return leave(s);
}

unsigned char *recvx_actor_zombie_allocate(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=1 || actor->exp0 || s->zombie[slot].owner_generation)
        stop(RECVX_ACTOR_SOURCE_INVALID,"zombie expansion allocation owner invalid");
    RecvxZombieSourceExpansion *work=&s->zombie[slot];
    memset(work,0,sizeof(*work));
    work->owner_generation=s->slot_generation[slot];
    return work->scalar.bytes;
}

BH_PWORK **recvx_actor_zombie_child_slot(BH_PWORK *actor,unsigned index)
{
    if(index>=9)stop(RECVX_ACTOR_SOURCE_INVALID,"zombie child slot invalid");
    return &zombie_work(actor)->children[index];
}

void recvx_actor_zombie_clear_children(BH_PWORK *actor)
{
    RecvxZombieSourceExpansion *work=zombie_work(actor);
    memset(work->children,0,sizeof(work->children));
    memset(work->child_refs,0,sizeof(work->child_refs));
    work->line_collision=NULL;
    work->stair_collision=NULL;
    work->head_severed=0;
    work->impact_weapon=work->impact_volley=0;
    work->damage_weapon=work->damage_volley=0;
    work->lethal_weapon=work->lethal_volley=0;
    work->death_order=0;
    RecvxActorSourceState *s=recvx_actor_source_active;
    memset(&s->wounds[slot_of(s,actor)],0,sizeof(RecvxEnemyWounds));
}

void bhEne_SetCallFunc(void (*callback)(BH_PWORK *),unsigned id)
{
    if(!callback || id>=128)stop(RECVX_ACTOR_SOURCE_INVALID,"zombie callback registration invalid");
    recvx_actor_source_active->source_controllers[id]=callback;
}

unsigned char *recvx_actor_child_allocate(BH_PWORK *actor,int bytes,int alignment)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    const int expected=actor->id==17u?84:actor->id==12u?176:actor->id==25u?12:actor->id==0x1f?(s->source_controllers[31]==bhEne05s?96:32):
        (actor->id==0x20 || actor->id==0x21 || actor->id==0x22 || actor->id==0x23)?112:0;
    if(slot<0 || !expected || bytes!=expected || alignment!=8 || actor->exp0 ||
       s->child_work[slot].owner_generation)
        stop(RECVX_ACTOR_SOURCE_INVALID,"child expansion allocation invalid");
    RecvxActorChildExpansion *work=&s->child_work[slot];
    memset(work,0,sizeof(*work));work->size=(size_t)bytes;
    work->owner_generation=s->slot_generation[slot];
    return work->scalar.bytes;
}

ATR_WORK *recvx_actor_ceiling_wall(BH_PWORK *actor,int allocate)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=25u || !s->slot_generation[slot] ||
       s->child_work[slot].owner_generation!=s->slot_generation[slot] ||
       s->child_work[slot].size!=12u || actor->exp0!=s->child_work[slot].scalar.bytes ||
       s->system.mwalp!=s->dynamic_wall_storage)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"ceiling.expansion-owner");
    RecvxActorChildExpansion *work=&s->child_work[slot];
    if(allocate && !work->ceiling_wall) {
        work->ceiling_wall=recvx_actor_worm_wall_slot();
        ++s->system.mwal_n;
    }
    if(!work->ceiling_wall || s->system.mwal_n<1 || s->system.mwal_n>64 ||
       work->ceiling_wall>=s->dynamic_wall_storage+s->system.mwal_n)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"ceiling.wall-owner");
    return work->ceiling_wall;
}

_Static_assert(sizeof(EFFSUB365_WORK)<=sizeof(O_WRK) && sizeof(EFFSUB366_WORK)<=sizeof(O_WRK),
    "Steve impact work must fit the original reserved slot");

RecvxActorChildExpansion *recvx_actor_steve_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=17u || !s->slot_generation[slot] ||
       s->child_work[slot].owner_generation!=s->slot_generation[slot] ||
       s->child_work[slot].size!=84u || actor->exp0!=s->child_work[slot].scalar.bytes)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"steve.expansion-owner");
    return &s->child_work[slot];
}

void recvx_actor_steve_link(BH_PWORK *actor,BH_PWORK *arm,int model)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,arm);
    if(slot<0 || (model!=3 && model!=4) || arm->id!=(model==4?31u:32u) ||
       !actor->mdl[model].objP || !actor->mdl[model].owP || actor->mdl[model].obj_num<(model==4?2u:1u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"steve.arm-model");
    recvx_actor_steve_work(actor)->arms[4-model]=reference(s,arm);
    s->linked_parent[slot]=reference(s,actor);
}

BH_PWORK *recvx_actor_steve_left(BH_PWORK *actor)
{
    BH_PWORK *arm=recvx_actor_source_resolve(recvx_actor_source_active,recvx_actor_steve_work(actor)->arms[0]);
    if(!arm || (unsigned char *)arm!=actor->exp2 || arm->id!=31u ||
       arm->mlwP!=&arm->mdl[0] || arm->mlwP->owP!=actor->mdl[4].owP ||
       !arm->mlwP->owP || arm->mlwP->obj_num<2u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"steve.left-arm");
    return arm;
}

void recvx_actor_steve_validate(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || s->dispatch_slot!=slot || !s->slot_generation[slot] ||
       !actor->mlwP || !actor->mlwP->objP || !actor->mlwP->owP || !actor->mnwP)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"steve.model-owner");
    if(actor->id==17u) {
        if(actor->mode0>=6u || (actor->mode0==1u && actor->mode2>=7u) ||
           (actor->mode0==3u && actor->mode2!=0u) || actor->mlwP->obj_num<24u ||
           !s->player.mlwP || !s->player.mlwP->owP || s->player.mlwP->obj_num<22u)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"steve.dispatch-model");
        if(!actor->mode0 && !actor->exp0)return;
        RecvxActorChildExpansion *work=recvx_actor_steve_work(actor);
        if(actor->exp1!=(unsigned char *)work->axe)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"steve.axe-owner");
        if(!(actor->flg&0x80u)) {
            BH_PWORK *left=recvx_actor_source_resolve(s,work->arms[0]);
            BH_PWORK *right=recvx_actor_source_resolve(s,work->arms[1]);
            if(!left || !right || (unsigned char *)left!=actor->exp2 || (unsigned char *)right!=actor->exp3)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"steve.arm-generation");
        }
    } else {
        BH_PWORK *parent=recvx_actor_source_resolve(s,s->linked_parent[slot]);
        if(!parent || (actor->id!=31u && actor->id!=32u) || actor->mode0>1u ||
           actor->lkwkp!=(unsigned char *)parent || actor->mlwP->owP!=parent->mdl[35u-actor->id].owP ||
           parent->exp1!=(unsigned char *)recvx_actor_steve_work(parent)->axe ||
           recvx_actor_source_resolve(s,recvx_actor_steve_work(parent)->arms[actor->id-31u])!=actor)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"steve.arm-parent");
    }
}

/* Steve's story actor never consumes lethal damage. Keep the original
 * work, links and HP alive while the three-hit enhancement interrupts AI. */
static int steve_chase(const RecvxActorSourceState *s,const BH_PWORK *a)
{
    return s->system.stg_no==9 && s->system.rom_no==28 && a->id==17u &&
        !(a->flg&0x82u) && (a->mode0==1u || a->mode0==3u) &&
        a->mnwP!=s->system.rmthp && s->player.mode0!=7u && !(a->stflg&0x1000000u);
}

static void steve_idle(BH_PWORK *a)
{
    a->mode0=1;a->mode1=a->mode2=a->mode3=0;
    a->flg2&=~1u;
    a->spd=0.0f;
}

static void steve_stagger(BH_PWORK *a,RecvxActorChildExpansion *w)
{
    /* Hold motion 6 in its own crouch. Sample through frame 31 as in bhEne17_DG00.
     * bhSetMotion samples before advancing. Only defeat tilts the root. */
    const unsigned left=w->down_ticks;
    a->mtn_add=(left>430u || left<=12u)?65536:0;
    a->flg&=~0x40000u; /* Keep the held reaction in place. */
    if(left==450u)w->push_mask=a->flg&0x40u;
    a->flg&=~0x40u;
    if(!--w->down_ticks) {
        a->flg|=w->push_mask;
        steve_idle(a);
    }
}

/* MR7 uses the closest capsule. EN17 body capsules include both arms,
 * and the 5 -> 5 sphere alone returns joint 5 (neck 4 -> 5 returns 4).
 * A linked arm can only contribute an ordinary stagger. */
static void steve_rifle_contact(RecvxActorSourceState *s,BH_PWORK *target,int slot)
{
    BH_PWORK *a=target;
    if(target->id==31u || target->id==32u)
        a=recvx_actor_source_resolve(s,s->linked_parent[slot]);
    if(!a || !steve_chase(s,a) || s->system.ply_id!=0 || s->player.hp<0)return;
    RecvxActorChildExpansion *w=recvx_actor_steve_work(a);
    if(w->defeat_tick)return;
    if(!w->rifle_pending)w->rifle_pending=1;
    if(a==target && target->djnt_no==5)w->rifle_pending=2;
    w->recoil_heading=target->day;
}

static void steve_recoil(BH_PWORK *a,RecvxActorChildExpansion *w)
{
    const unsigned duration=w->heavy_recoil?60u:30u;
    const unsigned age=duration-w->recoil_ticks;
    a->mtn_add=w->heavy_recoil?32768:65536;
    if(age<12u) {
        a->spd=(float)(12u-age)*(w->heavy_recoil?0.12f:0.055f);
        bhAddSpeed(a,(int)(((unsigned)w->recoil_heading-(unsigned)a->ay)&65535u));
        a->spd=0.0f;
    }
    --w->recoil_ticks;
}

static void steve_defeated(BH_PWORK *a,RecvxActorChildExpansion *w)
{
    const unsigned tick=w->defeat_tick;
    const float t=tick<24u?(float)tick/24.0f:1.0f;
    /* Motion 6 holds sample 20. Match the foot height of that pose
     * together with the local bank applied before contact sampling. */
    int pitch=(int)(12700.0f*t*t*(3.0f-2.0f*t));
    if(tick>24u && tick<66u)
        pitch-=(int)((float)(66u-tick)*19.0f*fabsf(njSin((int)(tick-24u)*4096)));
    a->ax=w->applied_pitch=w->standing_pitch+pitch;
    a->mtn_add=tick<=20u?65536:0;
    a->flg&=~0x40060u;
    /* Settle the evaluated pose before emitting the pool or advancing. */
}

/* Sample the same 25-row EN17 capsule table as the scope. Sphere
 * offsets occupy the following row. Long segments also need a midpoint
 * for the narrow columns in the passage. */
typedef struct SteveContact {
    NJS_POINT3 center;
    float radius;
} SteveContact;

static unsigned steve_contacts(BH_PWORK *a,SteveContact points[75])
{
    unsigned count=0;
    if(!a->cpcl)recvx_actor_source_require("steve.contact.capsules");
    for(unsigned i=0;i<25u;++i) {
        const CPCL *row=&a->cpcl[i];
        recvx_actor_cpcl_row(a,row);
        if(!row->cap_r)break;
        const int first=recvx_actor_player_gun_joint(a,row->jnt_a);
        const int last=recvx_actor_player_gun_joint(a,row->jnt_b);
        const float radius=(float)row->cap_r*0.1f;
        const O_WORK *joints=a->mlwP->owP;
        if(first==last) {
            if(++i>=25u)recvx_actor_source_invalid("steve.contact.offset");
            const CPCL *ofs=&a->cpcl[i];
            recvx_actor_cpcl_row(a,ofs);
            const NJS_POINT3 local={0.1f*(float)ofs->jnt_a,0.1f*(float)ofs->jnt_b,0.1f*(float)ofs->cap_r};
            njCalcPoint(&joints[first].mtx,&local,&points[count].center);
            points[count++].radius=radius;
        } else {
            const float *from=joints[first].mtx+12;
            const float *to=joints[last].mtx+12;
            for(unsigned part=0;part<3u;++part) {
                const float t=0.5f*(float)part;
                SteveContact *point=&points[count++];
                point->center.x=from[0]+t*(to[0]-from[0]);
                point->center.y=from[1]+t*(to[1]-from[1]);
                point->center.z=from[2]+t*(to[2]-from[2]);
                point->radius=radius;
            }
        }
    }
    return count;
}

static float contact_floor(RecvxActorSourceState *s,float support,float x,float z)
{
    /* Query near the feet, not above the cell walls or the upper floor.
     * Preserve the gameplay ground query's selected ATR. */
    ATR_WORK *prior=s->system.htp;
    /* Include the two-unit low ledges and their adjoining ramps. */
    NJS_POINT3 probe={x,support+2.05f,z};
    const float y=bhGetGroundPosition(&probe);
    const int found=s->system.htp!=NULL;
    s->system.htp=prior;
    return found?y:support;
}

static float steve_support(const BH_PWORK *a,const SteveContact *points,unsigned count,
    float dx,float dz)
{
    float lift=-FLT_MAX;
    for(unsigned i=0;i<count;++i) {
        const NJS_POINT3 p=points[i].center;
        const float floor_y=contact_floor(recvx_actor_source_active,a->py,p.x+dx,p.z+dz);
        const float gap=floor_y+points[i].radius-p.y;
        if(!isfinite(gap))recvx_actor_source_invalid("steve.contact.height");
        lift=fmaxf(lift,gap);
    }
    return lift;
}

/* Rotate the evaluated pose about the actor's forward axis. Writing az
 * would bank about world Z before yaw in njRotateXYZ. Keep the gameplay
 * angles and script position intact, including on pursuit retirement. */
static void steve_bank_matrix(float *matrix,const BH_PWORK *a,float right_x,
    float right_z,float sine,float cosine)
{
    for(unsigned i=0;i<16u;i+=4u) {
        const float x=matrix[i]-(i==12u?a->px:0.0f);
        const float y=matrix[i+1]-(i==12u?a->py:0.0f);
        const float z=matrix[i+2]-(i==12u?a->pz:0.0f);
        const float lateral=x*right_x+z*right_z;
        const float delta=(cosine-1.0f)*lateral-sine*y;
        matrix[i]+=delta*right_x;
        matrix[i+1]+=sine*lateral+(cosine-1.0f)*y;
        matrix[i+2]+=delta*right_z;
    }
}

void recvx_steve_settle_body(BH_PWORK *a)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    RecvxActorChildExpansion *w=recvx_actor_steve_work(a);
    /* A recoverable handgun stagger retains its original motion 6
     * knockdown and recovery, without the defeat pose or its lift. */
    if(!w->defeat_tick)return;
    if(!a->mtx || !a->mlwP || !a->mlwP->owP || a->mlwP->obj_num!=24u)
        recvx_actor_source_invalid("steve.contact.pose");
    if(!(a->flg&0x1000u)) {
        const float t=w->defeat_tick<24u?(float)w->defeat_tick/24.0f:1.0f;
        float sine,cosine,yaw_sine,yaw_cosine;
        recvx_player_sincos((int)(3600.0f*t*t*(3.0f-2.0f*t)),&sine,&cosine);
        recvx_player_sincos(a->ay,&yaw_sine,&yaw_cosine);
        steve_bank_matrix(a->mtx[0],a,yaw_cosine,-yaw_sine,sine,cosine);
        for(unsigned i=0;i<a->mlwP->obj_num;++i)
            steve_bank_matrix(a->mlwP->owP[i].mtx,a,yaw_cosine,-yaw_sine,sine,cosine);
    }
    SteveContact points[75];
    const unsigned count=steve_contacts(a,points);
    if(!count)recvx_actor_source_invalid("steve.contact.pose");
    RecvxRoomCollisionRecord dynamic[64];
    size_t dynamic_count=0;
    recvx_actor_wall_owner();
    if(recvx_actor_source_dynamic_walls(s,dynamic,64u,&dynamic_count))
        recvx_actor_source_require("steve.contact.dynamic-walls");
    /* Pure geometry only. No duplicate player pushes, temporary step
     * walls or sound submissions. Sweep from the supported root side. */
    RecvxPlayerCollisionState body={0};
    body.flags=a->flg&~0x100u;
    body.status=a->stflg&0x4000u;
    body.floor=(int8_t)a->flr_no;
    const float root[3]={a->px,a->py,a->pz};
    const float weight=fminf(1.0f,fabsf((float)(w->applied_pitch-w->standing_pitch))/3950.0f);
    float dx=0.0f,dz=0.0f;
    float lift=steve_support(a,points,count,dx,dz);
    for(unsigned pass=0;pass<3u;++pass) {
        /* Solve against the supported pose. Opposing constraints share
         * the overlap instead of letting the last limb win every pass. */
        float min_x=0.0f,max_x=0.0f,min_z=0.0f,max_z=0.0f;
        for(unsigned i=0;i<count;++i) {
            const NJS_POINT3 p=points[i].center;
            const float r=points[i].radius;
            const float probe[3]={p.x+dx,p.y+lift-r+0.01f,p.z+dz};
            float result[3];
            RecvxPlayerCollisionState next;
            int hit;
            const int status=recvx_actor_collision_step(s->collision->records[0],s->collision->counts[0],
                dynamic,dynamic_count,s->room.h,s->room.grand,31u,&body,root,probe,r,2.0f*r,&next,result,&hit);
            if(status)stop(status==RECVX_ROOM_REQUIRED?RECVX_ACTOR_SOURCE_REQUIRED:RECVX_ACTOR_SOURCE_INVALID,
                "steve.contact.wall");
            if(hit) {
                const float push_x=result[0]-probe[0],push_z=result[2]-probe[2];
                min_x=fminf(min_x,push_x);max_x=fmaxf(max_x,push_x);
                min_z=fminf(min_z,push_z);max_z=fmaxf(max_z,push_z);
            }
        }
        const float step_x=(min_x+max_x)*(min_x<0.0f && max_x>0.0f?0.5f:1.0f);
        const float step_z=(min_z+max_z)*(min_z<0.0f && max_z>0.0f?0.5f:1.0f);
        if(fabsf(step_x)+fabsf(step_z)<0.01f)break;
        dx+=step_x;dz+=step_z;
        /* A wall response must not teleport the body to another cell. */
        const float distance=sqrtf(dx*dx+dz*dz);
        const float limit=2.0f*a->ar;
        if(distance>limit && distance>0.0f) {
            dx*=limit/distance;dz*=limit/distance;
        }
        lift=steve_support(a,points,count,dx,dz);
    }
    /* Ease into the contact correction during the fall. */
    if(weight<1.0f && (dx!=0.0f || dz!=0.0f)) {
        dx*=weight;dz*=weight;
        lift=steve_support(a,points,count,dx,dz);
    }
    const float dy=weight*lift;
    if(!isfinite(dx) || !isfinite(dy) || !isfinite(dz))
        recvx_actor_source_invalid("steve.contact.pose");
    /* The next model evaluation builds from the untouched gameplay root.
     * Translate this tick's world matrices once, before CalcEnemy derives
     * the hit capsule, the linked arms evaluate and the draw is captured. */
    if(!(a->flg&0x1000u)) {
        a->mtx[0][12]+=dx;a->mtx[0][13]+=dy;a->mtx[0][14]+=dz;
    }
    for(unsigned i=0;i<a->mlwP->obj_num;++i) {
        float *m=a->mlwP->owP[i].mtx;
        m[12]+=dx;m[13]+=dy;m[14]+=dz;
    }
    if(w->defeat_tick==24u) {
        extern BP_WORK en01_BldTbl;
        const float *head=a->mlwP->owP[5].mtx;
        NJS_POINT3 base={head[12],contact_floor(s,a->py,head[12],head[14]),head[14]};
        const int pool=bhSetBloodPoolLnk(NULL,&base,a->ay,&en01_BldTbl,0);
        if(!w->axe_dropped) {
            const float *hand=a->mlwP->owP[13].mtx;
            w->drop_position=(NJS_POINT3){hand[12],contact_floor(s,a->py,hand[12],hand[14])+0.15f,hand[14]};
            w->axe_dropped=1u;
        }
        fprintf(stderr,"Steve pursuit grounded: pool=%d offset=%.3f,%.3f,%.3f floor=%.3f\n",
            pool,dx,dy,dz,base.y);
    }
    if(w->defeat_tick && w->defeat_tick<66u)++w->defeat_tick;
}

int recvx_steve_fall(BH_PWORK *a)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned slot=(unsigned)s->dispatch_slot;
    if(slot<128u && steve_chase(s,a) && s->player.hp>=0) {
        RecvxActorChildExpansion *work=recvx_actor_steve_work(a);
        if(work->rifle_pending) {
            work->heavy_recoil=work->rifle_pending==2u;
            work->rifle_pending=0;
            if(work->heavy_recoil)++work->rifle_heads;
            s->handgun_kill_hits[slot]=s->handgun_kill_pending[slot]=0;
            steve_idle(a);
            ((unsigned *)a->exp0)[2]&=~0x40000300u;
            a->flg&=~0x40000u;
            bhEne_ChgMtn(a,6u,0,6);
            a->frm_no=0;
            if(work->rifle_heads>=2u) {
                work->defeat_tick=1;
                work->standing_pitch=a->ax;
                work->push_mask=a->flg&0x60u;
                s->steve_stop_bgm=1;
                steve_defeated(a,work);
            } else {
                work->recoil_ticks=work->heavy_recoil?60u:30u;
                steve_recoil(a,work);
            }
            fprintf(stderr,"Steve MR7: slot=%u head=%d total=%u defeated=%u\n",
                slot,work->heavy_recoil,work->rifle_heads,work->defeat_tick!=0u?1u:0u);
            return 1;
        }
    }
    const unsigned limit=handgun_kill_limit(17u);
    if(!limit || slot>=128u || s->handgun_kill_hits[slot]<limit)return 0;
    s->handgun_kill_hits[slot]=0;
    if(!steve_chase(s,a) || s->player.hp<0)return 0;
    RecvxActorChildExpansion *w=recvx_actor_steve_work(a);
    w->down_ticks=450u;
    steve_idle(a);
    ((unsigned *)a->exp0)[2]&=~0x40000000u;
    bhEne_ChgMtn(a,6u,0,6);
    a->frm_no=0;
    steve_stagger(a,w);
    fprintf(stderr,"Steve knockdown: slot=%u ticks=450 hp=%d\n",slot,a->hp);
    return 1;
}

/* InitModelSet can hide EN17 before its next dispatch. Release only
 * pursuit-owned overrides, without advancing the AI or the script pose. */
void recvx_steve_end_pursuit(RecvxActorSourceState *s,unsigned slot)
{
    if(!s || slot>=128u)return;
    BH_PWORK *a=&s->actors[slot];
    RecvxActorChildExpansion *w=&s->child_work[slot];
    if(a->id!=17u || !w->owner_generation || w->owner_generation!=s->slot_generation[slot])
        return;
    w->rifle_pending=w->rifle_heads=0;
    if(w->defeat_tick || w->down_ticks) {
        if(w->defeat_tick) {
            if(a->ax==w->applied_pitch)a->ax=w->standing_pitch;
            if(a->axb==w->applied_pitch)a->axb=w->standing_pitch;
        }
        if(a->mode0!=5u && !(a->flg&0x82u))a->flg|=w->push_mask;
        if(a->mtn_no==6u && a->mnwP!=s->system.rmthp && !a->mtn_add)a->mtn_add=65536;
        w->defeat_tick=w->down_ticks=0;
    }
    if(w->recoil_ticks && a->mtn_no==6u && a->mnwP!=s->system.rmthp &&
       a->mtn_add==32768)a->mtn_add=65536;
    w->recoil_ticks=0;
}

int recvx_steve_control(BH_PWORK *a)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!a->exp0)return 0;
    RecvxActorChildExpansion *w=recvx_actor_steve_work(a);
    const unsigned slot=(unsigned)s->dispatch_slot;
    handgun_test_sync(s);
    const int chase=steve_chase(s,a);
    if(!chase || s->player.hp<0)recvx_steve_end_pursuit(s,slot);
    if(!a->mode0)return 0;
    if(w->defeat_tick) {
        s->handgun_kill_pending[slot]=0;
        steve_defeated(a,w);
        return 1;
    }
    if(w->recoil_ticks) {
        if(!w->rifle_pending && !(a->flg&4u)) {
            steve_recoil(a,w);
            return 1;
        }
        w->recoil_ticks=0;
        a->mtn_add=65536;
    }
    if(w->down_ticks) {
        if(chase && !w->rifle_pending && handgun_kill_limit(17u)) {
            s->handgun_kill_hits[slot]=s->handgun_kill_pending[slot]=0;
            steve_stagger(a,w);
            return 1;
        }
        if(a->mode0!=5u && !(a->flg&0x82u))a->flg|=w->push_mask;
        w->down_ticks=0;
        if(steve_chase(s,a)) {
            steve_idle(a);
            a->mtn_add=65536;
        }
    }
    RecvxSteveFinish *f=&s->steve_finish;
    if(f->kind && s->player.hp>=0)memset(f,0,sizeof(*f));
    if(!f->kind || !steve_chase(s,a) ||
       recvx_actor_source_resolve(s,f->attacker)!=a)return 0;
    if(f->kind==2u && !f->split_age && f->follow && f->grounded &&
       f->age>=f->grounded && f->age<f->grounded+RECVX_STEVE_CRAWL_TICKS) {
        /* One draw for the whole window. Quadratic cumulative probability
         * reaches 50% with 45 ticks left for MV05 and its contact frames. */
        const unsigned elapsed=f->age-f->grounded;
        const unsigned last=RECVX_STEVE_CRAWL_TICKS-45u;
        if(f->follow==1u && elapsed<=last &&
           f->follow_roll*last*last < 5000u*elapsed*elapsed) {
            steve_idle(a);
            a->mode2=5; /* MV05: overhead strike, motion 2, frames 31..36. */
            f->follow=2u;
            fprintf(stderr,"Steve follow start: age=%u elapsed=%u roll=%u\n",f->age,elapsed,f->follow_roll);
        }
        if(f->follow==2u) {
            if(a->mode2==5u && (a->mode3==0u || (!(a->flg&0x2000000u) && a->frm_no/65536<37)))return 0;
            fprintf(stderr,"Steve follow ended without contact: age=%u\n",f->age);
            f->follow=0;
        } else if(elapsed>=last)f->follow=0;
    }
    steve_idle(a);
    ((unsigned *)a->exp0)[2]&=~0x40000000u;
    bhEne_ChgMtn(a,0u,0,8);
    return 1;
}

void recvx_steve_lethal(BH_PWORK *a,int prior_hp)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    RecvxSteveFinish *f=&s->steve_finish;
    BH_PWORK *p=&s->player;
    /* RM9280 keeps the story encounter when a different playable rig is installed. */
    if(prior_hp<0 || p->hp>=0 || (unsigned)s->system.ply_id>=4u ||
       !steve_chase(s,a) || recvx_actor_player_protected() || !head_gore_enabled ||
       (p->stflg&0x40000u) || (a->mtn_no!=2u && a->mtn_no!=15u && a->mtn_no!=16u))return;
    /* MV02's running swings (15) and the two ground impacts (16,2)
     * keep their identity even at the turning point of the blade. */
    memset(f,0,sizeof(*f));
    f->attacker=reference(s,a);
    f->kind=a->mtn_no==15u?2u:1u;
    f->player=(unsigned)s->system.ply_id;
    f->yaw=p->ay;
    f->origin[0]=p->px;f->origin[1]=p->py;f->origin[2]=p->pz;
    if(f->kind==2u) {
        for(unsigned hand=0;hand<2u;++hand)
            memcpy(f->release[hand],p->mlwP->owP[9u+4u*hand].mtx+12,sizeof(f->release[hand]));
        unsigned roll;
        do {roll=(unsigned)recvx_actor_source_rand();} while(roll>=2147480000u);
        f->follow_roll=roll%10000u;
        f->follow=f->follow_roll<5000u;
    }
    fprintf(stderr,"Steve fatal contact: motion=%u frame=%d kind=%u follow=%u player=%u generation=%llu\n",
        (unsigned)a->mtn_no,a->frm_no/65536,f->kind,f->follow,f->player,
        (unsigned long long)s->room_generation);
}

/* Reuse the five live axe samples against the grounded torso. The normal
 * player capsule and dead flag stay untouched throughout the extra swing. */
int recvx_steve_follow_contact(BH_PWORK *a)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    RecvxSteveFinish *f=&s->steve_finish;
    if(f->kind!=2u || f->follow!=2u || f->split_age || !f->grounded || f->age>=f->grounded+RECVX_STEVE_CRAWL_TICKS ||
       s->player.hp>=0 || a->mtn_no!=2u || recvx_actor_player_protected() ||
       recvx_actor_source_resolve(s,f->attacker)!=a)return 0;
    const NJS_POINT3 *track=recvx_actor_steve_work(a)->axe;
    BH_PWORK *p=&s->player;
    const float *hip=p->mlwP->owP[2].mtx+12;
    const float *head=p->mlwP->owP[5].mtx+12;
    const float x=-RECVX_STEVE_TORSO_OFFSET*njSin(p->ay),z=-RECVX_STEVE_TORSO_OFFSET*njCos(p->ay);
    const float stroke=njSin((int)f->crawl_steps*2048);
    const float lift=RECVX_STEVE_TORSO_LIFT+0.12f*stroke*stroke;
    NJS_CAPSULE torso={{hip[0]+x,hip[1]+lift,hip[2]+z},{head[0]+x,head[1]+lift,head[2]+z},2.0f};
    for(int i=0;i<5;++i) {
        NJS_CAPSULE sweep={track[6+i],track[32+i],1.0f};
        if(npCollisionCheckCC(&sweep,&torso)) {
            f->split_age=f->age;
            f->follow=0;
            if(!(a->flg&0x10000u))
                recvx_actor_request_enemy_sound((unsigned)s->dispatch_slot,(NJS_POINT3 *)&a->px,0x01002308);
            fprintf(stderr,"Steve follow contact: age=%u frame=%d\n",f->age,a->frm_no/65536);
            bhEne_SetVibration(1);
            return 1;
        }
    }
    return 0;
}

/* Run the normal die motion and collision once per player tick. Hold only
 * the game-over task transition until the presentation has finished. */
static void steve_player_die(RecvxActorSourceState *s,BH_PWORK *p)
{
    RecvxSteveFinish *f=&s->steve_finish;
    if(!f->kind || f->attacker.room_generation!=s->room_generation ||
       f->player!=(unsigned)s->system.ply_id || p->hp>=0) {
        bhCPM0_die();
        return;
    }
    uint32_t *tasks=s->death_borrow.task_flags;
    if(!tasks || !s->death_borrow.gameover_modes)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"steve.death.task-owner");
    f->delayed_tasks=*tasks&~0x4000u;
    s->death_borrow.task_flags=&f->delayed_tasks;
    bhCPM0_die();
    s->death_borrow.task_flags=tasks;
    if(f->kind==2u && !f->grounded && p->mode3==2u) {
        /* Motion 25 has just finished. Keep the original pool independent
         * of the moving root, under the arrested lower torso. */
        extern BP_WORK en01_BldTbl;
        f->grounded=f->age+1u;
        NJS_POINT3 base={f->origin[0],f->origin[1],f->origin[2]};
        if(f->lower_count) {
            base.x=f->lower_work[2].matrix[12];
            base.z=f->lower_work[2].matrix[14];
        }
        const int pool=bhSetBloodPoolLnk(NULL,&base,f->yaw,&en01_BldTbl,0);
        fprintf(stderr,"Steve grounded: age=%u pool=%d\n",f->grounded,pool);
    }
    const unsigned end=f->split_age?f->split_age+90u:(f->kind==1u?90u:f->grounded+RECVX_STEVE_CRAWL_TICKS+RECVX_STEVE_SETTLE_TICKS);
    if(!f->grounded && f->kind==2u) {
        ++f->age;
        return;
    }
    if(f->age<end)++f->age;
    if(f->kind==2u && !f->split_age && f->age>f->grounded && f->age<=f->grounded+RECVX_STEVE_CRAWL_TICKS) {
        const unsigned pad=s->system.pad_on;
        const int turn=((pad&4u)!=0u)-((pad&8u)!=0u);
        p->ay=(p->ay+turn*340)&65535;
        const int advance=((pad&1u)!=0u)-((pad&2u)!=0u);
        if(advance) {
            /* Both hands share this signed 32-tick cycle. Integrate the
             * same stroke profile as the supporting wrist in the draw. */
            const unsigned phase=(f->crawl_steps+(advance<0?31u:0u))&31u;
            f->crawl_steps=(phase+(advance>0?1u:0u))&31u;
            p->spd=(float)advance*0.085f*(1.0f-0.55f*njCos((int)phase*4096+2048));
            bhAddSpeed(p,0);
            p->spd=0.0f;
        }
    }
    if(f->age>=end && (*tasks&0x4000u)) {
        *tasks&=~0x4000u;
        memset(s->death_borrow.gameover_modes,0,4);
    }
}

RecvxActorChildExpansion *recvx_actor_alexia_work(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=12u || !s->slot_generation[slot] ||
       s->child_work[slot].owner_generation!=s->slot_generation[slot] ||
       s->child_work[slot].size!=176u || actor->exp0!=s->child_work[slot].scalar.bytes)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.expansion-owner");
    return &s->child_work[slot];
}

void recvx_actor_alexia_validate(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || s->dispatch_slot!=slot || !s->slot_generation[slot] || actor->id!=12u ||
       !actor->mlwP || !actor->mlwP->owP || !actor->mlwP->objP || actor->mlwP->obj_num<22u ||
       !actor->mnwP || !actor->mnwPb)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.model-owner");
    if(actor->mode0>=6u || (actor->mode0==1u && (actor->type>1u || actor->mode2>=8u)) ||
       (actor->mode0>=2u && actor->mode0<=4u && actor->mode2))
        stop(RECVX_ACTOR_SOURCE_INVALID,"alexia.dispatch");
    if(actor->mode0 || actor->exp0)(void)recvx_actor_alexia_work(actor);
    if(!s->player.mlwP || !s->player.mlwP->owP || s->player.mlwP->obj_num<6u ||
       !s->player.exp1 || !s->player.mnwPb)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.player-owner");
}

void recvx_actor_alexia_angles(BH_PWORK *actor,unsigned joint,short angles[3])
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    MN_WORK *m=recvx_actor_spider_motion(actor,(int)actor->mtn_no);
    const unsigned char *data=NULL;size_t bytes=0;
    if(!m->md2P || joint>=m->obj_num || actor->frm_no<0 ||
       !s->motion_span(s->service_context,m,&data,&bytes) || !data ||
       !m->md2P[joint].p[1])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.motion-angle");
    const unsigned char *channel=m->md2P[joint].p[1];
    const unsigned frame=(unsigned)actor->frm_no>>16;
    check_motion_read_for(actor,data,bytes,channel,frame,6u,actor->id==14u?"bhEne14":"bhEne12");
    memcpy(angles,channel+(size_t)frame*6u,6u);
}

void recvx_actor_alexia_bind(BH_PWORK *actor,int index,int slot)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(index<0 || index>16 || slot<0 || slot>=512 || !s->effect_epoch[slot] ||
       s->effects[slot].id!=(index?274u:262u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.fire-allocation");
    recvx_actor_alexia_work(actor)->fire[index]=(RecvxActorSourceRef){
        s->room_generation,s->effect_epoch[slot],(unsigned)slot};
}

O_WRK *recvx_actor_alexia_link(BH_PWORK *actor,int index)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(index<1 || index>16)stop(RECVX_ACTOR_SOURCE_INVALID,"alexia.fire-index");
    const RecvxActorSourceRef ref=recvx_actor_alexia_work(actor)->fire[index];
    if(ref.slot>=512u || ref.room_generation!=s->room_generation ||
       !ref.slot_generation || ref.slot_generation!=s->effect_epoch[ref.slot])return NULL;
    return &s->effects[ref.slot];
}

void recvx_actor_alexia_parent(int slot,RecvxActorSourceRef ref)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(slot<0 || slot>=512 || ref.slot>=512u || ref.room_generation!=s->room_generation ||
       !ref.slot_generation || ref.slot_generation!=s->effect_epoch[ref.slot] ||
       !(s->effects[ref.slot].flg&1u) || s->effects[ref.slot].id!=262u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.fire-manager");
    s->effect_effect_parent[slot]=ref;
    s->effects[slot].exp1=(unsigned char *)&s->effects[ref.slot];
}

RecvxActorSourceRef recvx_actor_alexia_manager(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    if(slot<0)stop(RECVX_ACTOR_SOURCE_INVALID,"alexia.fire-slot");
    const RecvxActorSourceRef ref=s->effect_effect_parent[slot];
    if(ref.slot>=512u || ref.room_generation!=s->room_generation ||
       !ref.slot_generation || ref.slot_generation!=s->effect_epoch[ref.slot] ||
       effect->exp1!=(unsigned char *)&s->effects[ref.slot] || s->effects[ref.slot].id!=262u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.fire-manager-reused");
    return ref;
}

/* Keep the 300 PS2 list entries as 32-bit pool indices in the original
 * reserved work. Avoid pointers at an unaligned offset on x64. */
void recvx_actor_alexia_enqueue(O_WRK *manager,O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int list=effect_workspace_slot(s,manager->exp0);
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    _Static_assert(sizeof(O_WRK)>=301u*sizeof(uint32_t),"fire burst list");
    if(list<0 || s->effects[list].flg!=2u || slot<0 || manager->ct0<0 || manager->ct0>=300)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.fire-list-owner");
    const uint32_t value=(uint32_t)slot;
    memcpy(manager->exp0+4u*(1u+(unsigned)manager->ct0),&value,sizeof(value));
}

static size_t ant_expansion_size(unsigned id)
{
    switch(id) {
    case 10u: return 0x24u;
    case 20u: return 0x30u;
    case 71u: return 4u;
    default: return 0;
    }
}

unsigned char *recvx_actor_ant_allocate(BH_PWORK *actor,int bytes,int alignment)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    const size_t expected=ant_expansion_size(actor->id);
    if(slot<0 || !s->slot_generation[slot] || !expected || bytes!=(int)expected ||
       alignment!=8 || actor->exp0 || s->child_work[slot].owner_generation)
        stop(RECVX_ACTOR_SOURCE_INVALID,"ant.expansion.allocate");
    RecvxActorChildExpansion *work=&s->child_work[slot];
    memset(work,0,sizeof(*work));
    work->size=expected;
    work->owner_generation=s->slot_generation[slot];
    return work->scalar.bytes;
}

int recvx_actor_ant_motion_frames(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || !actor->mnwP || actor->mtn_no>=s->motion_count[slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"ant.motion.bank");
    const MN_WORK *motion=&actor->mnwP[actor->mtn_no];
    const unsigned char *data=NULL;
    size_t size=0;
    if(motion->datP && (!s->motion_span ||
       !s->motion_span(s->service_context,motion,&data,&size) || !data || !size))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"ant.motion.clip-owner");
    if(motion->frm_num>INT_MAX/2u)
        stop(RECVX_ACTOR_SOURCE_INVALID,"ant.motion.frame-count");
    return (int)motion->frm_num;
}

static void ant_control(BH_PWORK *actor,void (*source)(BH_PWORK *))
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || !s->slot_generation[slot] || actor->mode0>=6u ||
       (actor->mode0==1u && ((actor->id==10u && actor->mode2>=3u) ||
                             (actor->id==20u && actor->mode2>=8u))) ||
       (actor->id==71u && actor->mode3>=4u))
        stop(RECVX_ACTOR_SOURCE_INVALID,"ant.controller.state");
    const RecvxActorChildExpansion *work=&s->child_work[slot];
    if(actor->exp0) {
        if(actor->exp0!=work->scalar.bytes || work->owner_generation!=s->slot_generation[slot] ||
           work->size!=ant_expansion_size(actor->id))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"ant.expansion.owner");
    } else if(actor->mode0!=0u && actor->id==10u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"ant.expansion.uninitialized");
    source(actor);
}

void bhEne10(BH_PWORK *actor) { ant_control(actor,recvx_raw_bhEne10); }
void bhEne20(BH_PWORK *actor) { ant_control(actor,recvx_raw_bhEne20); }
void bhEne71(BH_PWORK *actor) { ant_control(actor,recvx_raw_bhEne71); }

static void child_control(BH_PWORK *actor,unsigned id,void (*source)(BH_PWORK *))
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || !(actor->flg&1) || actor->id!=id)
        stop(RECVX_ACTOR_SOURCE_INVALID,"child controller identity invalid");
    if(actor->mode0>1 && (id!=0x22 || actor->mode0!=3))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"child damage controller required");
    const int parent=slot_of(s,(BH_PWORK*)actor->lkwkp);
    if(parent<0 || recvx_actor_source_resolve(s,s->linked_parent[slot])!=&s->actors[parent])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"child parent generation required");
    RecvxActorChildExpansion *work=&s->child_work[slot];
    const size_t bytes=id==0x1f?32:112;
    if((actor->exp0 && (actor->exp0!=work->scalar.bytes || work->size!=bytes ||
        work->owner_generation!=s->slot_generation[slot])) || (!actor->exp0 && actor->mode0!=0))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"child expansion owner required");
    source(actor);
}

#define CHILD_IDLE(name,id) void name(BH_PWORK *actor) { child_control(actor,id,recvx_raw_##name); }
CHILD_IDLE(bhEne01Head,0x1f)
CHILD_IDLE(bhEne01Arm,0x20)
CHILD_IDLE(bhEne01Leg,0x21)
CHILD_IDLE(bhEne01Cap,0x22)
#undef CHILD_IDLE

/* Only the source flying-cap branch uses no detached object/work pointer
 * slots. Other child damage layouts and cap DG01 remain explicit boundaries. */
#define CHILD_DAMAGE(name) void name(BH_PWORK *actor) { (void)actor; stop(RECVX_ACTOR_SOURCE_REQUIRED,#name " required"); }
CHILD_DAMAGE(bhEne01Head_Damage)
CHILD_DAMAGE(bhEne01Arm_Damage)
CHILD_DAMAGE(bhEne01Leg_Damage)
CHILD_DAMAGE(bhEne01Cap_DG01)
#undef CHILD_DAMAGE

void bhEne01Cap_Damage(BH_PWORK *actor)
{
    if(actor->mode2>1 || (actor->mode2==0 && (actor->mode3>2 || actor->waxp<0 || actor->waxp>=3)))
        stop(RECVX_ACTOR_SOURCE_INVALID,"child cap damage mode/index invalid");
    if(!actor->mlwP || !actor->mlwP->owP || !actor->mlwP->objP || !actor->mlwP->obj_num)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"child cap damage model owner required");
    if(!isfinite(actor->dpx) || actor->ct1<0 || actor->ct1==INT_MAX)
        stop(RECVX_ACTOR_SOURCE_INVALID,"child cap damage velocity/tick invalid");
    child_control(actor,0x22,recvx_raw_bhEne01Cap_Damage);
}

void bhEne01Parent(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(slot_of(s,actor)<0 || actor->id!=0x26 || !(actor->flg&1) || actor->mode0>1)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie tracker mode required");
    unsigned outside=0;
    for(unsigned i=0;i<s->system.ewk_n;++i) {
        BH_PWORK *a=&s->actors[i];
        if(a->id!=1 || !(a->flg&1) || a->type==10 || !a->exp0 ||
           (a->stflg&0x1000000) || (a->flg&0x82))continue;
        (void)zombie_work(a);
        if(!isfinite(*(float*)(a->exp0+84)))
            stop(RECVX_ACTOR_SOURCE_INVALID,"zombie tracker distance invalid");
        /* Original table has one stage0/room6 record, matched using OR.
         * Its local ep_p[10] must never receive an eleventh pointer. */
        if((s->system.stg_no==0 || s->system.rom_no==6) && a->flr_no!=2 && ++outside>10)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie tracker stair capacity required");
    }
    recvx_raw_bhEne01Parent(actor);
}

/* Bomb and scope borrow the parent's model and allocate no exp0. Do not
 * admit them through the detached limb's 32/112-byte expansion contract. */
static void zombie_attachment_control(BH_PWORK *actor,unsigned id,void (*source)(BH_PWORK *))
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || !(actor->flg&1u) || actor->id!=id || actor->mode0>1u ||
       (id==36u && actor->mode3>1u))
        stop(RECVX_ACTOR_SOURCE_INVALID,"zombie attachment identity/mode invalid");
    const BH_PWORK *parent=recvx_actor_source_resolve(s,s->linked_parent[slot]);
    if(!parent || parent->id!=1u || actor->lkwkp!=(const unsigned char *)parent)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie attachment parent generation required");
    if(!actor->mlwP || !actor->mlwP->objP || !actor->mlwP->owP || !actor->mlwP->obj_num)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie attachment model owner required");
    if(id==36u && actor->mode0==1u && actor->mode3==0u && (actor->flg&4u) &&
       actor->wpnr_no!=2 && actor->wpnr_no!=10 && (actor->wpnr_no!=17 || (actor->flg2&4u)) &&
       (actor->flr_no < -2 || actor->flr_no > 28 || !isfinite(s->room.grand[actor->flr_no+2])))
        stop(RECVX_ACTOR_SOURCE_INVALID,"zombie bomb floor invalid");
    source(actor);
}

void bhEne01Bom(BH_PWORK *actor)
{
    zombie_attachment_control(actor,36u,recvx_raw_bhEne01Bom);
}

void bhEne01Scope(BH_PWORK *actor)
{
    zombie_attachment_control(actor,37u,recvx_raw_bhEne01Scope);
}

void bhEne01Scope_Effect(BH_PWORK *actor)
{
    const BH_PWORK *parent=(const BH_PWORK *)actor->lkwkp;
    if(!(actor->mdflg&1u) && !(parent->flg&2u)) {
        if(!actor->mtx)stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie scope matrix owner required");
        for(unsigned n=0;n<16u;++n)if(!isfinite(actor->mtx[0][n]))
            stop(RECVX_ACTOR_SOURCE_INVALID,"zombie scope matrix invalid");
        if(actor->mtx[0][2]<-1.0f || actor->mtx[0][2]>1.0f)
            stop(RECVX_ACTOR_SOURCE_INVALID,"zombie scope angle domain invalid");
    }
    recvx_raw_bhEne01Scope_Effect(actor);
}

void bhEne01Worm(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || !(actor->flg&1u) || actor->id!=0x23u || actor->mode0>1u ||
       (actor->mode0==1u && actor->mode2>2u))
        stop(RECVX_ACTOR_SOURCE_INVALID,"zombie worm identity/mode invalid");
    const BH_PWORK *parent=recvx_actor_source_resolve(s,s->linked_parent[slot]);
    if(!parent || parent->id!=1u || actor->exp1!=(unsigned char *)parent)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie worm parent generation required");
    /* Original MV01 case2 redirects lkwkp to the player during the grab; the
     * release paths restore it from exp1. Both link targets are original. */
    if(actor->lkwkp!=actor->exp1 && actor->lkwkp!=(unsigned char *)&s->player)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie worm link owner required");
    const RecvxActorChildExpansion *work=&s->child_work[slot];
    if((actor->exp0 && (actor->exp0!=work->scalar.bytes || work->size!=112u ||
        work->owner_generation!=s->slot_generation[slot])) || (!actor->exp0 && actor->mode0!=0u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie worm expansion owner required");
    if(actor->mlwP!=&actor->mdl[0] || !actor->mlwP->objP || !actor->mlwP->owP ||
       !actor->mlwP->obj_num || actor->mlwP->objP!=parent->mdl[2].objP ||
       actor->mlwP->owP!=parent->mdl[2].owP || actor->mlwP->obj_num!=parent->mdl[2].obj_num)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie worm model owner required");
    s->zombie_worm_prefix_failed=1;
    recvx_raw_bhEne01Worm(actor);
    s->zombie_worm_prefix_failed=0;
}

int recvx_actor_source_zombie_expansion_init(RecvxActorSourceState *s,RecvxActorSourceRef ref)
{
    BH_PWORK *actor=recvx_actor_source_resolve(s,ref);
    if(!actor || actor->id!=1)return RECVX_ACTOR_SOURCE_INVALID;
    if(!actor->mdl[0].objP || !actor->mdl[0].owP || !actor->mnwP ||
       actor->mdl[0].obj_num<12)return RECVX_ACTOR_SOURCE_REQUIRED;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        if(actor->exp0) {
            RecvxZombieSourceExpansion *work=zombie_work(actor);
            if(actor->exp1 && recvx_actor_source_resolve(s,s->primary_child[ref.slot])!=(BH_PWORK*)actor->exp1)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie primary child generation required");
            for(unsigned i=0;i<7;++i)if(work->children[i] &&
                (recvx_actor_source_resolve(s,work->child_refs[i])!=work->children[i] ||
                 work->children[i]->lkwkp!=(unsigned char*)actor))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie preserved child generation required");
        }
        recvx_raw_zombie_expansion_init(actor);
        RecvxZombieSourceExpansion *work=zombie_work(actor);
        for(unsigned i=0;i<9;++i) {
            BH_PWORK *child=work->children[i];
            work->child_refs[i]=child?reference(s,child):(RecvxActorSourceRef){0};
        }
    }
    return leave(s);
}

unsigned *recvx_actor_magazine_cursor(void)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    RecvxEffectInstancePool *pool = s->effect_pool;
    if (pool && (pool->actor_slot_owner != s || pool->actor_slot_generation != s->room_generation))
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "effect.magazine-cursor.generation");
    unsigned *cursor = pool ? &pool->magazine_cursor : &s->system.mg_ct;
    if (*cursor > 7u)
        stop(RECVX_ACTOR_SOURCE_INVALID, "effect.magazine-cursor.range");
    return cursor;
}

void recvx_actor_retire_reload_casing(unsigned slot)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    if (slot >= RECVX_EFFECT_INSTANCE_CAPACITY)
        stop(RECVX_ACTOR_SOURCE_INVALID, "effect.reload.casing-slot");
    const int32_t cursor = *recvx_actor_casing_cursor();
    O_WRK *work = &s->effects[slot];
    if (work->flg & 3u) {
        if ((work->flg & 1u) && work->id == 0u && cursor == work->flr_no)
            work->flg = 0;
        return;
    }
    if (!s->effect_pool) return;
    const RecvxEffectInstance *view = &s->effect_pool->instances[slot];
    if ((view->flags & 1u) && view->id == 0u && view->floor == cursor) {
        if (view->native_owner != RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE ||
            !s->player_retire_reload_casing ||
            s->player_retire_reload_casing(s->player_weapon_context, slot))
            recvx_actor_source_require("effect.reload.casing-retirement");
    }
}

int32_t *recvx_actor_casing_cursor(void)
{
    /* Source lvalue service: called only inside the active enter/leave frame,
     * like the adjacent source RNG and checked scalar services. */
    RecvxActorSourceState *s = recvx_actor_source_active;
    if (!s || !s->entered) {
        /* No valid source escape exists outside the entered frame. */
        fputs("effect.casing-cursor entered owner required\n", stderr);
        abort();
    }
    RecvxEffectInstancePool *pool = s->effect_pool;
    if (pool && (pool->actor_slot_owner != s ||
            pool->actor_slot_generation != s->room_generation))
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "effect.casing-cursor generation required");
    int32_t *cursor = pool ? &pool->casing_cursor : &s->system.yk_ct;
    if (*cursor < 0 || *cursor > 31)
        stop(RECVX_ACTOR_SOURCE_INVALID, "effect.casing-cursor range invalid");
    return cursor;
}

int recvx_actor_source_rand(void)
{
    uint32_t *state=recvx_actor_source_active->random_state;
    if(!state)stop(RECVX_ACTOR_SOURCE_REQUIRED,"shared source RNG required");
    *state=*state*1103515245u+12345u;
    return (int)(*state&0x7fffffffu);
}

float njSin(int angle) { float s,c;recvx_player_sincos(angle,&s,&c);return s; }
float njCos(int angle) { float s,c;recvx_player_sincos(angle,&s,&c);return c; }
int njArcTan2(float x,float z) { return (int)(atan2f(x,z)*10430.381f); }
float njSqrt(float value) { return sqrtf(value); }
void njSinCos(int angle,float *sine,float *cosine) { recvx_player_sincos(angle,sine,cosine); }
void njUnitVector(NJS_VECTOR *v)
{
    const float length=sqrtf(v->x*v->x+v->y*v->y+v->z*v->z);
    if(!isfinite(length))stop(RECVX_ACTOR_SOURCE_REQUIRED,"vector normalization required");
    /* ps2_NaMatrix.c njUnitVector uses VU vrsqrt/vmulq: divide by zero
     * saturates Q to a finite maximum, so zero components remain zero.
     * npCollisionCheckCC legitimately normalizes an endpoint delta of zero. */
    if(length==0)return;
    v->x/=length;v->y/=length;v->z/=length;
}
void njAddVector(NJS_VECTOR *destination, const NJS_VECTOR *source)
{
    destination->x += source->x; destination->y += source->y; destination->z += source->z;
}
void njUnitMatrix(float (*matrix)[16])
{
    if(!matrix)matrix=&recvx_actor_source_active->current_matrix;
    memset(*matrix,0,64);(*matrix)[0]=(*matrix)[5]=(*matrix)[10]=(*matrix)[15]=1;
}
void njUnitRotPortion(float (*matrix)[16])
{
    if(!matrix)matrix=&recvx_actor_source_active->current_matrix;
    /* PS2 sqc2 stores all four lanes of the first three basis vectors. */
    for(unsigned column=0;column<3;++column)for(unsigned row=0;row<4;++row)
        (*matrix)[column*4+row]=column==row?1.0f:0.0f;
}

float njInvertSqrt(float value)
{
    /* Original ps2_NaMath.c vrsqrt(Q, 1, value) saturates a zero
     * denominator to signed finite Q. Keep zero-direction projections finite;
     * nonzero domains and their existing caller rejection remain unchanged. */
    if(value==0.0f)return copysignf(FLT_MAX,value);
    return 1.0f/sqrtf(value);
}
float njScalor(NJS_VECTOR *v) { return sqrtf(v->x*v->x+v->y*v->y+v->z*v->z); }
float njInnerProduct(NJS_VECTOR *a,NJS_VECTOR *b) { return a->x*b->x+a->y*b->y+a->z*b->z; }
void njGetTranslation(NJS_MATRIX *m,NJS_POINT3 *p)
{
    if(!m)m=&recvx_actor_source_active->current_matrix;
    p->x=(*m)[12];p->y=(*m)[13];p->z=(*m)[14];
}

int recvx_actor_source_dynamic_walls(const RecvxActorSourceState *s,
    RecvxRoomCollisionRecord *records, size_t capacity, size_t *count)
{
    if (!s || !s->room_generation || s->wall_response_pending || !count || s->system.mwal_n < 0 ||
        s->system.mwal_n > 64 || (size_t)s->system.mwal_n > capacity ||
        s->system.mwalp != s->dynamic_wall_storage ||
        (s->system.mwal_n && (!s->system.mwalp || !records)))
        return RECVX_ACTOR_SOURCE_INVALID;
    RecvxRoomCollisionRecord staged[64] = {0};
    for (int i = 0; i < s->system.mwal_n; ++i) {
        const ATR_WORK *source = &s->system.mwalp[i];
        RecvxRoomCollisionRecord *target = &staged[i];
        target->flags = source->flg; target->type = source->type;
        target->id = source->id; target->floor = source->flr_no;
        target->attributes = source->attr;
        memcpy(target->position, &source->px, sizeof(target->position));
        memcpy(target->extent, &source->w, sizeof(target->extent));
        memcpy(target->parameters, &source->prm0, sizeof(target->parameters));
        for (unsigned axis = 0; axis < 3; ++axis)
            if (!isfinite(target->position[axis]) || !isfinite(target->extent[axis]))
                return RECVX_ACTOR_SOURCE_INVALID;
    }
    if (s->system.mwal_n)
        memcpy(records, staged, (size_t)s->system.mwal_n * sizeof(*records));
    *count = (size_t)s->system.mwal_n;
    return RECVX_ACTOR_SOURCE_OK;
}

static void collision_owner(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s->collision || s->room.wal_n<0 || s->room.wal_n>65536 || s->system.mwal_n<0 ||
       s->system.mwal_n>64 || (unsigned)s->room.wal_n!=s->collision->counts[0] ||
       (s->collision->counts[0] && !s->collision->records[0]) ||
       (s->room.wal_n && !s->room.walp) || (s->system.mwal_n && !s->system.mwalp) ||
       s->room.etc_n<0 || (s->room.etc_n && !s->room.etcp) ||
       (s->system.metc_n && !s->system.metcp))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"room collision owner required");
}

void bhEne04_CollCheckWall(BH_PWORK *actor)
{
    (void)cerberus_work(actor);
    const unsigned flags=*(unsigned*)(actor->exp0+0x10);
    if(!(flags&0x10u) && (actor->flg&0x10u)) {
        collision_owner();
        BH_PWORK *parts=(flags&15u)==2?&recvx_actor_source_active->player:actor;
        if(((flags&15u)==1 || (flags&15u)==2) &&
            (!parts->mlwP || !parts->mlwP->objP || !parts->mlwP->owP || parts->mlwP->obj_num<6))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"cerberus wall parts owner required");
    }
    recvx_raw_bhEne04_CollCheckWall(actor);
}

int recvx_actor_source_cerberus_post_motion(RecvxActorSourceState *s,RecvxActorSourceRef ref)
{
    BH_PWORK *actor=recvx_actor_source_resolve(s,ref);
    if(!actor || actor->id!=4) return RECVX_ACTOR_SOURCE_INVALID;
    if(enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        (void)cerberus_work(actor);
        if(!actor->mlwP || !actor->mlwP->objP || !actor->mlwP->owP ||
            actor->mlwP->obj_num<19 || actor->mlwP->obj_num>64 || !s->model || !s->original_model)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"cerberus post-motion model owner required");
        collision_owner();
        bhEne04_CollisionCheck(actor);
        bhEne04_PlayerLink(&s->player,actor);
        bhCalcModel(actor);
        bhEne04_SetCollision(actor);
    }
    return leave(s);
}

ATR_WORK **recvx_actor_zombie_line_slot(BH_PWORK *actor)
{ return &zombie_work(actor)->line_collision; }

ATR_WORK *bhCollisionCheckLine(NJS_VECTOR *first,NJS_VECTOR *last)
{
    collision_owner();
    return recvx_raw_bhCollisionCheckLine(first,last);
}
ATR_WORK *bhCollisionCheckLine2(NJS_POINT3 *first,NJS_POINT3 *last,unsigned flags,char floor)
{
    collision_owner();
    return recvx_raw_bhCollisionCheckLine2(first,last,flags,floor);
}

void bhEne01_CollCheckWall(BH_PWORK *actor)
{
    collision_owner();(void)zombie_work(actor);
    if(!actor->mlwP || !actor->mlwP->objP || !actor->mlwP->owP || actor->mlwP->obj_num<18)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"wall model node owner required");
    recvx_raw_bhEne01_CollCheckWall(actor);
}

int bhCheckWallEx(BH_PWORK *actor,NJS_POINT3 *position,NJS_POINT3 *previous,float radius,float height)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(actor!=&s->player && (slot<0 || !(actor->flg&1u) || !s->slot_generation[slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"wall.actor-owner");
    if(s->wall_response_pending)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"wall.incomplete-source-prefix");
    if(!position || !previous || !isfinite(position->x) || !isfinite(position->y) ||
       !isfinite(position->z) || !isfinite(previous->x) || !isfinite(previous->y) ||
       !isfinite(previous->z) || !isfinite(radius) || radius<0 || !isfinite(height))
        stop(RECVX_ACTOR_SOURCE_INVALID,"wall.actor-geometry");
    s->wall_frame_prefix=1;
    s->wall_response_pending=1;
    const int hit=recvx_raw_bhCheckWallEx(actor,position,previous,radius,height);
    if(!isfinite(position->x) || !isfinite(position->y) || !isfinite(position->z))
        stop(RECVX_ACTOR_SOURCE_INVALID,"wall.result-geometry");
    s->wall_response_pending=0;
    return hit;
}

static unsigned dansa_actor_index(RecvxActorSourceState *s,BH_PWORK *actor)
{
    if(actor==&s->player)return 128u;
    const int slot=slot_of(s,actor);
    if(slot<0 || !(actor->flg&1u) || !s->slot_generation[slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"wall.actor-owner");
    return (unsigned)slot;
}

void recvx_actor_source_retire_dansa(RecvxActorSourceState *s)
{
    if(!s)return;
    for(unsigned i=0;i<128u;++i)s->actors[i].dan_ap=NULL;
    s->player.dan_ap=NULL;
    memset(s->dansa_room_generation,0,sizeof(s->dansa_room_generation));
    memset(s->dansa_slot_generation,0,sizeof(s->dansa_slot_generation));
    s->system.dla_n=0;s->wall_response_pending=0;s->wall_frame_prefix=0;
}

void recvx_actor_wall_owner(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    collision_owner();
    if(!s->room_generation || s->system.mwalp!=s->dynamic_wall_storage ||
       s->room.etc_n>65536 || s->system.metc_n>64u ||
       (s->system.metc_n && s->system.metcp!=s->box_misc_storage) ||
       (unsigned)s->room.etc_n!=s->collision->counts[1] ||
       (s->room.etc_n && !s->collision->records[1]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"wall.collision-owner");
}

void recvx_actor_dansa_record(const ATR_WORK *record)
{
    if(!record || !isfinite(record->px) || !isfinite(record->py) || !isfinite(record->pz) ||
       !isfinite(record->w) || !isfinite(record->h) || !isfinite(record->d) ||
       !isfinite(record->px+record->w) || !isfinite(record->pz+record->d))
        stop(RECVX_ACTOR_SOURCE_INVALID,"wall.dansa-geometry");
}

void recvx_actor_dansa_query(int floor,float x,float z)
{
    (void)floor; /* Source accepts the full int floor operand. */
    recvx_actor_wall_owner();
    if(!isfinite(x) || !isfinite(z))stop(RECVX_ACTOR_SOURCE_INVALID,"wall.dansa-query");
}

void recvx_actor_dansa_query_record(const ATR_WORK *record)
{
    if(!record || !isfinite(record->px) || !isfinite(record->pz) ||
       !isfinite(record->w) || !isfinite(record->d) ||
       !isfinite(record->px+record->w) || !isfinite(record->pz+record->d))
        stop(RECVX_ACTOR_SOURCE_INVALID,"wall.dansa-query-geometry");
}

void recvx_actor_dansa_actor(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    (void)dansa_actor_index(s,actor);
    recvx_actor_wall_owner();
    if(!isfinite(actor->px) || !isfinite(actor->pz) || !isfinite(actor->ar) || actor->ar<0 ||
       !isfinite(actor->px+actor->ar) || !isfinite(actor->px-actor->ar) ||
       !isfinite(actor->pz+actor->ar) || !isfinite(actor->pz-actor->ar))
        stop(RECVX_ACTOR_SOURCE_INVALID,"wall.dansa-actor");
}

float recvx_actor_dansa_height(const ATR_WORK *record)
{
    if(!isfinite(record->py))stop(RECVX_ACTOR_SOURCE_INVALID,"wall.dansa-height");
    return record->py;
}

short recvx_actor_wall_push_increment(short count)
{
    if(count==SHRT_MAX)stop(RECVX_ACTOR_SOURCE_INVALID,"wall.push-count");
    return (short)(count+1);
}

short recvx_actor_wall_push_index(int index)
{
    if(index<SHRT_MIN || index>SHRT_MAX)stop(RECVX_ACTOR_SOURCE_INVALID,"wall.push-index");
    return (short)index;
}

static int dansa_record_owned(const RecvxActorSourceState *s,const ATR_WORK *record)
{
    const uintptr_t address=(uintptr_t)record,room=(uintptr_t)s->room.etcp,
        dynamic=(uintptr_t)s->system.metcp;
    const size_t room_bytes=(size_t)s->room.etc_n*sizeof(*record),
        dynamic_bytes=(size_t)s->system.metc_n*sizeof(*record);
    return (room && address>=room && address-room<room_bytes &&
            (address-room)%sizeof(*record)==0) ||
        (dynamic && address>=dynamic && address-dynamic<dynamic_bytes &&
            (address-dynamic)%sizeof(*record)==0);
}

ATR_WORK *recvx_actor_dansa_previous(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned index=dansa_actor_index(s,actor);
    ATR_WORK *record=(ATR_WORK *)actor->dan_ap;
    if(record && (s->dansa_room_generation[index]!=s->room_generation ||
       (index<128u && s->dansa_slot_generation[index]!=s->slot_generation[index]) ||
       !dansa_record_owned(s,record)))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"wall.dansa-previous-owner");
    return record;
}

ATR_WORK *recvx_actor_dansa_publish(BH_PWORK *actor,ATR_WORK *record)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned index=dansa_actor_index(s,actor);
    if(!record || !dansa_record_owned(s,record))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"wall.dansa-publish-owner");
    s->dansa_room_generation[index]=s->room_generation;
    s->dansa_slot_generation[index]=index<128u?s->slot_generation[index]:0;
    return record;
}

ATR_WORK *recvx_actor_dansa_append(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(s->system.mwalp!=s->dynamic_wall_storage || s->system.mwal_n<0 ||
       s->system.mwal_n>=64)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"wall.dansa-capacity");
    return &s->system.mwalp[s->system.mwal_n++];
}

float recvx_actor_wall_sqrt(float value)
{
    const float result=njSqrt(value);
    if(!isfinite(result))stop(RECVX_ACTOR_SOURCE_INVALID,"wall.sqrt");
    return result;
}

int recvx_actor_wall_angle(float x,float z)
{
    const float angle=10430.381f*atan2f(x,z);
    if(!isfinite(angle))stop(RECVX_ACTOR_SOURCE_INVALID,"wall.angle");
    return (int)angle;
}

float recvx_actor_wall_floor(int floor)
{
    if(floor<-2 || floor>28)stop(RECVX_ACTOR_SOURCE_INVALID,"wall.floor-index");
    const float height=recvx_actor_source_active->room.grand[floor+2];
    if(!isfinite(height))stop(RECVX_ACTOR_SOURCE_INVALID,"wall.floor-height");
    return height;
}

void recvx_actor_wall_record(const ATR_WORK *wall)
{
    recvx_actor_dansa_record(wall);
    if(!wall->h && !isfinite(recvx_actor_source_active->room.h))
        stop(RECVX_ACTOR_SOURCE_INVALID,"wall.room-height");
    if(wall->type>7u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"wall.record-type-id");
}

void recvx_actor_wall_distance(NJS_POINT3 *point,NJS_LINE *line,NJS_POINT3 *cross)
{
    const float length=line->vx*line->vx+line->vy*line->vy+line->vz*line->vz;
    if(!isfinite(length) || length<=0 || !isfinite(line->px) || !isfinite(line->py) ||
       !isfinite(line->pz))stop(RECVX_ACTOR_SOURCE_INVALID,"wall.line-geometry");
    /* Source callers discard distance; a roundoff-negative distance radicand
     * does not invalidate the independently calculated projection. */
    (void)njDistanceP2L(point,line,cross);
    if(!isfinite(cross->x) || !isfinite(cross->y) || !isfinite(cross->z))
        stop(RECVX_ACTOR_SOURCE_INVALID,"wall.line-projection");
}

int recvx_actor_collision_box(ATR_WORK *wall,NJS_POINT3 *position,float radius,float height,unsigned mask)
{
    RecvxRoomCollisionRecord record={0};
    memcpy(record.position,&wall->px,12);memcpy(record.extent,&wall->w,12);
    float next[3];int hit;
    if(recvx_player_collision_box(&record,recvx_actor_source_active->room.h,
        (const float *)position,radius,height,mask,next,&hit))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"wall.box-response");
    memcpy(position,next,sizeof(next));
    return hit;
}

int recvx_actor_wall_query_floor(const BH_PWORK *actor)
{
    /* Source DD00's stack query does not establish flr_no. Refuse only if
     * an authored floor-qualified wall actually reads that missing value. */
    RecvxActorSourceState *s=recvx_actor_source_active;
    /* Enemy controllers also query the bound player after pushing/linking it.
     * Only that exact source work has an initialized floor outside the pool;
     * arbitrary stack queries still require their original floor evidence. */
    if(actor!=&s->player && slot_of(s,actor)<0)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"wall.stack-query.floor-evidence");
    return actor->flr_no;
}

void recvx_actor_worm_wall_query(BH_PWORK *parent,BH_PWORK *query)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(slot_of(s,parent)<0 || parent->id!=2u || parent->mode0!=4u || parent->mode2!=0u ||
        !query || query->flg!=0x19u || query->stflg!=0u || query->ar!=20.0f || query->ah!=1.0f)
        stop(RECVX_ACTOR_SOURCE_INVALID,"worm.death.wall-query");
    recvx_actor_source_ground_owner((NJS_POINT3 *)&query->px);
    s->wall_response_pending=1;
    recvx_raw_bhCheckWall(query); /* Synchronous stack value, never a pool actor. */
    s->wall_response_pending=0;s->wall_frame_prefix=1;
}

void bhCheckWall(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    /* Like WallEx, accept the single bound player as well as live enemy work.
     * en19 Move uses this after its circle/oval push, before restoring ah/ar
     * and committing EXP0 stop X/Z. Do not redirect the query to the enemy. */
    if(actor!=&s->player && (slot_of(s,actor)<0 || !(actor->flg&1u)))
        stop(RECVX_ACTOR_SOURCE_INVALID,"enemy.wall.identity");
    recvx_actor_source_ground_owner((NJS_POINT3 *)&actor->px);
    if(!isfinite(actor->ar) || !isfinite(actor->ah) || actor->ar<0 || actor->ah<0) {
        fprintf(stderr,"Native boundary failure: boundary=enemy.wall.dimensions caller=bhCheckWall "
            "room=%d/%d generation=%llu slot=%d id=%u ar=%g ah=%g cah=%g py=%g pitch=%d\n",
            s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,
            slot_of(s,actor),(unsigned)actor->id,actor->ar,actor->ah,actor->cah,actor->py,actor->ax);
        stop(RECVX_ACTOR_SOURCE_INVALID,"enemy.wall.dimensions");
    }
    s->wall_response_pending=1;
    recvx_raw_bhCheckWall(actor);
    s->wall_response_pending=0;s->wall_frame_prefix=1;
}

int bhCheckInnerTriangle(ATR_WORK *wall,NJS_POINT3 *position,float radius,float height)
{
    RecvxRoomCollisionRecord record={0};
    record.type=wall->type;record.id=wall->id;
    memcpy(record.position,&wall->px,12);memcpy(record.extent,&wall->w,12);
    int hit=0;
    if(recvx_player_collision_triangle_contains(&record,recvx_actor_source_active->room.h,
        (float*)position,radius,height,&hit))stop(RECVX_ACTOR_SOURCE_REQUIRED,"triangle predicate required");
    return hit;
}

void bhCheckPlayer(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if((actor->flg&8) && !(actor->stflg&0x40000000) && !(actor->flg2&1) && (actor->flg&0x40) &&
       !(s->player.flg&8) && (!s->player_expansion || s->player.exp0!=(unsigned char*)s->player_expansion))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"player collision expansion owner required");
    recvx_raw_bhCheckPlayer(actor);
}

void bhCheckEnemies(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(s->system.ewk_n>128)stop(RECVX_ACTOR_SOURCE_INVALID,"collision pool range invalid");
    recvx_raw_bhCheckEnemies(actor);
}

void bhEne01_Move(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    (void)zombie_work(actor);
    if(!s->player.mlwP || !s->player.mlwP->owP || actor->type>=16)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie Move player/model owner required");
    recvx_raw_bhEne01_Move(actor);
}
static void zombie_damage_owner(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    (void)zombie_work(actor);
    const int slot=slot_of(s,actor);
    if (!actor->mlwP || !actor->mlwP->owP || !actor->mlwP->objP ||
        actor->mlwP->obj_num!=18u || actor->wpnr_no<0 || actor->wpnr_no>=22 ||
        actor->comb_wep<0 || actor->comb_wep>=22 || actor->djnt_no<0 || actor->djnt_no>=18 ||
        actor->type>=16u)
        stop(RECVX_ACTOR_SOURCE_INVALID,"zombie damage model/index invalid");
    if (actor->exp1 && recvx_actor_source_resolve(s,s->primary_child[slot])!=(BH_PWORK *)actor->exp1)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie damage primary child required");
    if (*(unsigned *)(actor->exp0+0x40)&0x80000000u) {
        BH_PWORK *parent=recvx_actor_source_resolve(s,s->linked_parent[slot]);
        if (!parent || actor->lkwkp!=(unsigned char *)parent)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie damage linked parent required");
        (void)zombie_work(parent);
    }
    for(unsigned axis=0;axis<3;++axis)
        if(!isfinite((&actor->dpx)[axis]) || !isfinite((&actor->dvx)[axis]))
            stop(RECVX_ACTOR_SOURCE_INVALID,"zombie damage vector invalid");
}
/* The original leg counters decide reactions. A grenade may also cross
 * the gate directly, without injecting damage into the combo or HP tables. */
static unsigned impact_percent(void)
{
    unsigned sample;
    do { sample=(unsigned)recvx_actor_source_rand(); } while(sample>=2147483600u);
    return sample%100u;
}

static int grenade_impact(const BH_PWORK *actor)
{
    /* bhEff130 sets at_flg 0x80 only on the lingering fire patch. Its
     * bhCheckFlyAtari writes only range bit 0x40. Direct hits and the
     * initial blast set 0x10/20. bhEne_InitDamage clears all three. */
    return actor->wpnr_no>=14 && actor->wpnr_no<=17 &&
        (actor->wpnr_no!=16 || (actor->comb_flg&0x30u));
}

int recvx_actor_grenade_leg(BH_PWORK *actor)
{
    const int weapon=actor->wpnr_no;
    /* Only a real thigh/shin/foot contact. Enhanced Glock shares damage
     * index 6 with the Magnum and must retain handgun behavior. */
    if(weapon==11 || (weapon==6 && !(recvx_actor_source_active->player.wpnr_no==3 &&
       (recvx_actor_source_active->system.gm_flg&0x10000000u)))) {
        if(actor->total_dam<=0 || actor->djnt_no<2 || actor->djnt_no>7 ||
           *(int *)(actor->exp0+0x88)<0 || *(int *)(actor->exp0+0x8c)<0)return 0;
        return actor->djnt_no<5?3:6;
    }
    if(!grenade_impact(actor) || actor->total_dam<=0 || (weapon==15 && actor->hp<0))return 0;
    const int right=*(int *)(actor->exp0+0x88),left=*(int *)(actor->exp0+0x8c);
    if(right<0 || left<0 || ((weapon==14 || weapon==16) && (right>=50 || left>=50)))return 0;
    static const unsigned chance[]={32,18,26,36};
    if(impact_percent()>=chance[weapon-14])return 0;
    if(actor->djnt_no>=2 && actor->djnt_no<=7)return actor->djnt_no<5?3:6;
    if(left!=right)return left>right?3:6;
    return impact_percent()<50u?3:6;
}

static void zombie_leg_cut(BH_PWORK *actor,unsigned side,unsigned acid)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    RecvxLegCut *leg=&s->wounds[slot_of(s,actor)].legs[side];
    if(leg->active)return;
    const float *knee=actor->mlwP->owP[side?6:3].mtx;
    for(unsigned i=12;i<=14;++i)if(!isfinite(knee[i]))
        stop(RECVX_ACTOR_SOURCE_INVALID,"zombie.leg.knee-position");
    leg->ground[0]=knee[12];leg->ground[2]=knee[14];
    leg->ground[1]=contact_floor(s,actor->py,knee[12],knee[14]);
    const int facing=(int)(((unsigned)actor->ay+(side?0x3200u:0xce00u))&65535u);
    leg->direction[0]=njSin(facing);leg->direction[1]=njCos(facing);
    leg->age=0;leg->active=1;leg->acid=acid;
}

static void zombie_drag_step(RecvxActorSourceState *s,BH_PWORK *actor,RecvxEnemyWounds *wound)
{
    if(!wound->legs[0].active && !wound->legs[1].active)return;
    if(!(actor->flg&1u) || (actor->flg&0x80u) || actor->hp<0 || actor->mode0!=1 ||
       (actor->type!=2 && actor->type!=3)) {
        wound->tracking=0;
        return;
    }
    /* Turning in place swings the leg anchor, but does not drag the body. */
    const float rx=actor->px-wound->last_root[0],rz=actor->pz-wound->last_root[1];
    const float travel2=rx*rx+rz*rz;
    if(wound->tracking && travel2<0.64f)return;
    const float x=actor->px-2.0f*njSin(actor->ay),z=actor->pz-2.0f*njCos(actor->ay);
    const float dx=x-wound->last[0],dz=z-wound->last[2],distance2=dx*dx+dz*dz;
    const float point[3]={x,contact_floor(s,actor->py,x,z)+0.024f,z};
    if(wound->tracking && travel2<=16.0f && distance2>=0.04f && distance2<=16.0f &&
       fabsf(point[1]-wound->last[1])<1.0f) {
        RecvxDragSegment *mark=&s->drag[s->drag_next];
        memcpy(mark->ends[0],wound->last,sizeof(point));
        memcpy(mark->ends[1],point,sizeof(point));
        const float length=sqrtf(distance2);
        mark->side[0]=dz/length;mark->side[1]=-dx/length;
        s->drag_next=(s->drag_next+1u)%RECVX_DRAG_CAPACITY;
        if(s->drag_count<RECVX_DRAG_CAPACITY)++s->drag_count;
    }
    wound->last_root[0]=actor->px;wound->last_root[1]=actor->pz;
    memcpy(wound->last,point,sizeof(point));
    wound->tracking=1;
}

static void zombie_acid_death(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(recvx_actor_zombie_strong(actor))return;
    s->wounds[slot_of(s,actor)].acid_head=1;
    zombie_work(actor)->head_severed=1;
    zombie_leg_cut(actor,0,1);zombie_leg_cut(actor,1,1);
}

void bhEne01_DamageAdd(BH_PWORK *actor)
{
    zombie_damage_owner(actor);
    const int64_t hp=(int64_t)actor->hp-actor->total_dam;
    if(hp<INT_MIN || hp>INT_MAX)
        stop(RECVX_ACTOR_SOURCE_INVALID,"zombie damage HP overflow");
    const unsigned offsets[]={0x78,0x80,0x84,0x7c,0x88,0x8c};
    const unsigned joints[][3]={{11,0,0},{15,16,17},{12,13,14},{1,8,9},{5,6,7},{2,3,4}};
    for(unsigned i=0;i<6;++i) {
        const int value=*(int *)(actor->exp0+offsets[i]);
        if(i && value<0)continue;
        int64_t sum=actor->dam[joints[i][0]];
        /* Source expressions add left to right before accumulating the part.
         * Opposite signed damage must not hide an intermediate overflow. */
        for(unsigned j=1;i && j<3;++j) {
            sum+=actor->dam[joints[i][j]];
            if(sum<INT_MIN || sum>INT_MAX)
                stop(RECVX_ACTOR_SOURCE_INVALID,"zombie part damage overflow");
        }
        if(value+sum<INT_MIN || value+sum>INT_MAX)
            stop(RECVX_ACTOR_SOURCE_INVALID,"zombie part damage overflow");
    }
    const int alive=actor->hp>=0;
    recvx_raw_bhEne01_DamageAdd(actor);
    if(!alive || actor->total_dam<=0 || (actor->flg&0x80u))return;
    RecvxZombieSourceExpansion *fact=zombie_work(actor);
    if(fact->impact_weapon==actor->wpnr_no) {
        fact->damage_weapon=fact->impact_weapon;
        fact->damage_volley=fact->impact_volley;
    }
    const int acid=actor->wpnr_no==15;
    /* The original caller normalizes 6/7/9 to 2/3 after DamageAdd. */
    const int crawling=actor->type==2 || actor->type==3 || actor->type==6 ||
        actor->type==7 || actor->type==9;
    /* Type02 has its own damage controller and never enters Type00. */
    const int critical=(acid || crawling) && !recvx_actor_zombie_strong(actor) &&
        recvx_actor_headshot_test(actor) &&
        actor->mdlver!=31 && actor->mdlver!=42 && actor->type!=4 && actor->type!=5 &&
        actor->mode0==1 && !(*(unsigned *)(actor->exp0+0x40)&0x440000u);
    if(critical) {
        actor->hp=-1;
        if(actor->exp1)((BH_PWORK *)actor->exp1)->hp=actor->hp;
    }
    if(acid && actor->hp<0)zombie_acid_death(actor);
    else if(critical) {
        bhEne01_ExpHeadEffect2(actor,0);
        *(int *)(actor->exp0+0x78)=-1;
    }
}
void bhEne01_DmgCheckType00(BH_PWORK *actor)
{
    zombie_damage_owner(actor);
    const int alive=actor->hp>=0;
    recvx_raw_bhEne01_DmgCheckType00(actor);
    /* Type12 kills on a successful cut even when the subtraction did not. */
    if(alive && actor->hp<0 && actor->wpnr_no==15)zombie_acid_death(actor);
}
void bhEne01_DmgCheckType02(BH_PWORK *actor)
{ zombie_damage_owner(actor);recvx_raw_bhEne01_DmgCheckType02(actor); }
void bhEne01_SetBlood(BH_PWORK *actor,int hp)
{ zombie_damage_owner(actor);recvx_raw_bhEne01_SetBlood(actor,hp); }
int bhEne01_CutLeg(BH_PWORK *actor)
{
    zombie_damage_owner(actor);
    if(actor->wpnr_no==15 && actor->hp<0)return 0;
    const int right=*(int *)(actor->exp0+0x88);
    const int cut=recvx_raw_bhEne01_CutLeg(actor);
    if(cut)zombie_leg_cut(actor,(right>=0 && *(int *)(actor->exp0+0x88)<0)?1u:0u,
        (actor->wpnr_no==15 && actor->type==12)?1u:0u);
    return cut;
}
void bhEne01_ExpHeadEffect2(BH_PWORK *actor,int type)
{
    RecvxZombieSourceExpansion *work=zombie_work(actor);
    if(type!=0 || !parent_joint_owned(recvx_actor_source_active,actor,10) || actor->mlwP->obj_num!=18u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"headshot effect model/type owner required");
    /* Visual event survives allocator exhaustion, just as source HP/part
     * writes do. The original producer still decides particle allocation. */
    work->head_severed=1;
    fprintf(stderr,"Native zombie headshot: room=%d/%d slot=%d room_generation=%llu slot_generation=%llu model=%u weapon=%d test=%d gore=%d\n",
        recvx_actor_source_active->system.stg_no,recvx_actor_source_active->system.rom_no,
        slot_of(recvx_actor_source_active,actor),
        (unsigned long long)recvx_actor_source_active->room_generation,
        (unsigned long long)work->owner_generation,actor->mdlver,actor->wpnr_no,
        handgun_kill_all,head_gore_enabled);
    recvx_raw_bhEne01_ExpHeadEffect2(actor,type);
}
void bhEne01_CutHead(BH_PWORK *actor,int type)
{
    RecvxZombieSourceExpansion *work=zombie_work(actor);
    recvx_raw_bhEne01_CutHead(actor,type);
    work->head_severed=1;
}
int recvx_actor_zombie_strong(BH_PWORK *actor)
{
    return recvx_actor_source_active->system.hard_story &&
        zombie_work(actor)->hard_role==RECVX_ZOMBIE_STRONG;
}

int recvx_actor_zombie_fast_walk(BH_PWORK *actor)
{
    /* Consume exactly the original draw, at the original short-circuit point.
     * The room, animation and single-pursuer gates still belong to MV02. */
    const int roll=recvx_actor_source_rand();
    const RecvxActorSourceState *s=recvx_actor_source_active;
    if(s->system.hard_story) {
        const unsigned role=zombie_work(actor)->hard_role;
        if(role==RECVX_ZOMBIE_STRONG)return roll%20==1;
        if(role==RECVX_ZOMBIE_AGILE) {
            const unsigned stage=(unsigned char)s->system.stg_no;
            const int chance=stage==9u ? 25 : stage>=7u ? 20 : 12;
            return roll%100<chance;
        }
    }
    return roll%10==1;
}

int recvx_actor_headshot_test(BH_PWORK *actor)
{
    /* A source hit rolls once; both zombie eligibility/check reads use the
     * same damage-pass latch. No RNG in the render or damage-check readers. */
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    handgun_test_sync(s);
    return slot>=0 && s->critical_damage[slot] && !(actor->flg&0x80u);
}
/* Mode indices are relative to the selected Move/Damage table. Linked
 * bodies, scripted variants and the worm transition keep their own gates. */
static int regular_zombie(const RecvxActorSourceState *s,const BH_PWORK *a,int slot)
{
    return a->id==1u && a->type<10u && a->mdlver!=21u && a->mdlver!=22u &&
        s->zombie[slot].owner_generation==s->slot_generation[slot] &&
        a->exp0==s->zombie[slot].scalar.bytes && !(*(const unsigned *)(a->exp0+0x40)&0x80000000u);
}

static int crawler_table(const BH_PWORK *a)
{
    return a->type==2u || a->type==3u || a->type==6u || a->type==7u || a->type==9u;
}

/* A combat query only. Die, death order, script flags and effects remain
 * on their original clocks. NG and DG06 can restore negative HP to zero. */
int recvx_actor_terminal(const RecvxActorSourceState *s,const BH_PWORK *a)
{
    if(!s || s->recorded_demo || !a || a->hp>=0 || (a->flg&0x81u)!=1u)return 0;
    const int slot=slot_of(s,a);
    if(slot<0 || !s->slot_generation[slot])return 0;
    if(a->id==4u)
        return s->cerberus[slot].owner_generation==s->slot_generation[slot] &&
            a->exp0==s->cerberus[slot].scalar.bytes &&
            (a->mode0==4u || (a->mode0==3u && a->mode2<=1u));
    if(!regular_zombie(s,a,slot))return 0;
    if(a->mode0==4u)return 1;
    if(a->mode0==1u)return !crawler_table(a) && a->mode2==4u && a->mode3==0u;
    if(a->mode0!=3u)return 0;
    if(crawler_table(a))return a->mode2<=1u;
    switch(a->mode2) {
    case 3: case 4: case 7: case 8: case 10: case 11: case 14: case 15: case 16:
        return 1;
    default:return 0;
    }
}

/* Weapon selection only. Damage, scripts and door persistence keep
 * their original clocks. A negative HP value alone is not final. */
int recvx_actor_aim_dead(const RecvxActorSourceState *s,const BH_PWORK *a)
{
    if(!s || s->recorded_demo || !a)return 0;
    if(!s->classic_auto_aim)return recvx_actor_terminal(s,a);
    if(a->flg&2u)return 1;
    int slot=slot_of(s,a);
    if(slot<0 || !s->slot_generation[slot])return 0;

    /* A bomb and a tentacle damage segment borrow their owner's death.
     * Spider hatchlings and other independently active children do not. */
    const int segment=a->id==29u && a->type==8u;
    if(segment || (a->id==36u && (a->flg&0x80u))) {
        const RecvxActorSourceRef ref=s->linked_parent[slot];
        if(ref.slot>=128u || ref.room_generation!=s->room_generation || !ref.slot_generation ||
           ref.slot_generation!=s->slot_generation[ref.slot])return segment;
        const BH_PWORK *parent=&s->actors[ref.slot];
        if(segment) {
            if(parent->id!=29u || parent->type>3u || !(parent->flg&1u))return 1;
        } else if(parent->id!=1u || !(parent->flg&1u) ||
                  a->lkwkp!=(const unsigned char *)parent)return 0;
        a=parent;
        slot=(int)ref.slot;
        if(a->flg&2u)return 1;
    }
    switch(a->id) {
    case 1:
        if((a->flg&0x81u)!=1u || s->zombie[slot].owner_generation!=s->slot_generation[slot] ||
           a->exp0!=s->zombie[slot].scalar.bytes || (*(const unsigned *)(a->exp0+0x40)&0x80000000u))
            return 0;
        if(a->mode0==4u || recvx_actor_terminal(s,a))return 1;
        /* Both damage tables lead here. These branches finish in Die
         * even when HP is assigned on the last frame (DG05/09). */
        if(a->mode0==3u) {
            const unsigned dg=(unsigned)a->mode2+(crawler_table(a)?10u:0u);
            if((dg==3u && a->mode3==3u) ||
               (dg==4u && a->mode3>=7u && a->mode3<=9u) ||
               ((dg==5u || dg==9u || dg==11u) && a->mode3<=1u) ||
               (dg==10u && a->mode3==2u))return 1;
        }
        if(a->hp>=0 || !regular_zombie(s,a,slot))return 0;
        break;
    case 4:
        return a->mode0==4u || recvx_actor_terminal(s,a);
    case 9: /* DG03..10 enter Die on lethal damage. */
        return a->mode0==4u || (a->hp<0 && a->mode0==3u && a->mode2>=3u && a->mode2<=10u &&
            s->bandersnatch[slot].owner_generation==s->slot_generation[slot] &&
            a->exp0==s->bandersnatch[slot].scalar.bytes);
    case 11:
        return a->mode0==4u || (s->spotter[slot].owner_generation==s->slot_generation[slot] &&
            a->exp0==s->spotter[slot].scalar.bytes && s->spotter[slot].disabled_ticks);
    case 26: /* Anatomist has a separate damage table. */
        return a->mode0==4u || (a->hp<0 && a->mode0==3u &&
            (a->mode2==3u || a->mode2==4u || a->mode2==15u) &&
            s->anatomist_generation[slot]==s->slot_generation[slot] &&
            a->exp0==s->anatomist[slot].bytes);
    case 29: {
        const en29_freework *work=&s->tentacle[slot];
        if(a->type>3u || s->tentacle_generation[slot]!=s->slot_generation[slot] ||
           a->exp0!=(const unsigned char *)work)return 0;
        return a->mode0==TC_PRG_DIE || work->br_mde0==TC_BR0_DIE ||
               (a->hp<0 && work->dmg_lvl>=3);
    }
    /* Die is entry 4 in these tables. EN21 can set HP later, EN24
     * can die by trampling and its mode 6 is a dummy. */
    case 3: case 5: case 6: case 7: case 10: case 18: case 20:
    case 21: case 22: case 24: case 27: case 30:
        return a->mode0==4u;
    default:
        return 0;
    }
    if(a->mode0!=1u && a->mode0!=3u)return 0;
    if(a->mode0==3u && !crawler_table(a) && a->mode2==6u)return 0;
    if(s->zombie[slot].head_severed && *(const int *)(a->exp0+0x78)==-1)return 1;
    if(a->mode0!=1u)return 0;
    /* MV15 enters Die on completion. Ordinary MV04 case 5 sends a
     * negative-HP body into DG03/04. MV14 and the worm keep their gates. */
    if(crawler_table(a))return a->mode2==5u;
    return a->mode2==15u || (a->mode2==4u && a->mode3==5u);
}

unsigned recvx_actor_turn_distance(int yaw,int facing)
{
    const unsigned delta=((unsigned)yaw-(unsigned)facing)&65535u;
    return delta>32768u?65536u-delta:delta;
}

void recvx_actor_weapon_lock(BH_PWORK *primary,BH_PWORK *secondary)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s->classic_auto_aim)return;
    s->aim_primary=reference(s,primary);
    s->aim_secondary=secondary?reference(s,secondary):(RecvxActorSourceRef){0};
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    fprintf(stderr,"Classic weapon lock: room=%d/%d generation=%llu weapon=%d slot=%u epoch=%llu id=%u type=%u "
        "hp=%d mode=%u/%u/%u second=%d yaw=%d\n",s->system.stg_no,s->system.rom_no,
        (unsigned long long)s->room_generation,s->player.wpnr_no,s->aim_primary.slot,
        (unsigned long long)s->aim_primary.slot_generation,(unsigned)primary->id,(unsigned)primary->type,
        primary->hp,(unsigned)primary->mode0,
        (unsigned)primary->mode2,(unsigned)primary->mode3,secondary?slot_of(s,secondary):-1,s->player.ay);
#endif
}

int recvx_actor_lock_yaw(BH_PWORK *player,BH_PWORK *actor,int anchored_yaw)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s->classic_auto_aim || player!=&s->player)return anchored_yaw;
    recvx_actor_weapon_lock(actor,NULL);
    const float dx=0.5f*(actor->watr.c1.x+actor->watr.c2.x)-player->px;
    const float dz=0.5f*(actor->watr.c1.z+actor->watr.c2.z)-player->pz;
    const float distance=sqrtf(dx*dx+dz*dz);
    if(distance==0.0f)return player->ay;
    /* Preserve the source foot pivot unless its projected ray misses the
     * horizontal target radius at contact. Never change the shot itself. */
    const float radius=actor->watr.r;
    if(radius>0.0f && distance<=radius+3.0f) {
        float sine,cosine;
        recvx_player_sincos(anchored_yaw,&sine,&cosine);
        if(dx*sine+dz*cosine>=0.0f || fabsf(dx*cosine-dz*sine)>radius)
            return (int)(10430.381f*atan2f(-dx,-dz));
    }
    return anchored_yaw;
}

static int weapon_lock_lost(RecvxActorSourceState *s,RecvxActorSourceRef ref)
{
    BH_PWORK *a=recvx_actor_source_resolve(s,ref);
    if(!a)return 1;
    if((a->flg&0x20u) && !(a->flg2&0x10u) && !(a->stflg&0x41000000u) &&
       !recvx_actor_aim_dead(s,a))return 0;
    a->stflg&=~0x800u;
    return 1;
}

/* Called after the source entry and before the weapon actions and timed yaw.
 * Only invalidate a current pose. Do not search again while the gun is up. */
static void check_weapon_lock(RecvxActorSourceState *s,unsigned weapon_flags)
{
    BH_PWORK *p=&s->player;
    const int raising=(p->mode2==64u || p->mode2==164u) && p->mode3==0u;
    if(!s->classic_auto_aim || (p->mode2==68u && !(p->flg&0x100000u))) {
        s->aim_primary=s->aim_secondary=(RecvxActorSourceRef){0};
        return;
    }
    if(!s->aim_primary.slot_generation && !s->aim_secondary.slot_generation)return;
    const int lost_main=s->aim_primary.slot_generation && weapon_lock_lost(s,s->aim_primary);
    const int lost_other=s->aim_secondary.slot_generation && weapon_lock_lost(s,s->aim_secondary);
    if(!raising && !lost_main && !lost_other)return;
    PP_WORK *arms=(weapon_flags&0x800u)?recvx_actor_player_pouch_work(s):NULL;
    const int left_main=arms && (arms->mode&8u);
    const int drop_left=left_main?lost_main:lost_other;
    const int drop_right=left_main?lost_other:lost_main;
    const int pending=arms && p->mode2==169u && arms->gun_delay>=0;
    if((p->flg&0x4100000u)==0x100000u) {
        /* During a split turn the body points between two targets.
         * Finish the existing turn toward the surviving arm's original
         * bearing. Never acquire a third target or redirect a queued shot. */
        if(!raising && !pending && arms && s->aim_primary.slot_generation &&
           s->aim_secondary.slot_generation && lost_main!=lost_other) {
            const int offset=drop_left?arms->arm_dr:arms->arm_dl;
            p->ayp=(int)(((unsigned)p->ayp+(unsigned)offset)&65535u);
            arms->arm_dr=arms->arm_dl=0;
        } else {
            p->flg&=~0x100000u;
            p->stflg&=~0x800u;
            p->ayp=p->ay;
            s->player_expansion->yrct=0;
        }
    }
    if(raising) {
        s->aim_primary=s->aim_secondary=(RecvxActorSourceRef){0};
        return;
    }
    if(arms) {
        if(drop_right)arms->arm_dr=arms->arm_ar=0;
        if(lost_main)arms->endPP=arms->LckTbl;
        /* The source still needs the left yaw until gun_delay expires. */
        if(drop_left && pending)return;
        if(drop_left)arms->arm_dl=arms->arm_al=0;
    }
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    fprintf(stderr,"Classic weapon release: room=%d/%d generation=%llu weapon=%d main=%d other=%d ticks=%d\n",
        s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,p->wpnr_no,
        lost_main?(int)s->aim_primary.slot:-1,lost_other?(int)s->aim_secondary.slot:-1,
        s->player_expansion->yrct);
#endif
    if(lost_main)s->aim_primary=(RecvxActorSourceRef){0};
    if(lost_other)s->aim_secondary=(RecvxActorSourceRef){0};
}

static int rising_contact(const RecvxActorSourceState *s,const BH_PWORK *a,int slot)
{
    if(s->recorded_demo || a->wpnr_no==10 || a->wpnr_no==19 || a->hp<0 ||
       (a->flg&0x83u)!=1u || a->mode0!=1u || a->mode2!=4u ||
       !regular_zombie(s,a,slot) || crawler_table(a))return 0;
    return (a->mode3==2u && (a->mtn_no==13u || a->mtn_no==14u ||
            a->mtn_no==52u || a->mtn_no==55u)) || (a->mode3==3u && a->mtn_no==15u);
}

int recvx_actor_aimed_contact(const BH_PWORK *actor)
{
    const RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    return slot>=0 && s->aimed_weapon[slot] && (int)s->aimed_weapon[slot]==actor->wpnr_no+1;
}
void recvx_actor_clear_aimed_contact(const BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot>=0)s->aimed_weapon[slot]=0;
}
static void record_enemy_impact(RecvxActorSourceState *s,int slot,uint8_t weapon,uint8_t volley)
{
    if(s->actors[slot].id==1u) {
        RecvxZombieSourceExpansion *hit=&s->zombie[slot];
        hit->impact_weapon=weapon;
        hit->impact_volley=volley;
    } else if(s->actors[slot].id==4u) {
        RecvxCerberusSourceExpansion *hit=&s->cerberus[slot];
        hit->impact_weapon=weapon;
        hit->impact_volley=volley;
    }
}

static void record_contact(BH_PWORK *actor,int damage,int gun_contact)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0)stop(RECVX_ACTOR_SOURCE_INVALID,"bullet critical actor invalid");
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    if(s->shoulder_aim && s->shoulder_aim->trace) {
        RecvxShoulderTrace *trace=s->shoulder_aim->trace;
        if(trace->weapon && trace->weapon==(unsigned)actor->wpnr_no &&
           trace->frame==s->shoulder_aim->frame) {
            /* Capture the first contact for display, log all piercing contacts. */
            if(!trace->hits++) {
                trace->impact[0]=actor->dpx;
                trace->impact[1]=actor->dpy;
                trace->impact[2]=actor->dpz;
            }
            fprintf(stderr,"Native aim hit: generation=%llu frame=%u weapon=%u contact=%u slot=%d "
                "epoch=%llu id=%u joint=%d position=(%.3f,%.3f,%.3f) base_damage=%d\n",
                (unsigned long long)s->room_generation,trace->frame,trace->weapon,trace->hits,slot,
                (unsigned long long)s->slot_generation[slot],(unsigned)actor->id,(int)actor->djnt_no,
                actor->dpx,actor->dpy,actor->dpz,damage);
        }
    }
#endif
    s->aimed_weapon[slot]=(uint8_t)(damage>0 && (s->shoulder_aim ||
        (gun_contact && rising_contact(s,actor,slot))) ? actor->wpnr_no+1 : 0);
    handgun_test_sync(s);
    if(actor->wpnr_no==13 && (actor->id==17u || actor->id==31u || actor->id==32u))
        steve_rifle_contact(s,actor,slot);
    if(actor->hp<0 || (actor->flg&(2u|0x80u)) || damage<=0)return;
    /* bhCheckGunAtari supplies direct gun contacts. CalcDamage also calls
     * here for knife and initial grenade hits. Bolts require their link. */
    const int w=actor->wpnr_no;
    const int direct=w==2 || w==3 || w==4 || w==8 || w==11 || w==14 || w==15;
    record_enemy_impact(s,slot,(uint8_t)(direct?w:0),0);
    /* Enhanced Glock weapon6 is a real handgun only in this equipped mode. */
    const int enhanced_glock=s->player.wpnr_no==3 && (s->system.gm_flg&0x10000000u);
    const int weapon=(actor->wpnr_no==6 && enhanced_glock)?3:actor->wpnr_no;
    const unsigned limit=handgun_kill_limit(actor->id);
    /* Adult Albinoid and tentacle also count Magnum and Gold Lugers. */
    const int extra_handguns=(actor->id==22u || actor->id==29u) && weapon<=7;
    const int forced=limit && weapon>=3 && (weapon<=5 || extra_handguns);
    if(forced && (actor->id!=2u || (actor->flg&0x400000u)) &&
        s->handgun_kill_pending[slot]<limit)++s->handgun_kill_pending[slot];
    /* Zombie/dog presentation retains its established critical path. Other
     * species only change accepted damage, never borrow their gore. */
    if(actor->id!=1u && actor->id!=4u)return;
    unsigned rate=0;
    /* SetWeapon: Claire9/10 ->4/5; Chris5/131 ->3; M100P142 ->9;
     * opening assault rifle2 ->12. Enhanced Glock shares source weapon3. */
    if(weapon==2)rate=2;
    else if(weapon==4)rate=5;
    else if(weapon==5)rate=10;
    else if(weapon==3)rate=(s->system.gm_flg&0x10000000u)?15u:7u;
    else if(weapon==6)rate=22;
    else if(weapon==7)rate=9;
    else if(weapon==8)rate=4;
    else if(weapon==9 || weapon==10 || weapon==19)rate=8;
    else if(weapon==12)rate=3;
    else if(weapon==14)rate=14;
    else if(weapon==15)rate=18;
    else if(weapon==16)rate=12;
    else if(weapon==17)rate=24;
    if(!forced && (!random_headshots_enabled || !rate))return;
    const unsigned roll=forced?100u:impact_percent();
    if(forced || roll<rate) {
        s->critical_pending[slot]=1;
        fprintf(stderr,"Native bullet critical: boundary=combat.bullet-critical room=%d/%d slot=%d "
            "room_generation=%llu slot_generation=%llu enemy=%u weapon=%d rate=%u roll=%u forced=%d\n",
            s->system.stg_no,s->system.rom_no,slot,(unsigned long long)s->room_generation,
            (unsigned long long)s->slot_generation[slot],actor->id,weapon,rate,roll,forced);
    }
}

void recvx_actor_bullet_critical(BH_PWORK *actor,int damage)
{
    record_contact(actor,damage,1);
}
/* EN01 only. Use the projectile origin and the accepted world hit, not
 * the moving player or the short segment used for this collision step. */
void recvx_actor_normal_bolt_damage(BH_PWORK *actor,int joint,const O_WRK *bolt)
{
    const float dx=actor->dpx-bolt->gpx,dy=actor->dpy-bolt->gpy,dz=actor->dpz-bolt->gpz;
    const float distance2=dx*dx+dy*dy+dz*dz;
    if(!isfinite(distance2) || joint<0 || joint>=64)
        recvx_actor_source_invalid("crossbow.direct-hit.range");
    const unsigned range=distance2<15.0f*15.0f ? 0u : distance2<40.0f*40.0f ? 1u : 2u;
    const short (*table)[22]=range==0u ? EneDamNear : range==1u ? EneDamMid : EneDamFar;
    const int bonus=range==0u ? 6 : range==1u ? 4 : 2;
    const int damage=recvx_actor_gun_damage_row(actor,table)[10]+bonus;
    if(actor->dam[joint]>INT_MAX-damage)recvx_actor_source_invalid("crossbow.damage.overflow");
    actor->dam[joint]+=damage;
    record_contact(actor,damage,0);
    actor->comb_flg|=0x10u<<range;
}

int recvx_actor_handgun_damage(BH_PWORK *actor,int damage)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0)stop(RECVX_ACTOR_SOURCE_INVALID,"handgun damage actor invalid");
    handgun_test_sync(s);
    const unsigned hits=s->handgun_kill_pending[slot];
    s->handgun_kill_pending[slot]=0;
    const unsigned limit=handgun_kill_limit(actor->id);
    if(!limit || !hits || damage<=0 || actor->hp<0 || (actor->flg&(2u|0x80u)) ||
       (actor->id==2u && !(actor->flg&0x400000u)))return damage;
    const unsigned count=s->handgun_kill_hits[slot]+hits;
    s->handgun_kill_hits[slot]=(uint8_t)(count>=limit?limit:count);
    if(actor->id==19u && actor->type==2u) {
        /* Preserve the separate type2 policy. The plane type1 uses the
         * normal hp<0 threshold below: Br01 publishes cargo readiness from
         * that predicate; hp==0 leaves the authored escape branch locked. */
        if(count>=limit || damage>actor->hp) damage=actor->hp;
    } else if(actor->id!=17u && count>=limit && damage<=actor->hp) {
        if(actor->hp==INT_MAX)stop(RECVX_ACTOR_SOURCE_INVALID,"handgun lethal damage overflow");
        damage=actor->hp+1; /* Authored source death uses hp<0. */
    }
    fprintf(stderr,"Native handgun kills: boundary=combat.handgun-kills enemy=%u slot=%d "
        "room_generation=%llu slot_generation=%llu hits=%u limit=%u hp=%d damage=%d global=%d type=%u cargo_threshold_damage=%u\n",
        actor->id,slot,(unsigned long long)s->room_generation,(unsigned long long)s->slot_generation[slot],
        (unsigned)s->handgun_kill_hits[slot],limit,actor->hp,damage,handgun_kill_all,
        (unsigned)actor->type,(unsigned)(actor->id==19u && actor->type==1u && damage>actor->hp));
    return damage;
}
int recvx_actor_adult_albinoid_handgun_damage(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=22u)
        stop(RECVX_ACTOR_SOURCE_INVALID,"albinoid22.handgun-damage-actor");
    handgun_test_sync(s);
    const int handgun_hit=s->handgun_kill_pending[slot]!=0;
    actor->total_dam=recvx_actor_handgun_damage(actor,actor->total_dam);
    return handgun_hit && actor->hp>=0 && actor->total_dam>actor->hp;
}
unsigned recvx_actor_tentacle_take_handgun_hit(BH_PWORK *proxy)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,proxy);
    if(slot<0 || proxy->id!=29u || proxy->type!=8u || !s->slot_generation[slot])
        stop(RECVX_ACTOR_SOURCE_INVALID,"tentacle.handgun-proxy-owner");
    handgun_test_sync(s);
    const unsigned hit=s->handgun_kill_pending[slot];
    s->handgun_kill_pending[slot]=0;
    return hit;
}
void recvx_actor_tentacle_import_handgun_hit(BH_PWORK *actor,unsigned hit)
{
    (void)tentacle_work(actor);
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    s->handgun_kill_pending[slot]=(uint8_t)hit;
}
void recvx_actor_effect_link_actor(int index,BH_PWORK *actor)
{
    if(index<0 || index>=512 || slot_of(recvx_actor_source_active,actor)<0)
        stop(RECVX_ACTOR_SOURCE_INVALID,"effect actor link index invalid");
    recvx_actor_source_active->effect_parent[index]=reference(recvx_actor_source_active,actor);
}
/* bhEff_Sub369 shares its animation, but each emitter owns a different atlas. */
int recvx_actor_smoke_texture(unsigned actor_id, unsigned type)
{
    if (actor_id == 9u && type == 1u) return 10;
    if (actor_id == 17u && type <= 1u) return 7;
    return -1;
}

void recvx_actor_effect_texture_actor(int index,BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(index<0 || index>=512 || slot_of(s,actor)<0 || !actor->mlwP)
        stop(RECVX_ACTOR_SOURCE_INVALID,"effect actor texture index invalid");
    for(unsigned slot=0;slot<s->system.ewk_n;++slot)
        for(unsigned model=0;model<16u;++model)if(actor->mlwP==&s->actors[slot].mdl[model]) {
            s->effect_texture_actor[index]=reference(s,&s->actors[slot]);
            s->effect_texture_model[index]=(uint8_t)model;
            return;
        }
    stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect actor texture model owner required");
}
void recvx_actor_effect_texture_copy(int index,O_WRK *parent)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const uintptr_t p=(uintptr_t)parent,b=(uintptr_t)s->effects;
    if(index<0 || index>=512 || p<b || p-b>=sizeof(s->effects) || (p-b)%sizeof(*parent))
        stop(RECVX_ACTOR_SOURCE_INVALID,"effect texture inheritance index invalid");
    s->effect_texture_actor[index]=s->effect_texture_actor[(p-b)/sizeof(*parent)];
    s->effect_texture_model[index]=s->effect_texture_model[(p-b)/sizeof(*parent)];
}
void recvx_actor_zombie_acid_record(int index, BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(index<0 || index>=512 || slot<0 || !(actor->flg&1u) || actor->id!=1u ||
       !s->slot_generation[slot] || !s->effect_epoch[index] ||
       s->effects[index].id!=350u || (s->effects[index].flg&0x80u) ||
       s->effects[index].lkwkp!=(unsigned char *)actor ||
       !actor->mlwP || !s->effects[index].txp[0] ||
       s->effects[index].txp[0]!=actor->mlwP->texP)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie.acid.emitter-allocation");
    /* Sound remembers the emitter; the unlinked projectile stays in world
     * space. The texture donor can be a different model descriptor owner. */
    recvx_actor_effect_link_actor(index,actor);
    recvx_actor_effect_texture_actor(index,actor);
}

void recvx_actor_zombie_acid_sound(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int index=effect_workspace_slot(s,(const unsigned char *)effect);
    if(index<0 || effect->id!=350u)
        stop(RECVX_ACTOR_SOURCE_INVALID,"zombie.acid.sound-effect");
    const RecvxActorSourceRef ref=s->effect_parent[index];
    if(ref.room_generation!=s->room_generation || ref.slot>=128u ||
       !ref.slot_generation || ref.slot_generation!=s->slot_generation[ref.slot] ||
       effect->lkwkp!=(unsigned char *)&s->actors[ref.slot] || s->actors[ref.slot].id!=1u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie.acid.sound-emitter-generation");
    /* Original bhEne01_SePlay uses the retained SYS.enow and actor position.
     * Sound 8961 does not consult the zombie expansion variant. */
    bhEne01_SePlay(&s->actors[ref.slot],(NJS_POINT3 *)&effect->px,8961);
}

void recvx_actor_zombie_acid_hit_parts(NJS_POINT3 *position)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    BH_PWORK *player=&s->player;
    if(!(player->flg&1u) || !parent_joint_owned(s,player,2) || player->mlwP->obj_num>256u ||
       !parent_joint_owned(s,player,(int)player->mlwP->obj_num-1))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie.acid.player-hit-model");
    bhEne_HitCheckParts(player,position);
}

void bhEne01_CollCheckPush(BH_PWORK *actor, BH_PWORK *first)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    if(actor->id==26u)(void)anatomist_work(actor);
    else (void)zombie_work(actor);
    if (first != s->actors || s->system.ewk_n > 128u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "zombie push pool owner required");
    for (unsigned i = 0; i < s->system.ewk_n; ++i) {
        BH_PWORK *target = &s->actors[i];
        if ((target->id == 1 || target->id == 26) && (target->flg & 1u) && target->exp0)
            {
                if(target->id==26u)(void)anatomist_work(target);
                else (void)zombie_work(target);
            }
    }
    if (actor->exp1) {
        const int child = slot_of(s, (BH_PWORK *)actor->exp1);
        if (child < 0 || recvx_actor_source_resolve(s, s->primary_child[slot_of(s, actor)]) !=
            (BH_PWORK *)actor->exp1)
            stop(RECVX_ACTOR_SOURCE_REQUIRED, "zombie push child owner required");
    }
    recvx_raw_bhEne01_CollCheckPush(actor, first);
}
void bhEne01_LinkFireEffect(BH_PWORK *actor, int type)
{
    (void)zombie_work(actor);
    if (type < 0 || type >= 12 || !actor->mlwP || !actor->mlwP->owP ||
        actor->mlwP->obj_num < 16u)
        stop(RECVX_ACTOR_SOURCE_INVALID, "linked fire actor/type/node invalid");
    /* The adapted source checks the water hit before using its height.
     * Each linked fire then gets that height for bhEff_Sub352. */
    recvx_raw_bhEne01_LinkFireEffect(actor, type);
}

int bhSetEffectTb(EF_WORK *request, NJS_POINT3 *offset, unsigned char *parent, int node)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    if (!request || request->id >= 450u)
        stop(RECVX_ACTOR_SOURCE_INVALID, "source effect request invalid");
    int result;
    EF_WORK aimed_projectile;
    NJS_POINT3 aimed_velocity;
    if(s->shoulder_aim && request->id==130u && offset && !parent && !node &&
       ((s->player.wpnr_no>=14 && s->player.wpnr_no<=18) ||
        (s->player.wpnr_no==20 && request->type==6u))) {
        // Keep the four slower satellite grenades on their source spread.
        const float speed2=offset->x*offset->x+offset->y*offset->y+offset->z*offset->z;
        if(speed2>3.9f) {
            aimed_projectile=*request;aimed_velocity=*offset;
            shoulder_projectile(s,&aimed_projectile,&aimed_velocity);
            request=&aimed_projectile;offset=&aimed_velocity;
        }
    }
    if(request->id==364u) {
        const int slot=s->dispatch_slot;
        if(request!=&s->system.ef || request->flg!=1u ||
           request->mdlver!=1u || offset || parent || node || slot<0 || slot>=128 ||
           !((s->actors[slot].id==22u && request->type==1u) ||
             (s->actors[slot].id==17u && request->type==0u)) || !s->slot_generation[slot])
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect364.request-owner");
    }
    if (request->id == 369u) {
        const int slot = s->dispatch_slot;
        if (request != &s->system.ef || request->flg != 1u || request->mdlver != 0u ||
            parent || offset || node || slot < 0 || slot >= 128 || !s->slot_generation[slot] ||
            recvx_actor_smoke_texture(s->actors[slot].id, request->type) < 0)
            stop(RECVX_ACTOR_SOURCE_REQUIRED, "actor.smoke-emitter");
    }
    if(request->id==269u && (request!=&s->system.ef || !s->spider_prefix_failed ||
       request->type!=1u || request->flg!=1u || offset || parent || node))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.final.fire-request");
    if(request->id==267u && (request!=&s->system.ef || request->type>1u ||
       request->flg!=1u || parent || offset || node || s->dispatch_slot<0 || s->dispatch_slot>=128 ||
       s->actors[s->dispatch_slot].id!=30u || !s->slot_generation[s->dispatch_slot]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.final.fluid-emitter");
    if(request->id==256u) {
        if(request->type>6u)stop(RECVX_ACTOR_SOURCE_INVALID,"effect256.type-range");
        const int slot=s->dispatch_slot;
        const unsigned id=slot>=0 && slot<128?s->actors[slot].id:UINT_MAX;
        if(!((id==3u && (request->type==1u || request->type==5u)) ||
             (id==12u && request->type==3u) || (id==14u && (request->type==4u || request->type==6u)) || (id==23u && request->type==2u)))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect256.original-caller-or-type");
        if(parent || offset || node)stop(RECVX_ACTOR_SOURCE_INVALID,"spider.acid.request-shape");
    }
    if(request->id==301u) {
        if(parent || offset || node)stop(RECVX_ACTOR_SOURCE_REQUIRED,"bloodstain301.linked-caller");
        if(s->dispatch_slot<0 || s->dispatch_slot>=128 ||
           (s->actors[s->dispatch_slot].id!=2u && s->actors[s->dispatch_slot].id!=3u && s->actors[s->dispatch_slot].id!=6u &&
            s->actors[s->dispatch_slot].id!=23u && s->actors[s->dispatch_slot].id!=13u && s->actors[s->dispatch_slot].id!=30u &&
            !(s->actors[s->dispatch_slot].id==29u && request->type==6u && request->mdlver==2u &&
              request->flg==1u) && s->actors[s->dispatch_slot].id!=18u))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"bloodstain301.request-caller-family");
    }
    if(request->id==250u) {
        if(parent || offset || node)stop(RECVX_ACTOR_SOURCE_REQUIRED,"mince.linked-caller-not-adopted");
        if(s->dispatch_slot<0 || s->dispatch_slot>=128 ||
           (s->actors[s->dispatch_slot].id!=3u && s->actors[s->dispatch_slot].id!=6u &&
            s->actors[s->dispatch_slot].id!=7u && s->actors[s->dispatch_slot].id!=23u && s->actors[s->dispatch_slot].id!=30u &&
            !(s->core53_prefix_failed && s->actors[s->dispatch_slot].id==15u && request->type==2u)))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"mince.original-caller-family");
    }
    if (request->id == 259u && (parent || offset || node || request->type > 1u ||
        s->dispatch_slot < 0 || s->dispatch_slot >= 128 ||
        s->actors[s->dispatch_slot].id != 5u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "hunter.blood.emitter-owner");
    if(request->id==260u && (request->type>1u || parent || offset || node ||
       s->dispatch_slot<0 || s->dispatch_slot>=128 || s->actors[s->dispatch_slot].id!=6u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.rinpun.request-owner");
    if(request->id==397u) {
        const int slot=s->dispatch_slot;
        const int boss_call=slot>=0 && slot<128 && s->actors[slot].id==15u;
        if(request!=&s->system.ef || request->flg!=1u || request->type>4u)
            stop(RECVX_ACTOR_SOURCE_INVALID,"nosferatu.poison.request-shape");
        if(request->type<=1u) {
            if(!boss_call || parent!=(unsigned char *)&s->actors[slot] || !offset ||
               node!=s->actors[slot].djnt_no || !parent_joint_owned(s,&s->actors[slot],node))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"nosferatu.poison.hit-joint-owner");
            if(!isfinite(offset->x) || !isfinite(offset->y) || !isfinite(offset->z))
                stop(RECVX_ACTOR_SOURCE_INVALID,"nosferatu.poison.hit-offset");
        } else {
            if(parent || offset || node)
                stop(RECVX_ACTOR_SOURCE_INVALID,"nosferatu.poison.request-shape");
            if(!(request->type==4u ? boss_call : slot<0 && s->nosferatu_prefix_failed))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"nosferatu.poison.request-caller");
        }
    }
    if(request->id==203u) {
        if(parent || offset || node || (request->type!=1u && request->type!=2u))
            stop(RECVX_ACTOR_SOURCE_INVALID,"effect.jet.child-request");
        const float values[6]={request->px,request->py,request->pz,request->sx,request->sy,request->sz};
        for(unsigned i=0;i<6u;++i)if(!isfinite(values[i]))
            stop(RECVX_ACTOR_SOURCE_INVALID,"effect.jet.child-nonfinite");
    }
    const int linked_reload = s->effect_pool &&
        (request->id == 7u || (request->id == 0u && request->type == 10u));
    if (linked_reload) {
        if (request != &s->system.ef || parent != (unsigned char *)&s->player ||
            !offset || node != 9 || !s->player_weapon_effect ||
            s->effect_pool != s->player_weapon_effects)
            recvx_actor_source_require("effect.reload.request-owner");
        if (!isfinite(offset->x) || !isfinite(offset->y) || !isfinite(offset->z))
            stop(RECVX_ACTOR_SOURCE_INVALID, "effect.reload.offset");
    }
    /* The original water impact emits ID15 before the ID11 side splashes.
     * Both controllers run on the existing weapon-effect work. */
    const int water_impact=request->id==15u && request->type==2u;
    const int grenade_smoke=request->id==2u && ((request->type==7u && request->mdlver==4u) ||
        (request->type==8u && request->mdlver==3u));
    const int launcher_impact=request->id==23u && request->mdlver==1u &&
        ((request->type==2u && request->flr_no==0) ||
         (request->type==0u && request->flr_no==1));
    const int ceiling_dust=request->id==2u && request->type==3u && !request->mdlver &&
        request->flg==0x100001u && !request->flr_no && !parent && !node && !offset;
    if(linked_reload || water_impact || grenade_smoke || ceiling_dust || launcher_impact ||
       (s->player_weapon_effect && request->id==11u)) {
        if((!linked_reload && (parent || node<0 || node>2)) || !s->player_weapon_effect ||
           (water_impact && (offset || node || request->mdlver!=0u)) ||
           (launcher_impact && (offset || node || request->flg!=1u)))
            recvx_actor_source_require("player.firearm.impact-effect-owner");
        RecvxEffectSpawn spawn={0};spawn.flags=request->flg;spawn.id=request->id;
        spawn.type=request->type;spawn.floor=request->flr_no;spawn.model_version=request->mdlver;
        memcpy(spawn.position,&request->px,12);memcpy(spawn.scale,&request->sx,12);
        spawn.angle_x=request->ax;spawn.angle_y=request->ay;
        if(recvx_actor_source_effect_pool_sync(s))recvx_actor_source_require("effect.pool.weapon-impact");
        result=s->player_weapon_effect(s->player_weapon_context,&spawn,(const float *)offset,node);
        if(result >= RECVX_EFFECT_INSTANCE_CAPACITY)
            stop(RECVX_ACTOR_SOURCE_INVALID,"weapon effect allocation index invalid");
        if(result < -1)recvx_actor_source_require(linked_reload ? "effect.reload.allocation" :
            "player.firearm.impact-effect");
        return result;
    } else if (request->id == 352u && s->effect_allocate) {
        result = s->effect_allocate(s->service_context, request, offset, parent, node);
        if (result < -1) stop(RECVX_ACTOR_SOURCE_REQUIRED, "linked fire native allocation required");
    } else result = recvx_raw_bhSetEffectTb(request, offset, parent, node);
    if (result >= 512) stop(RECVX_ACTOR_SOURCE_INVALID,"source effect allocation index invalid");
    if (result >= 0 && parent && request->id!=136u)
        s->effect_parent[result] = effect_parent_reference(s,(BH_PWORK *)parent);
    if(result>=0 && request->id==369u)
        recvx_actor_effect_texture_actor(result,&s->actors[s->dispatch_slot]);
    if (result >= 0 && request->id == 136u) {
        const unsigned emitter=request->type;
        if(emitter>=512u || s->effects[emitter].id!=135u || !s->effect_epoch[emitter])
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.afterimage.allocation-parent");
        if(!parent || parent!=s->effects[emitter].lkwkp)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.afterimage.child-parent");
        s->effect_parent[result]=s->effect_parent[emitter];
        s->effect_effect_parent[result]=(RecvxActorSourceRef){
            s->room_generation,s->effect_epoch[emitter],emitter};
    }
    if (result >= 0 && request->id == 259u)
        recvx_actor_effect_texture_actor(result, &s->actors[s->dispatch_slot]);
    return result;
}
/* Move/Nage/Damage/Die family leaves: route, sound, effect, damage and skin
 * services remain explicit REQUIRED boundaries; the dispatch spine above them
 * is now original source. */
int bhCheckFloorNum(float py)
{
    if(!isfinite(py))stop(RECVX_ACTOR_SOURCE_INVALID,"floor query height invalid");
    return recvx_raw_bhCheckFloorNum(py);
}
void recvx_actor_water_floor(const ATR_WORK *floor)
{
    /* Called at the original matching-record read, before any output write.
     * Negative extents retain the source no-hit comparisons. */
    if (!isfinite(floor->px) || !isfinite(floor->py) || !isfinite(floor->pz) ||
        !isfinite(floor->w) || !isfinite(floor->h) || !isfinite(floor->d) ||
        !isfinite(floor->py + floor->h))
        stop(RECVX_ACTOR_SOURCE_INVALID,"water.floor.nonfinite");
}

ATR_WORK *bhCheckL2Water(NJS_LINE *l,NJS_POINT3 *p)
{
    const RecvxActorSourceState *s = recvx_actor_source_active;
    if (!l || !p || !isfinite(l->px) || !isfinite(l->py) || !isfinite(l->pz) ||
        !isfinite(l->vx) || !isfinite(l->vy) || !isfinite(l->vz) ||
        !isfinite(l->vx*l->vx + l->vy*l->vy + l->vz*l->vz))
        stop(RECVX_ACTOR_SOURCE_INVALID,"water.line.invalid");
    if (s->room.flr_n < 0 || s->room.flr_n > 65536 || s->system.mflr_n > 64u ||
        (s->room.flr_n && !s->room.flrp) || (s->system.mflr_n && !s->system.mflrp))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"water.floor.owner-required");
    return recvx_raw_bhCheckL2Water(l,p);
}

void recvx_actor_water_position_required(NJS_LINE *line,NJS_POINT3 *position)
{
    if (!bhCheckL2Water(line,position))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"water.position.hit-required");
}
int bhGetFrameNum(unsigned int fo,unsigned int fn,int now)
{
    int32_t result;
    if (recvx_player_frame_remap(fo, fn, now, &result))
        stop(RECVX_ACTOR_SOURCE_INVALID, "bhGetFrameNum invalid motion frame range");
    return result;
}
/* The source DG14 initial search has no established terminating owner.
 * Preserve refusal at its original query, after the accepted source prefix. */
float recvx_actor_source_ground_search_required(NJS_POINT3 *position)
{
    (void)position;
    recvx_actor_source_require("enemy.ground-search.termination-required");
}
void recvx_actor_source_ground_owner(const NJS_POINT3 *p)
{
    const RecvxActorSourceState *s=recvx_actor_source_active;
    if(s->wall_response_pending)stop(RECVX_ACTOR_SOURCE_REQUIRED,"wall.incomplete-source-prefix");
    if(!p || !isfinite(p->x) || !isfinite(p->y) || !isfinite(p->z))
        stop(RECVX_ACTOR_SOURCE_INVALID,"ground query position invalid");
    if(s->room.wal_n<0 || s->room.wal_n>65536 || s->system.mwal_n<0 || s->system.mwal_n>64)
        stop(RECVX_ACTOR_SOURCE_INVALID,"ground wall count invalid");
    if(!s->room_generation || !s->collision ||
       (unsigned)s->room.wal_n!=s->collision->counts[0] ||
       (s->room.wal_n && (!s->room.walp || !s->collision->records[0])))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"ground room wall owner required");
    if(s->system.mwalp!=s->dynamic_wall_storage)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"ground dynamic wall owner required");
}

void recvx_actor_source_ground_wall(const ATR_WORK *wall)
{
    /* Other source types are deliberately ignored by the query. */
    if(wall->type!=0 && wall->type!=2 && wall->type!=4 && wall->type!=6 && wall->type!=7)
        return;
    if(!isfinite(wall->px) || !isfinite(wall->py) || !isfinite(wall->pz) ||
       !isfinite(wall->w) || !isfinite(wall->h) || !isfinite(wall->d) ||
       (!wall->h && !isfinite(recvx_actor_source_active->room.h)))
        stop(RECVX_ACTOR_SOURCE_INVALID,"ground wall geometry invalid");
}

ATR_WORK *bhCheckWallRefAngle(NJS_POINT3 *p,unsigned flags,float radius,float height,int *angle)
{
    recvx_actor_source_ground_owner(p);
    if(!angle || *angle< -INT_MAX/4 || *angle>INT_MAX/4 || !isfinite(radius) || !isfinite(height) || radius<0 || height<0)
        stop(RECVX_ACTOR_SOURCE_INVALID,"wall.reflect.operands");
    RecvxActorSourceState *s=recvx_actor_source_active;
    for(int i=0;i<s->room.wal_n+s->system.mwal_n;++i) {
        const ATR_WORK *wall=i<s->room.wal_n?&s->room.walp[i]:&s->system.mwalp[i-s->room.wal_n];
        if(!(wall->flg&1u))continue;
        recvx_actor_source_ground_wall(wall);
        if(((wall->type>=4 && wall->type<=6) && wall->id>3) ||
            (wall->type==6 && (!wall->w || !wall->d)))
            stop(RECVX_ACTOR_SOURCE_INVALID,"wall.reflect.slope");
    }
    return recvx_raw_bhCheckWallRefAngle(p,flags,radius,height,angle);
}

float bhGetGroundPosition(NJS_POINT3 *p)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const float result=recvx_raw_bhGetGroundPosition(p);
    if(!isfinite(result))stop(RECVX_ACTOR_SOURCE_INVALID,"ground query result invalid");
    if(s->system.htp) {
        const uintptr_t address=(uintptr_t)s->system.htp;
        const uintptr_t room=(uintptr_t)s->room.walp;
        const uintptr_t dynamic=(uintptr_t)s->dynamic_wall_storage;
        const size_t room_bytes=(size_t)s->room.wal_n*sizeof(ATR_WORK);
        const size_t dynamic_bytes=(size_t)s->system.mwal_n*sizeof(ATR_WORK);
        const int in_room=room && address>=room && address-room<room_bytes &&
            (address-room)%sizeof(ATR_WORK)==0;
        const int in_dynamic=dynamic_bytes && address>=dynamic &&
            address-dynamic<dynamic_bytes && (address-dynamic)%sizeof(ATR_WORK)==0;
        if(!in_room && !in_dynamic)
            stop(RECVX_ACTOR_SOURCE_INVALID,"ground selected wall owner invalid");
    }
    return result;
}
void bhGetHitCollisionNormal(NJS_POINT3 *n)
{ if(!n)stop(RECVX_ACTOR_SOURCE_INVALID,"collision normal output invalid");recvx_raw_bhGetHitCollisionNormal(n); }
int bhSetBloodPoolLnk(BH_PWORK *a,NJS_POINT3 *p,int ay,BP_WORK *t,int b)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if (!p || !t || (a && (effect_parent_resolve(s,effect_parent_reference(s,a))!=a)))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"blood pool position/table/parent owner required");
    if (b<0 || b>1 || !isfinite(p->x) || !isfinite(p->y) || !isfinite(p->z) ||
        !isfinite(t->off_pos.x) || !isfinite(t->off_pos.y) || !isfinite(t->off_pos.z) ||
        !isfinite(t->srd_pos) || !isfinite(t->bld_spd) ||
        !isfinite(t->srd_pos*t->bld_spd) || s->system.bl_ct>511u)
        stop(RECVX_ACTOR_SOURCE_INVALID,"blood pool parameters invalid");
    for (unsigned n=0;n<5;++n)
        if (!isfinite(t->srt_spd[n]) || t->srt_dir[n]<0 || t->srt_dir[n]>=16)
            stop(RECVX_ACTOR_SOURCE_INVALID,"blood pool spread table invalid");
    unsigned char occupied[512];
    for (unsigned i=0;i<512;++i) occupied[i]=(s->effects[i].flg&3u)!=0;
    const int result=recvx_raw_bhSetBloodPoolLnk(a,p,(int)((unsigned)ay&65535u),t,b);
    if (result) for (unsigned i=0;i<512;++i)
        if (!occupied[i] && (s->effects[i].flg&1u) && s->effects[i].id==300u)
            s->effect_parent[i]=a?effect_parent_reference(s,a):(RecvxActorSourceRef){0};
    return result;
}
O_WRK *bhSetEffParticle(BH_PWORK *a,int l,NJS_POINT3 *o,NJS_POINT3 *d,unsigned int c,int t)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    if (t < 0 || t >= 19)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "particle type renderer required");
    if (!d || (!a && !o) || (a && (effect_parent_resolve(s,effect_parent_reference(s,a))!=a || !a->mlwP ||
            !a->mlwP->owP || l < 0 || (unsigned)l >= a->mlwP->obj_num)))
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "particle parent/node required");
    const float length = d->x*d->x + d->y*d->y + d->z*d->z;
    if (!isfinite(length) || length <= 0 || (o &&
        (!isfinite(o->x) || !isfinite(o->y) || !isfinite(o->z))))
        stop(RECVX_ACTOR_SOURCE_INVALID, "particle vector invalid");
    unsigned char occupied[512];
    for (unsigned i = 0; i < 512; ++i) occupied[i] = (s->effects[i].flg & 3u) != 0;
    O_WRK *result = recvx_raw_bhSetEffParticle(a, l, o, d, c, t);
    for (unsigned i = 0; i < 512; ++i)
        if (!occupied[i] && (s->effects[i].flg & 1u) && s->effects[i].id == 302u)
            s->effect_parent[i] = a ? effect_parent_reference(s, a) : (RecvxActorSourceRef){0};
    return result;
}
int recvx_actor_source_event_blood_set(RecvxActorSourceState *s, BH_PWORK *actor,
    unsigned char type, NJS_POINT3 *offset, short angle)
{
    if(!s || !s->room_generation || !actor || !offset || slot_of(s,actor)<0)
        return RECVX_ACTOR_SOURCE_INVALID;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape))bhEne_SetBlood2(actor,type,offset,angle);
    return leave(s);
}
int recvx_actor_source_event_shadow(RecvxActorSourceState *s, RecvxActorSourceRef parent,
    float x, float y, float z)
{
    if(!s || !s->room_generation || parent.room_generation!=s->room_generation ||
       parent.slot>=128u || !parent.slot_generation ||
       parent.slot_generation!=s->slot_generation[parent.slot] ||
       !isfinite(x) || !isfinite(y) || !isfinite(z))return RECVX_ACTOR_SOURCE_INVALID;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        /* Shared wrapper defers model consumption for every type1 caller. */
        (void)bhSetShadow(NULL,(unsigned char *)&s->actors[parent.slot],1,x,y,z);
    }
    return leave(s);
}

/* Bounded original queue write. Epoch labels this actual enqueue, including
 * prefixes preserved when a later effect controller refuses. */
void recvx_actor_shadow_enqueue(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const uintptr_t at=(uintptr_t)effect,base=(uintptr_t)s->effects;
    if(at<base || at-base>=sizeof(s->effects) || (at-base)%sizeof(*effect))
        stop(RECVX_ACTOR_SOURCE_INVALID,"shadow.queue.effect-owner");
    const unsigned slot=(unsigned)((at-base)/sizeof(*effect));
    const unsigned q=s->system.ef_mdfn;
    if(q>=512u)stop(RECVX_ACTOR_SOURCE_INVALID,"shadow.queue.capacity");
    s->system.ef_mdf[q]=effect;
    s->modifier_epoch[q]=s->effect_epoch[slot];
    s->system.ef_mdfn=q+1u;
}

int recvx_actor_source_event_blood_pool(RecvxActorSourceState *s,const unsigned char **cursor)
{
    if(!s || !s->room_generation || !cursor || !*cursor)return RECVX_ACTOR_SOURCE_INVALID;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape))(void)recvx_raw_bhEffBloodPoolSet2(cursor);
    return leave(s);
}
int recvx_actor_source_event_particle_ex(RecvxActorSourceState *s, unsigned weapon,
    const float position[3], const float direction[3], uint32_t source_color, uint32_t destination_color)
{
    const int type=recvx_actor_weapon_hit_effect(weapon);
    if(!s || !s->room_generation || !position || !direction || type<0 || type>=19)
        return RECVX_ACTOR_SOURCE_INVALID;
    const float length=direction[0]*direction[0]+direction[1]*direction[1]+direction[2]*direction[2];
    if(!isfinite(length) || length<=0)return RECVX_ACTOR_SOURCE_INVALID;
    for(unsigned a=0;a<3;++a)if(!isfinite(position[a]))return RECVX_ACTOR_SOURCE_INVALID;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        NJS_POINT3 p={position[0],position[1],position[2]};
        NJS_POINT3 d={direction[0],direction[1],direction[2]};
        /* bhCyodanSetEx ignores NULL allocation result. The original Mk2
         * allocator preserves completed particles and cleans its failed trio. */
        unsigned char occupied[512];
        for(unsigned i=0;i<512;++i)occupied[i]=(s->effects[i].flg&3u)!=0;
        (void)recvx_raw_bhSetEffParticleMk2(NULL,0,&p,&d,source_color,destination_color,type);
        for(unsigned i=0;i<512;++i)
            if(!occupied[i] && (s->effects[i].flg&1u) && s->effects[i].id==302u)
                s->effect_parent[i]=(RecvxActorSourceRef){0};
    }
    return leave(s);
}

int recvx_actor_source_event_particle(RecvxActorSourceState *s, unsigned weapon,
    const float position[3], const float direction[3], uint32_t color)
{
    const int type=recvx_actor_weapon_hit_effect(weapon);
    if(!s || !s->room_generation || !position || !direction || type<0)
        return RECVX_ACTOR_SOURCE_INVALID;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        NJS_POINT3 p={position[0],position[1],position[2]};
        NJS_POINT3 d={direction[0],direction[1],direction[2]};
        /* Original bhCyodanSet ignores allocation failure. Partial writes
         * and reservations retain the original allocator semantics. */
        (void)bhSetEffParticle(NULL,0,&p,&d,color,type);
    }
    return leave(s);
}

static RecvxActorTrailQuad *trail_quads;
static unsigned trail_quad_capacity,trail_quad_count;
static void emit_actor_quad(const NJS_TEXTURE_VTX *vertices,int textured,unsigned slot,
    const NJS_POINT3 *center)
{
    if(!vertices || (textured!=0 && textured!=1))
        stop(RECVX_ACTOR_SOURCE_INVALID,"textured-quad.primitive");
    for(unsigned vertex=0;vertex<4u;++vertex)
        if(!isfinite(vertices[vertex].x) || !isfinite(vertices[vertex].y) ||
           !isfinite(vertices[vertex].z))stop(RECVX_ACTOR_SOURCE_INVALID,"textured-quad.nonfinite");
    if(center && (!isfinite(center->x) || !isfinite(center->y) || !isfinite(center->z)))
        stop(RECVX_ACTOR_SOURCE_INVALID,"rap-blood.quad-center");
    if(trail_quad_count<trail_quad_capacity) {
        if(center)trail_quads[trail_quad_count].billboard_center=*center;
        memcpy(trail_quads[trail_quad_count].vertices,vertices,4u*sizeof(*vertices));
        trail_quads[trail_quad_count].textured=textured;
        trail_quads[trail_quad_count].texture_slot=slot;
    }
    ++trail_quad_count;
}
void recvx_actor_emit_tyrant_trail(const NJS_TEXTURE_VTX *vertices,int textured)
{
    emit_actor_quad(vertices,textured,UINT32_MAX,NULL);
}
void recvx_actor_emit_rap_blood_quad(const NJS_TEXTURE_VTX *vertices,
    const NJS_POINT3 *center,unsigned texture_slot)
{
    emit_actor_quad(vertices,1,texture_slot,center);
}
int recvx_actor_source_trail_quads(RecvxActorSourceState *s,unsigned slot,
    RecvxActorTrailQuad *quads,unsigned capacity,unsigned *count)
{
    if(!s || slot>=512u || !count || (!quads && capacity))return RECVX_ACTOR_SOURCE_INVALID;
    const RecvxTyrantRapWork *payload=&s->tyrant_rap[slot];
    if(s->effects[slot].id!=307u || payload->effect_epoch!=s->effect_epoch[slot] ||
       payload->room_generation!=s->room_generation || payload->trail.vtx_num<3 ||
       payload->trail.vtx_num>17)return RECVX_ACTOR_SOURCE_REQUIRED;
    /* Original draw only mutates spline/poly scratch. Copy for repeated
     * count/fill publication without introducing a persistent second writer. */
    R07_WORK work=payload->trail;
    if(!isfinite(work.eff_prm.frm_inc) || work.eff_prm.frm_inc<=0.0f ||
       work.eff_prm.frm_inc>1.0f)return RECVX_ACTOR_SOURCE_INVALID;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    trail_quads=quads;trail_quad_capacity=capacity;trail_quad_count=0;
    if(!setjmp(s->escape))recvx_raw_tyrant_trail_draw(&work);
    *count=trail_quad_count;
    trail_quads=NULL;trail_quad_capacity=0;
    return leave(s);
}
/* RAP blood 309/311 publish their per-particle textured quads through the same
 * channel. The payload keeps the SYSTEM effect-atlas group, and every quad
 * carries its relative slot (309 pal_bank, 311 time & 3). Both source draws
 * only read their work, so repeated count/fill publication stays repeatable. */
int recvx_actor_source_rap_blood_quads(RecvxActorSourceState *s,unsigned slot,
    RecvxActorTrailQuad *quads,unsigned capacity,unsigned *count)
{
    if(!s || slot>=512u || !count || (!quads && capacity))return RECVX_ACTOR_SOURCE_INVALID;
    const O_WRK *effect=&s->effects[slot];
    const RecvxRapBloodWork *payload=&s->rap_blood[slot];
    if(!(effect->flg&1u) || (effect->id!=309u && effect->id!=311u) ||
       payload->id!=effect->id || payload->effect_epoch!=s->effect_epoch[slot] ||
       payload->room_generation!=s->room_generation ||
       (payload->texture_group!=5u && payload->texture_group!=4u))
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    trail_quads=quads;trail_quad_capacity=capacity;trail_quad_count=0;
    if(!setjmp(s->escape)) {
        if(effect->id==309u)recvx_raw_rap_blood309_draw(&s->rap_blood[slot].r09);
        else recvx_raw_rap_blood30b_draw(&s->rap_blood[slot].r0b);
    }
    *count=trail_quad_count;
    trail_quads=NULL;trail_quad_capacity=0;
    return leave(s);
}

static RecvxActorParticleLine *particle_lines;
static unsigned particle_line_capacity,particle_line_count;
static int effect_workspace_slot(const RecvxActorSourceState *s, const unsigned char *pointer);
void recvx_actor_emit_particle_line(NJS_POINT3COL *points,int count,unsigned attributes)
{
    if(!points || !points->p || !points->col || points->num!=1 || count!=1 || attributes!=0x40u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"particle line primitive required");
    for(unsigned vertex=0;vertex<2;++vertex) {
        const float *p=&points->p[vertex].x;
        for(unsigned axis=0;axis<3;++axis)
            if(!isfinite(p[axis]))stop(RECVX_ACTOR_SOURCE_INVALID,"particle line endpoint invalid");
        if(particle_line_count<particle_line_capacity) {
            memcpy(particle_lines[particle_line_count].position[vertex],p,3*sizeof(float));
            particle_lines[particle_line_count].color[vertex]=points->col[vertex].color;
        }
    }
    ++particle_line_count;
}
int recvx_actor_source_particle_lines(RecvxActorSourceState *s,unsigned slot,
    RecvxActorParticleLine *lines,unsigned capacity,unsigned *count)
{
    if(!s || slot>=512 || (!lines && capacity) || !count)return RECVX_ACTOR_SOURCE_INVALID;
    O_WRK *effect=&s->effects[slot];
    if(effect->id==308u) {
        const RecvxTyrantRapWork *payload=&s->tyrant_rap[slot];
        if(!(effect->flg&1u) || payload->effect_epoch!=s->effect_epoch[slot] ||
           payload->room_generation!=s->room_generation || payload->spark.mode!=1 ||
           payload->spark.prm_a.vtx_num<1 || payload->spark.prm_a.vtx_num>16)
            return RECVX_ACTOR_SOURCE_REQUIRED;
        /* Original draw rewrites only its NJS_POINT3COL scratch pointers. */
        R08_WORK work=payload->spark;
        if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
        particle_lines=lines;particle_line_capacity=capacity;particle_line_count=0;
        if(!setjmp(s->escape))recvx_raw_tyrant_spark_draw(&work);
        *count=particle_line_count;
        particle_lines=NULL;particle_line_capacity=0;
        return leave(s);
    }
    const int first=effect_workspace_slot(s,effect->exp0),second=effect_workspace_slot(s,effect->exp1);
    if(first<0 || second<0 || first==second || first==(int)slot || second==(int)slot ||
        s->effects[first].flg!=2u || s->effects[second].flg!=2u)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    const E02_WORK *work=(const E02_WORK *)effect->exp0;
    if(!(effect->flg&1u) || effect->id!=302 || effect->mode0!=1 || !work ||
        recvx_actor_particle_draw_kind(effect->type)!=2 || work->stg_stt<0 ||
        work->stg_num<0 || work->stg_stt>6 || work->stg_num>6-work->stg_stt)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    const E02_WRK *vertices=(const E02_WRK *)effect->exp1;
    for(unsigned stage=0;stage<6;++stage)
        if(work->stg_buf[stage]!=&vertices->vtx_pos[stage*16] ||
            work->stg_spd[stage]!=&work->vtx_spd[stage*16])return RECVX_ACTOR_SOURCE_REQUIRED;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    particle_lines=lines;particle_line_capacity=capacity;particle_line_count=0;
    if(!setjmp(s->escape))recvx_raw_bhEff_PtclLineDraw(effect);
    *count=particle_line_count;
    particle_lines=NULL;particle_line_capacity=0;
    return leave(s);
}
void bhSetUseKaidanFlag(BH_PWORK *a,ATR_WORK *e,int i)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int local=i-s->room.etc_n;
    if(!a || !e || i<0 || (i<s->room.etc_n ?
        e!=s->room.etcp+i : local<0 || (unsigned)local>=s->system.metc_n || e!=s->system.metcp+local))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"stair collision identity required");
    const int neighbor=i+(e->prm0==0?1:-1);
    if(e->prm3==255 ? (i<s->room.etc_n ? neighbor<0 || neighbor>=s->room.etc_n :
        neighbor<s->room.etc_n || (unsigned)(neighbor-s->room.etc_n)>=s->system.metc_n) :
        e->prm3>=s->room.etc_n)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"stair paired record required");
    recvx_raw_bhSetUseKaidanFlag(a,e,i);
}

int bhCheckFloorSound(BH_PWORK *a,int floor,float x,float z)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!a || !isfinite(x) || !isfinite(z) || s->room.flr_n<0 ||
        (s->room.flr_n && !s->room.flrp) || (s->system.mflr_n && !s->system.mflrp))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"floor sound records required");
    return recvx_raw_bhCheckFloorSound(a,floor,x,z);
}

void CallPlayerFootStepSe(int floor,int type,int enabled)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!enabled)stop(RECVX_ACTOR_SOURCE_REQUIRED,"player footstep retained-control owner required");
    if(floor<0 || floor>4 || type<0 || type>1)
        stop(RECVX_ACTOR_SOURCE_INVALID,"player footstep material/type invalid");
    if(!s->player_footstep || s->player_footstep(s->player_footstep_context,(unsigned)type,(unsigned)floor))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"player stair footstep delivery required");
}

void bhGetObjMotion(BH_PWORK *a,int node,float *position,int *angles)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,a);
    const size_t count=a==&s->player?s->player_motion_count:slot>=0?s->motion_count[slot]:0;
    if(!a || !position || !angles || !a->mnwP || a->mtn_no>=count ||
        node<0 || node>=64 || a->frm_no<0)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object motion owner required");
    const char *remap=NULL;size_t remap_size=64;
    if((a->mtn_md&2u) && recvx_actor_motion_remap(a->mtn_tp,&remap,&remap_size))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object motion remap owner required");
    if((size_t)node>=remap_size)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object motion remap extent required");
    const unsigned channel=remap?(unsigned char)remap[node]:(unsigned)node;
    const MN_WORK *motion=&a->mnwP[a->mtn_no];
    if(!motion->md2P || channel>=64u || channel>=motion->obj_num ||
        (unsigned)(a->frm_no>>16)>=motion->frm_num ||
        (motion->md2P[channel].p[1] && !motion->md2P[channel].p[0]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object motion channel/frame required");
    if(motion->md2P[channel].p[1] && s->motion_span) {
        const unsigned char *data=NULL;size_t size=0;
        if(!s->motion_span(s->service_context,motion,&data,&size) || !data || !size)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"object motion physical block owner required");
        const unsigned frame=(unsigned)a->frm_no>>16;
        check_motion_read_for(a,data,size,motion->md2P[channel].p[0],frame,12u,"bhGetObjMotion");
        check_motion_read_for(a,data,size,motion->md2P[channel].p[1],frame,6u,"bhGetObjMotion");
    }
    recvx_raw_bhGetObjMotion(a,node,position,angles);
}

/* This runs at the original loop read, after root/earlier-node matrix writes.
 * NJS object locals are owned by the same live ML_WORK used by motion/model. */
void recvx_actor_parts_node(BH_PWORK *actor,const char *tree,const char *tree_base,size_t tree_bytes)
{
    if(!tree || !model_descriptor_owned(recvx_actor_source_active,actor->mlwP) || !actor->mlwP->objP ||
       !actor->mlwP->obj_num || actor->mlwP->obj_num>64u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"part-position model/tree owner required");
    const uintptr_t base=(uintptr_t)tree_base,address=(uintptr_t)tree;
    if(!tree_base || address<base || address-base>=tree_bytes)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"part-position tree storage owner required");
    const int node=*tree; /* Preserve the source char promotion, including negatives. */
    if(node<0 || (unsigned)node>=actor->mlwP->obj_num)
        stop(RECVX_ACTOR_SOURCE_INVALID,"part-position tree index invalid");
    (void)recvx_actor_model_object(actor->mlwP,node);
}

/* Check FixOffset's actual byte operand without constructing datP[-1]
 * before its containing row. Internal empty starts may read a prior byte. */
int recvx_actor_fix_tree_read(const char *tree,const char *tree_base,size_t tree_bytes,int previous)
{
    const uintptr_t base=(uintptr_t)tree_base,address=(uintptr_t)tree;
    if(!tree || !tree_base || address<base ||
       (previous ? address==base || address-base>tree_bytes : address-base>=tree_bytes))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"fix-offset tree storage owner required");
    return previous ? tree[-1] : *tree; /* Preserve original plain-char promotion. */
}

void bhCalcFixOffset(BH_PWORK *actor,char *tree,NJS_POINT3 *offset,NJS_POINT3 *result)
{
    const char *base;size_t bytes;
    recvx_actor_fix_tree_span(tree,&base,&bytes);
    recvx_raw_bhCalcFixOffset(actor,tree,offset,result,base,bytes);
}

/* Admit the actual GetPartsPos condition/index byte at its source read.
 * A missing terminator retains Push/root and all earlier-node matrix writes. */
int recvx_actor_get_parts_tree_read(const char *tree,const char *tree_base,size_t tree_bytes)
{
    const uintptr_t base=(uintptr_t)tree_base,address=(uintptr_t)tree;
    if(!tree || !tree_base || address<base || address-base>=tree_bytes)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"get-parts-position tree storage owner required");
    return *tree; /* Preserve original plain-char promotion and -1 comparison. */
}

void bhEne_GetPartsPos(BH_PWORK *actor,char *tree,NJS_POINT3 *position)
{
    const char *base;size_t bytes;
    recvx_actor_get_parts_tree_span(tree,&base,&bytes);
    recvx_raw_bhEne_GetPartsPos(actor,tree,position,base,bytes);
}

/* PartsPos accepts the original caller's independent work matrix, not the
 * actor model destination. Admit its storage only at each source operand. */
NJS_MATRIX *recvx_actor_parts_matrix(NJS_MATRIX *matrix)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || (matrix && matrix!=&s->current_matrix && matrix!=&s->local_matrix &&
       matrix!=&s->bandersnatch_matrix[0] && matrix!=&s->bandersnatch_matrix[1]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"part-position matrix storage owner required");
    return matrix;
}

static void parts_position(BH_PWORK *actor,NJS_MATRIX *matrix,NJS_POINT3 *position,
    char *tree,int count,int clear,const char *tree_base,size_t tree_bytes)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=s && actor?slot_of(s,actor):-1;
    if(!s || !actor || (actor!=&s->player && slot<0))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"part-position actor owner required");
    if(!position || count<0 || count>64)
        stop(RECVX_ACTOR_SOURCE_INVALID,"part-position arguments invalid");
    /* NULL matrix selects the shared Ninja matrix. A zero-node call reads no
     * model/tree. Per-node admission retains every source matrix prefix. */
    recvx_raw_bhEne_CalcPartsPos(actor,matrix,position,tree,count,clear,tree_base,tree_bytes);
    if(!isfinite(position->x) || !isfinite(position->y) || !isfinite(position->z))
        stop(RECVX_ACTOR_SOURCE_INVALID,"part-position result invalid");
}

/* Static rows and explicit source locals share one control/argument owner.
 * Resolve storage without reading it; the original loop decides demand time. */
void bhEne_CalcPartsPos(BH_PWORK *actor,NJS_MATRIX *matrix,NJS_POINT3 *position,
    char *tree,int count,int clear)
{
    const char *base;size_t bytes;
    recvx_actor_parts_tree_span(tree,&base,&bytes);
    parts_position(actor,matrix,position,tree,count,clear,base,bytes);
}

void recvx_actor_parts_position_local(BH_PWORK *actor,NJS_MATRIX *matrix,NJS_POINT3 *position,
    char *tree,int count,int clear,size_t tree_bytes)
{
    parts_position(actor,matrix,position,tree,count,clear,tree,tree_bytes);
}

/* bhControlPlayer protects the lighter arm from the motion sampler.
 * Scripted movement, stairs and enemy reactions share this sampler. */
static void player_lighter_motion(BH_PWORK *player)
{
    if(player->wpnr_no==1) {
        if(!player->mlwP || !player->mlwP->owP || player->mlwP->obj_num<=9u)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.lighter.arm-nodes");
        for(unsigned i=7u;i<=9u;++i)player->mlwP->owP[i].flg|=2u;
    }
    recvx_raw_player_stair_motion();
}

/* Death and enemy-owned reactions use one original motion/collision tail.
 * The enclosing room/Game pass retains this prefix until publication. */
static int player_selected_motion(RecvxActorSourceState *s,int non_action)
{
    if(!s || !s->room_generation || !s->player_expansion ||
       s->player.exp0!=(unsigned char*)s->player_expansion || !s->player.exp1 ||
       !s->player.mnwP || !s->player.mnwPb || !s->player.mlwP ||
       !s->player.mlwP->objP || !s->player.mlwP->owP)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    s->wall_frame_prefix=1;
    if(!setjmp(s->escape)) {
        BH_PWORK *p=&s->player;EXP_WORK *e=s->player_expansion;
        p->pxb=p->px;p->pyb=p->py;p->pzb=p->pz;
        p->axb=p->ax;p->ayb=p->ay;p->azb=p->az;
        e->bpxb=e->bpx;e->bpyb=e->bpy;e->bpzb=e->bpz;
        p->stflg&=~0x300u;
        if(non_action) {
            if(p->mode0==4u)bhCPM0_nage();
            else if(p->mode0==5u)bhCPM0_enedam();
            else if(p->mode0==6u)bhCPM0_enedie();
            else stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.non-action.selected-mode");
        } else {
            recvx_raw_player_death_entry();
            if(p->mode0!=3u || p->mode1>1u || p->mode3>2u)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.normal-death.selected-mode");
            steve_player_die(s,p);
        }
        recvx_raw_player_script_turn();
        /* The Monitor owns the linked effect and room light. The player
         * owns the flag and the arm pose, including during a grab. */
        if(p->wpnr_no==1)p->flg|=0x1000000u;
        else p->flg&=~0x1000000u;
        unsigned weapon_flags=0;
        if(p->wpnr_no<0 || p->wpnr_no>=23 ||
           recvx_player_weapon_flags((unsigned)p->wpnr_no,&weapon_flags))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.normal-death.pouch-weapon");
        player_pouch_step(s, weapon_flags);
        player_lighter_motion(p);
        recvx_raw_player_script_probe();
        recvx_raw_player_script_collision();
    }
    return leave(s);
}

int recvx_actor_source_player_death(RecvxActorSourceState *s) {return player_selected_motion(s,0);}
int recvx_actor_source_player_non_action(RecvxActorSourceState *s) {return player_selected_motion(s,1);}

int recvx_actor_source_player_script_motion(RecvxActorSourceState *s)
{
    if(!s || !s->room_generation)return RECVX_ACTOR_SOURCE_INVALID;
    BH_PWORK *p=&s->player;
    const int admitted=p->mode2<=9u;
    const unsigned phase_limit=(p->mode2==5u || p->mode2==8u)?4u:(p->mode2==0u || p->mode2==9u)?2u:1u;
    /* pl_smove08 has no default in its ct0 switch. An unmatched value
     * keeps phase 0 while the original controller still selects the clip. */
    if(p->mode0!=7u || !admitted || p->mode3>phase_limit || !s->player_expansion ||
        p->exp0!=(unsigned char*)s->player_expansion || !p->mnwP || !p->mlwP ||
        !p->mlwP->objP || !p->mlwP->owP || !p->exp1 ||
        s->player_expansion->wpntp<0 || s->player_expansion->wpntp>1 ||
        s->player_expansion->dmlvl<0 || s->player_expansion->dmlvl>2 ||
        s->system.ply_id<0 || s->system.ply_id>3 || p->mlwP->obj_num<=21u ||
        (p->mode2==1u && p->mode1>2u) || (p->mode2==4u && p->mode1>2u) ||
        (p->mode2==5u && !p->mode3 && (p->ct0<0 || p->ct0>2)))
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        p->pxb=p->px;p->pyb=p->py;p->pzb=p->pz;
        p->axb=p->ax;p->ayb=p->ay;p->azb=p->az;
        EXP_WORK *e=s->player_expansion;
        e->bpxb=e->bpx;e->bpyb=e->bpy;e->bpzb=e->bpz;
        /* pl_smove08 reads the clip from its second tick onward. Validate
         * that dereference before source entry; mode3=0 first selects mode1. */
        if(p->mode3 && p->mode2!=2u && p->mode2!=3u && p->mode2!=6u && p->mode2!=7u && (p->mode2!=5u || p->mode3==1u) &&
            !recvx_actor_script_empty_stand(s,p->mtn_no) &&
            (p->mtn_no>=s->player_motion_count ||
            !p->mnwP[p->mtn_no].datP || p->mnwP[p->mtn_no].frm_num<2u ||
            p->frm_no<0 || (p->mode2==8u && p->mode3==3u && p->ct2<2)))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.script-motion.clip-owner");
        if(p->mode2==4u && !p->mode3 &&
            ((s->system.pad_old&1u) || (p->flg&0x800000u)) &&
            (p->mtn_no>=s->player_motion_count || !p->mnwP[p->mtn_no].datP ||
                p->mnwP[p->mtn_no].frm_num<2u))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.script-motion.remap-clip");
        recvx_raw_player_script_control();
        recvx_raw_player_script_turn();
        if((!recvx_actor_script_empty_stand(s,p->mtn_no) &&
            (p->mtn_no>=s->player_motion_count || !p->mnwP[p->mtn_no].datP ||
             p->mnwP[p->mtn_no].frm_num<2u)) || p->frm_no<0 ||
            (p->mode2==8u && p->mode3==3u && p->ct2<2))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.script-motion.clip-range");
        /* Same original bhControlPlayer sampling/end-frame/anchor tail used
         * by stairs; event input never enters the ordinary pad controller. */
        player_lighter_motion(p);
        recvx_raw_player_script_probe();
        recvx_raw_player_script_collision();
    }
    return leave(s);
}

/* The original common tail consumes the already accepted model. Keep its
 * ground query/SYS.htp and capsule writes on the same player; a late invalid
 * capsule retains the source prefix and the enclosing Game failure lock. */
static void player_ground_tail_entered(RecvxActorSourceState *s)
{
    recvx_raw_player_script_ground();
    if(!isfinite(s->player.watr.c1.y) || !isfinite(s->player.watr.c2.y))
        stop(RECVX_ACTOR_SOURCE_INVALID,"player.ground.capsule-position");
    s->player_basic_ground_position_valid=1;
}

/* The room caller evaluates model data once between these original ranges.
 * The same source player and floor/ground services retain partial writes. */
int recvx_actor_source_player_script_tail(RecvxActorSourceState *s,int after_model)
{
    if(!s || !s->room_generation || (s->player.mode0!=7u && (s->player.mode0<2u || s->player.mode0>6u)) ||
        (after_model!=0 && after_model!=1))return RECVX_ACTOR_SOURCE_REQUIRED;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        if(after_model) {
            recvx_raw_player_stair_release();
            player_ground_tail_entered(s);
        } else {
            recvx_raw_player_script_floor_effect();
            if(recvx_actor_source_player_head(s))stop(RECVX_ACTOR_SOURCE_REQUIRED,s->failure?s->failure:"player.head.source");
        }
    }
    return leave(s);
}

int recvx_actor_source_player_stair(RecvxActorSourceState *s,int begin,unsigned index,unsigned down)
{
    if(!s || !s->room_generation || begin<0 || begin>2 || down>1u)
        return RECVX_ACTOR_SOURCE_INVALID;
    BH_PWORK *a=&s->player;
    s->failure=NULL;
    if(a->exp0!=(unsigned char*)s->player_expansion || !s->player_expansion ||
        !a->exp1 || !a->mlwP || !a->mlwP->objP || !a->mlwP->owP ||
        a->mlwP->obj_num<=21u || s->player_expansion->wpntp<0 ||
        s->player_expansion->wpntp>1 || s->player_expansion->dmlvl<0 ||
        s->player_expansion->dmlvl>2 || s->system.ply_id<0 || s->system.ply_id>3)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    ATR_WORK *entry_record=NULL;
    if(begin) {
        if(index!=UINT32_MAX) {
            if(index<(unsigned)s->room.etc_n) entry_record=&s->room.etcp[index];
            else if(index-(unsigned)s->room.etc_n<s->system.metc_n && s->system.metcp==s->box_misc_storage)
                entry_record=&s->system.metcp[index-(unsigned)s->room.etc_n];
            /* Script bhKaidanPlayerMotion indexes room ETC directly; its
             * operand need not be an enabled type1 interaction. RM_1120 uses
             * a type3/zero-step record until its timed fade/door transition.
             * attr1 selects the still unsupported hsu/hsd action family. */
            if(!entry_record || (begin==2 ? index>=(unsigned)s->room.etc_n ||
                    (entry_record->attr&1u) :
                !(entry_record->flg&1u) || (entry_record->type!=1 && entry_record->type!=2) ||
                    (entry_record->type==1 && (entry_record->attr&1u)))) {
                s->failure="player traversal variant/entry_record required";
                return RECVX_ACTOR_SOURCE_REQUIRED;
            }
        } else if(begin!=1) return RECVX_ACTOR_SOURCE_INVALID;
    }
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        if(begin) {
            if(begin==2)bhKaidanPlayerMotion((int)down,(int)index);
            else if(!entry_record) recvx_raw_player_climb_descent(a);
            else if(entry_record->type==2) recvx_raw_player_climb_interaction(a,entry_record);
            else recvx_raw_player_stair_interaction(a,entry_record,(int)index);
        } else {
            const uintptr_t record=(uintptr_t)s->system.pl_htp,base=(uintptr_t)s->room.etcp;
            if(a->mode0!=1 || a->mode1 || (a->mode2<14 || a->mode2>17) ||
                a->mode3>(a->mode2==14?6:5) ||
                (a->mode2<16 && (!base || record<base ||
                record-base>=(size_t)s->room.etc_n*sizeof(ATR_WORK) ||
                (record-base)%sizeof(ATR_WORK) || a->kdnp!=(unsigned char*)s->system.pl_htp)))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"player stair continuous owner required");
            /* Poison has already ticked in the common player pass. */
            if(a->hp<0 || (a->stflg&0x1000u) || (a->flg&0x20100000u))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"player stair overlapping health/turn/recoil owner required");
            /* bhCPM1_act_bas sets rtspd before dispatch even when input is
             * locked by stairs. Ordinary host turns never owned this field. */
            recvx_raw_player_stair_rate();
            /* Zero steps is source-authored for timed scripted transitions;
             * the script/room lifetime, rather than stair completion, ends it. */
            if((a->mode2<16 && s->system.pl_htp->prm1>3u) ||
                !isfinite(s->player_expansion->rtspd) || s->player_expansion->rtspd<=0)
                stop(RECVX_ACTOR_SOURCE_INVALID,"player stair direction/steps/speed invalid");
            a->pxb=a->px;a->pyb=a->py;a->pzb=a->pz;
            a->axb=a->ax;a->ayb=a->ay;a->azb=a->az;
            EXP_WORK *e=s->player_expansion;
            e->bpxb=e->bpx;e->bpyb=e->bpy;e->bpzb=e->bpz;
            a->stflg&=~0x300u;
            a->mtn_md=0; /* bhCPM0_action prefix, before the action dispatch. */
            if(a->mode2==14)bhCPM2_act_kdu();
            else if(a->mode2==15)bhCPM2_act_kdd();
            else if(a->mode2==16)bhCPM2_act_dnu();
            else bhCPM2_act_dnd();
            if(a->mode2!=3)a->psh_ct=0;
            player_lighter_motion(a);
        }
    }
    return leave(s);
}
static void rotate(float *m,unsigned a,unsigned b,int angle);
void njRotateY(NJS_MATRIX *m,int ang)
{
    float (*matrix)[16]=m?(float (*)[16])m:&recvx_actor_source_active->current_matrix;
    rotate(*matrix,2,0,ang);
}
void njCalcVector(const float (*matrix)[16],const NJS_VECTOR *source,NJS_VECTOR *destination)
{
    /* Original VU0 path multiplies by the 3x3 rotation part only. */
    if(!matrix)matrix=&recvx_actor_source_active->current_matrix;
    if(!source || !destination)stop(RECVX_ACTOR_SOURCE_REQUIRED,"vector matrix owner required");
    const float *m=*matrix;const float x=source->x,y=source->y,z=source->z;
    destination->x=m[0]*x+m[4]*y+m[8]*z;
    destination->y=m[1]*x+m[5]*y+m[9]*z;
    destination->z=m[2]*x+m[6]*y+m[10]*z;
}
float njScalor2(NJS_VECTOR *v)
{
    /* ps2_NaMatrix.c VU vmul.xyz, vaddy.x, vaddz.x: squared magnitude. */
    const float length=(v->x*v->x+v->y*v->y)+v->z*v->z;
    if (!isfinite(length)) stop(RECVX_ACTOR_SOURCE_INVALID,"joint distance overflow");
    return length;
}
int npCollisionCheckSC(NJS_SPHERE *s,NJS_CAPSULE *c)
{
    if(!s || !c)stop(RECVX_ACTOR_SOURCE_INVALID,"npCollisionCheckSC invalid");
    return recvx_raw_npCollisionCheckSC(s,c);
}
void npCutSkin(BH_PWORK *a,int p1,int p2,int p3,float p4,float p5,float p6)
{ (void)a;(void)p1;(void)p2;(void)p3;(void)p4;(void)p5;(void)p6;stop(RECVX_ACTOR_SOURCE_REQUIRED,"npCutSkin required"); }
int bhSetEffect(int effno,POINT *pnt,unsigned char *lkp,int lkono)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int steve_particle=(effno==365 || effno==366) && !lkp && !lkono &&
        s->dispatch_slot>=0 && s->dispatch_slot<128 && s->actors[s->dispatch_slot].id==17u;
    if(!steve_particle && effno!=108 && effno!=16 && effno!=17 && effno!=29 && effno!=140 && effno!=120)stop(RECVX_ACTOR_SOURCE_REQUIRED,"bhSetEffect source family required");
    if(!pnt || lkono<0)stop(RECVX_ACTOR_SOURCE_INVALID,"explosion.effect.operands");
    const float *values=(const float *)pnt;
    for(unsigned i=0;i<((effno==108 || effno==29 || effno==140)?3u:6u);++i)if(!isfinite(values[i]))
        stop(RECVX_ACTOR_SOURCE_INVALID,"explosion.effect.position");
    if(effno==108 && lkp)stop(RECVX_ACTOR_SOURCE_INVALID,"water.ripple.unexpected-parent");
    BH_PWORK *parent=(BH_PWORK *)lkp;
    if(effno==29) {
        const uintptr_t address=(uintptr_t)lkp,base=(uintptr_t)s->room.walp;
        if(!base || s->room.wal_n<0 || address<base ||
            address-base>=(size_t)s->room.wal_n*sizeof(ATR_WORK) || (address-base)%sizeof(ATR_WORK))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"cylinder.effect.wall-owner");
    }
    if(effno==120 && (slot_of(s,parent)<0 || lkono!=0))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.sensya120.parent-allocation");
    if(effno==16 && parent)stop(RECVX_ACTOR_SOURCE_INVALID,"explosion.delay.unexpected-parent");
    if(effno==17 && (slot_of(s,parent)<0 || !(parent->flg&1u) || parent->id!=0 ||
        !parent->mlwP || !parent->mlwP->owP || (unsigned)lkono>=parent->mlwP->obj_num ||
        parent->ct0<0 || parent->ct0>=s->system.mwal_n || s->system.mwal_n>64 ||
        s->system.mwalp!=s->dynamic_wall_storage))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"explosion.wall.parent-owner");
    const int slot=recvx_raw_bhSetEffect(effno,pnt,lkp,lkono);
    if(slot>=0)s->effect_parent[slot]=parent && effno!=29?reference(s,parent):(RecvxActorSourceRef){0};
    return slot;
}
int recvx_actor_effect_palette_bank(int texture)
{
    const RecvxEffectTextureOwner *owner = recvx_actor_source_active->effect_palette_owner;
    if (!owner || texture < 0 || texture >= 450 || !owner->slot_count[texture])
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "cave.dust.palette-owner");
    return owner->ef_pbkb[texture];
}

int16_t recvx_actor_thermometer_texture(void)
{
    const RecvxEffectTextureOwner *owner=recvx_actor_source_active->effect_palette_owner;
    if(!owner || owner->first_slot || !owner->slot_count[42] || owner->ef_tn[42]<0 || owner->ef_tn[42]>SHRT_MAX)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.thermometer.texture42");
    return (int16_t)owner->ef_tn[42];
}

/* bhEff135 reads only the common O_WRK prefix before the typed model
 * adapters. Object references use their exact room index, never ene[]. */
_Static_assert(offsetof(O_WRK,flg)==offsetof(BH_PWORK,flg) &&
               offsetof(O_WRK,px)==offsetof(BH_PWORK,px) &&
               offsetof(O_WRK,py)==offsetof(BH_PWORK,py) &&
               offsetof(O_WRK,pz)==offsetof(BH_PWORK,pz) &&
               offsetof(O_WRK,mlwP)==offsetof(BH_PWORK,mlwP),"afterimage parent prefix");
static O_WRK *effect_room_object(RecvxActorSourceState *s,RecvxActorSourceRef ref)
{
    const unsigned index=ref.slot-RECVX_EFFECT_OBJECT_BASE;
    if(!ref.room_generation || ref.room_generation!=s->room_generation || ref.slot_generation ||
       index<4u || index>=128u || s->room.obj_n<0 || index>=(unsigned)s->room.obj_n)return NULL;
    return &s->objects[index];
}

int recvx_actor_source_adopt_table(RecvxActorSourceState *s,
    RecvxEffectInstancePool *pool,unsigned slot,const RecvxEffectSpawn *spawn,int node,
    RecvxActorSourceRef parent,const float offset[3])
{
    if(!s || !spawn || !pool || slot>=512u ||
       (spawn->id!=133u && spawn->id!=134u && spawn->id!=135u &&
        spawn->id!=147u && spawn->id!=148u && spawn->id!=238u &&
        spawn->id!=143u && spawn->id!=149u && spawn->id!=263u && spawn->id!=265u && spawn->id!=273u && spawn->id!=276u &&
        spawn->id!=137u && spawn->id!=138u && spawn->id!=160u && spawn->id!=170u &&
        spawn->id!=127u && spawn->id!=190u && spawn->id!=202u && spawn->id!=206u && spawn->id!=215u && spawn->id!=224u) || node<0 ||
       !(spawn->flags&3u) || recvx_effect_validate_table(pool,spawn) ||
       recvx_actor_source_effect_pool_bind(s,pool))return RECVX_ACTOR_SOURCE_REQUIRED;
    RecvxEffectInstance *view=&pool->instances[slot];
    if(view->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE || view->id!=spawn->id ||
       (s->effects[slot].flg&3u))
        return RECVX_ACTOR_SOURCE_REQUIRED;
    unsigned char *link=NULL;
    NJS_POINT3 local_offset;
    if((spawn->id==135u || spawn->id==149u) && parent.slot>=RECVX_EFFECT_OBJECT_BASE) {
        O_WRK *object=effect_room_object(s,parent);
        if(!object || !offset || (spawn->id==135u && spawn->type) || view->flags!=(spawn->flags|0x80u) ||
           view->link_kind!=3u || view->link_index!=parent.slot-RECVX_EFFECT_OBJECT_BASE ||
           view->link_node!=(unsigned)node || !s->model_joint ||
           !s->model_joint(s->service_context,object->mlwP,(unsigned)node) ||
           !isfinite(offset[0]) || !isfinite(offset[1]) || !isfinite(offset[2]))
            return RECVX_ACTOR_SOURCE_REQUIRED;
        link=(unsigned char *)object;
        memcpy(&local_offset,offset,sizeof(local_offset));
    } else if(spawn->id==224u || parent.room_generation) {
        if(!offset || view->flags!=(spawn->flags|0x80u) || view->link_kind!=2u ||
           view->link_index!=parent.slot || view->link_room_generation!=parent.room_generation ||
           view->link_slot_generation!=parent.slot_generation ||
           !isfinite(offset[0]) || !isfinite(offset[1]) || !isfinite(offset[2]))
            return RECVX_ACTOR_SOURCE_REQUIRED;
        BH_PWORK *actor=recvx_actor_source_resolve(s,parent);
        link=(unsigned char *)actor;
        /* bhControlEffect positions 224 from the linked model joint.
         * The parent actor ID is not part of that binding. */
        if(spawn->id==148u || spawn->id==238u ||
           spawn->id==224u || spawn->id==149u || spawn->id==263u || spawn->id==276u) {
            if(!actor || (spawn->id==276u && actor->id!=12u) ||
               view->link_node!=(unsigned)node || !parent_joint_owned(s,actor,node))
                return RECVX_ACTOR_SOURCE_REQUIRED;
        } else if(!actor || (spawn->id!=135u &&
                  ((spawn->id!=160u && spawn->id!=170u) || actor->id!=2u)) ||
                  !parent_joint_owned(s,actor,node)) {
            return RECVX_ACTOR_SOURCE_REQUIRED;
        }
        memcpy(&local_offset,offset,sizeof(local_offset));
    } else if(spawn->id==135u || spawn->id==276u || parent.slot_generation || offset || view->flags!=spawn->flags ||
              (view->flags&0x80u)) {
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    const uint32_t status=view->status_flags;
    const uint8_t mode=view->mode1;
    /* The room allocator already chose this first free shared slot. Transfer
     * only after checking that the original allocator must choose it again. */
    for(unsigned i=0;i<slot;++i)
        if(!(pool->instances[i].flags&3u) && !(s->effects[i].flg&3u))
            return RECVX_ACTOR_SOURCE_REQUIRED;
    EF_WORK request={0};request.flg=spawn->flags;request.id=spawn->id;request.type=spawn->type;
    request.flr_no=spawn->floor;request.mdlver=spawn->model_version;
    /* bhSetEffectLink writes the table position, while O_WRK keeps the
     * originally allocated position until its linked control prepass. */
    const float *position=(spawn->id==160u || spawn->id==170u || spawn->id==135u ||
        spawn->id==148u || spawn->id==238u ||
        spawn->id==149u || spawn->id==263u || spawn->id==276u)?view->position:spawn->position;
    memcpy(&request.px,position,12);memcpy(&request.sx,spawn->scale,12);
    request.ax=spawn->angle_x;request.ay=spawn->angle_y;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    memset(view,0,sizeof(*view));
    if(!setjmp(s->escape)) {
        const int allocated=recvx_raw_bhSetEffectTb(&request,link?&local_offset:NULL,link,node);
        if(allocated!=(int)slot)stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.table.transfer-slot");
        if(link)s->effect_parent[slot]=parent;
        s->effects[slot].stflg=status;
        s->effects[slot].mode1=mode;
    }
    return leave(s);
}

int recvx_actor_source_set_effect(RecvxActorSourceState *s,unsigned id,
    const POINT *point,RecvxActorSourceRef parent,int node,int *slot)
{
    if(!s || !s->room_generation || !point || !slot || id>INT_MAX || enter(s))
        return RECVX_ACTOR_SOURCE_INVALID;
    int allocated=-1;
    if(!setjmp(s->escape)) {
        BH_PWORK *actor=parent.room_generation?recvx_actor_source_resolve(s,parent):NULL;
        /* ID120 keeps allocation identity even when the original parent is
         * inactive. bhControlEffect still runs its controller in that state. */
        if(id==120u && parent.room_generation==s->room_generation && parent.slot<128u &&
           parent.slot_generation && parent.slot_generation==s->slot_generation[parent.slot])
            actor=&s->actors[parent.slot];
        if(parent.room_generation && !actor)stop(RECVX_ACTOR_SOURCE_REQUIRED,"explosion.effect.stale-parent");
        POINT copy=*point;
        allocated=bhSetEffect((int)id,&copy,(unsigned char *)actor,node);
    }
    const int result=leave(s);
    if(!result)*slot=allocated;
    return result;
}
void bhSetWaterSplash2(BH_PWORK *a,NJS_POINT3 *pos,int t,float sx,float sy,float sz)
{ recvx_raw_bhSetWaterSplash2(a,pos,t,sx,sy,sz); }
/* The source producer and consumer share this native EXP0+0x74 owner.
 * Room clear/slot reuse and the source expansion memset retire it. Source
 * bhClrUseKaidanFlag releases occupancy only and retains the pointer. */
static void zombie_stair_owner(const ATR_WORK *record)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const uintptr_t p=(uintptr_t)record,base=(uintptr_t)s->room.etcp,extra=(uintptr_t)s->system.metcp;
    const int in_room=base && s->room.etc_n>0 && s->room.etc_n<=65536 && p>=base &&
        p-base<(size_t)s->room.etc_n*sizeof(*record) && (p-base)%sizeof(*record)==0;
    const int in_extra=extra && s->system.metc_n<=64u && p>=extra &&
        p-extra<(size_t)s->system.metc_n*sizeof(*record) && (p-extra)%sizeof(*record)==0;
    if(!record || (!in_room && !in_extra))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie stair collision owner required");
    if(record->type!=1 || record->prm1>=4 || record->prm2<4)
        stop(RECVX_ACTOR_SOURCE_INVALID,"zombie stair collision parameters invalid");
}

void recvx_actor_zombie_set_stair_record(BH_PWORK *a,ATR_WORK *record)
{
    RecvxZombieSourceExpansion *work=zombie_work(a);
    zombie_stair_owner(record);
    work->stair_collision=record;
}

unsigned char *recvx_actor_zombie_stair_record(BH_PWORK *a)
{
    ATR_WORK *record=zombie_work(a)->stair_collision;
    zombie_stair_owner(record);
    return (unsigned char*)record;
}
int recvx_actor_neck_parent_yaw(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    BH_PWORK *parent=(BH_PWORK *)actor->lkwkp;
    if(slot<0 || !parent || recvx_actor_source_resolve(s,s->linked_parent[slot])!=parent)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"neck.link.parent-generation");
    return parent->ay;
}

/* PlayerLink has already published px/pz/ay before this first direct read.
 * Keep its matrix on the actual player/room allocation, never NULL/current. */
void recvx_actor_player_link_matrix(BH_PWORK *player)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(player!=&s->player || !s->model_matrix ||
        !s->model_matrix(s->service_context,player))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.link.matrix-owner");
}

void bhEne01_RotNeck(BH_PWORK *actor, int node, BH_PWORK *player, int player_node)
{
    static unsigned diagnostic_samples;
    RecvxActorSourceState *s=recvx_actor_source_active;
    if (!s || !actor || !player ||
        (actor!=&s->player && slot_of(s,actor)<0) ||
        (player!=&s->player && slot_of(s,player)<0) ||
        !actor->mlwP || !model_descriptor_owned(s,player->mlwP) ||
        !player->mlwP->owP || node < 0 || player_node < 0 ||
        (unsigned)player_node >= player->mlwP->obj_num)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "neck tracking owner required");
    const int actor_angle = (actor->flg & 0x80u) ? recvx_actor_neck_parent_yaw(actor) : actor->ay;
    (void)recvx_actor_model_joint_matrix(player->mlwP,player_node);
    const O_WORK *target = &player->mlwP->owP[player_node];
    if (!isfinite(target->mtx[12]) || !isfinite(target->mtx[14]))
        stop(RECVX_ACTOR_SOURCE_INVALID, "neck tracking target matrix invalid");
    /* Retain the previous target-finite rejection before this own-node guard. */
    if (!model_descriptor_owned(s,actor->mlwP) || !actor->mlwP->objP ||
        !actor->mlwP->owP || (unsigned)node >= actor->mlwP->obj_num)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "neck tracking model owner required");
    recvx_raw_bhEne01_RotNeck(actor,node,player,player_node);
    const int result = actor->mlwP->objP[node].ang[1];
    if (actor->id == 91u && ((diagnostic_samples++ % 60u) == 0u))
        fprintf(stderr,
            "Monitor ID91 neck tracking: node=%d player_node=%d actor_mode=%u/%u/%u/%u "
            "flg=0x%08x flg2=0x%08x exp0_flags=0x%08x actor_angle=%d "
            "player_matrix=%.4f,%.4f,%.4f node_angle=%d\n",
            node, player_node, actor->mode0, actor->mode1, actor->mode2, actor->mode3,
            actor->flg, actor->flg2, actor->exp0 ? *(const unsigned *)(actor->exp0 + 0x40) : 0u,
            actor_angle, target->mtx[12], target->mtx[13], target->mtx[14], result);
}
void bhEne_CalcDamage(BH_PWORK *a,COMBWEP_WORK *w,COMBJOINT_WORK *j)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    COMBWEP_WORK *weapons=NULL;COMBJOINT_WORK *joints=NULL;
    size_t weapon_count=0,joint_count=0;
    if(slot_of(s,a)<0 || !(a->flg&1))
        stop(RECVX_ACTOR_SOURCE_INVALID,"damage actor invalid");
    if(recvx_actor_damage_tables(a->id,&weapons,&weapon_count,&joints,&joint_count) ||
        w!=weapons || j!=joints || !a->mlwP || !a->mlwP->objP || !a->mlwP->owP ||
        !a->mlwP->obj_num || a->mlwP->obj_num>joint_count || a->mlwP->obj_num>64)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"damage model/table owner required");
    if(a->id==2) (void)recvx_actor_worm_child(a,0);
    else if(a->id==9) (void)bandersnatch_work(a);
    else if(a->id==3) (void)spider_work(a);
    else if(a->id==23) (void)recvx_actor_giant_spider_basis(a);
    else if(a->id==26) (void)anatomist_work(a);
    else if(a->id==17u) (void)recvx_actor_steve_work(a);
    else if(a->id==14u || a->id==18u) {
        const unsigned id=a->id==14u?23u:1u+a->type;
        if(id>=25u || (a->id==18u && a->type>=10u) ||
           recvx_actor_source_resolve(s,s->alexia_final.refs[id])!=a ||
           a->exp0!=(a->id==14u?s->alexia_final.flying.raw:s->alexia_final.tentacles[a->type].raw))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.final.damage-owner");
    }
    else if(a->id==12u) (void)recvx_actor_alexia_work(a);
    else if(a->id==29u) (void)tentacle_work(a);
    else if(a->id==22) (void)adult_albinoid_work(a);
    else if(a->id==4) (void)cerberus_work(a);
    else if(a->id==5) (void)hunter_work(a);
    else if(a->id==15u) {
        const int boss_slot=slot_of(s,a);
        if(s->dispatch_slot!=boss_slot || !s->nosferatu_prefix_failed || !recvx_actor_nosferatu_work_owned(s,a))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"nosferatu.damage.dispatch-owner");
    }
    else if(a->id==19) {
        const unsigned slot=(unsigned)slot_of(s,a);
        if(a->exp0!=(unsigned char *)&s->tyrant[slot] || s->tyrant_generation[slot]!=s->slot_generation[slot])
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"tyrant.damage.expansion-generation");
    }
    else (void)zombie_work(a);
    if(a->wpnr_no<0 || (size_t)a->wpnr_no>=weapon_count || a->ay==INT_MIN ||
        !isfinite(a->dvx) || !isfinite(a->dvy) || !isfinite(a->dvz))
        stop(RECVX_ACTOR_SOURCE_INVALID,"damage index/direction invalid");
    /* The original uses signed32 intermediates before division. Reject
     * overflow before any combo/total write; never clamp authored damage or
     * silently replace integer multiply/divide with floating-point math. */
    const COMBWEP_WORK *weapon=&w[a->wpnr_no];
    unsigned flags=a->comb_flg&~0xdu,combo_weapon=a->comb_wep;
    int timeout=a->comb_timeout;
    int64_t points=a->comb_pnt,total=0;
    for(unsigned i=1;i<a->mlwP->obj_num;++i) if(a->dam[i]) {
        if(!(j[i].flg&1)) {
            if(combo_weapon!=(unsigned)a->wpnr_no || !timeout) {
                combo_weapon=(unsigned)a->wpnr_no;points=0;
            }
            timeout=weapon->timeout;
            for(unsigned part=0;part<3;++part) if(flags&(0x10u<<part)) {
                points+=weapon->pt[part];
                if(points<INT_MIN || points>INT_MAX)
                    stop(RECVX_ACTOR_SOURCE_INVALID,"damage combo arithmetic invalid");
            }
        }
        int64_t correction=j[i].correct;
        if(weapon->crit && points>=weapon->crit) {
            flags|=1;
            if(!(flags&2))points=0;
            correction+=weapon->bonus;
        }
        if(correction<INT_MIN || correction>INT_MAX)
            stop(RECVX_ACTOR_SOURCE_INVALID,"damage correction arithmetic invalid");
        const int64_t product=(int64_t)a->dam[i]*correction;
        if(product<INT_MIN || product>INT_MAX)
            stop(RECVX_ACTOR_SOURCE_INVALID,"damage multiplier arithmetic invalid");
        const int64_t damage=(int64_t)a->dam[i]+product/100;
        total+=damage;
        if(damage<INT_MIN || damage>INT_MAX || total<INT_MIN || total>INT_MAX)
            stop(RECVX_ACTOR_SOURCE_INVALID,"damage total arithmetic invalid");
    }
    recvx_raw_bhEne_CalcDamage(a,w,j);
    const int slot=slot_of(s,a);
    /* Knife and projectile paths bypass bhCheckGunAtari. Roll once per
     * positive damage pass, not per overlapping grenade capsule / joint. */
    if((a->id==1u || a->id==4u) && (a->wpnr_no==2 || grenade_impact(a)))
        record_contact(a,a->total_dam,0);
    s->critical_damage[slot]=(uint8_t)(a->total_dam>0 && s->critical_pending[slot]);
    s->critical_pending[slot]=0;
    /* ID22 consumes the bonus at its own HP subtraction and death gate. */
    if(a->id!=22u)a->total_dam=recvx_actor_handgun_damage(a,a->total_dam);
}
ATR_WORK *bhCheckFloorEffect(int floor,float x,float z)
{
    const RecvxActorSourceState *s=recvx_actor_source_active;
    if(!isfinite(x) || !isfinite(z))
        stop(RECVX_ACTOR_SOURCE_INVALID,"floor.effect.point.invalid");
    if(s->room.flr_n<0 || s->room.flr_n>65536 || s->system.mflr_n>64u ||
        (s->room.flr_n && !s->room.flrp) || (s->system.mflr_n && !s->system.mflrp))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"floor.effect.owner-required");
    return recvx_raw_bhCheckFloorEffect(floor,x,z);
}
ATR_WORK *bhCheckWater(NJS_POINT3 *p)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!p || !isfinite(p->x) || !isfinite(p->y) || !isfinite(p->z) ||
        s->room.flr_n<0 || (s->room.flr_n && !s->room.flrp) ||
        s->system.mflr_n>64u || (s->system.mflr_n && !s->system.mflrp))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"water query floor owner required");
    return recvx_raw_bhCheckWater(p);
}
int bhArcTan2(float y, float x)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    if (!s || !isfinite(y) || !isfinite(x))
        stop(RECVX_ACTOR_SOURCE_INVALID, "angle.atan2.input");
    return recvx_raw_bhArcTan2(y, x);
}
/* No sound controller here: the complete generated source owns branch order.
 * A child scan can pass its parent actor; enow remains the current scan slot. */
void recvx_actor_enemy_sound_actor(BH_PWORK *actor)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    if (!s || !actor || slot_of(s, actor) < 0)
        stop(RECVX_ACTOR_SOURCE_INVALID, "enemy.seplay.actor-owner");
}

unsigned recvx_actor_zombie_sound_variant(BH_PWORK *actor)
{
    const RecvxZombieSourceExpansion *work = zombie_work(actor);
    int variant;
    memcpy(&variant, work->scalar.bytes + 0x4c, sizeof(variant));
    if (variant < 0 || variant >= 27)
        stop(RECVX_ACTOR_SOURCE_INVALID, "enemy.seplay.variant-range");
    return (unsigned)variant;
}

int recvx_actor_enemy_sound_add(int number, int delta)
{
    const int64_t sum = (int64_t)number + delta;
    if (sum < INT_MIN || sum > INT_MAX)
        stop(RECVX_ACTOR_SOURCE_INVALID, "enemy.seplay.number-overflow");
    return (int)sum;
}

static void enemy_sound_scan_owner(RecvxActorSourceState *s, unsigned slot)
{
    if (!s || slot >= 128u || slot >= s->system.ewk_n || slot != s->system.enow)
        stop(RECVX_ACTOR_SOURCE_INVALID, "enemy.seplay.scan-owner");
}

int recvx_actor_enemy_sound_check(unsigned slot, int number)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    enemy_sound_scan_owner(s, slot);
    if (!s->enemy_sound_check)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "enemy.seplay.check-service");
    const int result = s->enemy_sound_check(s->enemy_sound_context, slot, number);
    if (result < 0)
        stop(result == -2 ? RECVX_ACTOR_SOURCE_INVALID : RECVX_ACTOR_SOURCE_REQUIRED,
            "enemy.seplay.check-rejected");
    return result;
}

void recvx_actor_enemy_sound_request(unsigned slot, NJS_POINT3 *position, int number)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    enemy_sound_scan_owner(s, slot);
    if (!position || number < 0 || !isfinite(position->x) ||
        !isfinite(position->y) || !isfinite(position->z))
        stop(RECVX_ACTOR_SOURCE_INVALID, "enemy.seplay.request-input");
    if (!s->enemy_sound_request || s->enemy_sound_request(s->enemy_sound_context,
            slot, (const float *)position, number))
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "enemy.seplay.request-rejected");
}

void recvx_actor_request_enemy_sound(unsigned slot,NJS_POINT3 *position,int sound)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || slot>=s->system.ewk_n || slot>=128u)
        stop(RECVX_ACTOR_SOURCE_INVALID,"enemy.sound.slot-owner");
    const BH_PWORK *actor=&s->actors[slot];
    switch(actor->id) {
    case 10u:
        if(sound!=0x2303 && sound!=0x12300 && sound!=0x12302)
            stop(RECVX_ACTOR_SOURCE_INVALID,"ant.sound.command");
        break;
    case 2u: case 3u: case 4u: case 5u: case 6u: case 7u: case 9u: case 11u:
    case 15u: case 16u: case 19u: case 21u: case 22u: case 23u: case 24u: case 26u: case 27u:
        break;
    case 12u: case 13u: case 14u: case 18u: case 30u: case 31u:
        /* bhEne_CallSE uses sys->enow even when EN18 calls PutAttacker
         * with the EN13 parent, or EN13B emits from arm joint 18.
         * Preserve the caller's position and packed SE word verbatim. */
        enemy_sound_scan_owner(s,slot);
        if(s->dispatch_slot!=(int)slot)
            stop(RECVX_ACTOR_SOURCE_INVALID,"alexia.sound.dispatch-owner");
        if(actor->id==18u || actor->id==31u) {
            const RecvxAlexiaFinalWork *family=&s->alexia_final;
            const BH_PWORK *parent=recvx_actor_source_resolve(s,family->owner);
            const unsigned index=actor->id==31u?24u:1u+actor->type;
            if(!parent || parent->id!=13u || actor->lkwkp!=(const unsigned char *)parent ||
               (actor->id==18u && actor->type>=10u) || family->links[index]!=actor ||
               recvx_actor_source_resolve(s,family->refs[index])!=actor ||
               recvx_actor_source_resolve(s,s->linked_parent[slot])!=parent)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.sound.child-generation");
            if(actor->id==18u) {
                if(position!=(const NJS_POINT3 *)&parent->px)
                    stop(RECVX_ACTOR_SOURCE_INVALID,"alexia.sound.hatch-origin");
            } else if(position!=(const NJS_POINT3 *)&actor->px &&
                      (actor->mlwP!=&parent->mdl[13] || !actor->mlwP->owP ||
                       actor->mlwP->obj_num!=20 || position!=(const NJS_POINT3 *)&actor->mlwP->owP[18].mtx[12])) {
                stop(RECVX_ACTOR_SOURCE_INVALID,"alexia.sound.arm-origin");
            }
        } else if(position!=(const NJS_POINT3 *)&actor->px)
            stop(RECVX_ACTOR_SOURCE_INVALID,"alexia.sound.body-owner");
        break;
    case 17u:
        /* bhEne17_SePlay uses the body for both motion cues and impact SE. */
        enemy_sound_scan_owner(s,slot);
        if(s->dispatch_slot!=(int)slot || position!=(const NJS_POINT3 *)&actor->px)
            stop(RECVX_ACTOR_SOURCE_INVALID,"steve.sound.owner");
        (void)recvx_actor_steve_work(&s->actors[slot]);
        switch(sound) {
        case 0x12300: case 0x12303: case 0x12304: case 0x12307:
        case 0x01002302: case 0x01002308: case 0x01002309:
            break;
        default:
            stop(RECVX_ACTOR_SOURCE_INVALID,"steve.sound.command");
        }
        break;
    case 29u:
        /* The original action callbacks use the live tentacle, not its hit proxies. */
        enemy_sound_scan_owner(s,slot);
        if(actor->type>3u || !actor->exp0)
            stop(RECVX_ACTOR_SOURCE_INVALID,"enemy.sound.caller-family");
        (void)tentacle_work(actor);
        break;
    default:
        stop(RECVX_ACTOR_SOURCE_INVALID,"enemy.sound.caller-family");
    }
    if(!(actor->flg&1u) || !position || sound<0 ||
        !isfinite(position->x) || !isfinite(position->y) || !isfinite(position->z))
        stop(RECVX_ACTOR_SOURCE_INVALID,"enemy.sound.request-input");
    if(!s->enemy_sound_request || s->enemy_sound_request(s->enemy_sound_context,
        slot,(const float*)position,sound))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"enemy sound acceptance required");
}
void recvx_actor_request_player_voice(int n)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    if (!s || n < 0 || n > 65535 || !s->player_voice_request) {
        fprintf(stderr, "Actor player voice owner missing: sound=%d source=%p callback=%p\n",
            n, (void *)s,
            s ? (void *)s->player_voice_request : NULL);
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "player voice service required");
    }
    const int result = s->player_voice_request(s->player_voice_context, (unsigned)n);
    if (n >= 1024 && n <= 1027)
        fprintf(stderr, "Native player voice context: room=%d/%d/%u generation=%llu game_frame=%u "
            "mode=%u/%u/%u/%u hp=%d motion=%u sound=0x%04x result=%d audible=unverified\n",
            (int)s->system.stg_no, (int)s->system.rom_no, s->effect_room_case,
            (unsigned long long)s->room_generation, (unsigned)s->system.gfrm_ct,
            (unsigned)s->player.mode0, (unsigned)s->player.mode1, (unsigned)s->player.mode2,
            (unsigned)s->player.mode3, (int)s->player.hp, (unsigned)s->player.mtn_no, (unsigned)n, result);
    if (result)
        stop(result == -2 ? RECVX_ACTOR_SOURCE_INVALID : RECVX_ACTOR_SOURCE_REQUIRED,
             "player voice acceptance required");
}
/* Original zonzon translation borrows the same immutable payload as motion
 * sampling. No logical-frame truncation or scratch gameplay state is added. */
MN_WORK *recvx_actor_translation_motion(BH_PWORK *actor)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    const int slot = slot_of(s, actor);
    const int parent = slot_of(s, actor ? (BH_PWORK *)actor->lkwkp : NULL);
    size_t count = slot < 0 ? 0 : s->motion_count[slot];
    if (!count && parent >= 0) count = s->motion_count[parent];
    if (!actor || slot < 0 || !actor->mnwP || actor->mtn_no >= count)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "motion translation bank owner required");
    MN_WORK *motion = &actor->mnwP[actor->mtn_no];
    if (!motion->md2P || !motion->frm_num || motion->obj_num == 0 || motion->obj_num > 64u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "motion translation channel required");
    if (s->motion_span) {
        const unsigned char *data = NULL; size_t size = 0;
        /* The callback verifies bank/channel-table identity before we follow
         * md2P. A scalar sample below checks its actual byte extent. */
        if (!s->motion_span(s->service_context, motion, &data, &size) || !data || !size)
            stop(RECVX_ACTOR_SOURCE_REQUIRED, "motion translation physical block owner required");
    }
    if (!motion->md2P[0].p[0])
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "motion translation channel required");
    return motion;
}

RecvxActorTranslationFrame recvx_actor_translation_frame(BH_PWORK *actor,
    const MN_WORK *motion, int frame)
{
    /* The original creates this address before testing whether a sample is
     * needed. Defer byte access/extent rejection until its actual source read. */
    const RecvxActorTranslationFrame operand = {actor, motion, frame};
    return operand;
}

float recvx_actor_translation_read(RecvxActorTranslationFrame operand, int scalar)
{
    if (scalar < -3 || scalar > 2 || (scalar < 0 && operand.frame == 0))
        stop(RECVX_ACTOR_SOURCE_INVALID, "motion translation scalar invalid");
    if (operand.frame < 0)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "motion translation source frame required");
    RecvxActorSourceState *s = recvx_actor_source_active;
    const MN_WORK *motion = operand.motion;
    const unsigned frame = (unsigned)operand.frame - (scalar < 0 ? 1u : 0u);
    const unsigned axis = (unsigned)(scalar < 0 ? scalar + 3 : scalar);
    const unsigned char *channel = motion->md2P[0].p[0];
    if (s->motion_span) {
        const unsigned char *data = NULL; size_t size = 0;
        if (!s->motion_span(s->service_context, motion, &data, &size) || !data || !size)
            stop(RECVX_ACTOR_SOURCE_REQUIRED, "motion translation physical block owner required");
        check_motion_read_for(operand.actor, data, size, channel, frame, 12u,
            "bhEne_GetTranslateMtn/2");
    } else if (frame >= motion->frm_num) {
        /* Independent fixtures have no evidence for physical tail reads. */
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "motion translation storage extent required");
    }
    /* A prior triplet is in the same admitted payload, not the current
     * NJS_MKEY.key[3] subobject. memcpy also avoids typed aliasing. */
    float value;
    memcpy(&value, channel + (size_t)frame * 12u + (size_t)axis * sizeof(value), sizeof(value));
    if (!isfinite(value))
        stop(RECVX_ACTOR_SOURCE_INVALID, "motion translation key nonfinite");
    return value;
}

float recvx_actor_translation_delta(float value)
{
    if (!isfinite(value))
        stop(RECVX_ACTOR_SOURCE_INVALID, "motion translation delta nonfinite");
    return value;
}

void recvx_actor_translation_round(BH_PWORK *actor)
{
    /* Source njCalcPoint has already published px/py/pz. Keep those writes
     * if the following original float-to-int quantization is malformed. */
    const float scaled = 100.0f * (0.001f + actor->py);
    if (!isfinite(scaled) || scaled < (float)INT_MIN || scaled >= 2147483648.0f)
        stop(RECVX_ACTOR_SOURCE_INVALID, "motion translation height integer range invalid");
}

void recvx_actor_translation_speed(BH_PWORK *actor)
{
    if (!isfinite(actor->spd))
        stop(RECVX_ACTOR_SOURCE_INVALID, "motion translation speed nonfinite");
}

void bhEne_GetTranslateMtn(BH_PWORK *actor, int frame, int mode)
{
    if (!actor) stop(RECVX_ACTOR_SOURCE_INVALID, "motion translation actor invalid");
    recvx_raw_bhEne_GetTranslateMtn(actor, frame, mode);
}

void bhEne_GetTranslateMtn2(BH_PWORK *actor, int frame, int mode)
{
    if (!actor) stop(RECVX_ACTOR_SOURCE_INVALID, "motion translation2 actor invalid");
    recvx_raw_bhEne_GetTranslateMtn2(actor, frame, mode);
}
void ikou(BH_PWORK *a,NJS_POINT3 *p,int add_dir)
{
    if (!a || !p)
        stop(RECVX_ACTOR_SOURCE_INVALID,"zombie steering arguments invalid");
    recvx_raw_ikou(a,p,add_dir);
}

void recvx_actor_enemy_vibration(int attribute, int pattern)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    if (attribute != 1 || pattern < 9 || pattern > 12)
        stop(RECVX_ACTOR_SOURCE_INVALID,"enemy.vibration.operand");
    if (!s->vibration_request || s->vibration_request(s->vibration_context,
            (unsigned)attribute, (unsigned)pattern))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie vibration acceptance required");
}

void bhEne_SetVibration(int action)
{
    recvx_raw_bhEne_SetVibration(action);
}

void bhEne_Event(BH_PWORK *actor)
{
    if(actor->ct2<0 || actor->ct2>=15)
        stop(RECVX_ACTOR_SOURCE_INVALID,"enemy Event table index invalid");
    recvx_raw_bhEne_Event(actor);
}

void bhSubpl(BH_PWORK *actor)
{
    static unsigned id91_samples;
    if(!((actor->id>=40 && actor->id<=52) || (actor->id>=57 && actor->id<=70) ||
         (actor->id>=72 && actor->id<=99)) ||
       !(actor->mode0==0 || actor->mode0==1 || actor->mode0==5 || actor->mode0==6) ||
       (actor->mode0==1 && (actor->mode2!=0 || actor->ct2<0 || actor->ct2>=15)) ||
       (actor->mode0>=5 && (actor->ct2<0 || actor->ct2>=15)))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"subpl dispatch state required");
    if (actor->id == 91u && ((id91_samples++ % 60u) == 0u))
        fprintf(stderr,
            "Monitor ID91 subpl dispatch: mode=%u/%u/%u/%u ct=%d/%d/%d/%d "
            "flg=0x%08x flg2=0x%08x exp0_flags=0x%08x linked=%p\n",
            actor->mode0, actor->mode1, actor->mode2, actor->mode3,
            actor->ct0, actor->ct1, actor->ct2, actor->ct3, actor->flg, actor->flg2,
            actor->exp0 ? *(const unsigned *)(actor->exp0 + 0x40) : 0u,
            (void *)actor->lkwkp);
    recvx_raw_bhSubpl(actor);
}

/* The initializer has its own complete admission/restoration boundary.
 * The source Mode0 table calls this while already inside a pool frame. */
static void zombie_initialize_entered(RecvxActorSourceState *s, BH_PWORK *actor);

void bhEne01_Init(BH_PWORK *actor)
{
    zombie_initialize_entered(recvx_actor_source_active,actor);
}

int bhEne01_SetMtn(BH_PWORK *actor)
{
    (void)zombie_work(actor);
    ML_WORK *owner=actor->mlwP;
    if(!owner || !owner->objP || !owner->owP || owner->obj_num<12 || owner->obj_num>64)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie model view required");
    const unsigned flags=*(unsigned*)(actor->exp0+0x40);
    if(flags&0x80000000u) {
        const int slot=slot_of(recvx_actor_source_active,actor);
        BH_PWORK *parent=(BH_PWORK*)actor->lkwkp;
        if(slot<0 || recvx_actor_source_resolve(recvx_actor_source_active,
            recvx_actor_source_active->linked_parent[slot])!=parent)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie motion parent required");
        (void)zombie_work(parent);
        if((*(unsigned*)(parent->exp0+0x40)&0x8000000u) && actor->exp0[0x2c]>=8)
            stop(RECVX_ACTOR_SOURCE_INVALID,"zombie linked rotation table index invalid");
    }
    const int frame=actor->frm_no/65536;
    if((flags&0x10000000u) && ((actor->mtn_no==8 || actor->mtn_no==120) ? frame<0 || frame>=71 :
        (actor->mtn_no==85 || actor->mtn_no==121) ? frame<0 || frame>=70 : frame<0))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie shape frame required");
    return recvx_raw_bhEne01_SetMtn(actor);
}

void bhEne01(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=1 || !(actor->flg&1) || actor->mode0>6 || actor->type>=16)
        stop(RECVX_ACTOR_SOURCE_INVALID,"zombie controller identity invalid");
    (void)zombie_work(actor);
    if((*(unsigned*)(actor->exp0+0x40)&0x20000u) &&
       (s->player.mode0==4 || s->player.mode0==6) && s->player.mode2>=2)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie player damage dispatch required");
    if(!actor->mlwP || !actor->mlwP->objP || !actor->mlwP->owP || actor->mlwP->obj_num<12)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie controller model required");
    if(actor->exp1) {
        BH_PWORK *body=recvx_actor_source_resolve(s,s->primary_child[slot]);
        if(body!=(BH_PWORK*)actor->exp1)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie controller body generation required");
        (void)zombie_work(body);
    }
    if(actor->flg&0x80) {
        const int parent=slot_of(s,(BH_PWORK*)actor->lkwkp);
        if(parent<0 || recvx_actor_source_resolve(s,s->linked_parent[slot])!=&s->actors[parent])
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie controller parent generation required");
        (void)zombie_work(&s->actors[parent]);
    }
    RecvxEnemyWounds *wound=&s->wounds[slot];
    if(s->zombie[slot].head_severed && wound->head_age<64u)++wound->head_age;
    for(unsigned i=0;i<2;++i)
        if(wound->legs[i].active && wound->legs[i].age<64u)++wound->legs[i].age;
    RecvxZombieSourceExpansion *fact=&s->zombie[slot];
    const int alive_before=actor->hp>=0;
    fact->damage_weapon=fact->damage_volley=0;
    recvx_raw_bhEne01(actor);
    if(recvx_actor_terminal(s,actor))actor->stflg&=~0x800u;
    if(!(actor->flg&0x80u) && fact->owner_generation==s->slot_generation[slot] && !fact->death_order) {
        /* The type-specific checks can sever the head after DamageAdd.
         * Keep lethal attribution through knockdown until Die is selected. */
        if(actor->hp>=0)fact->lethal_weapon=fact->lethal_volley=0;
        else {
            if(alive_before) {
                fact->lethal_weapon=fact->damage_weapon;
                fact->lethal_volley=fact->damage_volley;
            }
            if(actor->mode0==4u && s->enemy_deaths!=UINT64_MAX)
                fact->death_order=++s->enemy_deaths;
        }
    }
    if(!(actor->flg&4u))fact->impact_weapon=fact->impact_volley=0;
    zombie_drag_step(s,actor,wound);
    /* Source discarded/consumed this impact; never carry enhancement into a later hit. */
    if(!(actor->flg&4u)) {
        const int impact_slot=slot_of(s,actor);
        s->critical_pending[impact_slot]=s->critical_damage[impact_slot]=0;
        s->handgun_kill_pending[impact_slot]=0;
    }
}

void npSetMemoryL(void *destination,size_t words,int value)
{
    /* Existing source callers own the full writable extent. Keep host size_t
     * admission outside the original uint32 word loop; do not truncate it. */
    if(words>UINT_MAX || words>SIZE_MAX/sizeof(unsigned int) ||
       (words && (!destination || (uintptr_t)destination%_Alignof(unsigned int))))
        stop(RECVX_ACTOR_SOURCE_INVALID,"word writer range/alignment invalid");
    recvx_raw_npSetMemoryL((unsigned int*)destination,(unsigned int)words,value);
}

int bhSetShadow(char *joints,unsigned char *parent,int node,float x,float y,float z)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,(BH_PWORK*)parent);
    if(slot<0 || !parent || !s->slot_generation[slot] ||
       !isfinite(x) || !isfinite(y) || !isfinite(z) || node<0)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"shadow parent allocation required");
    if(joints && (!s->actors[slot].mlwP || (unsigned)node>=s->actors[slot].mlwP->obj_num))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"shadow type0 parent node required");
    /* Original type1 allocation never reads a model/joint. The same credential
     * survives normal full-pool drop and parent inactive retirement. */
    if(!joints)s->shadow_parent_generation[slot]=s->slot_generation[slot];
    const int result=recvx_raw_bhSetShadow(joints,parent,node,x,y,z);
    if(result < -1 || result>=512)stop(RECVX_ACTOR_SOURCE_INVALID,"shadow allocation index invalid");
    if(result>=0)s->effect_parent[result]=reference(s,(BH_PWORK *)parent);
    return result;
}

static unsigned read_short(const unsigned char *p) { return p[0]|(unsigned)p[1]<<8; }

short *recvx_actor_adult_albinoid_plist(NJS_CNK_OBJECT *object,int index)
{
    NJS_CNK_MODEL *model=object->model; /* object came from the checked room node. */
    if(!model || !model->plist || index<0)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.material-stream");
    const unsigned char *bytes=(const unsigned char *)model->plist;
    size_t at=0;
    int ordinal=0;
    while(at<=model->plist_size && model->plist_size-at>=2u) {
        const unsigned head=bytes[at];
        at+=2;
        if(head==255u)return model->plist; /* Source decides miss vs required address. */
        if(model->plist_size-at<2u)break;
        if(head==8u) { at+=2; continue; }
        const int material=head>=17u && head<24u;
        if(!material && !(head>=64u && head<67u) && !(head>=56u && head<=58u))break;
        const unsigned words=read_short(bytes+at);
        at+=2;
        if(words>INT16_MAX || (size_t)words*2u>model->plist_size-at)break;
        if(material && ordinal++==index) {
            if(words<(head==19u || head==23u?4u:2u))break;
            return model->plist;
        }
        at+=(size_t)words*2u;
    }
    stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.material-stream-extent");
}

void npSetAllMatColor(NJS_CNK_OBJECT *objects,int count,unsigned color)
{
    if(!objects || count<0 || count>64)stop(RECVX_ACTOR_SOURCE_INVALID,"material object range invalid");
    /* Validate the exact source walk, including its terminating 16-bit token.
     * Source owns the subsequent byte writes in the caller-owned mutable copy. */
    for(int i=0;i<count;++i)if(objects[i].model && !(objects[i].evalflags&8)) {
        const NJS_CNK_MODEL *model=objects[i].model;
        const unsigned char *p=(const unsigned char*)model->plist;
        size_t offset=0;
        if(!p || (uintptr_t)p%2)stop(RECVX_ACTOR_SOURCE_INVALID,"material stream alignment invalid");
        for(;;) {
            if(offset>model->plist_size || model->plist_size-offset<2)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"material stream terminator required");
            const unsigned head=p[offset];offset+=2;
            if(head==255)break;
            if(head==8) {
                if(model->plist_size-offset<2)stop(RECVX_ACTOR_SOURCE_REQUIRED,"material texture word required");
                offset+=2;continue;
            }
            if(!((head>=64 && head<67) || (head>=17 && head<24) || (head>=56 && head<59)))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"material source opcode required");
            if(model->plist_size-offset<2)stop(RECVX_ACTOR_SOURCE_REQUIRED,"material chunk size required");
            const unsigned words=read_short(p+offset);
            if(words>INT16_MAX)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"material signed chunk size required");
            const size_t bytes=(size_t)words*2;
            if(bytes>model->plist_size-offset-2 ||
               ((head==17 || head==21) && bytes<4) ||
               ((head==19 || head==23) && bytes<8))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"material chunk payload required");
            offset+=2+bytes;
        }
    }
    recvx_raw_npSetAllMatColor(objects,count,color);
}

void bhClrUseKaidanFlag(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    ATR_WORK *at=(ATR_WORK*)actor->kdnp;
    if(at) {
        const uintptr_t p=(uintptr_t)at,base=(uintptr_t)s->room.etcp,extra=(uintptr_t)s->system.metcp;
        const int in_room=base && p>=base && p-base<(size_t)s->room.etc_n*sizeof(*at) && (p-base)%sizeof(*at)==0;
        const int in_extra=extra && p>=extra && p-extra<(size_t)s->system.metc_n*sizeof(*at) && (p-extra)%sizeof(*at)==0;
        if(!in_room && !in_extra)stop(RECVX_ACTOR_SOURCE_REQUIRED,"stair collision owner required");
        if(at->prm3==255) {
            const int idx=actor->kdnidx;
            const int room=idx>=0 && idx<s->room.etc_n;
            const int local=room?idx:idx-s->room.etc_n;
            const int neighbor=local+(at->prm0==0?1:-1);
            if(local<0 || neighbor<0 || (unsigned)local>=(room?(unsigned)s->room.etc_n:s->system.metc_n) ||
               (unsigned)neighbor>=(room?(unsigned)s->room.etc_n:s->system.metc_n))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"stair adjacent record required");
        } else if(!s->room.etcp || at->prm3>=s->room.etc_n)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"stair paired record required");
    }
    recvx_raw_bhClrUseKaidanFlag(actor);
}

static void check_motion_read_for(const BH_PWORK *actor, const unsigned char *data, size_t size,
    const void *channel, unsigned frame, size_t stride, const char *caller)
{
    const uintptr_t pointer = (uintptr_t)channel, base = (uintptr_t)data;
    if (pointer < base || pointer - base > size || pointer % (stride == 12u ? 4u : 2u) ||
        (size_t)frame + 1u > (size - (size_t)(pointer - base)) / stride) {
        RecvxActorSourceState *s = recvx_actor_source_active;
        fprintf(stderr, "Native boundary failure: boundary=actor.motion.sample caller=%s generation=%llu slot=%d id=%u type=%u motion=%u frame=%d sample=%u stride=%zu block_bytes=%zu channel_offset=%llu\n",
            caller, (unsigned long long)s->room_generation, slot_of(s, actor), actor->id,
            actor->type, actor->mtn_no, actor->frm_no, frame, stride, size,
            (unsigned long long)(pointer - base));
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "actor.motion.sample physical block extent required");
    }
}

static void check_motion_read(const BH_PWORK *actor, const unsigned char *data, size_t size,
    const void *channel, unsigned frame, size_t stride)
{
    check_motion_read_for(actor, data, size, channel, frame, stride, "bhSetMotion");
}

void recvx_actor_player_pouch_motion(BH_PWORK *actor,int node)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(actor!=&s->player || !actor->mnwP || actor->mtn_no>=s->player_motion_count ||
       node<0 || node>=64 || actor->frm_no<0)
        recvx_actor_source_require("player.firearm.pouch-motion-owner");
    const MN_WORK *motion=&actor->mnwP[actor->mtn_no];
    const char *remap=NULL;size_t remap_size=64;
    if((actor->mtn_md&2) && recvx_actor_motion_remap(actor->mtn_tp,&remap,&remap_size))
        recvx_actor_source_require("player.firearm.pouch-motion-remap");
    if(remap && (size_t)node>=remap_size)
        recvx_actor_source_require("player.firearm.pouch-motion-node");
    const int channel=remap?remap[node]:node;
    if(!motion->datP || !motion->md2P || channel<0 || channel>=64 || (unsigned)channel>=motion->obj_num)
        recvx_actor_source_require("player.firearm.pouch-motion-channel");
    if(motion->md2P[channel].p[1]) {
        const unsigned char *data=NULL;size_t size=0;
        const unsigned frame=(unsigned)actor->frm_no>>16;
        if(s->motion_span) {
            if(!s->motion_span(s->service_context,motion,&data,&size) || !data || !size)
                recvx_actor_source_require("player.firearm.pouch-motion-span");
            check_motion_read_for(actor,data,size,motion->md2P[channel].p[1],frame,6u,"GetOneObjectMotion");
        } else if(frame>=motion->frm_num)
            recvx_actor_source_require("player.firearm.pouch-motion-frame");
    }
}

/* Keep all authored channels without extending the geometry tree. Ordinary,
 * non-remapped full actors may own animation-only tail poses. Linked/sliced
 * and remapped layouts still require their concrete mapping. */
static RecvxActorMotionTail *motion_tail(BH_PWORK *actor,int node,int mode)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    const unsigned index=actor==&s->player?128u:(unsigned)slot;
    const size_t count=actor==&s->player?s->player_motion_count:slot<0?0:s->motion_count[slot];
    if(!s->entered || index>=129u || !count || !actor->mnwP || actor->mtn_no>=count ||
       !model_descriptor_owned(s,actor->mlwP) || actor->mlwP!=&actor->mdl[0] ||
       actor->mdl_no || (actor->flg&0x80u) || (mode&2) || node<0 || node>=64)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"actor.motion.tail-layout required");
    if(!s->motion_tail_model || !s->motion_tail_model(s->service_context,actor))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"actor.motion.tail-full-model-owner required");
    const ML_WORK *model=actor->mlwP;
    const MN_WORK *motion=&actor->mnwP[actor->mtn_no];
    if(!model->objP || !model->owP || !model->obj_num || model->obj_num>=64u ||
       motion->obj_num<=model->obj_num || motion->obj_num>64u || (unsigned)node>=motion->obj_num)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"actor.motion.tail-channel required");
    if((s->model_object && (!s->model_object(s->service_context,model,0u) ||
         !s->model_object(s->service_context,model,model->obj_num-1u))) ||
       (s->model_joint && (!s->model_joint(s->service_context,model,0u) ||
         !s->model_joint(s->service_context,model,model->obj_num-1u))))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"actor.motion.tail-geometry-owner required");
    RecvxActorMotionTail *tail=&s->motion_tail[index];
    const uint64_t epoch=index==128u?1u:s->slot_generation[index];
    if(tail->room_generation!=s->room_generation || tail->slot_generation!=epoch ||
       tail->geometry!=model->objP || tail->work!=model->owP || tail->geometry_count!=model->obj_num) {
        memset(tail,0,sizeof(*tail));
        tail->room_generation=s->room_generation;tail->slot_generation=epoch;
        tail->geometry=model->objP;tail->work=model->owP;tail->geometry_count=model->obj_num;
        fprintf(stderr,"Native motion tail: generation=%llu slot=%u epoch=%llu geometry=%u channels=%u policy=non-rendering-pose\n",
            (unsigned long long)s->room_generation,index,(unsigned long long)epoch,model->obj_num,motion->obj_num);
    }
    return tail;
}

static int motion_geometry_node(BH_PWORK *actor,int node)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(node<0 || node>=64 || !model_descriptor_owned(s,actor->mlwP) ||
       !actor->mlwP->objP || !actor->mlwP->owP)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"actor.motion.node-owner required");
    return (unsigned)node<actor->mlwP->obj_num;
}

unsigned recvx_actor_motion_flags(BH_PWORK *actor,int node,int mode)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!motion_geometry_node(actor,node)) { (void)motion_tail(actor,node,mode);return 0; }
    if(s->model_joint && !s->model_joint(s->service_context,actor->mlwP,(unsigned)node))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"actor.motion.work-owner required");
    return actor->mlwP->owP[node].flg;
}

float *recvx_actor_motion_position(BH_PWORK *actor,int node,int mode)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!motion_geometry_node(actor,node))return motion_tail(actor,node,mode)->pose[node].position;
    if(s->model_object && !s->model_object(s->service_context,actor->mlwP,(unsigned)node))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"actor.motion.pose-owner required");
    return actor->mlwP->objP[node].pos;
}

int *recvx_actor_motion_angles(BH_PWORK *actor,int node,int mode)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!motion_geometry_node(actor,node))return motion_tail(actor,node,mode)->pose[node].angles;
    if(s->model_object && !s->model_object(s->service_context,actor->mlwP,(unsigned)node))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"actor.motion.pose-owner required");
    return actor->mlwP->objP[node].ang;
}

int recvx_actor_source_set_motion(BH_PWORK *actor,int add,int mode,void *type)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    const int parent=slot_of(s,(BH_PWORK*)actor->lkwkp);
    size_t count=actor==&s->player?s->player_motion_count:slot<0?0:s->motion_count[slot];
    if(!count && parent>=0)count=s->motion_count[parent];
    if(actor==&s->player && actor->mnwP && s->dispatch_slot>=0 &&
       (unsigned)s->dispatch_slot<s->system.ewk_n && s->slot_generation[s->dispatch_slot] &&
       (s->actors[s->dispatch_slot].id==12u || s->actors[s->dispatch_slot].id==13u || s->actors[s->dispatch_slot].id==14u ||
        s->actors[s->dispatch_slot].id==17u ||
        s->actors[s->dispatch_slot].id==15u ||
        s->actors[s->dispatch_slot].id==23u) &&
       s->actors[s->dispatch_slot].mnwP==actor->mnwP)
        count=actor->mnwP==s->system.rmthp ? s->room_motion_count : s->motion_count[s->dispatch_slot];
    if((actor->id==6u || actor->id==11u || actor->id==12u || actor->id==13u || actor->id==14u || actor->id==30u || actor->id==17u || actor->id==25u) && slot>=0 && actor->mnwP && actor->mnwP==s->system.rmthp)
        count=s->room_motion_count;
    if(actor->id==27u && slot>=0 && actor->mnwP==s->egg_motion)
        count=s->egg_motion_count;
    /* Linked worm shares its zombie parent's motion bank; the original grab
     * redirects lkwkp to the player while exp1 retains the spawn parent. */
    if(actor->id==0x23u && slot>=0) {
        const BH_PWORK *donor=recvx_actor_source_resolve(s,s->linked_parent[slot]);
        if(!donor || donor->id!=1u || actor->exp1!=(const unsigned char *)donor ||
           !actor->mnwP || (actor->mnwP!=donor->mnwP && actor->mnwP!=s->system.emtp[1]))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie.worm.motion-donor");
        count=actor->mnwP==s->system.rmthp?s->room_motion_count:s->motion_count[s->linked_parent[slot].slot];
    }
    if((slot<0 && actor!=&s->player) || actor->mtn_no>=count || !actor->mnwP)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie motion bank owner required");
    const MN_WORK *motion=&actor->mnwP[actor->mtn_no];
    /* A valid allocated bank may contain authored empty slots. The original
     * bhSetMotion explicitly returns without touching the actor for datP=NULL. */
    if(!motion->datP) {
        if(motion->md2P || motion->frm_num || motion->obj_num || motion->atrP)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"incomplete source motion clip required");
        return bhSetMotion(actor,add,mode,type);
    }
    /* Authored empty clips return before reading any model descriptor. */
    if(!model_descriptor_owned(s,actor->mlwP) || !actor->mlwP->objP || !actor->mlwP->owP)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie motion model owner required");
    if(!motion->md2P || !motion->frm_num || !motion->obj_num ||
       motion->obj_num>64 || actor->frm_no<0)
        {
            static char reason[160];
            fprintf(stderr,"Native boundary failure: boundary=actor.motion.sample caller=bhSetMotion generation=%llu slot=%d id=%u type=%u motion=%u frame=%d frames=%u add=%d mode=0x%x room_bank=%u id_bank=%u\n",
                (unsigned long long)s->room_generation,slot,actor->id,actor->type,
                actor->mtn_no,actor->frm_no,motion->frm_num,add,mode,
                actor->mnwP==s->system.rmthp,actor->id<128 && actor->mnwP==s->system.emtp[actor->id]);
            snprintf(reason, sizeof(reason),
                "zombie motion clip required (slot=%d motion=%u frame=%d bank=%p clip=%p/%u/%u/%u)",
                slot, actor->mtn_no, actor->frm_no, (void *)actor->mnwP,
                (void *)motion->datP, motion->frm_num, motion->obj_num,
                motion->md2P ? 1u : 0u);
            stop(RECVX_ACTOR_SOURCE_REQUIRED, reason);
        }
    if(motion->frm_num>32767u || add>INT_MAX-actor->frm_no ||
       (actor->hokan_count>0 && !isfinite((1.0f/actor->hokan_count)-(0.000015258789f*actor->hokan_rate))))
        stop(RECVX_ACTOR_SOURCE_INVALID,"motion fixed-point range invalid");
    const unsigned char *data = NULL;
    size_t size = 0;
    const unsigned frame = (unsigned)actor->frm_no >> 16;
    if (s->motion_span) {
        if (!s->motion_span(s->service_context, motion, &data, &size) || !data || !size)
            stop(RECVX_ACTOR_SOURCE_REQUIRED, "actor.motion.sample block owner required");
    } else if (frame >= motion->frm_num) {
        /* Synthetic/source-only banks have no independently proven tail. */
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "actor.motion.sample storage extent required");
    }
    /* Admit only generated source-owned remap tables. Bounds follow the
     * original sampler: NormalHokan consumes masked channels; other samplers
     * advance the table but retain the channel for a masked work node. */
    const char *remap=NULL;size_t remap_size=64;
    if((mode&2) && recvx_actor_motion_remap(type,&remap,&remap_size))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"actor.motion.remap table owner required");
    if(!(mode&8) && !(motion->flg&0x30) && !motion->md2P[0].p[0])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie motion traversal required");
    const int normal_hokan = actor->hokan_count && !(mode & 8) &&
        !(motion->flg & 0x20) && (motion->flg & 0x10);
    const int slow = (mode & 8) || (motion->flg & 0x20);
    const int fast = !slow && !(motion->flg & 0x10);
    const unsigned next = frame + 1u >= motion->frm_num ? 0 : frame + 1u;
    if (data && fast)
        check_motion_read(actor, data, size, motion->md2P[0].p[0], frame, 12u);
    unsigned channels = 0;
    for (unsigned cursor = 0; channels < motion->obj_num; ++cursor) {
        if(cursor>=remap_size)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"actor.motion.remap table extent required");
        const unsigned node=remap?(unsigned char)remap[cursor]:cursor;
        const unsigned work_flags=recvx_actor_motion_flags(actor,(int)node,mode);
        if (work_flags & 4u) {
            if (normal_hokan)++channels;
            continue;
        }
        if (data) {
            const NJS_MDATA2_MOD *channel = &motion->md2P[channels];
            if (!fast && channel->p[0]) {
                check_motion_read(actor, data, size, channel->p[0], frame, 12u);
                if (slow) check_motion_read(actor, data, size, channel->p[0], next, 12u);
            }
            if (!(work_flags & 2u) && channel->p[1]) {
                check_motion_read(actor, data, size, channel->p[1], frame, 6u);
                if (slow) check_motion_read(actor, data, size, channel->p[1], next, 6u);
            }
        }
        ++channels;
    }
    if (data && motion->atrP)
        check_motion_read(actor, data, size, motion->atrP, frame, 2u);
    return bhSetMotion(actor,add,mode,type);
}

static void zombie_initialize_entered(RecvxActorSourceState *s, BH_PWORK *actor)
{
    const int slot=slot_of(s,actor);
    if(slot<0 || actor->id!=1 || actor->type>=16)
        stop(RECVX_ACTOR_SOURCE_INVALID,"zombie initializer identity invalid");
    if(!actor->mlwP || !actor->mlwP->objP || !actor->mlwP->owP || actor->mlwP->obj_num<12 ||
       !actor->mnwP || !s->random_state || !s->model)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie initializer owners required");
    for(unsigned i=0;i<(unsigned)slot;++i) {
        BH_PWORK *prior=&s->actors[i];
        if(prior->id==1 && (prior->flg&1) && !(prior->flg&0x80)) (void)zombie_work(prior);
    }
    if(actor->exp0) {
        RecvxZombieSourceExpansion *work=zombie_work(actor);
        if(actor->exp1 && recvx_actor_source_resolve(s,s->primary_child[slot])!=(BH_PWORK*)actor->exp1)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie primary child generation required");
        for(unsigned i=0;i<7;++i)if(work->children[i] &&
            recvx_actor_source_resolve(s,work->child_refs[i])!=work->children[i])
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie preserved child generation required");
    }
    if((actor->flg&0x80) || (actor->exp0 && (*(unsigned*)(actor->exp0+0x40)&0x80000000u))) {
        const int parent=slot_of(s,(BH_PWORK*)actor->lkwkp);
        if(parent<0 || recvx_actor_source_resolve(s,s->linked_parent[slot])!=&s->actors[parent])
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie initializer parent required");
    }
    const ML_WORK before=*actor->mlwP;
    recvx_raw_zombie_init(actor);
    if((actor->flg&0x80) && (actor->mlwP->objP!=before.objP || actor->mlwP->owP!=before.owP ||
       actor->mlwP->obj_num!=before.obj_num))
        stop(RECVX_ACTOR_SOURCE_INVALID,"zombie initializer model slice restoration invalid");
    RecvxZombieSourceExpansion *work=zombie_work(actor);
    for(unsigned i=0;i<9;++i)work->child_refs[i]=work->children[i]?reference(s,work->children[i]):(RecvxActorSourceRef){0};
    fprintf(stderr,"Zombie source initialized: boundary=enemy.zombie.init slot=%d generation=%llu epoch=%llu mdlver=%u mode=%u/%u hat=%u caller=%s\n",
        slot,(unsigned long long)s->room_generation,(unsigned long long)s->slot_generation[slot],
        actor->mdlver,actor->mode0,actor->mode1,work->children[5]!=NULL,s->dispatch_slot>=0?"bhEne01":"room-entry");
}

int recvx_actor_source_zombie_init(RecvxActorSourceState *s,RecvxActorSourceRef ref)
{
    BH_PWORK *actor=recvx_actor_source_resolve(s,ref);
    if(!actor || actor->id!=1 || actor->type>=16)return RECVX_ACTOR_SOURCE_INVALID;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    const int snapshot=borrow_model_views(s);
    if(snapshot) {s->result=snapshot;return leave(s);}
    if(!setjmp(s->escape))zombie_initialize_entered(s,actor);
    return leave(s);
}

static void service(RecvxActorSourceService callback, BH_PWORK *actor, const char *name)
{
    if (!callback) stop(RECVX_ACTOR_SOURCE_REQUIRED, name);
    const int result = callback(recvx_actor_source_active->service_context, actor);
    if (result) stop(result, name);
}

/* Parent identity is resolved by each caller before this descriptor is read.
 * No geometry or whole-tree admission belongs before the source joint read. */
static int parent_joint_owned(RecvxActorSourceState *s, const BH_PWORK *parent, int node)
{
    return parent && node >= 0 && s->model_joint &&
        s->model_joint(s->service_context, parent->mlwP, (unsigned)node);
}

/* These helpers run at original source pointer operands. A rejected later
 * object/joint retains the root and all prior node matrix operations. */
NJS_CNK_OBJECT *recvx_actor_model_object(ML_WORK *model, int node)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(node<0)stop(RECVX_ACTOR_SOURCE_INVALID,"model object index invalid");
    if(!s->model_object || !s->model_object(s->service_context,model,(unsigned)node))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"model object storage owner required");
    return &model->objP[node];
}

void recvx_actor_model_flags_publish(ML_WORK *model, int node)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(node<0)stop(RECVX_ACTOR_SOURCE_INVALID,"model flags index invalid");
    if(s->model_flags_prefix_failed || !s->model_flags_publish ||
        !s->model_flags_publish(s->service_context,model,(unsigned)node)) {
        s->model_flags_prefix_failed=1;
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"model flags projection owner required; source prefix retained");
    }
}

NJS_MATRIX *recvx_actor_model_joint_matrix(ML_WORK *model, int node)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(node<0)stop(RECVX_ACTOR_SOURCE_INVALID,"model joint index invalid");
    if(!s->model_joint || !s->model_joint(s->service_context,model,(unsigned)node))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"model joint storage owner required");
    return &model->owP[node].mtx;
}

/* Damage effects demand the descriptor count before any source work writes.
 * Geometry and joint ownership are separate, deferred original operands. */
ML_WORK *recvx_actor_damage_effect_model(ML_WORK *model)
{
    if(!model_descriptor_owned(recvx_actor_source_active,model))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"damage-effect model descriptor owner required");
    return model;
}

/* Keep O_WORK's type at the source direction/distance operand. */
O_WORK *recvx_actor_model_joint_work(ML_WORK *model,int node)
{
    (void)recvx_actor_model_joint_matrix(model,node);
    return &model->owP[node];
}

NJS_MATRIX *recvx_actor_fix_parent_matrix(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 && actor!=&s->player)stop(RECVX_ACTOR_SOURCE_REQUIRED,"fix-offset linked child owner required");
    const O_WRK *parent=recvx_actor_source_link_parent(s,actor);
    if(!parent)stop(RECVX_ACTOR_SOURCE_REQUIRED,"fix-offset linked parent generation required");
    return recvx_actor_model_joint_matrix(parent->mlwP,actor->lkono);
}

void bhControlMask(BH_PWORK *actor) { service(recvx_actor_source_active->mask, actor, "source MASK service required"); }
void bhCalcModel(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s->original_model) { service(s->model,actor,"source model service required");return; }
    /* The original root writes precede its final tree consumption. The
     * concrete tree service owns model/geometry/work admission at that point;
     * FinishRoom supplies typed tree borrows instead of actor objP/owP. */
    if(!s->model_matrix || !s->model_matrix(s->service_context,actor))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"model matrix storage owner required");
    if(actor->flg&0x80) {
        const O_WRK *parent=recvx_actor_source_link_parent(s,actor);
        if(!parent || actor->lkono<0 || !s->model_joint ||
           !s->model_joint(s->service_context,parent->mlwP,(unsigned)actor->lkono))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"model linked matrix owner required");
    }
    BH_PWORK *previous=s->model_actor;s->model_actor=actor;
    recvx_raw_bhCalcModel(actor);s->model_actor=previous;
}

void bhCalcTree(float (*matrix)[16],ML_WORK *model)
{
    RecvxActorSourceState *s=recvx_actor_source_active;BH_PWORK *actor=s->model_actor;
    if(!actor || matrix!=actor->mtx || model!=actor->mlwP)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"model tree caller owner required");
    service(s->model,actor,"source model tree service required");
}
int recvx_actor_source_draw_model(RecvxActorSourceState *s,unsigned slot,
    unsigned state_flags,int enemy_object,int *evaluated)
{
    if(!s || !evaluated || slot>=s->system.ewk_n || slot>=128u)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    *evaluated=0;
    if(s->draw_model_prefix_failed || s->spider_prefix_failed ||
       s->model_flags_prefix_failed || s->zombie_worm_prefix_failed) {
        s->failure="enemy.draw.previous-model-prefix: retire room before retry";
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    BH_PWORK *actor=&s->actors[slot];
    /* bhDrawEneObject has its own outer gate. Both callers evaluate the
     * model before clipping or checking the model's hidden bit. */
    if(!(actor->flg&1u) || (actor->stflg&0x41000000u))return 0;
    if(!enemy_object && ((actor->flg&0x80000000u) ||
       (!(state_flags&0x20u) && (actor->mdflg&0x200u))))return 0;
    const O_WRK *parent=NULL;
    if((actor->flg&0x80u) && (!enemy_object || (actor->mdflg&4u))) {
        parent=recvx_actor_source_link_parent(s,actor);
        if(!parent) {s->failure="enemy.draw.link-parent-generation";return RECVX_ACTOR_SOURCE_REQUIRED;}
        if(!enemy_object && (parent->stflg&0x1000000u))return 0;
    }
    if(!(actor->mdflg&4u))return 0;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        /* Facade checks precede any original matrix write. */
        if(!s->model_matrix || !s->model_matrix(s->service_context,actor))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"enemy.draw.matrix-owner");
        if(parent && (actor->lkono<0 || !s->model_joint ||
           !s->model_joint(s->service_context,parent->mlwP,(unsigned)actor->lkono)))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"enemy.draw.joint-owner");
        s->draw_model_prefix_failed=1;
        bhCalcModel(actor);
        s->draw_model_prefix_failed=0;*evaluated=1;
    }
    return leave(s);
}

int recvx_actor_source_event_model(RecvxActorSourceState *s, RecvxActorSourceRef ref)
{
    if (!s || !ref.room_generation || !ref.slot_generation || ref.slot >= 128u ||
        ref.room_generation != s->room_generation ||
        ref.slot_generation != s->slot_generation[ref.slot])
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    if (!setjmp(s->escape)) bhCalcModel(&s->actors[ref.slot]);
    return leave(s);
}

int recvx_actor_source_player_event_motion(RecvxActorSourceState *s)
{
    if (!s || !s->room_generation) return RECVX_ACTOR_SOURCE_REQUIRED;
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    if (!setjmp(s->escape)) (void)recvx_actor_source_set_motion(&s->player, 0, 0, NULL);
    return leave(s);
}

int recvx_actor_source_player_event_model(RecvxActorSourceState *s)
{
    if (!s || !s->room_generation) return RECVX_ACTOR_SOURCE_REQUIRED;
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    if (!setjmp(s->escape)) bhCalcModel(&s->player);
    return leave(s);
}

int recvx_actor_source_finish_model(RecvxActorSourceState *s, BH_PWORK *actor,
    RecvxActorSourceService tree, void *context)
{
    if (!s || !actor || !actor->mtx || !actor->mlwP || !tree ||
        (actor->flg & 0x1080u) || s->effect_pool || s->model_actor || s->model_borrow_count)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    RecvxActorSourceService previous_model = s->model;
    void *previous_context = s->service_context;
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    s->model = tree;
    s->service_context = context;
    s->model_actor = actor;
    /* This body reads only root scalars and forwards mlwP to the checked tree
     * facade. The callback consumes real typed room work; no NJS/O_WORK cast. */
    if (!setjmp(s->escape)) recvx_raw_bhCalcModel(actor);
    const int result = leave(s);
    s->model = previous_model;
    s->service_context = previous_context;
    return result;
}

void bhCalcLinkModel(BH_PWORK *actor) { service(recvx_actor_source_active->links, actor, "source links service required"); }

void njSetMatrix(float (*destination)[16],const float (*source)[16])
{
    if(!destination)destination=&recvx_actor_source_active->current_matrix;
    if(!source)stop(RECVX_ACTOR_SOURCE_REQUIRED,"matrix source owner required");
    /* PS2 loads all four vectors before any store, including aliases. */
    memmove(destination,source,sizeof(float)*16);
}

NJS_MATRIX *recvx_actor_modifier_parent_matrix(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    if(slot<0)stop(RECVX_ACTOR_SOURCE_INVALID,"modifier.matrix.effect-slot");
    const RecvxActorSourceRef ref=s->effect_parent[slot];
    /* The draw reads retained work, independently of the parent's active bit. */
    if(ref.room_generation!=s->room_generation || ref.slot>=128u ||
       !ref.slot_generation || ref.slot_generation!=s->slot_generation[ref.slot] ||
       effect->lkwkp!=(const unsigned char *)&s->actors[ref.slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"modifier.matrix.parent-generation");
    return recvx_actor_model_joint_matrix(s->actors[ref.slot].mlwP,effect->lkono);
}

int recvx_actor_source_modifier_matrix(RecvxActorSourceState *s,unsigned slot)
{
    if(!s || !s->room_generation || slot>=512u ||
       (s->effects[slot].id!=1u && s->effects[slot].id!=304u && s->effects[slot].id!=258u) ||
       s->effects[slot].mtx!=(NJS_MATRIX *)s->effects[slot].mtxbuf)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    const unsigned depth=s->matrix_stack_depth;
    NJS_MATRIX scratch;memcpy(scratch,s->current_matrix,sizeof(scratch));
    if(!setjmp(s->escape))recvx_raw_modifier_matrix(&s->effects[slot]);
    /* Scratch stack is call-local. Accepted O_WRK writes are never restored. */
    s->matrix_stack_depth=depth;memcpy(s->current_matrix,scratch,sizeof(scratch));
    return leave(s);
}

void njMultiMatrix(float (*destination)[16],const float (*source)[16])
{
    if(!destination)destination=&recvx_actor_source_active->current_matrix;
    if(!source)recvx_actor_source_require("matrix multiply source owner required");
    recvx_player_matrix_multiply(*destination,*source,*destination);
}

int njInvertMatrix(float (*matrix)[16])
{
    if (!matrix) matrix = &recvx_actor_source_active->current_matrix;
    float inverse[16];
    /* ps2_NaMatrix.c uses a transpose/translation VU sequence, matching the
     * existing player helper, including its preserved translation w. */
    if (recvx_player_matrix_inverse(*matrix, inverse))
        stop(RECVX_ACTOR_SOURCE_INVALID, "effect joint matrix invalid");
    memcpy(*matrix, inverse, sizeof(inverse));
    return 1;
}

void njPushMatrixEx(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(s->matrix_stack_depth>=32)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"matrix stack overflow");
    memcpy(s->matrix_stack[s->matrix_stack_depth++],s->current_matrix,64);
}
void njPopMatrixEx(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s->matrix_stack_depth)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"matrix stack underflow");
    memcpy(s->current_matrix,s->matrix_stack[--s->matrix_stack_depth],64);
}
void njSubVector(NJS_VECTOR *a,const NJS_VECTOR *b)
{
    a->x-=b->x;a->y-=b->y;a->z-=b->z;
}

void njCalcPoint(const float (*matrix)[16],const NJS_POINT3 *source,NJS_POINT3 *destination)
{
    if(!matrix)matrix=&recvx_actor_source_active->current_matrix;
    if(!source || !destination)stop(RECVX_ACTOR_SOURCE_REQUIRED,"point matrix owner required");
    const float *m=*matrix;const float x=source->x,y=source->y,z=source->z;
    destination->x=m[0]*x+m[4]*y+m[8]*z+m[12];
    destination->y=m[1]*x+m[5]*y+m[9]*z+m[13];
    destination->z=m[2]*x+m[6]*y+m[10]*z+m[14];
}

void njTranslate(float (*matrix)[16],float x,float y,float z)
{
    if(!matrix)matrix=&recvx_actor_source_active->current_matrix;
    float *m=*matrix;
    for(unsigned i=0;i<3;++i)m[12+i]+=x*m[i]+y*m[4+i]+z*m[8+i];
}

static void rotate(float *m,unsigned a,unsigned b,int angle)
{
    float sine,cosine;recvx_player_sincos(angle,&sine,&cosine);
    for(unsigned i=0;i<4;++i) {
        const float x=m[a*4+i],y=m[b*4+i];
        m[a*4+i]=cosine*x+sine*y;m[b*4+i]=-sine*x+cosine*y;
    }
}

void njRotateZ(float (*matrix)[16],int angle)
{
    if(!matrix)matrix=&recvx_actor_source_active->current_matrix;
    rotate(*matrix,0,1,angle);
}

#define RECVX_ROTATE_MATRIX NJS_MATRIX
#define RECVX_ROTATE_CURRENT_MATRIX (&recvx_actor_source_active->current_matrix)
#include "matrix_rotate_xyz.inc"
#undef RECVX_ROTATE_CURRENT_MATRIX
#undef RECVX_ROTATE_MATRIX

void njRotateX(float (*matrix)[16],int angle)
{
    if(!matrix) matrix=&recvx_actor_source_active->current_matrix;
    rotate(*matrix,1,2,angle);
}

/* These guards run only after the original scan selects a concrete child.
 * A rejected suffix must not prevent earlier model/effect matrix writes. */
void recvx_actor_link_enemy_owner(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0 || !recvx_actor_source_link_parent(s,actor))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"model.link.enemy-parent-generation");
}

void recvx_actor_link_effect_owner(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    if(slot<0)stop(RECVX_ACTOR_SOURCE_INVALID,"model.link.effect-slot");
    BH_PWORK *parent=(BH_PWORK *)effect->lkwkp;
    /* Match the existing linked-effect tick contract: never accept a reused
     * parent or redirect the write to an unowned/current matrix. */
    if(!parent || effect_parent_resolve(s,s->effect_parent[slot])!=parent ||
       !parent_joint_owned(s,parent,effect->lkono) ||
       effect->mtx!=(float (*)[16])effect->mtxbuf)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"model.link.effect-parent-matrix");
}

int recvx_actor_source_link_models(void *state,BH_PWORK *parent)
{
    RecvxActorSourceState *s=state;
    if(!s || s!=recvx_actor_source_active || !s->entered || slot_of(s,parent)<0 ||
       s->room.obj_n<0 || s->room.obj_n>128 || s->room.itm_n<0 || s->room.itm_n>128 ||
       s->system.ewk_n>128 || s->system.obwp!=s->objects || s->system.itwp!=s->items)
        return RECVX_ACTOR_SOURCE_INVALID;
    /* The source scan gates each child; parent flags are not an operand. */
    recvx_raw_bhCalcLinkModel(parent);
    return 0;
}
void recvx_actor_source_dispatch(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0) stop(RECVX_ACTOR_SOURCE_INVALID,"source enemy dispatch owner invalid");
    s->dispatch_slot=slot;
    if (actor->id >= 128) stop(RECVX_ACTOR_SOURCE_INVALID, "source enemy ID out of range");
    if(!s->source_controllers[actor->id] && !s->controllers[actor->id]) {
        fprintf(stderr,"Native boundary failure: boundary=actor.controller.missing dependency=enemy-controller-%u caller=bhControlEnemy stage=%u room=%u generation=%llu slot_generation=%llu slot=%u id=%u mode=%u/%u/%u/%u\n",
            actor->id,(unsigned)(unsigned char)s->system.stg_no,(unsigned)(unsigned char)s->system.rom_no,
            (unsigned long long)s->room_generation,(unsigned long long)s->slot_generation[slot],
            (unsigned)slot,actor->id,actor->mode0,actor->mode1,actor->mode2,actor->mode3);
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"source enemy controller required");
    }
    if(recvx_actor_source_active->source_controllers[actor->id]) {
        recvx_actor_source_active->source_controllers[actor->id](actor);
        return;
    }
    service(recvx_actor_source_active->controllers[actor->id], actor, "source enemy controller required");
}

/* Admit only exact native descriptor members without reading a foreign view.
 * Original linked children may alias any parent ordinal; the descriptor's
 * geometry/work slices and donor generation remain separate checks. */
static int model_descriptor_owned(const RecvxActorSourceState *s,const ML_WORK *model)
{
    const uintptr_t address=(uintptr_t)model;
    const uintptr_t player=(uintptr_t)s->player.mdl;
    const uintptr_t actors=(uintptr_t)s->actors[0].mdl;
    if(!model)return 0;
    if(address>=player && address-player<sizeof(s->player.mdl) &&
        (address-player)%sizeof(ML_WORK)==0)return 1;
    if(address<actors)return 0;
    const uintptr_t offset=address-actors;
    const uintptr_t slot=offset/sizeof(BH_PWORK),member=offset%sizeof(BH_PWORK);
    return slot<128u && member<sizeof(s->actors[0].mdl) && member%sizeof(ML_WORK)==0;
}

static int borrow_model_views(RecvxActorSourceState *s)
{
    /* Frame and initializer preserve their temporary descriptor views. */
    if(s->system.ewk_n>128u) {
        s->failure="model.snapshot.actor-count";
        return RECVX_ACTOR_SOURCE_INVALID;
    }
    for(unsigned i=0;i<s->system.ewk_n;++i) {
        ML_WORK *owner=s->actors[i].mlwP;
        if(!owner || !(s->actors[i].flg&1))continue;
        /* Snapshot preparation precedes setjmp; return through checked leave.
         * Never read or silently skip an unowned active descriptor. */
        if(!model_descriptor_owned(s,owner)) {
            s->failure="model.snapshot.descriptor-owner";
            return RECVX_ACTOR_SOURCE_REQUIRED;
        }
        unsigned j=0;
        for(;j<s->model_borrow_count;++j)if(s->model_borrows[j].owner==owner)break;
        if(j<s->model_borrow_count)continue;
        s->model_borrows[j].owner=owner;s->model_borrows[j].view=*owner;
        ++s->model_borrow_count;
    }
    return RECVX_ACTOR_SOURCE_OK;
}

/* Advance once in the source Game pass. Wall response uses a private
 * collision state, never the player's push counter, movement or triggers. */
static void hunter_head_step(RecvxActorSourceState *s)
{
    if(!s->hunter_decapitation.generation || s->hunter_decapitation.generation!=s->room_generation ||
       !hunter_decapitation_enabled || s->hunter_decapitation.carry || s->hunter_decapitation.resting ||
       s->hunter_decapitation.last_frame==s->system.gfrm_ct || s->player.hp>=0 ||
       s->hunter_decapitation.player!=(unsigned)s->system.ply_id)return;
    const float radius=RECVX_HUNTER_HEAD_RADIUS,gravity=0.11f;
    float *center=s->hunter_decapitation.center;
    const float *dir=s->hunter_decapitation.direction;
    const float speed=s->hunter_decapitation.horizontal;
    const float vy=s->hunter_decapitation.vertical;
    const float previous[3]={center[0],center[1]-radius,center[2]};
    const float candidate[3]={center[0]+speed*dir[0],previous[1]+vy-0.5f*gravity,center[2]+speed*dir[1]};
    RecvxRoomCollisionRecord walls[64];
    size_t count=0;
    recvx_actor_wall_owner();
    if(recvx_actor_source_dynamic_walls(s,walls,64u,&count))
        recvx_actor_source_require("hunter.decapitation.dynamic-walls");
    RecvxPlayerCollisionState body={0},next;
    body.flags=s->player.flg&~0x100u;
    body.status=s->player.stflg&0x4000u;
    body.floor=(int8_t)s->player.flr_no;
    float position[3];
    int hit;
    const int result=recvx_actor_collision_step(s->collision->records[0],s->collision->counts[0],
        walls,count,s->room.h,s->room.grand,31u,&body,previous,candidate,radius,2.0f*radius,&next,position,&hit);
    if(result)stop(result==RECVX_ROOM_REQUIRED?RECVX_ACTOR_SOURCE_REQUIRED:RECVX_ACTOR_SOURCE_INVALID,
        "hunter.decapitation.wall");
    const float ground=contact_floor(s,s->hunter_decapitation.floor_y,position[0],position[2]);
    const float dx=position[0]-center[0],dz=position[2]-center[2];
    const float travel=fminf(speed,sqrtf(dx*dx+dz*dz));
    float vertical=vy-gravity;
    float horizontal=hit?travel:speed;
    if(position[1]<=ground) {
        position[1]=ground;
        if(!s->hunter_decapitation.landed) {
            s->hunter_decapitation.landed=1u;
            horizontal*=0.75f;
        }
        vertical=vertical< -0.48f?-0.21f*vertical:0.0f;
        horizontal=fmaxf(0.0f,horizontal-0.009f);
        if(horizontal==0.0f && vertical==0.0f)s->hunter_decapitation.resting=1u;
    }
    s->hunter_decapitation.roll+=s->hunter_decapitation.landed?travel/radius:0.105f;
    s->hunter_decapitation.floor_y=ground;
    s->hunter_decapitation.vertical=vertical;
    s->hunter_decapitation.horizontal=horizontal;
    s->hunter_decapitation.last_frame=s->system.gfrm_ct;
    center[0]=position[0];center[1]=position[1]+radius;center[2]=position[2];
}

int recvx_actor_source_frame(RecvxActorSourceState *s)
{
    if (!s || !s->room_generation || s->system.ewk_n > 128) return RECVX_ACTOR_SOURCE_INVALID;
    if(s->tentacle_prefix_failed) {
        s->failure="tentacle.previous-source-prefix: retire room before retry";
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    if(s->adult_albinoid_prefix_failed) {
        s->failure="albinoid22.previous-source-prefix: retire room before retry";
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    if(s->nosferatu_prefix_failed) {
        s->failure="nosferatu.previous-source-prefix: retire room before retry";
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    if(s->spotter_prefix_failed) {
        s->failure="spotter.previous-source-prefix";
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    if(s->core53_prefix_failed) {
        s->failure="core53.previous-source-prefix: retire room before retry";
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    if(s->hunter_prefix_failed) {
        s->failure="hunter.previous-source-prefix: retire room before retry";
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    if(s->zombie_worm_prefix_failed) {
        s->failure="zombie.worm.previous-source-prefix: retire room before retry";
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    if(s->moth_prefix_failed) {
        s->failure="moth.previous-source-prefix: retire room before retry";
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    if(s->spider_prefix_failed) {
        s->failure="spider.previous-source-prefix: retire room before retry";
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    if(s->model_flags_prefix_failed) {
        s->failure="model.flags.previous-partial-failure: retire room before retry";
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    /* Every admitted source scan sees the same bounded live table, including
     * line queries that do not call the host wall-response adapter. */
    RecvxRoomCollisionRecord dynamic_walls[64]; size_t dynamic_count = 0;
    if (recvx_actor_source_dynamic_walls(s, dynamic_walls, 64, &dynamic_count))
        return RECVX_ACTOR_SOURCE_INVALID;
    /* Validate every source dereference before entering its unchecked loop. */
    for (unsigned i = 0; (s->system.sp_flg&2) && i < s->system.ewk_n; ++i) {
        BH_PWORK *a = &s->actors[i];
        if (a->stflg & 0x41000000u) continue;
        if (a->flg & 0x80) {
            if (!recvx_actor_source_link_parent(s,a)) {
                s->failure="enemy.scan.link-parent-generation";
                return RECVX_ACTOR_SOURCE_REQUIRED;
            }
        }
        if (a->mlwP && !model_descriptor_owned(s,a->mlwP)) {
            s->failure="enemy.scan.model-descriptor";
            return RECVX_ACTOR_SOURCE_REQUIRED;
        }
        if (a->mlwP && a->mlwP->obj_num > 64) return RECVX_ACTOR_SOURCE_INVALID;
    }
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    const int snapshot=borrow_model_views(s);
    if(snapshot) {s->result=snapshot;return leave(s);}
    if (!setjmp(s->escape)) {
        bhControlEnemy();
        if(s->hunter_decapitation.generation)hunter_head_step(s);
    }
    return leave(s);
}

static int effect_workspace_slot(const RecvxActorSourceState *s, const unsigned char *pointer)
{
    const uintptr_t p = (uintptr_t)pointer, base = (uintptr_t)s->effects;
    if (p < base || p - base >= sizeof(s->effects) || (p - base) % sizeof(O_WRK)) return -1;
    return (int)((p - base) / sizeof(O_WRK));
}

void CallPlayerVoice(int number)
{
    recvx_actor_request_player_voice(number);
}

RecvxPlayerTransZView recvx_actor_player_trans_z_track(int track)
{
    const RecvxActorSourceState *s = recvx_actor_source_active;
    RecvxPlayerTransZView view = {0};
    if (track < 0 || !s->player_resource)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.damage.transZ.owner");
    const int result = recvx_player_trans_z_track(s->player_resource, (unsigned)track, &view, NULL, 0);
    if (result) stop(result == RECVX_ROOM_BAD_ARGUMENT || result == RECVX_ROOM_BAD_MODEL ?
        RECVX_ACTOR_SOURCE_INVALID : RECVX_ACTOR_SOURCE_REQUIRED,"player.damage.transZ.track");
    return view;
}

float recvx_actor_player_trans_z_sample(RecvxPlayerTransZView track, int frame)
{
    if (frame < 0) stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.damage.transZ.frame");
    float value = 0;
    const int result = recvx_player_trans_z_sample(track, (unsigned)frame, &value, NULL, 0);
    if (result) {
        fprintf(stderr,"Native boundary failure: boundary=player.damage.transZ.sample "
            "caller=recvx_actor_player_trans_z_sample index=%d count=%zu result=%d\n",
            frame,track.size/sizeof(float),result);
        stop(result == RECVX_ROOM_BAD_ARGUMENT || result == RECVX_ROOM_BAD_MODEL ?
            RECVX_ACTOR_SOURCE_INVALID : RECVX_ACTOR_SOURCE_REQUIRED,"player.damage.transZ.sample");
    }
    return value;
}

int recvx_actor_source_player_damage(RecvxActorSourceState *s)
{
    if(!s || s->player.mode0!=2 || s->player.mode1>1 || s->player.mode2>2 ||
        s->player.mode3>1 || !s->player.exp1 || !s->player_expansion || enter(s))
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(!setjmp(s->escape))bhCPM0_damage();
    return leave(s);
}

int recvx_actor_source_cylinder_effect(RecvxActorSourceState *s,ATR_WORK *wall,float dx,float dz)
{
    if(!s || !wall || !isfinite(dx) || !isfinite(dz))return RECVX_ACTOR_SOURCE_INVALID;
    const uintptr_t address=(uintptr_t)wall,base=(uintptr_t)s->room.walp;
    if(!base || s->room.wal_n<0 || address<base ||
        address-base>=(size_t)s->room.wal_n*sizeof(*wall) || (address-base)%sizeof(*wall))
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape))recvx_raw_player_cylinder_effect(&s->player,wall,dx,dz);
    return leave(s);
}

void recvx_actor_bolt_link(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    BH_PWORK *parent=(BH_PWORK *)effect->lkwkp;
    if(slot<0 || slot_of(s,parent)<0 || !parent_joint_owned(s,parent,effect->lkono))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"crossbow.hit.parent-joint-owner");
    s->effect_parent[slot]=reference(s,parent);
    if(parent->wpnr_no==10 && !effect->mdlver && !(parent->flg&0x80u))
        record_enemy_impact(s,slot_of(s,parent),10,s->bolt_volley[slot]);
}
void recvx_actor_bolt_target(O_WRK *effect, int publish)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    if(slot<0 || effect->ct1 < -1 || effect->ct1>=128)
        stop(RECVX_ACTOR_SOURCE_INVALID,"crossbow.target.slot");
    if(effect->ct1<0)return;
    BH_PWORK *target=&s->actors[effect->ct1];
    if(publish)s->bolt_target[slot]=reference(s,target);
    else if(recvx_actor_source_resolve(s,s->bolt_target[slot])!=target)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"crossbow.target.generation");
}
void recvx_actor_bolt_validate(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(effect->mdlver>1u || effect->mode0>3u || effect->mode1>2u ||
       effect->ct1 < -1 || effect->ct1>=128 || effect->ct0==INT_MAX)
        stop(RECVX_ACTOR_SOURCE_INVALID,"crossbow.projectile.state");
    if(effect->mode0==0u)recvx_actor_player_pouch_targets();
    if(effect->mode0==2u && !(effect->flg&0x80u)) {
        const uintptr_t p=(uintptr_t)effect->exp0,b=(uintptr_t)s->room.walp;
        const uintptr_t d=(uintptr_t)s->dynamic_wall_storage;
        if(!((b && p>=b && p-b<(size_t)s->room.wal_n*sizeof(ATR_WORK) && (p-b)%sizeof(ATR_WORK)==0) ||
             (p>=d && p-d<(size_t)s->system.mwal_n*sizeof(ATR_WORK) && (p-d)%sizeof(ATR_WORK)==0)))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"crossbow.embedded.wall-owner");
    }
}
void recvx_actor_blood_burst_validate(O_WRK *effect)
{
    static const int rows[7]={2,4,5,2,5,2,1};
    if(effect->type>=7u || effect->mdlver>=4u || effect->mode0>2u ||
       effect->frm_no<0 || effect->frm_no>=rows[effect->type])
        stop(RECVX_ACTOR_SOURCE_INVALID,"blood.burst.source-index");
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=(int)(effect-s->effects);
    BH_PWORK *parent=effect_parent_resolve(s,s->effect_parent[slot]);
    if(!parent || parent!=(BH_PWORK *)effect->lkwkp || !parent_joint_owned(s,parent,effect->lkono))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"blood.burst.parent-generation");
}
void recvx_actor_blood_sprite_validate(O_WRK *effect)
{
    static const int frames[3]={12,11,13};
    if(effect->type>=3u || effect->mdlver>=4u || effect->mode0>1u ||
       effect->frm_no<0 || effect->frm_no>=frames[effect->type])
        stop(RECVX_ACTOR_SOURCE_INVALID,"blood.sprite.source-index");
}
int recvx_actor_sensya_angle(BH_PWORK *parent)
{
    return recvx_actor_model_object(parent->mlwP,11)->ang[2];
}
short recvx_actor_sensya_delta(int angle,int previous)
{
    const uint16_t low=(uint16_t)((uint32_t)angle-(uint32_t)previous);
    return (short)(low<32768u?(int)low:(int)low-65536);
}
int recvx_actor_sensya_add(int first,int second)
{
    const uint32_t bits=(uint32_t)first+(uint32_t)second;
    int result;memcpy(&result,&bits,sizeof(result));return result;
}
int recvx_actor_sensya_negate(int value)
{
    const uint32_t bits=0u-(uint32_t)value;
    int result;memcpy(&result,&bits,sizeof(result));return result;
}
void recvx_actor_sensya_offset_uv(BH_PWORK *parent,unsigned node,int offset)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->model_offset_uv)stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.sensya120.model-uv-owner");
    const uint16_t low=(uint16_t)offset;
    const int16_t v=(int16_t)(low<32768u?(int)low:(int)low-65536);
    const int result=s->model_offset_uv(s->service_context,parent,node,0,v);
    if(result) {
        const int slot=slot_of(s,parent);
        fprintf(stderr,"Native boundary failure: boundary=effect.sensya120.model-uv-prefix caller=bhEff120 "
            "stage=%u room=%u generation=%llu source_frame=%u parent_slot=%d parent_generation=%llu "
            "node=%u offset_v=%d result=%d partial_writes=retained replay=refused\n",
            (unsigned)(unsigned char)s->system.stg_no,(unsigned)(unsigned char)s->system.rom_no,
            (unsigned long long)s->room_generation,(unsigned)s->system.gfrm_ct,slot,
            (unsigned long long)(slot>=0?s->slot_generation[slot]:0u),node,(int)v,result);
        stop(result==RECVX_ROOM_BAD_ARGUMENT || result==RECVX_ROOM_BAD_CHUNK?
            RECVX_ACTOR_SOURCE_INVALID:RECVX_ACTOR_SOURCE_REQUIRED,"effect.sensya120.model-uv-prefix");
    }
}

/* Effect202/203 share the actual actor SYS scratch and ascending 512 slots.
 * Credentials never own gameplay fields or dereference an unwitnessed exp0. */
static unsigned jet_slot(const RecvxActorSourceState *s,const O_WRK *work)
{
    const uintptr_t p=(uintptr_t)work,base=(uintptr_t)s->effects;
    if(p<base || p-base>=sizeof(s->effects) || (p-base)%sizeof(O_WRK))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.jet.work-owner");
    return (unsigned)((p-base)/sizeof(O_WRK));
}
void recvx_actor_jet_parent_set(int child,O_WRK *parent)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned slot=jet_slot(s,parent);
    if(child<0 || child>=512 || (unsigned)child==slot || parent->id!=202u ||
       !(parent->flg&1u) || !s->effect_epoch[slot] ||
       s->effects[child].id!=203u || !(s->effects[child].flg&1u) ||
       !s->effect_epoch[child])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.jet.parent-bind");
    s->effects[child].exp0=(unsigned char *)parent;
    s->effect_effect_parent[child]=(RecvxActorSourceRef){s->room_generation,s->effect_epoch[slot],slot};
}
O_WRK *recvx_actor_jet_parent(O_WRK *child)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned slot=jet_slot(s,child);
    const RecvxActorSourceRef ref=s->effect_effect_parent[slot];
    if(ref.room_generation!=s->room_generation || ref.slot>=512u || !ref.slot_generation ||
       ref.slot_generation!=s->effect_epoch[ref.slot] || ref.slot==slot ||
       child->exp0!=(unsigned char *)&s->effects[ref.slot] || s->effects[ref.slot].id!=202u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.jet.parent-generation");
    if(!s->effect_pool || s->effect_pool->actor_slot_owner!=s ||
       s->effect_pool->actor_slot_generation!=s->room_generation)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.jet.parent-pool-generation");
    const RecvxEffectInstance *view=&s->effect_pool->instances[ref.slot];
    if((view->flags&3u) && (view->native_owner!=RECVX_EFFECT_NATIVE_OWNER_ACTOR || view->id!=202u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.jet.parent-slot-owner");
    /* The original reads stflg even after parent retirement. An occupied
     * foreign native reservation must never be mistaken for that allocation. */
    return &s->effects[ref.slot];
}
static int jet_signed(uint32_t bits)
{
    int value;memcpy(&value,&bits,sizeof(value));return value;
}
int recvx_actor_jet_increment(int value)
{
    return jet_signed((uint32_t)value+1u);
}
int recvx_actor_jet_lifetime(float numerator,float scale)
{
    if(!isfinite(scale) || scale==0.0f)
        stop(RECVX_ACTOR_SOURCE_INVALID,"effect.jet.lifetime-divisor");
    const float value=numerator/scale;
    if(!isfinite(value) || (double)value<INT32_MIN || (double)value>=2147483648.0)
        stop(RECVX_ACTOR_SOURCE_INVALID,"effect.jet.lifetime-conversion");
    return (int)value;
}
unsigned recvx_actor_jet_uv(unsigned index)
{
    if(index>=4u)stop(RECVX_ACTOR_SOURCE_INVALID,"effect.jet.uv-index");
    return index;
}
short recvx_actor_jet_damp(int angle,float scale)
{
    const double value=100.0-(5.0*(double)scale);
    if(!isfinite(value) || value<INT32_MIN || value>=2147483648.0)
        stop(RECVX_ACTOR_SOURCE_INVALID,"effect.jet.angle-conversion");
    const int product=jet_signed((uint32_t)angle*(uint32_t)(int)value);
    const uint16_t low=(uint16_t)(product/100);
    return (short)(low<32768u?(int)low:(int)low-65536);
}
uint32_t recvx_actor_jet_color(int elapsed,int duration)
{
    const int numerator=jet_signed((uint32_t)elapsed*255u);
    if(!duration || (duration==-1 && numerator==INT32_MIN))
        stop(RECVX_ACTOR_SOURCE_INVALID,"effect.jet.alpha-divisor");
    return ((255u-(uint32_t)(numerator/duration))<<24)|0xffffffu;
}

static int source_dust_effect(unsigned id)
{
    return id == 160u || id == 161u || id == 170u || id == 171u ||
           id == 215u || id == 216u || id == 217u;
}

float recvx_actor_gas_player_height(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!(s->player.flg&1u) || !parent_joint_owned(s,&s->player,5))
        recvx_actor_source_require("effect.gas.player-joint-owner");
    const float y=s->player.mlwP->owP[5].mtx[13];
    if(!isfinite(y))recvx_actor_source_invalid("effect.gas.player-height");
    return y;
}

#define RECVX_AFTERIMAGE_ARENA_BYTES 0x200000u

void recvx_actor_afterimage_arena(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(s->afterimage_arena)return;
    s->afterimage_arena=malloc(RECVX_AFTERIMAGE_ARENA_BYTES);
    if(!s->afterimage_arena) stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.afterimage.arena");
}

BH_PWORK *recvx_actor_afterimage_parent(const O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const size_t slot=(size_t)(effect-s->effects);
    const RecvxActorSourceRef ref=s->effect_parent[slot];
    if(ref.slot>=RECVX_EFFECT_OBJECT_BASE) {
        O_WRK *object=effect_room_object(s,ref);
        if(!object || effect->lkwkp!=(const unsigned char *)object)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.afterimage.object-generation");
        return (BH_PWORK *)(void *)object;
    }
    if(ref.slot>=128u || ref.room_generation!=s->room_generation ||
       !ref.slot_generation || ref.slot_generation!=s->slot_generation[ref.slot] ||
       effect->lkwkp!=(const unsigned char *)&s->actors[ref.slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.afterimage.actor-generation");
    /* A disabled actor still owns the model until its slot is reused. */
    return &s->actors[ref.slot];
}

static NJS_CNK_OBJECT *afterimage_object(BH_PWORK *actor,unsigned model,int node)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(model>=16u || model>=(unsigned)actor->mdl_n || node<0 ||
       !s->model_object || !s->model_object(s->service_context,&actor->mdl[model],(unsigned)node))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.afterimage.model-node");
    return &actor->mdl[model].objP[node];
}

static unsigned afterimage_vertices(const NJS_CNK_MODEL *mesh)
{
    if(!mesh || !mesh->vlist || mesh->vlist_size<8u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.afterimage.vertex-header");
    unsigned header;
    memcpy(&header,mesh->vlist+1,sizeof(header));
    return header>>16;
}

static size_t afterimage_stride(unsigned vertices)
{
    const size_t bytes=(size_t)vertices*32u+72u;
    return bytes+64u-bytes%64u;
}

/* The original reserves eight aligned vertex blocks even for rigid
 * meshes. Only skinned enemy nodes need a separate world-space copy. */
static unsigned afterimage_mesh(O_WRK *effect,BH_PWORK *parent,unsigned ordinal,
    ML_WORK **model,unsigned *flags)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const RecvxActorSourceRef ref=s->effect_parent[effect-s->effects];
    if(ref.slot>=RECVX_EFFECT_OBJECT_BASE) {
        O_WRK *object=effect_room_object(s,ref);
        unsigned count=0;
        if(!object || (void *)parent!=(void *)object || ordinal || effect->lkono<0 ||
           recvx_room_afterimage_object(s->service_context,ref.slot-RECVX_EFFECT_OBJECT_BASE,
               (unsigned)effect->lkono,&count,flags))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.afterimage.object-model");
        *model=object->mlwP;
        return count;
    }
    const NJS_CNK_OBJECT *node=afterimage_object(parent,ordinal,effect->lkono);
    *flags=node->evalflags;
    *model=&parent->mdl[ordinal];
    return node->model?afterimage_vertices(node->model):0u;
}

void recvx_actor_afterimage_reserve(O_WRK *effect, BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    ML_WORK *model=NULL;
    unsigned flags=0;
    const unsigned count=afterimage_mesh(effect,actor,effect->type,&model,&flags);
    if(!count)return;
    const size_t stride=afterimage_stride(count);
    effect->exp0=s->afterimage_arena+s->afterimage_used;
    if(8u*stride>=RECVX_AFTERIMAGE_ARENA_BYTES-s->afterimage_used)return;
    s->afterimage_used+=8u*stride;
    effect->ct1=(int)count;
    effect->ct0=0;
    effect->mode0=1;
    memset(s->afterimage_queue,0,sizeof(s->afterimage_queue));
}

void recvx_actor_afterimage_capture(O_WRK *effect, BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned slot=(unsigned)(effect-s->effects);
    const unsigned emitter=effect->type;
    ML_WORK *model=NULL;
    unsigned flags=0;
    const unsigned count=afterimage_mesh(effect,actor,effect->mdlver,&model,&flags);
    if(!count)stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.afterimage.capture-mesh");
    if(emitter>=512u || !s->afterimage_arena || effect->flr_no<0 || effect->flr_no>5 ||
       s->effects[emitter].id!=135u || s->effects[emitter].mode0!=1u ||
       s->effects[emitter].ct1!=(int)count ||
       s->effect_effect_parent[slot].slot!=emitter ||
       s->effect_effect_parent[slot].slot_generation!=s->effect_epoch[emitter] ||
       s->effect_effect_parent[slot].room_generation!=s->room_generation)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.afterimage.emitter-generation");
    const uintptr_t storage=(uintptr_t)s->effects[emitter].exp0-(uintptr_t)s->afterimage_arena;
    const size_t stride=afterimage_stride(count);
    if(storage>=s->afterimage_used || 8u*stride>s->afterimage_used-storage)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.afterimage.vertex-arena");
    njSetMatrix(effect->mtx,recvx_actor_model_joint_matrix(model,effect->lkono));
    if(flags&0x80000000u) {
        njUnitMatrix(effect->mtx);
        njTranslate(effect->mtx,effect->px,effect->py,effect->pz);
    }
    effect->exp0=s->afterimage_arena+storage+stride*(unsigned)effect->flr_no;
    effect->ct1=0;
    if(s->effect_parent[slot].slot>=RECVX_EFFECT_OBJECT_BASE) {
        effect->ct2=effect->lkono;
        return;
    }
    float (*vertices)[8]=(float (*)[8])effect->exp0;
    const float origin[3]={effect->px,effect->py,effect->pz};
    int skinned=0;
    unsigned mesh_node=0;
    if(recvx_room_actor_afterimage_copy(s->service_context,actor,effect->mdlver,
        (unsigned)effect->lkono,origin,vertices,count,&skinned,&mesh_node))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.afterimage.skin-copy");
    effect->ct2=(int)mesh_node;
    if(skinned)effect->ct1=(int)count;
}

void recvx_actor_afterimage_enqueue(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(effect->ct0<1 || effect->ct0>5)
        stop(RECVX_ACTOR_SOURCE_INVALID,"effect.afterimage.age");
    if((s->system.stg_no==1 && s->system.rom_no==0 && s->effect_room_case==2u) ||
       (s->system.stg_no==5 && s->system.rom_no==82) ||
       (s->system.stg_no==9 && s->system.rom_no==32 && s->effect_room_case==1u)) {
        if(s->system.ef_fncn>=512u)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.afterimage.function-list");
        s->system.ef_fnc[s->system.ef_fncn++]=effect;
    } else s->afterimage_queue[effect->ct0]=effect;
}

/* Native projection of the original bhEff_3DSpriteDraw matrix for ID354.
 * The room draw packet consumes its UVs, blend and texture in original FIFO order. */
void recvx_actor_adult_albinoid_sprite(void *work)
{
    O_WRK *effect=work;
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!(effect->flg&1u) || (effect->flg&0x1000000u) ||
       (effect->stflg&0x1000000u) ||
       ((s->system.gm_flg&0x4000u) && (effect->mdflg&0x40u)))return;
    if((effect->flg&0x80u) && !(effect->flg&0x200000u)) {
        BH_PWORK *parent=(BH_PWORK *)effect->lkwkp;
        njSetMatrix(effect->mtx,recvx_actor_model_joint_matrix(parent->mlwP,effect->lkono));
        njTranslate(effect->mtx,effect->lox,effect->loy,effect->loz);
    } else {
        njUnitMatrix(effect->mtx);
        njTranslate(effect->mtx,effect->px,effect->py,effect->pz);
    }
    njRotateXYZ(effect->mtx,effect->ax,effect->ay,effect->az);
}

/* World-space bhEff_ModelDraw placement for the Albinoid's unlinked type.
 * Keep the unscaled matrix in O_WRK; scale is applied to the draw borrow. */
void recvx_actor_adult_albinoid_model(void *work)
{
    O_WRK *effect=work;
    njUnitMatrix(effect->mtx);
    njTranslate(effect->mtx,effect->px,effect->py,effect->pz);
    njRotateXYZ(effect->mtx,effect->ax,effect->ay,effect->az);
}

int recvx_actor_source_effect364_matrix(RecvxActorSourceState *s,unsigned slot)
{
    if(!s || slot>=512u || !s->room_generation)return RECVX_ACTOR_SOURCE_INVALID;
    O_WRK *effect=&s->effects[slot];
    if(effect->id!=364u || effect->func!=recvx_actor_adult_albinoid_model ||
       effect->mtx!=(NJS_MATRIX *)effect->mtxbuf)return RECVX_ACTOR_SOURCE_REQUIRED;
    /* The callback operates on the explicit O_WRK matrix. No source
     * session or effect-pool projection is needed during presentation. */
    effect->func(effect);
    return RECVX_ACTOR_SOURCE_OK;
}

void recvx_actor_grenade_overlay_enqueue(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(s->system.ef_ntx2dn>=sizeof(s->system.ef_ntx2d)/sizeof(s->system.ef_ntx2d[0]))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"grenade.overlay.queue-capacity");
    s->system.ef_ntx2d[s->system.ef_ntx2dn++]=effect;
}

static O_WRK *linear_fragment_workspace(RecvxActorSourceState *s, const O_WRK *effect)
{
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    if(slot<0 || !s->effect_epoch[slot])return NULL;
    const RecvxActorSourceRef ref=s->effect_effect_parent[slot];
    if(ref.room_generation!=s->room_generation || !ref.slot_generation || ref.slot>=512u ||
       ref.slot_generation!=s->effect_epoch[ref.slot] || s->effects[ref.slot].flg!=2u ||
       effect->exp0!=(unsigned char *)&s->effects[ref.slot])
        return NULL;
    return &s->effects[ref.slot];
}

unsigned char *recvx_actor_linear_fragment_reserve(O_WRK *effect, O_WRK *scratch)
{
    if(!scratch)return NULL; /* Authored pool exhaustion retires the emitter. */
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    const int extra=effect_workspace_slot(s,(const unsigned char *)scratch);
    if(slot<0 || extra<0 || slot==extra || scratch->flg!=2u || !s->effect_epoch[extra])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"linear-launcher.fragment.scratch-owner");
    s->effect_effect_parent[slot]=(RecvxActorSourceRef){s->room_generation,s->effect_epoch[extra],(unsigned)extra};
    return (unsigned char *)scratch;
}

static RecvxLinearFragmentDraw *linear_fragment_draw;

void recvx_actor_linear_fragment_quad(const NJS_TEXTURE_VTX vertices[4],
    const NJS_POINT3 *center, const NJS_VECTOR *scale)
{
    if(!linear_fragment_draw || linear_fragment_draw->count>=16u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"linear-launcher.fragment.draw-capacity");
    if(!isfinite(center->x) || !isfinite(center->y) || !isfinite(center->z) ||
       !isfinite(scale->x) || !isfinite(scale->y))
        stop(RECVX_ACTOR_SOURCE_INVALID,"linear-launcher.fragment.draw-coordinates");
    RecvxLinearFragmentQuad *quad=&linear_fragment_draw->quads[linear_fragment_draw->count++];
    quad->center[0]=center->x;quad->center[1]=center->y;quad->center[2]=center->z;
    quad->scale[0]=scale->x;quad->scale[1]=scale->y;quad->color=vertices[0].col;
    for(unsigned corner=0;corner<4u;++corner) {
        quad->uv[corner][0]=vertices[corner].u;
        quad->uv[corner][1]=vertices[corner].v;
    }
}

static int alexia_effect(unsigned id)
{
    return id==143u || id==149u || (id>=262u && id<=265u) || id==269u || (id>=273u && id<=276u);
}

/* Mucus stores the first active EN14 at init. Its final cut may still
 * read that allocation after deactivation, but not after slot reuse. */
BH_PWORK *recvx_actor_mucus_parent(O_WRK *effect)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
    if(slot<0 || effect->id!=273u || !s->effect_epoch[slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.final.mucus-owner");
    const RecvxActorSourceRef ref=s->effect_parent[slot];
    if(ref.room_generation!=s->room_generation || ref.slot>=128u || !ref.slot_generation ||
       s->slot_generation[ref.slot]!=ref.slot_generation || s->actors[ref.slot].id!=14u ||
       effect->lkwkp!=(unsigned char *)&s->actors[ref.slot])
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.final.mucus-parent");
    return &s->actors[ref.slot];
}

static void alexia_effect_tick(RecvxActorSourceState *s,unsigned slot)
{
    O_WRK *op=&s->effects[slot];
    if(!s->effect_epoch[slot] || op->mtx!=(NJS_MATRIX *)op->mtxbuf ||
       op->tvp!=op->tv || op->pn!=4)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.effect-owner");
    op->idx=(int)slot;
    op->pxb=op->px;op->pyb=op->py;op->pzb=op->pz;
    op->axb=op->ax;op->ayb=op->ay;op->azb=op->az;
    if(op->flg&0x80u) {
        const RecvxActorSourceRef ref=s->effect_parent[slot];
        ML_WORK *model=NULL;
        unsigned active=0;
        if(op->id==149u && ref.slot>=RECVX_EFFECT_OBJECT_BASE) {
            O_WRK *object=effect_room_object(s,ref);
            if(!object || (unsigned char *)object!=op->lkwkp)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect149.object-generation");
            active=object->flg&1u;model=object->mlwP;
        } else {
            if(ref.slot>=128u || ref.room_generation!=s->room_generation ||
               !ref.slot_generation || ref.slot_generation!=s->slot_generation[ref.slot] ||
               op->lkwkp!=(unsigned char *)&s->actors[ref.slot])
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.effect-link");
            BH_PWORK *parent=&s->actors[ref.slot];
            if(op->id!=149u && op->id!=263u && parent->id!=12u)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.effect-parent-id");
            active=parent->flg&1u;model=parent->mlwP;
        }
        /* A disabled parent retains its allocation and the previous point. */
        if(active) {
            O_WORK *joint=recvx_actor_model_joint_work(model,op->lkono);
            njCalcPoint(&joint->mtx,(NJS_POINT3 *)&op->lox,(NJS_POINT3 *)&op->px);
        }
    }
    switch(op->id) {
    case 143:
        if(op->mode0>2u || (op->mode0 && recvx_actor_worm_particle_work(op)->num!=16))
            stop(RECVX_ACTOR_SOURCE_INVALID,"effect143.particle-state");
        bhEff143(op);return;
    case 149:
        if(op->mode0>6u)stop(RECVX_ACTOR_SOURCE_INVALID,"effect149.mode");
        bhEff149(op);break;
    case 262: bhEff_E12_FireManager(op);return;
    case 263:
        if(op->mode0==2u && op->type<=1u &&
           (!s->player_expansion || s->player.exp0!=(unsigned char *)s->player_expansion))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.fire-player");
        bhEff_E12_Fire(op);break;
    case 264: bhEff_E12_FireSpark(op);return;
    case 265: bhEff_E12_FrameLiquid(op);break;
    case 269:
        if((op->flg&0x80u) || op->type!=1u || op->mode0>4u ||
           (op->mode0==2u && (op->ct0<0 || op->ct3<0)) ||
           (op->mode0==4u && (unsigned)op->ct3>128u))
            stop(RECVX_ACTOR_SOURCE_INVALID,"alexia.final.fire-state");
        if(!op->mode0 && (!s->player_expansion || s->player.exp0!=(unsigned char *)s->player_expansion))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.final.fire-player");
        bhEff_E14_Fire(op);break;
    case 273:
        if((op->flg&0x80u) || op->mode0>3u || (op->mode0==1u && op->frm_no!=0) ||
           s->system.ewk_n>128u)
            stop(RECVX_ACTOR_SOURCE_INVALID,"alexia.final.mucus-state");
        bhEff_E14_Mucus(op);return;
    case 274: bhEff_E12_Fire2(op);break;
    case 275: bhEff_E12_Fire3(op);break;
    case 276: bhEff_E12_BintaEffControl(op);return;
    default: stop(RECVX_ACTOR_SOURCE_INVALID,"alexia.effect-id");
    }
    njUnitMatrix(op->mtx);
    njTranslate(op->mtx,op->px,op->py,op->pz);
    njRotateXYZ(op->mtx,op->ax,op->ay,op->az);
}

static int source_effect_supported(unsigned id)
{
    return id==147u || id==148u || id==238u || id==239u ||
        alexia_effect(id) || source_dust_effect(id) || id==22u || id==130u || id==131u || id==132u || id==18u || id==252u || id==259u || id==350u || id==351u || id==260u || id==261u || id==301u || id==250u || id==256u || id==267u || id==258u || id==308u || id==307u || id==309u || id==311u || id==303u || id==305u || id==306u || id==310u || id==312u || id==349u || id==304u || id==127u || id==128u || id==190u || id==191u || id==202u || id==203u || id==206u || id==207u || id==224u || id==225u || id==120u || id==108u || id==296u || id==297u || id==253u || id==254u || id==1u || id==133u || id==134u || id==135u || id==136u || id==137u || id==138u || id==396u || id==397u || id==399u || id==13u || id==19u || id==140u || id==355u || id==270u || id==352u || id==5u || id==302u || id==298u || id==257u || id==300u || id==16u || id==17u || id==29u ||
        id==353u || id==354u || id==356u || id==362u || id==363u || id==364u || id==365u || id==366u || id==369u || id==370u ||
        id==371u || id==372u || id==373u;
}

int recvx_actor_source_fire_tick(RecvxActorSourceState *s, uint32_t point_flags,
    const float camera_direction[3])
{
    if (!s || !camera_direction || !s->room_generation) return RECVX_ACTOR_SOURCE_INVALID;
    if(s->spotter_prefix_failed) {
        s->failure="spotter.previous-source-prefix";
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    if(s->spider_prefix_failed) {
        s->failure="spider.previous-source-prefix: retire room before retry";
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    if(s->moth_prefix_failed) {
        s->failure="moth.previous-source-prefix: retire room before retry";
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    RecvxRoomCollisionRecord dynamic_walls[64]; size_t dynamic_count = 0;
    if (recvx_actor_source_dynamic_walls(s, dynamic_walls, 64, &dynamic_count))
        return RECVX_ACTOR_SOURCE_INVALID;
    for (unsigned axis = 0; axis < 3; ++axis)
        if (!isfinite(camera_direction[axis])) return RECVX_ACTOR_SOURCE_INVALID;
    for (unsigned i = 0; i < 512u; ++i) {
        const O_WRK *effect = &s->effects[i];
        if (!(effect->flg & 1u) || !source_effect_supported(effect->id)) continue;
        if(effect->id==147u || effect->id==148u ||
           effect->id==238u || effect->id==239u)continue; /* Validate at the active slot. */
        if(alexia_effect(effect->id) || source_dust_effect(effect->id) || effect->id==135u || effect->id==136u ||
           effect->id==353u || effect->id==354u || effect->id==364u ||
           effect->id==365u || effect->id==366u || effect->id==369u)continue;
        if(effect->id==252u || effect->id==259u || effect->id==350u || effect->id==351u || effect->id==260u || effect->id==261u || effect->id==308u || effect->id==307u || effect->id==309u || effect->id==311u || effect->id==303u || effect->id==305u || effect->id==306u || effect->id==310u || effect->id==312u || effect->id==349u || effect->id==120u || effect->id==127u || effect->id==128u || effect->id==190u || effect->id==191u || effect->id==202u || effect->id==203u || effect->id==206u || effect->id==207u || effect->id==224u || effect->id==225u || effect->id==397u)continue; /* Validate at reached ascending control slot, preserving prefixes. */
        if(effect->id==304u) {
            const BH_PWORK *p=effect_parent_resolve(s,s->effect_parent[i]);
            if(!p || p!=(const BH_PWORK *)effect->lkwkp || (p->id!=19u && p->id!=29u) ||
               effect->ct0<0 || effect->ct1<0 || effect->ct2<0)
                return RECVX_ACTOR_SOURCE_REQUIRED;
            continue; /* Joint storage consumed at each original read. */
        }
        if(effect->id==1u || effect->id==258u || effect->id==256u || effect->id==250u || effect->id==301u)continue; /* Authenticate at reached slot; retain earlier source prefixes. */
        const BH_PWORK *parent = (const BH_PWORK *)effect->lkwkp;
        if(effect->id==270u && (slot_of(s,parent)<0 ||
            s->effect_parent[i].room_generation!=s->room_generation ||
            s->effect_parent[i].slot!=(unsigned)slot_of(s,parent) ||
            s->effect_parent[i].slot_generation!=s->slot_generation[slot_of(s,parent)] ||
            parent->id!=16u || effect->mode0>2u ||
            (parent->flg && (!parent->mlwP || !parent->mlwP->owP || effect->lkono<0 ||
                (unsigned)effect->lkono>=parent->mlwP->obj_num)))) {
            s->failure="alfred.effect.parent-model-generation";
            return RECVX_ACTOR_SOURCE_REQUIRED;
        }
        if(effect->id==355u) {
            const BH_PWORK *owner=(const BH_PWORK *)effect->exp0;
            const int slot=slot_of(s,owner);
            const RecvxActorSourceRef ref=s->effect_parent[i];
            /* Source reads stflg through exp0 even after parent death. Allow
             * the same retired slot, but never a reused actor/room owner. */
            if(slot<0 || ref.room_generation!=s->room_generation || ref.slot!=(unsigned)slot ||
               ref.slot_generation!=s->slot_generation[slot] || owner->id!=1u ||
               effect->mode0>2u || effect->mode2>1u || effect->ct3==INT_MIN || effect->type) {
                s->failure="zombie.scope.effect-parent-generation";
                return RECVX_ACTOR_SOURCE_REQUIRED;
            }
        }
        if(effect->id==356u && (effect->mode0>5u || effect->type ||
            !recvx_actor_source_resolve(s,s->effect_parent[i]) ||
            recvx_actor_source_resolve(s,s->effect_parent[i])!=parent ||
            !parent_joint_owned(s,parent,10) || parent->mlwP->obj_num!=18u))
            return RECVX_ACTOR_SOURCE_REQUIRED;
        if((effect->id==362u && (effect->type>4u || effect->mode0>3u || effect->mode1>4u || effect->ct1<0 || effect->ct1>5)) ||
           (effect->id==363u && (effect->type>5u || effect->mode0>2u || effect->ct1<0 || effect->ct1>11)) ||
           (effect->id==370u && (effect->type>10u || effect->mode0>1u || effect->ct0<0 || effect->ct1<0 || effect->ct2<0)) ||
           (effect->id==371u && (effect->type>3u || effect->mode0>2u || effect->mode1>3u || effect->ct1<0 ||
                effect->ct1>(effect->mode1==0u?14:effect->mode1==1u?8:10))) ||
           (effect->id==372u && (effect->type || effect->mode0>2u || effect->mode1 || effect->ct1<0 || effect->ct1>8)) ||
           (effect->id==373u && (effect->type || effect->mode0>2u || effect->mode1 || effect->ct1<0 || effect->ct1>10)))
            return RECVX_ACTOR_SOURCE_REQUIRED;
        if((effect->id==396u && (effect->mode0>1u || effect->ct2<0 || effect->ct2>11)) ||
           (effect->id==399u && (effect->type>3u || effect->mode0>1u || (effect->mode0 && (effect->ct1<1 || effect->ct1>8)))))
            return RECVX_ACTOR_SOURCE_INVALID;
        if(effect->id==19u && (effect->mode0>1u || effect->type>3u || effect->ct0<0 ||
            effect->ct0>(effect->type==2u?7:14) || effect->ct1>255))
            return RECVX_ACTOR_SOURCE_INVALID;
        if(effect->id==29u) {
            const uintptr_t link=(uintptr_t)effect->lkwkp,base=(uintptr_t)s->room.walp;
            if(!base || link<base || link-base>=(size_t)s->room.wal_n*sizeof(ATR_WORK) ||
                (link-base)%sizeof(ATR_WORK) || (effect->flg&0x80u) || effect->ct0<0 || effect->ct0>31)
                return RECVX_ACTOR_SOURCE_REQUIRED;
        }
        if(effect->id==16u && (parent || effect->lkono<0 || effect->ct0<0 || effect->ct0==INT_MAX))
            return RECVX_ACTOR_SOURCE_INVALID;
        if(effect->id==17u && (slot_of(s,parent)<0 ||
            recvx_actor_source_resolve(s,s->effect_parent[i])!=parent || parent->id!=0 ||
            parent->ct0<0 || parent->ct0>=s->system.mwal_n))
            return RECVX_ACTOR_SOURCE_REQUIRED;
        if (effect->id==300u) {
            const int workspace=effect_workspace_slot(s,effect->exp0);
            if (workspace<0 || workspace==(int)i || s->effects[workspace].flg!=2u ||
                (parent && effect_parent_resolve(s,s->effect_parent[i])!=parent) ||
                effect->mode0>2u || effect->ct0<0 || effect->ct0>258 ||
                effect->pn!=16 || effect->tex_id!=17 || effect->ani_ct<0 || effect->ani_ct>1 ||
                effect->mtx!=(const float (*)[16])effect->mtxbuf)
                return RECVX_ACTOR_SOURCE_REQUIRED;
            const E17_WORK *work=(const E17_WORK *)effect->exp0;
            if (effect->tvp!=work->tv_buf || s->room.wal_n<0 || s->system.mwal_n<0 ||
                (s->room.wal_n && !s->room.walp) || (s->system.mwal_n && !s->system.mwalp))
                return RECVX_ACTOR_SOURCE_REQUIRED;
            for (unsigned n=0;n<5;++n)
                if (work->srt_vtx[n]<0 || work->srt_vtx[n]>=16 || !isfinite(work->srt_spd[n]))
                    return RECVX_ACTOR_SOURCE_INVALID;
        }
        if ((effect->flg & 0x80u) && (!parent ||
            effect_parent_resolve(s, s->effect_parent[i]) != parent ||
            !parent_joint_owned(s,parent,effect->lkono) ||
            effect->mtx != (float (*)[16])effect->mtxbuf)) {
            s->failure="effect.link.parent-model-generation";
            fprintf(stderr,"Native boundary failure: boundary=%s caller=bhControlEffect room=%d/%d "
                "generation=%llu effect_slot=%u effect_id=%u mode=%u/%u type=%u node=%d "
                "parent_slot=%u parent_generation=%llu parent_slot_generation=%llu player_link=%u\n",
                s->failure,s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,
                i,(unsigned)effect->id,(unsigned)effect->mode0,(unsigned)effect->mode1,
                (unsigned)effect->type,effect->lkono,
                s->effect_parent[i].slot,(unsigned long long)s->effect_parent[i].room_generation,
                (unsigned long long)s->effect_parent[i].slot_generation,parent==&s->player?1u:0u);
            return RECVX_ACTOR_SOURCE_REQUIRED;
        }
        if (effect->id == 352u && (effect->mode0 > 3u || effect->mode1 ||
            effect->type > 3u || effect->ct1 < 0 || effect->ct1 > 10)) return RECVX_ACTOR_SOURCE_REQUIRED;
        if (effect->id == 5u) {
            static const int sentinel[3] = {13, 11, 12};
            if (effect->type > 2u || effect->mode0 > 1u || (effect->mode0 &&
                (effect->ct0 < 0 || effect->ct0 > sentinel[effect->type])))
                return RECVX_ACTOR_SOURCE_REQUIRED;
        }
        /* ID298 type counts remaining emissions. bhEne_SetSanEffect2 starts
         * at 12..19, bhEne_SetAcidEffect at 20, Ene19 EffTbl[5] at 32
         * and E29EffTbl[8] at 40. Mode 2 decrements once per emission. */
        if (effect->id==298u && (effect->mode0>2u || effect->type>40u ||
            (effect->mode0==1u && (effect->ct0<0 || effect->ct0>4)))) {
            s->failure="effect.acid.generator-state";
            fprintf(stderr,"Native boundary failure: boundary=%s caller=bhControlEffect room=%d/%d "
                "generation=%llu frame=%u slot=%u epoch=%llu id=298 mode=%u type=%u ct0=%d parent_slot=%u parent_generation=%llu\n",
                s->failure,s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,
                s->system.gfrm_ct,i,(unsigned long long)s->effect_epoch[i],
                (unsigned)effect->mode0,(unsigned)effect->type,effect->ct0,s->effect_parent[i].slot,
                (unsigned long long)s->effect_parent[i].slot_generation);
            return RECVX_ACTOR_SOURCE_REQUIRED;
        }
        if (effect->id==257u && (effect->type || effect->mode0>1u ||
            (effect->mode0 && (effect->ct0<0 || effect->ct0>19 || effect->ct1<0 ||
                effect->ct1>7 || effect->ct2<0 || effect->ct2>64)))) {
            s->failure="effect.acid.particle-state";
            return RECVX_ACTOR_SOURCE_REQUIRED;
        }
        if (effect->id == 302u) {
            const int a = effect_workspace_slot(s, effect->exp0), b = effect_workspace_slot(s, effect->exp1);
            if (a < 0 || b < 0 || a == b || a == (int)i || b == (int)i ||
                s->effects[a].flg != 2u || s->effects[b].flg != 2u ||
                effect->mode0 > 1u || effect->type >= 20u) return RECVX_ACTOR_SOURCE_REQUIRED;
            const E02_WORK *work = (const E02_WORK *)effect->exp0;
            if (effect->mode0) {
                if (work->stg_stt < 0 || work->stg_stt >= 6 || work->stg_num < 0 ||
                    work->stg_num > 6 - work->stg_stt || work->vtx_num != work->stg_num * 16)
                    return RECVX_ACTOR_SOURCE_REQUIRED;
                const E02_WRK *vertices = (const E02_WRK *)effect->exp1;
                for (unsigned stage = 0; stage < 6; ++stage)
                    if (work->stg_buf[stage] != &vertices->vtx_pos[stage * 16] ||
                        work->stg_spd[stage] != &work->vtx_spd[stage * 16]) return RECVX_ACTOR_SOURCE_REQUIRED;
            }
        }
    }
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    s->system.pt_flg = point_flags;
    s->effect_camera.vx = camera_direction[0];
    s->effect_camera.vy = camera_direction[1];
    s->effect_camera.vz = camera_direction[2];
    s->system.ef_trsn = s->system.ef_fncn = s->system.ef_poln = s->system.ef_mdfn = s->system.ef_ntx2dn = 0;
    memset(s->afterimage_queue,0,sizeof(s->afterimage_queue));
    if (!setjmp(s->escape)) for (unsigned i = 0; i < 512u; ++i) {
        /* Advance once per Effect update, including after projectile retirement.
         * A paused frame can count and draw this same snapshot repeatedly. */
        RecvxFlameFlash *flash = &s->flame_flashes[i];
        if (flash->tick) {
            if (flash->tick >= RECVX_FLAME_FLASH_TICKS) flash->tick = 0;
            else {
                ++flash->tick;
                flash->center[1] += flash->rise;
                flash->rise *= 0.9f;
            }
        }
        O_WRK *effect = &s->effects[i];
        if (!(effect->flg & 1u) || !source_effect_supported(effect->id) ||
            (effect->stflg & 0x1000000u)) continue;
        if(alexia_effect(effect->id)) {alexia_effect_tick(s,i);continue;}
        if(effect->id==365u || effect->id==366u) {
            const int scratch=effect_workspace_slot(s,effect->exp0);
            if(scratch<0 || (unsigned)scratch==i || s->effects[scratch].flg!=2u ||
               ((D_WORK *)effect->exp0)->num!=(effect->id==365u?40u:16u) || effect->mode0>2u)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"steve.particle-owner");
            if(effect->id==365u)bhEff_Sub365(effect);
            else bhEff_Sub366(effect);
            continue;
        }
        if(effect->id==369u) {
            if(effect->type>1u || effect->mode0>2u || effect->mtx!=(NJS_MATRIX *)effect->mtxbuf ||
               effect->ct1<0 || effect->ct1>=(effect->type?16:12) || s->system.ef_trsn>=512u)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"actor.smoke-owner");
            bhEff_Sub369(effect);
            njUnitMatrix(effect->mtx);
            njTranslate(effect->mtx,effect->px,effect->py,effect->pz);
            continue;
        }
        if(effect->id==261u) {
            BH_PWORK *parent=spotter_light_parent(effect);
            O_WORK *joint=recvx_actor_model_joint_work(parent->mlwP,0);
            if(effect->mode0>3u && effect->mode0!=255u)
                stop(RECVX_ACTOR_SOURCE_INVALID,"spotter.searchlight-mode");
            effect->idx=(int)i;
            s->spotter_prefix_failed=1;
            memcpy(&effect->pxb,&effect->px,3u*sizeof(float));
            memcpy(&effect->axb,&effect->ax,3u*sizeof(int));
            njCalcPoint(&joint->mtx,(NJS_POINT3 *)&effect->lox,(NJS_POINT3 *)&effect->px);
            if(spotter_work(parent)->disabled_ticks || (parent->flg&4u)) {
                if(effect->mode0!=255u)effect->mode0=0;
            }
            bhEff_E11_SearchLight(effect);
            s->spotter_prefix_failed=0;
            continue;
        }
        if(effect->id==260u) {
            if(!s->effect_epoch[i] || effect->type>1u || effect->mode0>1u ||
               (effect->mode0 && (effect->ct0<0 || effect->ct2<4 || effect->ct2>255 ||
                                  effect->tex_id<1 || effect->tex_id>4)))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"moth.rinpun.control-owner");
            s->moth_prefix_failed=1;
            recvx_raw_bhEff_E06_Rinpun(effect);
            s->moth_prefix_failed=0;
            continue;
        }
        if(effect->id==308u) { bhEff308(effect);continue; }
        if(effect->id==307u) { bhEff307(effect);continue; }
        if(effect->id==309u) { bhEff309(effect);continue; }
        if(effect->id==311u) { bhEff30b(effect);continue; }
        if(effect->id==310u) { bhEff30a(effect);continue; }
        if(effect->id==312u) { bhEff30c(effect);continue; }
        if(effect->id==349u) { bhEff349(effect);continue; }
        BH_PWORK *parent = (BH_PWORK *)effect->lkwkp;
        if(effect->id==258u) {
            (void)recvx_actor_spider_shadow_parent(effect);
            if(effect->mode0>1u || effect->type || effect->mdlver ||
               effect->mlwP!=&s->system.efm[1] || effect->mtx!=(NJS_MATRIX *)effect->mtxbuf)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"spider.shadow.control-owner");
            effect->idx=(int)i;s->spider_prefix_failed=1;
            bhEff_E03_Shadow(effect);s->spider_prefix_failed=0;continue;
        }
        if(effect->id==304u) {
            effect->idx=(int)i;
            const unsigned before=s->system.ef_mdfn;
            bhEff304(effect);
            if(s->system.ef_mdfn>before)s->modifier_epoch[before]=s->effect_epoch[i];
            continue;
        }
        if(effect->id==1u) {
            const int parent_slot=slot_of(s,parent);
            const RecvxActorSourceRef ref=s->effect_parent[i];
            if(parent_slot<0 || ref.room_generation!=s->room_generation ||
               ref.slot!=(unsigned)parent_slot || !ref.slot_generation ||
               ref.slot_generation!=s->slot_generation[parent_slot] ||
               effect->type>1u || effect->mode0>1u ||
               (effect->mdlver!=0u && (effect->mdlver!=1u || effect->type!=0u ||
                   (parent->id!=6u && !(parent->id==7u && effect->lkono==1)))) ||
               effect->mtx!=(float (*)[16])effect->mtxbuf || !(effect->flg&0x80u)) {
                fprintf(stderr,"Native shadow rejected: effect=%u parent_slot=%d ref_slot=%u ref_room_gen=%llu cur_room_gen=%llu ref_slot_gen=%llu cur_slot_gen=%llu type=%u mdlver=%u mode0=%u mtx_alias=%u flg=0x%08x lkono=%d lkwkp=%p\n",
                    i,parent_slot,(unsigned)ref.slot,(unsigned long long)ref.room_generation,
                    (unsigned long long)s->room_generation,(unsigned long long)ref.slot_generation,
                    (unsigned long long)(parent_slot>=0?s->slot_generation[parent_slot]:0),
                    (unsigned)effect->type,(unsigned)effect->mdlver,(unsigned)effect->mode0,
                    effect->mtx==(float (*)[16])effect->mtxbuf?1u:0u,(unsigned)effect->flg,(int)effect->lkono,(void*)parent);
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"shadow.parent-allocation");
            }
            if(!effect->type) {
                /* Original type0 follows the parent joint table inside bhEff001;
                 * admit the model and every reached joint at this source read. */
                if(!parent->mlwP || !parent->mlwP->owP || parent->mlwP->obj_num>64u)
                    stop(RECVX_ACTOR_SOURCE_REQUIRED,"shadow.type0.parent-model");
                for(unsigned node=0;node<15u && effect->jno[node]>=0;++node)
                    if((unsigned)effect->jno[node]>=parent->mlwP->obj_num ||
                       !parent_joint_owned(s,parent,effect->jno[node]))
                        stop(RECVX_ACTOR_SOURCE_REQUIRED,"shadow.type0.parent-joint");
            }
            effect->idx=(int)i;
            effect->pxb=effect->px;effect->pyb=effect->py;effect->pzb=effect->pz;
            effect->axb=effect->ax;effect->ayb=effect->ay;effect->azb=effect->az;
            /* bhControlEffect places the linked moth or bat shadow before bhEff001.
             * With mdlver1 the controller keeps that height. */
            if((effect->type==1u || effect->mdlver==1u) && (parent->flg&1u)) {
                if(!parent_joint_owned(s,parent,effect->lkono))
                    stop(RECVX_ACTOR_SOURCE_REQUIRED,"shadow.placement.parent-joint");
                njCalcPoint(&parent->mlwP->owP[effect->lkono].mtx,
                    (NJS_POINT3 *)&effect->lox,(NJS_POINT3 *)&effect->px);
            }
            bhEff001(effect);
            continue;
        }
        effect->idx = (int)i;
        effect->pxb = effect->px; effect->pyb = effect->py; effect->pzb = effect->pz;
        effect->axb = effect->ax; effect->ayb = effect->ay; effect->azb = effect->az;
        O_WORK *joint = NULL;
        if(effect->id==147u || effect->id==148u ||
           effect->id==238u || effect->id==239u) {
            if(!s->effect_epoch[i] || effect->mtx!=(NJS_MATRIX *)effect->mtxbuf ||
               effect->pn!=4 || effect->tvp!=effect->tv)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.scripted.sprite-owner");
            /* bhEff148 clears the link bit on release but retains lkwkp.
             * Reacquire the source joint when it returns to the mouth. */
            if((effect->flg&0x80u) || (effect->id==148u && parent &&
               (!effect->mode0 || !effect->mode1))) {
                const RecvxActorSourceRef ref=s->effect_parent[i];
                if(ref.room_generation!=s->room_generation || ref.slot>=128u ||
                   !ref.slot_generation || ref.slot_generation!=s->slot_generation[ref.slot] ||
                   parent!=&s->actors[ref.slot] || !parent_joint_owned(s,parent,effect->lkono))
                    stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.scripted.parent-joint");
                joint=recvx_actor_model_joint_work(parent->mlwP,effect->lkono);
                if((effect->flg&0x80u) && (parent->flg&1u))
                    njCalcPoint(&joint->mtx,(NJS_POINT3 *)&effect->lox,(NJS_POINT3 *)&effect->px);
            }
            switch(effect->id) {
            case 147: bhEff147(effect);break;
            case 148:
                /* A hidden table slot may receive Disp, SSize, LinkOffset and
                 * Mode in one event slice before its first control. The init
                 * branch only anchors the drop and clears mode1. Reapply the
                 * script's size and release, advancing gravity exactly once. */
                if(!effect->mode0 && effect->mode1==1u) {
                    bhEff148(effect);
                    effect->sx=effect->sxb;
                    effect->sy=effect->syb;
                    effect->sz=effect->szb;
                    effect->mode1=1;
                }
                if(effect->mode1==1u && effect->yn==0.0f)
                    fprintf(stderr,"Room blood drop: generation=%llu frame=%u slot=%u epoch=%llu parent=%u node=%d y=%.3f ground=%.3f\n",
                        (unsigned long long)s->room_generation,s->system.gfrm_ct,i,
                        (unsigned long long)s->effect_epoch[i],s->effect_parent[i].slot,
                        effect->lkono,effect->py,effect->gpy);
                bhEff148(effect);
                joint=NULL; /* Falling drops use their own world position. */
                break;
            case 238: bhEff238(effect);continue;
            case 239: bhEff239(effect);break;
            }
            goto source_sprite_placement;
        }
        if(source_dust_effect(effect->id)) {
            if(!s->effect_epoch[i] || effect->mtx!=(NJS_MATRIX *)effect->mtxbuf ||
               effect->pn!=4 || effect->tvp!=effect->tv)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"dust.source-slot-owner");
            if(effect->flg&0x80u) {
                const RecvxActorSourceRef ref=s->effect_parent[i];
                if((effect->id!=160u && effect->id!=170u) ||
                   ref.room_generation!=s->room_generation || ref.slot>=128u ||
                   !ref.slot_generation || ref.slot_generation!=s->slot_generation[ref.slot] ||
                   parent!=&s->actors[ref.slot] || parent->id!=2u ||
                   !parent_joint_owned(s,parent,effect->lkono))
                    stop(RECVX_ACTOR_SOURCE_REQUIRED,"cave.dust.source-parent");
                /* The linked prepass uses the current joint and source lox.
                 * ID170 then accumulates its own offset and restores on expiry. */
                if(parent->flg&1u)
                    njCalcPoint(&parent->mlwP->owP[effect->lkono].mtx,
                        (NJS_POINT3 *)&effect->lox,(NJS_POINT3 *)&effect->px);
            }
            switch(effect->id) {
            case 160: bhEff160(effect);continue;
            case 170:
                if(effect->ct0<0 || effect->ct0>2*(int)UINT16_MAX)
                    stop(RECVX_ACTOR_SOURCE_INVALID,"cave.dust.emitter-count");
                bhEff170(effect);continue;
            case 215: bhEff215(effect);continue;
            case 217:
                if(effect->mode0>1u || effect->type>2u || effect->ct0<0 || effect->ct0>20)
                    stop(RECVX_ACTOR_SOURCE_INVALID,"cemetery.debris.particle-state");
                bhEff217(effect);continue;
            default: {
                /* Init fills the UV borrow and resets the counters before
                 * the first lookup. The frame bounds include each sentinel. */
                const int bad_frame=effect->mode0==1u &&
                    (effect->ct0<0 ||
                    (effect->id==161u && (!effect->exp0 ||
                        effect->ct0>(effect->type%10u==1u?15:10))) ||
                    (effect->id==171u && (!effect->exp0 || effect->ct0>10 || effect->ct1<=0)) ||
                    (effect->id==216u && effect->ct0>(effect->type%3u==2u?10:14)));
                if(effect->mode0>1u || bad_frame || (effect->id==216u && effect->type>=6u)) {
                    fprintf(stderr,"Native boundary failure: boundary=dust.source-sprite-state "
                        "caller=bhEff%u room=%d/%d generation=%llu frame=%u slot=%u epoch=%llu "
                        "type=%u mode=%u ct0=%d ct1=%d uv_bound=%d\n",
                        (unsigned)effect->id,s->system.stg_no,s->system.rom_no,
                        (unsigned long long)s->room_generation,s->system.gfrm_ct,i,
                        (unsigned long long)s->effect_epoch[i],(unsigned)effect->type,
                        (unsigned)effect->mode0,effect->ct0,effect->ct1,effect->exp0!=NULL);
                    stop(RECVX_ACTOR_SOURCE_INVALID,"dust.source-sprite-state");
                }
                if(effect->id==161u)bhEff161(effect);
                else if(effect->id==171u)bhEff171(effect);
                else bhEff216(effect);
                break;
            }
            }
            goto source_sprite_placement;
        }
        if(effect->id==224u) {
            const RecvxActorSourceRef ref=s->effect_parent[i];
            if(ref.room_generation!=s->room_generation || ref.slot>=128u ||
               !ref.slot_generation || ref.slot_generation!=s->slot_generation[ref.slot] ||
               parent!=&s->actors[ref.slot] || !(effect->flg&0x80u) ||
               !parent_joint_owned(s,parent,effect->lkono))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"nosferatu.flash224.parent-owner");
            if(parent->flg&1u)
                njCalcPoint(&parent->mlwP->owP[effect->lkono].mtx,(NJS_POINT3 *)&effect->lox,
                    (NJS_POINT3 *)&effect->px);
            bhEff224(effect);
            continue;
        }
        if(effect->id==127u || effect->id==128u) {
            if((effect->flg&0x80u) || !s->effect_epoch[i] ||
               effect->mtx!=(NJS_MATRIX *)effect->mtxbuf || effect->tvp!=effect->tv || effect->pn!=4)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.gas.slot-owner");
            if(effect->mode0>1u || effect->type>2u || effect->ct0<0 ||
               !isfinite(effect->px) || !isfinite(effect->py) || !isfinite(effect->pz) ||
               !isfinite(effect->sx) || !isfinite(effect->sy) || !isfinite(effect->sz))
                stop(RECVX_ACTOR_SOURCE_INVALID,"effect.gas.control-state");
            if(effect->id==127u) {
                if(effect->lkono<0 || effect->lkono>1 || effect->ct0==INT_MAX ||
                   !isfinite(effect->gpy) || !isfinite(s->system.gas_py))
                    stop(RECVX_ACTOR_SOURCE_INVALID,"effect.gas.emitter-state");
                bhEff127(effect);
                continue;
            }
            if(effect->mdlver>1u || (effect->type!=0u &&
               (effect->flr_no<0 || effect->flr_no>3 || effect->ct0>=32768 ||
                effect->ay>INT_MAX-65535 || fabsf(effect->sy)>1.0f)) ||
               (!effect->type && effect->mode0==1u && (effect->ct1<4 || effect->ct1>192)))
                stop(RECVX_ACTOR_SOURCE_INVALID,"effect.gas.sheet-state");
            bhEff128(effect);
            goto source_sprite_placement;
        }
        if(effect->id==190u || effect->id==191u) {
            if((effect->flg&0x80u) || !s->effect_epoch[i] ||
               effect->mtx!=(NJS_MATRIX *)effect->mtxbuf || effect->tvp!=effect->tv || effect->pn!=4)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.waterfall.slot-owner");
            if(effect->mode0>1u || effect->ct0<0 || effect->ct0>=(effect->id==190u?6:20) ||
               !isfinite(effect->px) || !isfinite(effect->py) || !isfinite(effect->pz) ||
               !isfinite(effect->sx) || !isfinite(effect->sy) || !isfinite(effect->sz) ||
               (effect->id==191u && effect->mode0==1u &&
                (!isfinite(effect->xn) || !isfinite(effect->yn) || !isfinite(effect->zn) ||
                 !isfinite(effect->sxb) || !isfinite(effect->syb))))
                stop(RECVX_ACTOR_SOURCE_INVALID,"effect.waterfall.control-state");
            if(effect->id==190u) { bhEff190(effect);continue; }
            bhEff191(effect);
            goto source_sprite_placement;
        }
        if(effect->id==206u || effect->id==207u) {
            if((effect->flg&0x80u) || !s->effect_epoch[i] ||
               effect->mtx!=(NJS_MATRIX *)effect->mtxbuf || effect->tvp!=effect->tv || effect->pn!=4)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.spray.slot-owner");
            if(effect->mode0>1u || (effect->mode0 &&
               (effect->ct0<0 || effect->ct0>=(effect->id==206u?6:24))) ||
               !isfinite(effect->px) || !isfinite(effect->py) || !isfinite(effect->pz) ||
               !isfinite(effect->sx) || !isfinite(effect->sy) || !isfinite(effect->sz) ||
               (effect->id==207u && !effect->mode0 &&
                (effect->ax<INT_MIN+1536 || effect->ax>INT_MAX-1536 ||
                 effect->ay<INT_MIN+1536 || effect->ay>INT_MAX-1536)))
                stop(RECVX_ACTOR_SOURCE_INVALID,"effect.spray.control-state");
            if(effect->id==206u) { bhEff206(effect);continue; }
            bhEff207(effect);
            goto source_sprite_placement;
        }
        if(effect->id==202u || effect->id==203u) {
            if((effect->flg&0x80u) || effect->mtx!=(float (*)[16])effect->mtxbuf || effect->pn!=4)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.jet.table-owner");
            if(effect->id==202u) { bhEff202(effect);continue; }
            bhEff203(effect);
        } else if(effect->id==120u) {
            const RecvxActorSourceRef ref=s->effect_parent[i];
            const int slot=slot_of(s,parent);
            if(slot<0 || ref.room_generation!=s->room_generation || ref.slot!=(unsigned)slot ||
               !ref.slot_generation || ref.slot_generation!=s->slot_generation[slot] ||
               !(effect->flg&0x80u) || effect->lkono!=0 ||
               effect->mtx!=(float (*)[16])effect->mtxbuf)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.sensya120.parent-generation");
            if(parent->flg&1u) {
                if(!parent_joint_owned(s,parent,0))
                    stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect.sensya120.parent-joint");
                njCalcPoint(&parent->mlwP->owP[0].mtx,(NJS_POINT3 *)&effect->lox,(NJS_POINT3 *)&effect->px);
            }
            bhEff120(effect);
            continue;
        }
        if(effect->id==301u && (s->system.gm_flg&0x2000000u)) {
            bhEff301(effect);continue;
        }
        if((effect->id==301u || effect->id==256u || effect->id==250u) && (effect->flg&0x80u))
            stop(RECVX_ACTOR_SOURCE_INVALID,"spider.acid.unlinked-shape");
        const int zombie_acid = effect->id==350u || effect->id==351u;
        if(zombie_acid) {
            if(!s->effect_epoch[i] || effect->mtx!=(NJS_MATRIX *)effect->mtxbuf ||
               effect->tvp!=effect->tv || effect->pn!=4 || effect->tex_id<0 ||
               !effect->txp[0] || !s->effect_texture_actor[i].slot_generation)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie.acid.effect-owner");
            if(effect->id==350u) {
                if((effect->flg&0x80u) || effect->mode0>3u || effect->mode1>1u ||
                   effect->mode2>1u || effect->ct3==INT_MIN ||
                   (effect->mode2 && (effect->ct0!=0 || effect->ct1<0 ||
                    effect->ct1>(effect->mode1?3:8))) ||
                   (effect->mode0==2u && (effect->ct2<0 || effect->ct2>150)))
                    stop(RECVX_ACTOR_SOURCE_INVALID,"zombie.acid.projectile-state");
                if(!(s->player.flg&1u) || !s->player_expansion ||
                   s->player.exp0!=(unsigned char *)s->player_expansion)
                    stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie.acid.current-player");
            } else {
                if(effect->mode0>2u || effect->mode2>1u || effect->ct3==INT_MIN ||
                   (effect->mode0==2u && (effect->ct3<0 || effect->ct3>14)) ||
                   (effect->mode2 && (effect->ct0!=0 || effect->ct1<0 || effect->ct1>14)))
                    stop(RECVX_ACTOR_SOURCE_INVALID,"zombie.acid.splash-state");
                if((effect->flg&0x80u) &&
                   (parent!=&s->player || effect_parent_resolve(s,s->effect_parent[i])!=parent ||
                    !parent_joint_owned(s,parent,effect->lkono)))
                    stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie.acid.splash-player-joint");
            }
            /* A same-pass child can reach this slot without preflight. */
            if(s->system.ef_trsn>=512u)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"zombie.acid.sprite-queue");
        }
        if (effect->id == 252u || effect->id == 259u) {
            if (!s->effect_epoch[i] || effect->mtx != (NJS_MATRIX *)effect->mtxbuf ||
                effect->tvp != effect->tv || effect->pn != 4)
                stop(RECVX_ACTOR_SOURCE_REQUIRED, "effect.attack-sprite.slot-owner");
            if (effect->id == 252u) {
                const RecvxActorSourceRef ref = s->effect_parent[i];
                if (!(effect->flg & 0x80u) || !parent)
                    stop(RECVX_ACTOR_SOURCE_REQUIRED, "effect.fire252.parent-link");
                const int parent_slot = slot_of(s, parent);
                /* A retired enemy can retain this model until the slot is reused.
                 * The controller still reads the parent's sleep flag. */
                const int same_enemy = parent_slot >= 0 &&
                    ref.room_generation == s->room_generation &&
                    ref.slot == (unsigned)parent_slot && ref.slot_generation &&
                    ref.slot_generation == s->slot_generation[parent_slot];
                if ((!same_enemy && effect_parent_resolve(s, ref) != parent) ||
                    !parent_joint_owned(s, parent, effect->lkono))
                    stop(RECVX_ACTOR_SOURCE_REQUIRED, "effect.fire252.parent-joint");
                if (!(parent->stflg & 0x1000000u) &&
                    (effect->type || effect->mode0 > 3u ||
                     (effect->mode0 && (effect->mtn_no != (unsigned)effect->mode0 - 1u ||
                      effect->frm_no < 0 || effect->frm_no >= 10)) ||
                     (effect->mode0 == 2u && effect->ct0 < 0)))
                    stop(RECVX_ACTOR_SOURCE_INVALID, "effect.fire252.state");
            } else {
                if (parent || (effect->flg & 0x80u) || !effect->txp[0] ||
                    !s->effect_texture_actor[i].slot_generation || effect->tex_id != 2)
                    stop(RECVX_ACTOR_SOURCE_REQUIRED, "hunter.blood.texture-owner");
                if (effect->type > 1u || effect->mode0 > 1u ||
                    (effect->mode0 && (effect->ct1 < 0 ||
                     effect->ct1 > (effect->type ? 5 : 17))))
                    stop(RECVX_ACTOR_SOURCE_INVALID, "hunter.blood.sprite-state");
            }
        }
        if(effect->id==225u) {
            static const int frames[4]={11,9,13,10};
            if(effect->type>=4u || effect->mode0>1u || (effect->flg&0x80u) ||
               effect->mtx!=(NJS_MATRIX *)effect->mtxbuf || effect->tvp!=effect->tv ||
               effect->pn!=4 || (effect->mode0 && (effect->ct0<0 || effect->ct0>=frames[effect->type])))
                stop(RECVX_ACTOR_SOURCE_INVALID,"nosferatu.flash225.state");
            bhEff225(effect);
            goto source_sprite_placement;
        }
        if(effect->id==397u) {
            static const int uv_frames[5]={15,15,22,29,4};
            static const int textures[5]={7,6,6,7,6};
            const BH_PWORK *emitter=recvx_actor_nosferatu_poison_parent(effect);
            const int linked=effect->type<=1u;
            if(effect->type>4u || effect->mode0>2u ||
               linked!=((effect->flg&0x80u)!=0) || !(effect->stflg&0x20u) ||
               effect->mtx!=(NJS_MATRIX *)effect->mtxbuf || effect->tvp!=effect->tv ||
               effect->pn!=4 || !effect->txp[0] || effect->ani_ct ||
               effect->tex_id!=textures[effect->type])
                stop(RECVX_ACTOR_SOURCE_INVALID,"nosferatu.poison.effect-state");
            if(linked) {
                if(parent!=emitter || !parent_joint_owned(s,parent,effect->lkono))
                    stop(RECVX_ACTOR_SOURCE_REQUIRED,"nosferatu.poison.effect-joint-owner");
                joint=&parent->mlwP->owP[effect->lkono];
                /* bhControlEffect updates the linked point only for an active
                 * parent. The draw still uses its retained joint allocation. */
                if(parent->flg&1u)
                    njCalcPoint(&joint->mtx,(NJS_POINT3 *)&effect->lox,(NJS_POINT3 *)&effect->px);
            }
            if(effect->ct0<0 || (effect->mode0==1u && (effect->ct0>=uv_frames[effect->type] ||
               effect->ct1<0 || effect->ct1>5 || effect->ct2<0 || effect->ct2==INT_MAX ||
               effect->ct3<0 || effect->ct3>99)) || (effect->mode0==2u && effect->ct0>15))
                stop(RECVX_ACTOR_SOURCE_INVALID,"nosferatu.poison.effect-frame");
            if(effect->type!=1u && effect->type!=2u && s->nosferatu_poison_attack_wait==0u &&
               !(((const short *)emitter->exp0)[0x5A / sizeof(short)]&1) && !(s->player.flg&1u))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"nosferatu.poison.player-owner");
            s->nosferatu_prefix_failed=1;
            bhEff_E15_Poison(effect);
            goto source_sprite_placement;
        }
        if(effect->id==364u) {
            if(effect->type>1u || effect->mode0>1u || (effect->mode0 && effect->ct0!=0) ||
               !s->effect_epoch[i] || s->system.ef_fncn>=512u)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect364.control-owner");
            bhEff_Sub364(effect);
            continue;
        }
        if(effect->id==353u || effect->id==354u) {
            const int sprite=effect->id==354u;
            const RecvxActorSourceRef texture=s->effect_texture_actor[i];
            if(!s->effect_epoch[i] || texture.slot>=128u ||
               texture.room_generation!=s->room_generation || !texture.slot_generation ||
               texture.slot_generation!=s->slot_generation[texture.slot] ||
               s->actors[texture.slot].id!=22u || effect->type ||
               effect->mode0>(sprite?2u:4u) || effect->mode1 || effect->mode2>1u ||
               effect->ct3==INT_MIN || effect->ct0==INT_MIN ||
               effect->ct1<0 || effect->ct1>(sprite?16:0) ||
               effect->mtx!=(NJS_MATRIX *)effect->mtxbuf || effect->tvp!=effect->tv ||
               effect->pn!=4 || effect->tex_id!=(sprite?6:5) || !effect->txp[0])
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.electric-effect-state");
            if(effect->flg&0x80u) {
                const RecvxActorSourceRef ref=s->effect_parent[i];
                const int slot=slot_of(s,parent);
                const int same_enemy=slot>=0 && ref.room_generation==s->room_generation &&
                    ref.slot==(unsigned)slot && ref.slot_generation==s->slot_generation[slot] &&
                    ref.slot_generation && (unsigned)slot==texture.slot;
                if((!same_enemy && (parent!=&s->player || !sprite ||
                    effect_parent_resolve(s,ref)!=parent)) || !parent_joint_owned(s,parent,effect->lkono))
                    stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.electric-effect-parent");
                joint=&parent->mlwP->owP[effect->lkono];
                if(parent->flg&1u)
                    njCalcPoint(&joint->mtx,(NJS_POINT3 *)&effect->lox,(NJS_POINT3 *)&effect->px);
            } else if(parent || !sprite) {
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.electric-effect-link");
            }
            if(sprite) {
                if(s->system.ef_fncn>=512u)
                    stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.function-queue");
                bhEff_Sub354(effect);
            } else {
                if(s->system.ef_trsn>=512u)
                    stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.translucent-queue");
                bhEff_Sub353(effect);
                goto source_sprite_placement;
            }
            continue;
        }
        if(effect->id==306u) {
            /* bhEff306 clears the generic link bit at init, but continues
             * reading the same actor joint in modes 1 through 3. */
            const int emitter=slot_of(s,parent);
            const RecvxActorSourceRef ref=s->effect_parent[i];
            if(!s->effect_epoch[i] || effect->mode0>4u || effect->mdlver!=1u ||
               effect->mtx!=(NJS_MATRIX *)effect->mtxbuf || effect->tvp!=effect->tv ||
               effect->pn!=4 || effect->ct0==INT_MIN || effect->ct2==INT_MIN)
                stop(RECVX_ACTOR_SOURCE_INVALID,"effect306.sprite-state");
            if(effect->mode0<4u && (emitter<0 || ref.room_generation!=s->room_generation ||
               ref.slot!=(unsigned)emitter || !ref.slot_generation ||
               ref.slot_generation!=s->slot_generation[emitter] ||
               (parent->id!=19u && parent->id!=29u) || !parent_joint_owned(s,parent,effect->lkono)))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"effect306.parent-joint");
        }
        joint=(effect->flg&0x80u)?&parent->mlwP->owP[effect->lkono]:NULL;
        if (joint && (parent->flg & 1u))
            njCalcPoint(&joint->mtx, (NJS_POINT3 *)&effect->lox, (NJS_POINT3 *)&effect->px);
        if(effect->id==301u) {
            bhEff301(effect);s->spider_prefix_failed=1;
            goto source_sprite_placement;
        }
        if(effect->id==303u) { bhEff303(effect);goto source_sprite_placement; }
        if(effect->id==305u) { bhEff305(effect);goto source_sprite_placement; }
        if(effect->id==306u) {
            bhEff306(effect);
            joint=NULL; /* Controller computed the eye offset in world space. */
            goto source_sprite_placement;
        }
        if(effect->id==203u)goto source_sprite_placement;
        if(effect->id==22u) {
            if(!s->effect_epoch[i] || effect->lkwkp || (effect->flg&0x80u) ||
               effect->type || effect->mdlver!=1u || effect->flr_no!=1 ||
               effect->mode0>1u || effect->ct0<0 || effect->ct0>30 ||
               (effect->mode0 ? !linear_fragment_workspace(s,effect) || effect->func!=bhDraw022 :
                                effect->ct0 || effect->exp0))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"linear-launcher.fragment.work-owner");
            if(s->system.ef_fncn>=512u)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"linear-launcher.fragment.function-queue");
            bhEff022(effect);
            continue;
        }
        if(effect->id==130u || effect->id==131u || effect->id==132u || effect->id==18u) {
            if(!s->effect_epoch[i] || effect->lkwkp || (effect->flg&0x80u) ||
               effect->mtx!=(NJS_MATRIX *)effect->mtxbuf || effect->tvp!=effect->tv ||
               effect->pvp!=effect->pv || effect->pn!=4 || effect->ct0<0)
                stop(RECVX_ACTOR_SOURCE_INVALID,"grenade.effect.work");
            if(s->system.ef_trsn>=512u)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"grenade.sprite.queue-capacity");
            if(effect->id==130u) {
                if((effect->type>4u && effect->type!=6u) || effect->mdlver ||
                   effect->mode0>2u || effect->mode1>2u ||
                   effect->ct0>50 || effect->ct3<0 || effect->ct2< -1 || effect->ct2>=128)
                    stop(RECVX_ACTOR_SOURCE_INVALID,"grenade.projectile.state");
                const int flame_impact = effect->type == 2u && effect->mode0 == 2u && !effect->mode1;
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
                const int flying=effect->mode0<2u;
#endif
                bhEff130(effect);
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
                if(flying && effect->mode0==2u) {
                    /* The wall branch already backed the sprite up by three units.
                     * ct2 is the slot returned by the direct pass, before splash damage. */
                    const int wall=effect->ct1>=0;
                    const char *contact=wall?"wall":effect->ct2>=0?"actor":
                        effect->ct3<=0?"expiry":(effect->stflg&0x100000u)?"water":"unknown";
                    fprintf(stderr,"Native projectile flight end: room=%d/%d generation=%llu frame=%u "
                        "slot=%u epoch=%llu weapon=%u reason=%s enemy=%d wall_type=%d "
                        "origin=%.3f,%.3f,%.3f position=%.3f,%.3f,%.3f\n",
                        s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,
                        (unsigned)s->system.gfrm_ct,(unsigned)i,(unsigned long long)s->effect_epoch[i],
                        (unsigned)effect->type+14u,contact,(int)effect->ct2,(int)effect->ct1,
                        effect->gpx,effect->gpy,effect->gpz,wall?s->system.apos.x:effect->px,
                        wall?s->system.apos.y:effect->py,wall?s->system.apos.z:effect->pz);
                }
#endif
                /* Match the first bhEff019 rise on the next impact tick
                 * without making a second source effect. */
                if (flame_impact && effect->mode1 == 2u) {
                    *flash = (RecvxFlameFlash){{effect->px, effect->py + 1.0f, effect->pz}, 0.9f, 1u};
                    fprintf(stderr,"Native flame impact flash: room=%d/%d generation=%llu frame=%u "
                        "slot=%u epoch=%llu position=%.3f,%.3f,%.3f\n",
                        s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,
                        s->system.gfrm_ct,i,(unsigned long long)s->effect_epoch[i],
                        effect->px,effect->py,effect->pz);
                }
            } else if(effect->id==131u) {
                if(effect->type || effect->mdlver || effect->mode0>1u || effect->ct0>13)
                    stop(RECVX_ACTOR_SOURCE_INVALID,"grenade.gas-particle.state");
                bhEff131(effect);
            } else if(effect->id==132u) {
                if(effect->type>2u || effect->mdlver || effect->mode0>1u ||
                   effect->ct0>(effect->type==2u?11:effect->type==0u?7:0) ||
                   (effect->mode0 && !effect->exp0))
                    stop(RECVX_ACTOR_SOURCE_INVALID,"launcher.trail.state");
                bhEff132(effect);
            } else {
                if((effect->type!=10u && effect->type!=11u) || effect->mdlver>3u ||
                   effect->mode0>1u || effect->mode1 ||
                   (effect->mode0 ? effect->ct0>(effect->mdlver?10:8) :
                    (unsigned)(uint8_t)effect->flr_no>7u))
                    stop(RECVX_ACTOR_SOURCE_INVALID,"grenade.flame.state");
                bhEff018(effect);
            }
            goto source_sprite_placement;
        }
        if(effect->id==13u) {
            bhEff013(effect);
            if(effect->flg && effect->mode0<3u) {
                if((effect->flg&0x80u) && !(effect->flg&0x200000u)) {
                    BH_PWORK *linked=effect_parent_resolve(s,s->effect_parent[i]);
                    if(!linked || linked!=(BH_PWORK *)effect->lkwkp || !parent_joint_owned(s,linked,effect->lkono))
                        stop(RECVX_ACTOR_SOURCE_REQUIRED,"crossbow.draw.parent-generation");
                    njSetMatrix(effect->mtx,&linked->mlwP->owP[effect->lkono].mtx);
                    njTranslate(effect->mtx,effect->lox,effect->loy,effect->loz);
                } else {njUnitMatrix(effect->mtx);njTranslate(effect->mtx,effect->px,effect->py,effect->pz);}
                njRotateXYZ(effect->mtx,effect->ax,effect->ay,effect->az);
            }
            continue;
        }
        if(effect->id==135u || effect->id==136u) {
            if(!s->effect_epoch[i] || effect->mtx!=(NJS_MATRIX *)effect->mtxbuf ||
               effect->mode0>1u || (effect->mode0 && (effect->ct0<0 || effect->ct0>5)))
                stop(RECVX_ACTOR_SOURCE_INVALID,"effect.afterimage.control-state");
            if(effect->id==135u) {
                if(effect->flg&0x80u) {
                    BH_PWORK *actor=recvx_actor_afterimage_parent(effect);
                    if(actor->flg&1u) {
                        const O_WORK *parent_joint=recvx_actor_model_joint_work(actor->mlwP,effect->lkono);
                        njCalcPoint(&parent_joint->mtx,(NJS_POINT3 *)&effect->lox,(NJS_POINT3 *)&effect->px);
                    }
                }
                bhEff135(effect);
            } else bhEff136(effect);
            continue;
        }
        if(effect->id==133u) {
            const unsigned before=effect->mode0;
            if(!s->effect_epoch[i] || effect->type || effect->mode0>2u ||
               s->system.ond_cx<0 || s->system.ond_cx>3)
                stop(RECVX_ACTOR_SOURCE_INVALID,"effect.thermometer.control-state");
            bhEff133(effect);
            if(before!=effect->mode0)
                fprintf(stderr,"Thermometer transition: room=%d/%d generation=%llu slot=%u epoch=%llu mode=%u->%u state=0x%08x\n",
                    s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,i,
                    (unsigned long long)s->effect_epoch[i],before,(unsigned)effect->mode0,s->system.st_flg);
            continue;
        }
        if(effect->id==138u) {
            const unsigned before=effect->mode0,active=effect->mode1;
            if(!s->effect_epoch[i] || effect->type || effect->mode1>1u ||
               (before>4u && before!=10u && before!=11u) ||
               (active && before && (effect->ct0<0 || effect->ct0>2 || effect->ct1<0 ||
                   effect->ct1>121 || !isfinite(effect->gpx) || !isfinite(effect->gpy) ||
                   !isfinite(effect->gpz))))
                stop(RECVX_ACTOR_SOURCE_INVALID,"effect.hydraulic.control-state");
            bhEff138(effect);
            if(before!=effect->mode0 || active!=effect->mode1)
                fprintf(stderr,"Hydraulic panel: caller=bhEff138 room=%d/%d generation=%llu slot=%u epoch=%llu mode=%u/%u->%u/%u point=0x%x special=0x%x\n",
                    s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,i,
                    (unsigned long long)s->effect_epoch[i],before,active,(unsigned)effect->mode0,
                    (unsigned)effect->mode1,s->system.pt_flg,s->system.sp_flg);
            continue;
        }
        if(effect->id==137u) {
            const unsigned before=effect->mode0,active=effect->mode1;
            if(effect->mode0>10u || effect->mode0==8u || effect->mode0==9u || effect->mode1>3u ||
               !isfinite(effect->xn) || !isfinite(effect->yn))
                stop(RECVX_ACTOR_SOURCE_INVALID,"monitor137.control-state");
            bhEff137(effect);
            if(before!=effect->mode0 || active!=effect->mode1)
                fprintf(stderr,"Monitor137 transition: room=%d/%d generation=%llu slot=%u epoch=%llu mode=%u/%u->%u/%u angles=%.2f/%.2f perspective=%d pad=0x%x/0x%x\n",
                    s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,i,
                    (unsigned long long)s->effect_epoch[i],before,active,(unsigned)effect->mode0,
                    (unsigned)effect->mode1,effect->xn,effect->yn,recvx_actor_monitor_camera()->pers,
                    s->system.pad_on,s->system.pad_ps);
            continue;
        }
        if(effect->id==134u) {
            const unsigned before_mode=effect->mode0, before_active=effect->mode1;
            bhEff134(effect);
            if(before_mode!=effect->mode0 || before_active!=effect->mode1)
                fprintf(stderr,"Crane source transition: boundary=effect.crane134.control caller=bhEff134 "
                    "room=%d/%d generation=%llu slot=%u epoch=%llu mode=%u/%u->%u/%u "
                    "pad=0x%08x/0x%08x special=0x%08x game=0x%08x state=0x%08x callback=0x%08x "
                    "ufo=%d/%u object=%d position=%.4f/%.4f/%.4f\n",
                    s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,i,
                    (unsigned long long)s->effect_epoch[i],before_mode,before_active,
                    (unsigned)effect->mode0,(unsigned)effect->mode1,s->system.pad_on,s->system.pad_ps,
                    s->system.sp_flg,s->system.gm_flg,s->system.st_flg,s->system.cb_flg,
                    (int)s->system.ufo_md,(unsigned)s->system.ufo_flg,s->system.ufo_oidx,
                    effect->px,effect->py,effect->pz);
            continue;
        }
        if(effect->id==108u) { bhEff108(effect);continue; }
        if(effect->id==140u) { bhEffDmy(effect);continue; }
        if(effect->id==270u) { bhEff_E16_LaserSight(effect);continue; }
        if(effect->id==16u) { bhEff016(effect);continue; }
        if(effect->id==17u) { bhEff017(effect);continue; }
        if((effect->id==396u && (effect->mode0>1u || effect->ct2<0 || effect->ct2>11)) ||
           (effect->id==399u && (effect->type>3u || effect->mode0>1u || (effect->mode0 && (effect->ct1<1 || effect->ct1>8)))))
            stop(RECVX_ACTOR_SOURCE_INVALID,"effect.source.state");
        if(effect->id==19u && (effect->mode0>1u || effect->type>3u || effect->ct0<0 ||
            effect->ct0>(effect->type==2u?7:14) || effect->ct1>255))
            stop(RECVX_ACTOR_SOURCE_INVALID,"effect.source.state");
        if(effect->id==29u) { bhEff029(effect);continue; }
        if(effect->id==396u) bhEff_E21_Mark(effect);
        else if(effect->id==399u) bhEff_E21_Spark(effect);
        else if(effect->id==19u) bhEff019(effect);
        else if(effect->id==355u) bhEff_Sub355(effect);
        else if(effect->id==356u) { bhEff_Sub356(effect);continue; }
        else if(effect->id==370u) { bhEff_Sub370(effect);continue; }
        else if (effect->id == 302u) { bhEff302(effect); continue; }
        else if (effect->id == 297u) { bhEff_E00_BloodBurst(effect); continue; }
        else if (effect->id == 296u) bhEff_E00_Blood(effect);
        else if (effect->id == 252u) bhEff_E00_Fire(effect);
        else if (effect->id == 259u) bhEff_E05_Blood(effect);
        else if (effect->id == 298u) { bhEff_E00_AcidGenerator(effect); continue; }
        else if (effect->id == 300u) bhEff300(effect);
        else if (effect->id == 254u) { bhEff_E02_SandParticle(effect);continue; }
        else if (effect->id == 253u) bhEff_E02_SandDust(effect);
        else if (effect->id == 5u) bhEff005(effect);
        else if (effect->id == 267u) {
            if((effect->flg&0x80u) || !s->effect_epoch[i] || effect->mtx!=(NJS_MATRIX *)effect->mtxbuf ||
               effect->tvp!=effect->tv || effect->pn!=4 || effect->type>1u || effect->mode0>2u ||
               (effect->mode0 && (effect->mtn_no>1u || (unsigned)effect->frm_no>=8u ||
               (unsigned)effect->ct0>=51u || (unsigned)effect->ct3>50u)))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"alexia.final.fluid-owner");
            bhEff_E13_Fluid(effect);
        }
        else if (effect->id == 257u) bhEff_E00_Acid(effect);
        else if (effect->id == 250u) {
            bhEff_E00_Mince(effect);
            s->spider_prefix_failed=1;
            goto source_sprite_placement;
        }
        else if (effect->id == 256u) {
            bhEff_E03_Acid(effect);
            /* Placement is a later consumer of the accepted acid prefix. */
            s->spider_prefix_failed=1;
            goto source_sprite_placement;
        }
        else if (effect->id == 350u) {
            const int hp_before=s->player.hp;
            bhEff_Sub350(effect);
            if(s->player.hp!=hp_before)
                fprintf(stderr,"Native zombie acid hit: room=%d/%d generation=%llu frame=%u "
                    "slot=%u epoch=%llu emitter=%u hp=%d->%d reaction=%u/%u/%u/%u\n",
                    s->system.stg_no,s->system.rom_no,(unsigned long long)s->room_generation,
                    s->system.gfrm_ct,i,(unsigned long long)s->effect_epoch[i],s->effect_parent[i].slot,
                    hp_before,s->player.hp,(unsigned)s->player.mode0,(unsigned)s->player.mode1,
                    (unsigned)s->player.mode2,(unsigned)s->player.mode3);
        }
        else if (effect->id == 351u) {
            bhEff_Sub351(effect);
            /* Source detaches on the first moving tick. Use the current
             * positions, not the joint borrowed before the update. */
            if(!(effect->flg&0x80u))joint=NULL;
        }
        else if (effect->id == 362u) bhEff_Sub362(effect);
        else if (effect->id == 363u) bhEff_Sub363(effect);
        else if (effect->id == 371u) bhEff_Sub371(effect);
        else if (effect->id == 372u) bhEff_Sub372(effect);
        else if (effect->id == 373u) bhEff_Sub373(effect);
        else bhEff_Sub352(effect);
source_sprite_placement:
        /* bhEff_3DSpriteDraw constructs the linked placement after the
         * controller updates lox/loy/loz. Preserve it for the next water test
         * and native draw publication, independently from pre-update px. */
        if (s->system.ef_trsn && s->system.ef_trs[s->system.ef_trsn - 1u] == effect &&
            effect->flg && !(effect->flg & 0x1000000u) &&
            !((s->system.gm_flg & 0x4000u) && (effect->mdflg & 0x40u))) {
            if (joint) {
                njSetMatrix(effect->mtx, &joint->mtx);
                njTranslate(effect->mtx, effect->lox, effect->loy, effect->loz);
            } else {
                njUnitMatrix(effect->mtx);
                njTranslate(effect->mtx, effect->px, effect->py, effect->pz);
            }
            njRotateXYZ(effect->mtx, effect->ax, effect->ay, effect->az);
        }
        if(effect->id==301u || effect->id==256u || effect->id==250u)s->spider_prefix_failed=0;
        if(effect->id==397u)s->nosferatu_prefix_failed=0;
    }
    if(!s->result && !setjmp(s->escape)) {
        for(unsigned n=0;n<s->system.ef_fncn;++n) {
            O_WRK *effect=s->system.ef_fnc[n];
            if(effect->id==22u) {
                const int slot=effect_workspace_slot(s,(const unsigned char *)effect);
                if(slot<0 || !linear_fragment_workspace(s,effect) ||
                   effect->ct0<1 || effect->ct0>30 || effect->func!=bhDraw022)
                    stop(RECVX_ACTOR_SOURCE_REQUIRED,"linear-launcher.fragment.draw-owner");
                linear_fragment_draw=&s->linear_fragments[slot];
                linear_fragment_draw->epoch=s->effect_epoch[slot];
                linear_fragment_draw->count=0;
                effect->func(effect);
                linear_fragment_draw=NULL;
            }
            if(effect->id==270u)bhEff_E16_LaserSightDraw(effect);
            if(effect->id==261u)recvx_actor_spotter_draw_callback(effect);
            if(effect->id==354u) {
                if(effect->func!=recvx_actor_adult_albinoid_sprite)
                    stop(RECVX_ACTOR_SOURCE_REQUIRED,"albinoid22.sprite-callback-owner");
                effect->func(effect);
            }
        }
    }
    linear_fragment_draw=NULL;
    laser_output.draws=NULL;
    return leave(s);
}

/* Original Event caller preserves outer s3=0; only that bounded route is admitted. */
static int worm_sand_event_register_witness;
EXP_WORK *recvx_actor_worm_player_expansion(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->player_expansion || s->player.exp0!=(unsigned char *)s->player_expansion)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"event.motion-position.player-expansion");
    return s->player_expansion;
}

int recvx_actor_source_motion_position_event(RecvxActorSourceState *s,
    RecvxActorSourceRef target,unsigned record,const unsigned char p[4])
{
    if(!recvx_actor_source_resolve(s,target) || !p || p[0]!=0x7du ||
        record>=128u || record!=p[1] || p[2]>=30u || s->room.enep)
        return RECVX_ACTOR_SOURCE_INVALID;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    ETTY_WORK records[128]={0};records[record].wrk_no=(unsigned char)target.slot;
    s->room.enep=records;s->cursor=(unsigned char *)p;
    if(!setjmp(s->escape)) {
        if(recvx_raw_bhMotionPosSetEnePly()!=1u || s->cursor!=p+4)
            stop(RECVX_ACTOR_SOURCE_INVALID,"event.motion-position.source-cursor");
    }
    s->room.enep=NULL;s->cursor=NULL;
    return leave(s);
}

int recvx_actor_worm_sand_event_angle(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s)recvx_actor_source_require("worm.sand-case8.caller-register-required");
    if(worm_sand_event_register_witness)return 0;
    /* Original bhMainSequence -> bhControlEnemy -> ID31/MV04 preserves s3.
     * The same outer zero register is witnessed for this concrete caller only. */
    if(s->dispatch_slot>=0 && s->dispatch_slot<128) {
        const BH_PWORK *child=&s->actors[s->dispatch_slot];
        if(child->id==31u && child->mode0==1u && child->mode2==4u && child->mode3==1u &&
            recvx_actor_source_resolve(s,s->linked_parent[s->dispatch_slot])==(BH_PWORK *)child->lkwkp)
            return 0;
    }
    recvx_actor_source_require("worm.sand-case8.caller-register-required");
}

int recvx_actor_source_worm_sand_event(RecvxActorSourceState *s,
    RecvxActorSourceRef target,unsigned record,const unsigned char p[12])
{
    BH_PWORK *actor=recvx_actor_source_resolve(s,target);
    if(!actor || !p || p[0]!=0x98u || record>=128u || record!=p[1] || s->room.enep)
        return RECVX_ACTOR_SOURCE_INVALID;
    if(!s->random_state || !s->effect_pool)return RECVX_ACTOR_SOURCE_REQUIRED;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    ETTY_WORK records[128]={0};records[record].wrk_no=(unsigned char)target.slot;
    s->room.enep=records;s->cursor=(unsigned char *)p;
    worm_sand_event_register_witness=1;
    if(!setjmp(s->escape)) {
        if(recvx_raw_bhEffectSandSet()!=1u || s->cursor!=p+12)
            stop(RECVX_ACTOR_SOURCE_INVALID,"event.worm-sand.source-cursor");
    }
    worm_sand_event_register_witness=0;
    s->room.enep=NULL;s->cursor=NULL;
    return leave(s);
}

int recvx_actor_source_enemy_hp_event(RecvxActorSourceState *s,
    RecvxActorSourceRef target, unsigned record, const unsigned char p[4])
{
    BH_PWORK *actor=recvx_actor_source_resolve(s,target);
    if(!actor || !p || record>=128u || s->room.enep) return RECVX_ACTOR_SOURCE_INVALID;
    if(p[0]!=0xd0 && p[0]!=0x99 && p[0]!=0x09) return RECVX_ACTOR_SOURCE_REQUIRED;
    if(p[0]==0x09 ? (p[1]<11u || p[1]>15u || record!=p[1]-11u) : record!=p[1])
        return RECVX_ACTOR_SOURCE_INVALID;
    if(p[0]==0x99) {
        const int64_t result=(int64_t)actor->hp+(int64_t)(actor->hp/100)*p[2];
        if(result<INT32_MIN || result>INT32_MAX) return RECVX_ACTOR_SOURCE_INVALID;
    }
    if(enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    ETTY_WORK records[128]={0};
    records[record].wrk_no=(unsigned char)target.slot;
    s->room.enep=records; s->cursor=(unsigned char *)p;
    if(!setjmp(s->escape)) {
        const unsigned result=p[0]==0xd0 ? recvx_raw_bhEneLifeSetM() :
            p[0]==0x99 ? recvx_raw_bhEnemyHpUp() : recvx_raw_enemy_saved_hp();
        if(result!=1u || s->cursor!=p+4)
            stop(RECVX_ACTOR_SOURCE_INVALID,"event.enemy-hp.source-cursor");
    }
    s->room.enep=NULL; s->cursor=NULL;
    return leave(s);
}

BH_PWORK *recvx_actor_motion_pause_child(BH_PWORK *actor)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int slot=slot_of(s,actor);
    if(slot<0)stop(RECVX_ACTOR_SOURCE_INVALID,"event.motion-pause.parent-slot");
    const RecvxActorSourceRef ref=s->primary_child[slot];
    BH_PWORK *child=recvx_actor_source_resolve(s,ref);
    if(!child || child!=(BH_PWORK *)actor->exp1 ||
       recvx_actor_source_resolve(s,s->linked_parent[ref.slot])!=actor ||
       child->lkwkp!=(unsigned char *)actor)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"event.motion-pause.child-generation");
    return child;
}

int recvx_actor_source_motion_pause(RecvxActorSourceState *s,RecvxActorSourceRef ref,unsigned selector)
{
    BH_PWORK *actor=recvx_actor_source_resolve(s,ref);
    if(!actor || selector>1u)return RECVX_ACTOR_SOURCE_INVALID;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    unsigned char instruction[2]={0x2b,(unsigned char)selector};
    if(!setjmp(s->escape)) {
        s->task.work=actor;s->cursor=instruction;
        if(recvx_raw_bhMotionPauseSet()!=1u || s->cursor!=instruction+2)
            stop(RECVX_ACTOR_SOURCE_INVALID,"event.motion-pause.source-cursor");
    }
    s->cursor=NULL;
    return leave(s);
}

int recvx_actor_source_spotter_light_event(RecvxActorSourceState *s,RecvxActorSourceRef ref,unsigned selector)
{
    BH_PWORK *actor=recvx_actor_source_resolve(s,ref);
    if(!actor || actor->id!=11u || !actor->exp0 || s->spotter_prefix_failed)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        s->spotter_prefix_failed=1;
        bhEne11_LightControl(actor,spotter_work(actor)->disabled_ticks?2:(int)selector);
        s->spotter_prefix_failed=0;
    }
    return leave(s);
}

BH_PWORK *recvx_actor_common_child(BH_PWORK *parent)
{
    RecvxActorSourceState *s = recvx_actor_source_active;
    const int slot = slot_of(s, parent);
    if (slot < 0 || parent->id != 1u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "Common reached child parent required");
    BH_PWORK *child = recvx_actor_source_resolve(s, s->primary_child[slot]);
    if (!child || parent->exp1 != (unsigned char *)child ||
        recvx_actor_source_resolve(s, s->linked_parent[s->primary_child[slot].slot]) != parent ||
        child->lkwkp != (unsigned char *)parent)
        stop(RECVX_ACTOR_SOURCE_REQUIRED, "Common reached child generation required");
    return child;
}

int recvx_actor_source_common(RecvxActorSourceState *s, RecvxActorSourceRef target,
    const unsigned char *p, size_t size, uint32_t task_motion_mode,
    int32_t task_interpolation_rate, size_t *consumed)
{
    if (consumed) *consumed = 1u;
    BH_PWORK *actor = recvx_actor_source_resolve(s, target);
    if (!actor || actor->id>=128 || !p || size < 8 || p[0] != 0x69) return RECVX_ACTOR_SOURCE_INVALID;
    const unsigned width=p[1]==34 ? 10u : 8u;
    if(size<width) return RECVX_ACTOR_SOURCE_INVALID;
    /* Common24/25 use the same authored service selector as the PS2
     * Common_controll family: 0=set motion+model+links, 1=no extra service,
     * 2=set motion, 3=model, 4=links, 5=set motion+model, 6=set
     * motion+links, and 7=model+links.  The control selector remains
     * admitted for 0..3 on Common24/34 and control1 on Common25. */
    if((p[1]==24 || p[1]==34) ? (p[2]>=26 || p[3]>3 || p[6]>7) :
        ((p[1]!=24 && p[1]!=25) || p[2]>=26 || p[3]!=1 || p[6]>7))
        return RECVX_ACTOR_SOURCE_REQUIRED;
    /* The case assigns its bank before any service. Only a reached motion
     * sampler dereferences it; scalar-only service1 accepts a NULL bank. */
    if (enter(s)) return RECVX_ACTOR_SOURCE_INVALID;
    /* These cases never change ML_WORK structure. Read only reached service
     * descriptors, preserving scalar/cursor prefixes and unrelated actors. */
    if (!setjmp(s->escape)) {
        s->task.work = actor;
        s->task.mtn_md = task_motion_mode;
        s->task.hokan_rate = task_interpolation_rate;
        s->cursor = (unsigned char *)p + 1;
        if (p[1] == 24) recvx_raw_actor_common24();
        else if(p[1]==34) recvx_raw_actor_common34();
        else recvx_raw_actor_common25();
        if (s->cursor != p + width) stop(RECVX_ACTOR_SOURCE_INVALID, "source Common cursor width");
    }
    if (consumed && (uintptr_t)s->cursor >= (uintptr_t)p &&
        (uintptr_t)s->cursor - (uintptr_t)p <= width)
        *consumed = (size_t)((uintptr_t)s->cursor - (uintptr_t)p);
    s->cursor=NULL;
    return leave(s);
}


NJS_POINT3 *recvx_actor_player_head_position(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->entered || !s->room_generation || !s->player.exp1 ||
       s->head_frame_prefix || s->head_frame_failed)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.basic.head-position-producer");
    if(!s->player_basic_head_position_valid) {
        /* The first action can precede the first Head in this room. Use the
         * same joint from the body just imported by the basic action owner,
         * without running the eye/RNG tail or accepting a Head frame. */
        if(!s->player_basic_prefix_failed || !s->player_resource || s->player.mlwP!=&s->player.mdl[0])
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.basic.head-position-producer");
        float *joint=*recvx_actor_model_joint_matrix(s->player.mlwP,5);
        if(joint[15]!=1.0f || !isfinite(joint[12]) || !isfinite(joint[13]) || !isfinite(joint[14]))
            stop(RECVX_ACTOR_SOURCE_INVALID,"player.basic.head-position-joint");
        /* bhSearchNearEnemyB reads this O_WORK translation synchronously.
         * Leave the previous/current EXP1 samples to Head itself. */
        return (NJS_POINT3*)(joint+12);
    }
    NJS_POINT3 *p=(NJS_POINT3*)(s->player.exp1+12);
    if(!isfinite(p->x) || !isfinite(p->y) || !isfinite(p->z))
        stop(RECVX_ACTOR_SOURCE_INVALID,"player.basic.head-position-value");
    return p;
}

float recvx_actor_player_ground_x(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->entered || !s->player_basic_ground_position_valid)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.basic.ground-position-producer");
    if(!isfinite(s->player.gpx) || !isfinite(s->player.gpz))
        stop(RECVX_ACTOR_SOURCE_INVALID,"player.basic.ground-position-value");
    return s->player.gpx;
}

short recvx_head_short(int64_t value)
{
    const uint16_t bits=(uint16_t)(uint64_t)value;short result;
    memcpy(&result,&bits,sizeof(result));return result;
}

int recvx_actor_head_target_count(int kind)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const int count=s->head_target_count?s->head_target_count(s->service_context,kind):-1;
    if(count<0)stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.head.target-count-owner");
    return count;
}

void recvx_actor_head_target_position(int kind,int index,int node,NJS_POINT3 *position)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!position || index<0 || node<0 || !s->head_target_position ||
        !s->head_target_position(s->service_context,kind,index,node,position)) {
        fprintf(stderr,"Native boundary failure: boundary=player.head.target-position-owner caller=bhSetHeadRotation kind=%d index=%d node=%d room_generation=%llu partial_writes=retained replay=refused\n",
            kind,index,node,(unsigned long long)s->room_generation);
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.head.target-position-owner");
    }
    if(!isfinite(position->x) || !isfinite(position->y) || !isfinite(position->z))
        stop(RECVX_ACTOR_SOURCE_INVALID,"player.head.target-position-value");
}

NJS_TEXLIST *recvx_actor_head_texture(unsigned model)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const void *identity=recvx_player_texture_list(s->head_texture_resource,model);
    unsigned first,count;
    if(model>=16u || !identity || s->player.txp[model]!=(NJS_TEXLIST*)identity ||
        recvx_player_texture_view(s->head_texture_resource,identity,&first,&count))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.head.texture-list-owner");
    return (NJS_TEXLIST*)identity;
}

int recvx_actor_source_player_head(RecvxActorSourceState *s)
{
    if(!s)return RECVX_ACTOR_SOURCE_REQUIRED;
    if(!s->room_generation || !s->player.exp1 || !s->head_texture_resource ||
       s->head_frame_prefix || s->head_frame_failed) {
        s->failure=(s->head_frame_prefix || s->head_frame_failed)?
            "player.head.incomplete-Game-prefix":"player.head.session-resource-owner";
        fprintf(stderr,"Native boundary failure: boundary=%s caller=bhControlPlayerHead "
            "room_generation=%llu exp1=%u texture=%u prefix=%d failed=%d "
            "mode=%u/%u/%u/%u partial_writes=retained replay=refused\n",
            s->failure,(unsigned long long)s->room_generation,s->player.exp1!=NULL,
            s->head_texture_resource!=NULL,s->head_frame_prefix,s->head_frame_failed,
            s->player.mode0,s->player.mode1,s->player.mode2,s->player.mode3);
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    const int entered=s->entered;
    if(entered && recvx_actor_source_active!=s)return RECVX_ACTOR_SOURCE_REQUIRED;
    if(!entered && enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    s->head_frame_prefix=1;
    if(entered) {recvx_raw_player_head();return RECVX_ACTOR_SOURCE_OK;}
    if(!setjmp(s->escape))recvx_raw_player_head();
    const int result=leave(s);
    if(result)s->head_frame_failed=1;
    return result;
}

int recvx_actor_source_player_basic_pose(RecvxActorSourceState *s,int after_model)
{
    if(!s || !s->room_generation || !s->player.exp1 || (after_model!=0 && after_model!=1))
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        if(after_model) {
            recvx_raw_player_stair_release();
            player_ground_tail_entered(s);
        }
        else if(recvx_actor_source_player_head(s))stop(RECVX_ACTOR_SOURCE_REQUIRED,s->failure?s->failure:"player.head.source");
    }
    return leave(s);
}

int recvx_actor_source_player_basic_action(RecvxActorSourceState *s)
{
    if(!s || !s->room_generation || !s->player_expansion ||
       s->player.exp0!=(unsigned char*)s->player_expansion || !s->player.exp1)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(s->player_basic_prefix_failed) {
        s->failure="player.basic-action.incomplete-frame-prefix";
        return RECVX_ACTOR_SOURCE_REQUIRED;
    }
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    /* Entry can allocate108 before any sound. Keep this receipt until the
     * enclosing motion/collision/model frame is accepted, including failure. */
    s->player_basic_prefix_failed=1;
    if(!setjmp(s->escape))recvx_raw_player_basic_action();
    return leave(s);
}

void CallPlayerActionSe(int number,int enabled)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(number<0 || enabled<0 || enabled>1)stop(RECVX_ACTOR_SOURCE_INVALID,"player.push.sound-operand");
    if(!s->player_action_sound || s->player_action_sound(s->player_action_sound_context,(unsigned)number,(unsigned)enabled))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.push.action-sound");
}

void recvx_actor_item_box_sound(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s->item_box_sound || s->item_box_sound(s->item_box_sound_context,&s->player))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.item-box.open-sound");
}

int recvx_actor_item_box_sound_try(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->entered || !s->item_box_sound)return RECVX_ACTOR_SOURCE_REQUIRED;
    const int result=s->item_box_sound(s->item_box_sound_context,&s->player);
    if(!result || result==RECVX_ITEM_BOX_SOURCE_WAITING)return result;
    return result<0?result:RECVX_ACTOR_SOURCE_INVALID;
}

/* Per-index controller bodies run only inside the caller's active source
 * entry and setjmp. Keep one leave/effect-pool sync for the complete call;
 * a reached stop retains earlier object and collision writes. */
/* Shared reached prefix: crane keeps its checked original source parent;
 * Event links borrow room identity at status and, after backup, joint reads. */
static int source_object_begin_entered(RecvxActorSourceState *s,int i)
{
    O_WRK *o=&s->objects[i];
    s->system.onow=i;
    BH_PWORK *parent=NULL;
    if(o->flg&0x80u) {
        uint32_t status=0;
        if(s->ufo_object_owned[i]) {
            if(!(parent=recvx_actor_source_resolve(s,s->ufo_object_parent[i])) ||
               parent->id!=56u || o->lkwkp!=(const unsigned char *)parent)
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.prefix.parent-status-owner");
            status=parent->stflg;
        } else if(!s->object_parent ||
                  !s->object_parent(s->service_context,(unsigned)i,0u,&status,NULL))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.prefix.parent-status-owner");
        o->stflg=(o->stflg&~0x1000000u)|(status&0x1000000u);
    }
    if(((o->stflg&0x1000000u) && !s->box_sleep_count) || !(o->flg&1u))return 0;
    memcpy(&o->pxb,&o->px,12);o->axb=o->ax;o->ayb=o->ay;o->azb=o->az;
    if(o->flg&0x80u) {
        uint32_t flags=0;NJS_MATRIX matrix;
        if(parent) {
            if(o->lkono<0 || !s->model_joint ||
               !s->model_joint(s->service_context,parent->mlwP,(unsigned)o->lkono))
                stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.prefix.parent-joint-owner");
            memcpy(matrix,parent->mlwP->owP[o->lkono].mtx,sizeof(matrix));
        } else if(!s->object_parent ||
                  !s->object_parent(s->service_context,(unsigned)i,1u,NULL,matrix))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.prefix.parent-joint-owner");
        njCalcPoint(&matrix,(NJS_POINT3 *)&o->lox,(NJS_POINT3 *)&o->px);
        /* The authored parent flag read follows the linked position write,
         * even when the child flag10 is clear. Refusal retains that position. */
        if(parent)flags=parent->flg;
        else if(!s->object_parent ||
                !s->object_parent(s->service_context,(unsigned)i,2u,&flags,NULL))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.prefix.parent-flags-owner");
        if(o->flg&0x10u) {
            if(flags&0x10u)o->flg|=0x10000u;
            else o->flg&=~0x10000u;
        }
    }
    if(o->flg&0xc80000u) {
        if(!s->equipment_action || !s->object_action ||
           s->object_action(s->service_context,(unsigned)i))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.prefix.action-weapon-owner");
    }
    if(o->id>=1200u && o->id>1212u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.prefix.alternate-dispatch-owner");
    return 1;
}

static void source_item_box_tick_entered(RecvxActorSourceState *s,int i)
{
    O_WRK *o=&s->objects[i];
    if(o->type!=100u || !source_object_begin_entered(s,i))return;
    if(o->mode0>3u ||
       (o->mode0==1u && (o->ct0<0 || o->ct0>15360)))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.item-box.controller-or-phase");
    bhObjItmBox(o);
}

static void source_box_tick_entered(RecvxActorSourceState *s,int i)
{
    O_WRK *o=&s->objects[i];
    if(o->type!=1u || !source_object_begin_entered(s,i))return;
    const int upper=o->aspd==0 || o->aspd==6;
    if(o->aspd<0 || o->aspd>7 || o->flr_no < -2 || o->flr_no>28 ||
       !isfinite(o->px) || !isfinite(o->py) || !isfinite(o->pz) ||
       (!o->mode0 && !(o->flg&0x100000u) &&
        (s->system.mwal_n>64-(upper?2:1) ||
         (upper && (s->system.metc_n>62 || s->system.mflr_n>=64u)))))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.box.collision-capacity-or-variant");
    if((!o->mode0 && (o->flg&0x100000u)) || o->mode0>1u ||
       (o->mode0 && (o->ct0<0 || o->ct0>=s->system.mwal_n ||
        s->system.mwalp[o->ct0].prm3!=i ||
        (o->pn && (o->ani_ct<0 || o->ani_ct>=s->system.mwal_n ||
         o->ct1<0 || (unsigned)o->ct1>=s->system.metc_n ||
         o->ct2<0 || (unsigned)o->ct2>=s->system.metc_n ||
         o->ct3<0 || (unsigned)o->ct3>=s->system.mflr_n)))))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.box.collision-lifetime");
    for(int k=0;k<s->room.wal_n+s->system.mwal_n;++k) {
        const ATR_WORK *w=k<s->room.wal_n?&s->room.walp[k]:&s->system.mwalp[k-s->room.wal_n];
        if((w->flg&1u) && ((w->type==4u || w->type==5u) && w->id>3u))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.box.triangle-id");
    }
    bhObj001(o);
}

static void source_container_tick_entered(RecvxActorSourceState *s,int i)
{
    O_WRK *o=&s->objects[i];
    if(o->type!=8u || !source_object_begin_entered(s,i))return;
    if(o->mode0>1u || o->flr_no < -2 || o->flr_no>28 ||
       !isfinite(o->px) || !isfinite(o->py) || !isfinite(o->pz) ||
       (!o->mode0 && !(o->flg&0x100000u) &&
        (s->system.mwal_n>=64 || !o->mlwP || !o->mlwP->owP ||
        !s->model_joint || !s->model_joint(s->service_context,o->mlwP,0))) ||
       (o->mode0 && (o->ct0<0 || o->ct0>=s->system.mwal_n)))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.container.collision-owner");
    bhObj008(o);
}

static void source_gate_tick_entered(RecvxActorSourceState *s,int i)
{
    O_WRK *o=&s->objects[i];
    if(o->type!=12u || !source_object_begin_entered(s,i))return;
    if(o->mode0) {
        if(o->ct0<0 || o->ct0>=s->system.mwal_n ||
           s->system.mwalp[o->ct0].prm3!=i)
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.gate.collision-lifetime");
    }
    /* Allocation capacity/floor and root matrix are checked at their actual
     * generated operands; a later failure retains flags/count/field prefix. */
    bhObj012(o);
}

int recvx_actor_source_item_box(RecvxActorSourceState *s,int begin,unsigned record)
{
    if(!s || !s->room_generation || s->box_prefix_failed ||
       s->room.obj_n<0 || s->room.obj_n>128)return RECVX_ACTOR_SOURCE_REQUIRED;
    if(begin && (record>=(unsigned)s->room.etc_n || !s->room.etcp ||
       s->room.etcp[record].type!=4u ||
       (!(s->room.etcp[record].attr&2u) &&
        (s->system.itwp!=s->items || s->room.etcp[record].prm0>=128u ||
         (s->items[s->room.etcp[record].prm0].flg&1u))) ||
       s->room.etcp[record].prm0>=(unsigned)s->room.obj_n))return RECVX_ACTOR_SOURCE_INVALID;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        if(begin)recvx_raw_player_item_box(&s->player,&s->room.etcp[record]);
        else if(s->system.sp_flg&4u) {
            const int count=(s->system.cb_flg&0x40000000u)?4:s->room.obj_n;
            for(int i=0;i<count;++i) {
                source_item_box_tick_entered(s,i);
            }
        }
    }
    const int result=leave(s);if(result)s->box_prefix_failed=1;return result;
}

/* This entry owns no stack continuation.  WAITING exits the current source
 * scope normally, retaining the same O_WRK and the exact next index/phase.
 * A resumed sound boundary does not repeat backup or any earlier controller. */
static int item_box_resume_range(RecvxActorSourceState *s,
    RecvxItemBoxResume *resume,uint64_t invocation_serial,
    unsigned loop_now,unsigned loop_count,unsigned first,unsigned limit)
{
    if(!s || !resume || !s->room_generation || !invocation_serial ||
       !loop_count || loop_now>=loop_count || first>limit || limit>128u || s->box_prefix_failed ||
       s->room.obj_n<0 || s->room.obj_n>128 || s->system.obwp!=s->objects)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(resume->active) {
        if(resume->room_generation!=s->room_generation ||
           resume->invocation_serial!=invocation_serial ||
           resume->loop_now!=loop_now || resume->loop_count!=loop_count ||
           resume->scheduled_count!=limit || resume->object_index<first ||
           resume->object_index>=resume->scheduled_count ||
           resume->phase!=RECVX_ITEM_BOX_WAIT_SOUND)
            return RECVX_ACTOR_SOURCE_REQUIRED;
        const O_WRK *o=&s->objects[resume->object_index];
        if(o->type!=100u || !(o->flg&1u) || (o->flg&0x80u) ||
           o->id>=1200u || o->mode0!=1u || o->ct0!=0)
            return RECVX_ACTOR_SOURCE_REQUIRED;
    } else {
        if(!(s->system.sp_flg&4u))return RECVX_ACTOR_SOURCE_OK;
        memset(resume,0,sizeof(*resume));
        resume->active=1u;resume->room_generation=s->room_generation;
        resume->invocation_serial=invocation_serial;
        resume->loop_now=loop_now;resume->loop_count=loop_count;
        resume->object_index=first;resume->scheduled_count=limit;
    }
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        while(resume->object_index<resume->scheduled_count) {
            O_WRK *o=&s->objects[resume->object_index];
            if(resume->phase==RECVX_ITEM_BOX_START) {
                if(o->type!=100u || !source_object_begin_entered(s,(int)resume->object_index)) {
                    ++resume->object_index;continue;
                }
                if(o->mode0>3u ||
                   (o->mode0==1u && (o->ct0<0 || o->ct0>15360)))
                    stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.item-box.controller-or-phase");
            }
            s->system.onow=(int)resume->object_index;
            const int result=recvx_actor_raw_item_box_resumable(o,&resume->phase);
            if(result==RECVX_ITEM_BOX_SOURCE_WAITING)break;
            if(result)stop(result,"object.item-box.open-sound");
            ++resume->object_index;resume->phase=RECVX_ITEM_BOX_START;
            resume->sound_session=resume->bank_generation=0;
            resume->sound_archive=resume->sound_key=0;
        }
    }
    const int result=leave(s);
    if(result) {s->box_prefix_failed=1;return result;}
    if(resume->object_index<resume->scheduled_count)return RECVX_ITEM_BOX_SOURCE_WAITING;
    resume->active=0u;resume->phase=RECVX_ITEM_BOX_CONTROLLER_DONE;
    return RECVX_ACTOR_SOURCE_OK;
}


int recvx_actor_source_item_box_resume(RecvxActorSourceState *s,
    RecvxItemBoxResume *resume,uint64_t invocation_serial,
    unsigned loop_now,unsigned loop_count)
{
    const unsigned count=resume && resume->active ? resume->scheduled_count :
        (s ? ((s->system.cb_flg&0x40000000u)?4u:(unsigned)s->room.obj_n) : 0u);
    return item_box_resume_range(s,resume,invocation_serial,loop_now,loop_count,0u,count);
}

int recvx_actor_source_item_box_index_resume(RecvxActorSourceState *s,
    RecvxItemBoxResume *resume,uint64_t invocation_serial,
    unsigned loop_now,unsigned loop_count,unsigned index)
{
    if(!s || index<4u || index>=(unsigned)s->room.obj_n || index>=128u)return RECVX_ACTOR_SOURCE_REQUIRED;
    return item_box_resume_range(s,resume,invocation_serial,loop_now,loop_count,index,index+1u);
}

static int source_boxes_range(RecvxActorSourceState *s,unsigned first,unsigned limit)
{
    if(!s || first>limit || limit>128u || !s->room_generation || s->box_prefix_failed || s->room.obj_n<0 || s->room.obj_n>128)return RECVX_ACTOR_SOURCE_REQUIRED;
    if(!(s->system.sp_flg&4u))return RECVX_ACTOR_SOURCE_OK;
    if(s->system.mwalp!=s->dynamic_wall_storage || s->system.mwal_n<0 || s->system.mwal_n>64 ||
       s->system.metc_n>64u || s->system.mflr_n>64u)return RECVX_ACTOR_SOURCE_INVALID;
    s->system.metcp=s->box_misc_storage;s->system.mflrp=s->box_floor_storage;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        for(unsigned i=first;i<limit;++i) {
            if (s->objects[i].type==1u) source_box_tick_entered(s,(int)i);
            else if (s->objects[i].type==8u) source_container_tick_entered(s,(int)i);
            else if (s->objects[i].type==12u) source_gate_tick_entered(s,(int)i);
        }
    }
    const int result=leave(s);if(result)s->box_prefix_failed=1;return result;
}

int recvx_actor_source_boxes(RecvxActorSourceState *s)
{
    return source_boxes_range(s,s && s->room.obj_n<4?(unsigned)s->room.obj_n:4u,
        s?(unsigned)s->room.obj_n:0u);
}

int recvx_actor_source_box_index(RecvxActorSourceState *s,unsigned index)
{
    if(!s || index<4u || index>=(unsigned)s->room.obj_n || index>=128u)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    return source_boxes_range(s,index,index+1u);
}

/* Reached ordinary scalar subset only. Source backup precedes the link/
 * ActionWeapon boundary; alpha/model remain with the actual room consumer. */
unsigned char recvx_actor_object_thunder(void)
{
    const RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->thunder_owner)recvx_actor_source_require("object.thunder.source-producer-required");
    return (unsigned char)*s->thunder_owner;
}

void recvx_actor_object_change_alpha(O_WRK *object,unsigned char alpha)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->object_change_alpha || !object || !object->mlwP)
        recvx_actor_source_require("object.change-alpha.model-owner");
    for(unsigned i=4u;i<(unsigned)s->room.obj_n && i<128u;++i) {
        if(object==&s->objects[i]) {
            if(!s->object_change_alpha(s->service_context,i,(int)object->mlwP->obj_num,alpha))
                recvx_actor_source_require("object.change-alpha.material-prefix");
            return;
        }
    }
    recvx_actor_source_require("object.change-alpha.source-identity");
}

int recvx_actor_object_room_flag31(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->object_room_flags_owner)recvx_actor_source_require("object.uv.room-flags-owner");
    return (*s->object_room_flags_owner&1u)!=0u;
}

#include "object_water_host.inc"

void recvx_actor_object_offset_uv(O_WRK *object,int16_t u,int16_t v)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->object_offset_uv || !object || !object->mlwP)
        recvx_actor_source_require("object.uv.source-model-owner");
    for(unsigned i=4u;i<128u;++i)if(object==&s->objects[i]) {
        if(s->object_offset_uv(s->service_context,i,u,v))return;
        recvx_actor_source_require("object.uv.mutable-plist-required");
    }
    recvx_actor_source_require("object.uv.source-identity");
}

float recvx_actor_object_path_position(int index,unsigned axis)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    float value=0;int32_t angle=0;
    if(!s || !s->object_path_position || !s->object_path_position(s->service_context,index,axis,&value,&angle))
        recvx_actor_source_require("object.path.position-owner");
    if(!isfinite(value))recvx_actor_source_invalid("object.path.position-nonfinite");
    return value;
}

int recvx_actor_object_path_angle(int index)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    float value=0;int32_t angle=0;
    if(!s || !s->object_path_position || !s->object_path_position(s->service_context,index,3u,&value,&angle))
        recvx_actor_source_require("object.path.angle-owner");
    return angle;
}

/* Only bhObj009's reached post-increment angle read uses this service.
 * Ordinary table reads keep their strict owner and never retry on failure. */
int recvx_actor_object_path_next_angle(O_WRK *object)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    int32_t angle=0;
    if(!s || !object || !s->object_path_next_angle || s->room.obj_n<0 || s->room.obj_n>128 ||
       s->system.obwp!=s->objects)
        recvx_actor_source_require("object.path.next-angle-owner");
    for(unsigned i=4u;i<(unsigned)s->room.obj_n;++i)if(object==&s->objects[i]) {
        if(s->object_path_next_angle(s->service_context,i,&angle))return angle;
        recvx_actor_source_require("object.path.next-angle-owner");
    }
    recvx_actor_source_require("object.path.next-angle-identity");
}

int recvx_actor_object_path_lerp(int angle,int target)
{
    const int64_t delta=(int64_t)target-angle;
    if(delta<INT_MIN || delta>INT_MAX)recvx_actor_source_invalid("object.path.signed-angle-delta");
    return recvx_actor_item_pulse_add(angle,(int)delta/16);
}

void recvx_actor_object_path_clear31(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->object_path_room_flags)recvx_actor_source_require("object.path.room-flags-write-owner");
    *s->object_path_room_flags&=~1u;
}

/* Complete ordinary Clpn services: only reached operands are borrowed.
 * EXP pointers remain original arena/SYS allocations; witnesses are identity. */
static unsigned clpn_index(RecvxActorSourceState *s,const O_WRK *object)
{
    if(s && s->entered && s->room_generation && object)
        for(unsigned i=4u;i<(unsigned)s->room.obj_n && i<128u;++i)
            if(object==&s->objects[i] && (object->id==1200u || object->id==1211u))return i;
    stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.source-identity");
}

int recvx_actor_clpn_parent_is_player(O_WRK *object)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned index=clpn_index(s,object);
    if(!s->clpn_parent_is_player)stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.parent-identity");
    return s->clpn_parent_is_player(s->service_context,index);
}

BH_PWORK *recvx_actor_clpn_parent(O_WRK *object)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned index=clpn_index(s,object);
    BH_PWORK *parent=s->clpn_parent?s->clpn_parent(s->service_context,index):NULL;
    if(!parent)stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.parent-generation");
    if(parent==&s->player)s->clpn_player_written=1;
    else {
        const int slot=slot_of(s,parent);
        if(slot<0)stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.parent-actor");
        s->clpn_parent_written[slot]=1;
    }
    return parent;
}

unsigned char *recvx_actor_clpn_player_exp(O_WRK *object,unsigned which)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned index=clpn_index(s,object), lane=which==3u?1u:0u;
    if((which!=0u && which!=3u) || !s->clpn_player_etc ||
       s->clpn_player_etc_size<32768u || ((uintptr_t)s->clpn_player_etc&31u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.SYS-pletcp-owner");
    unsigned char *p=s->clpn_player_etc+(which?0u:4096u);
    s->clpn_exp_witness[index][lane]=p;s->clpn_exp_generation[index][lane]=s->room_generation;
    return p;
}

unsigned char *recvx_actor_clpn_allocate(O_WRK *object,int bytes,int alignment)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned index=clpn_index(s,object);
    if((bytes!=0x4000 && bytes!=0x1000) || alignment!=32 || !s->clpn_allocate)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.room-arena-owner");
    unsigned char *p=s->clpn_allocate(bytes,alignment);
    if(!p || ((uintptr_t)p&31u))stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.room-arena-exhausted");
    const unsigned lane=bytes==0x1000?1u:0u;
    s->clpn_exp_witness[index][lane]=p;s->clpn_exp_generation[index][lane]=s->room_generation;
    return p;
}

unsigned char *recvx_actor_clpn_exp(O_WRK *object,unsigned which,size_t required)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    const unsigned index=clpn_index(s,object),lane=which==3u?1u:0u;
    unsigned char *p=which==3u?object->exp3:object->exp0;
    if((which!=0u && which!=3u) || required>(which==3u?0x1000u:0x4000u) ||
       !p || ((uintptr_t)p&31u) || p!=s->clpn_exp_witness[index][lane] ||
       s->clpn_exp_generation[index][lane]!=s->room_generation)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.EXP-owner-generation");
    return p;
}

NJS_MATRIX *recvx_actor_clpn_root(O_WRK *object)
{
    RecvxActorSourceState *s=recvx_actor_source_active;(void)clpn_index(s,object);
    if(!s->model_joint || !s->model_joint(s->service_context,object->mlwP,0u))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.previous-root-owner");
    return &object->mlwP->owP[0].mtx;
}

NJS_MATRIX *recvx_actor_clpn_joint(BH_PWORK *parent,unsigned node)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(s && parent==&s->player) {
        NJS_MATRIX *matrix=s->clpn_player_joint?s->clpn_player_joint(s->service_context,node):NULL;
        if(!matrix)stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.parent-joint-owner");
        return matrix;
    }
    if(!s || !parent || !s->model_joint ||
       !s->model_joint(s->service_context,parent->mlwP,node))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.parent-joint-owner");
    return &parent->mlwP->owP[node].mtx;
}

int recvx_actor_clpn_parent_angle(BH_PWORK *parent,unsigned node,unsigned axis)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !parent || axis>2u)stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.parent-angle-owner");
    if(parent==&s->player) {
        int angle=0;
        if(!s->clpn_player_angle || !s->clpn_player_angle(s->service_context,node,axis,&angle))
            stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.parent-local-owner");
        return angle;
    }
    if(node==UINT32_MAX)return axis==0u?parent->ax:axis==1u?parent->ay:parent->az;
    if(!s->model_object || !s->model_object(s->service_context,parent->mlwP,node))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.parent-local-owner");
    return parent->mlwP->objP[node].ang[axis];
}

int32_t *recvx_actor_clpn_angle(O_WRK *object,unsigned node,unsigned axis)
{
    RecvxActorSourceState *s=recvx_actor_source_active;const unsigned index=clpn_index(s,object);
    int32_t *p=s->clpn_angle?s->clpn_angle(s->service_context,index,node,axis):NULL;
    if(!p)stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.model-local-writer");
    return p;
}

int recvx_actor_clpn_cursor(O_WRK *object)
{
    (void)clpn_index(recvx_actor_source_active,object);
    if(object->ct0<0 || object->ct0>127)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.clpn.history-cursor");
    return object->ct0;
}

int16_t recvx_actor_clpn_short(int64_t value)
{
    const uint16_t bits=(uint16_t)((uint64_t)value&65535u);
    return (int16_t)(bits<32768u?(int32_t)bits:(int32_t)bits-65536);
}

int16_t recvx_actor_clpn_float(float value)
{
    if(!isfinite(value) || value < -2147483648.0f || value >= 2147483648.0f)
        stop(RECVX_ACTOR_SOURCE_INVALID,"object.clpn.float-short-domain");
    return recvx_actor_clpn_short((int32_t)value);
}

static int source_scalar_object_index(RecvxActorSourceState *s,unsigned index,int prefix_only)
{
    if(!s || !s->room_generation || s->box_prefix_failed || index<4u || index>=128u ||
       index>=(unsigned)s->room.obj_n || s->system.obwp!=s->objects)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(!(s->system.sp_flg&4u))return RECVX_ACTOR_SOURCE_OK;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        O_WRK *o=&s->objects[index];
        if(source_object_begin_entered(s,(int)index) && !prefix_only) {
            /* Alternate table takes precedence over type, including type100. */
            if(o->id==1210u) {
                if(!s->equipment_weapon || s->equipment_weapon(o->lkono,o->type,&o->ax,&o->ay,&o->az,
                    s->equipment_player_mode0,s->equipment_player_mode1))
                    stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.weapon.angle-table-owner");
            } else if(o->id==1200u || o->id==1211u)bhObjClpn(o);
            else if(o->id==1212u)bhObjWssg();
            else if(o->id>=1201u && o->id<=1209u)bhObjDmy();
            else if(o->type==0u || (o->type>=13u && o->type<100u))bhObjDmy();
            else if(o->type==2u) {
                const float delta=182.04445f*(0.5f*o->aspd);
                if(!isfinite(delta) || delta < -2147483648.0f || delta >= 2147483648.0f)
                    stop(RECVX_ACTOR_SOURCE_INVALID,"object.rotate.signed-conversion");
                bhObj002(o);
            } else if(o->type==3u)bhObj003(o);
            else if(o->type==4u)bhObj004(o);
            else if(o->type==5u)bhObj005(o);
            else if(o->type==7u) {
                if(o->py>=1.0f && o->mode0>=1u && o->mode0<=3u) {
                    if(!s->object_player_bound || !s->clpn_input || s->player.exp0!=(unsigned char*)s->player_expansion ||
                       !s->player_expansion || !isfinite(s->player.ar) || s->player.ar<=0)
                        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.rotating-push.player-owner");
                    if(o->ay<INT_MIN+65536 || o->ay>INT_MAX-65536 ||
                       s->player.ay<INT_MIN+65536 || s->player.ay>INT_MAX-65536 ||
                       (s->player.mode3==5u && (s->player.frm_no<0 || s->player.frm_no/65536>32767)))
                        stop(RECVX_ACTOR_SOURCE_INVALID,"object.rotating-push.angle-domain");
                }
                bhObj007(o);
            }
            else if(o->type==9u)bhObj009(o);
            else if(o->type==10u)bhObj010(o);
            else if(o->type==11u)bhObj011(o);
            else stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.scalar.controller-required");
        }
    }
    const int result=leave(s);if(result)s->box_prefix_failed=1;return result;
}

int recvx_actor_source_scalar_object_index(RecvxActorSourceState *s,unsigned index)
{
    return source_scalar_object_index(s,index,0);
}

int recvx_actor_source_object_prefix_index(RecvxActorSourceState *s,unsigned index)
{
    return source_scalar_object_index(s,index,1);
}

/* Check only each reached signed source addition, preserving prior items and
 * writes. Source behavior outside signed-int range is not invented by wrap. */
int recvx_actor_item_pulse_add(int value,int increment)
{
    const int64_t sum=(int64_t)value+increment;
    if(sum<INT_MIN || sum>INT_MAX)
        stop(RECVX_ACTOR_SOURCE_INVALID,"object.item-pulse.signed-add");
    return (int)sum;
}

int recvx_actor_source_item_pulses(RecvxActorSourceState *s)
{
    if(!s || !s->room_generation || s->item_pulse_prefix_failed ||
       s->room.itm_n<0 || s->room.itm_n>128 || s->system.itwp!=s->items)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        for(int i=0;i<s->room.itm_n;++i) {
            O_WRK *item=&s->items[i];
            if(!(item->stflg&0x1000000u) && (item->flg&1u))
                recvx_actor_raw_item_pulse(item);
        }
    }
    const int result=leave(s);
    if(result)s->item_pulse_prefix_failed=1;
    return result;
}

/* Alpha/model callbacks consume the already-entered actual item. Resolve
 * identity by equality only; no pointer subtraction over unrelated storage. */
void recvx_actor_item_service(O_WRK *item,unsigned stage)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->entered || stage>1u || s->room.itm_n<0 ||
       s->room.itm_n>128 || s->system.itwp!=s->items || !s->item_service)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.item-loop.entered-service-owner");
    unsigned index=128u;
    for(unsigned i=0;i<(unsigned)s->room.itm_n;++i)
        if(item==&s->items[i]) {index=i;break;}
    if(index==128u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"object.item-loop.reached-item-identity");
    if(s->item_service(s->item_service_context,index,item,stage))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,stage?
            "object.item-loop.model-service":"object.item-loop.alpha-service");
}

int recvx_actor_source_items_ordered(RecvxActorSourceState *s)
{
    if(!s || !s->room_generation || s->item_pulse_prefix_failed ||
       s->room.itm_n<0 || s->room.itm_n>128 || s->system.itwp!=s->items ||
       !s->item_service)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape))recvx_actor_raw_items_ordered();
    const int result=leave(s);
    if(result)s->item_pulse_prefix_failed=1;
    return result;
}

int recvx_actor_run_turntable(void)
{
    const RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->entered || !s->object_player_bound || s->player.mode2!=6u)return 0;
    const RecvxActorGraphFrameInput *input=s->clpn_input;
    return input && (input->modern_controls || input->run_push);
}

/* Room motion is installed once with the room generation. Validate at the
 * original switch/read, preserving earlier mode/flag writes on refusal. */
MN_WORK *recvx_actor_rotating_push_bank(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->system.rmthp || s->room_motion_count<2u)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.rotating-push.room-motion-owner");
    s->player_motion_count=s->room_motion_count;
    return s->system.rmthp;
}

int recvx_actor_rotating_push_last_frame(void)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(!s || !s->player.mnwP || s->player.mtn_no>=s->player_motion_count)
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.rotating-push.motion-owner");
    const unsigned frames=s->player.mnwP[s->player.mtn_no].frm_num;
    if(!frames || frames>32768u)
        stop(RECVX_ACTOR_SOURCE_INVALID,"player.rotating-push.frame-domain");
    return (int)(frames-1u)*65536;
}

int recvx_actor_source_push(RecvxActorSourceState *s,int action)
{
    if(!s || !s->room_generation || s->box_prefix_failed || action<0 || action>1 || !s->player_expansion ||
       s->player.exp0!=(unsigned char*)s->player_expansion || !s->player.exp1)
        return RECVX_ACTOR_SOURCE_REQUIRED;
    if(enter(s))return RECVX_ACTOR_SOURCE_INVALID;
    if(!setjmp(s->escape)) {
        BH_PWORK *p=&s->player;
        if(action) {
            if(p->mode2==18u || p->mode2==22u) {
                const unsigned mode=p->mode2;
                if(p->mode3>7u || s->player_expansion->wpntp<0 || s->player_expansion->wpntp>1 ||
                   s->player_expansion->dmlvl<0 || s->player_expansion->dmlvl>2 ||
                   s->system.ply_id<0 || s->system.ply_id>3 || !p->mnwP ||
                   (mode==18u && (s->player_motion_count<=50 || !p->mnwP[49].frm_num)) ||
                   p->ay<INT_MIN+65536 || p->ay>INT_MAX-65536)
                    stop(RECVX_ACTOR_SOURCE_INVALID,"player.push.phase-or-motion");
                /* Original action skips Pad while flg10000 owns the clip. */
                if(mode!=22u || !(p->flg&0x10000u)) {
                    RecvxPlayerPadState pad={p->flg,p->stflg,s->system.st_flg,p->mode1,p->mode2,p->mode3};
                    if(recvx_player_pad_state(&pad,s->system.pad_on,s->system.pad_old))
                        stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.push.pad-owner");
                    p->flg=pad.flags;p->stflg=pad.status_flags;s->system.st_flg=pad.system_flags;
                    p->mode1=pad.mode1;p->mode2=pad.mode2;p->mode3=pad.mode3;
                    if(p->mode2!=mode)stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.push.pad-transition");
                }
                recvx_raw_player_stair_rate();p->mtn_md=0;
                if(mode==22u)bhCPM2_act_rpsh();else bhCPM2_act_psh();
            } else recvx_raw_player_push_entry();
        } else recvx_raw_player_push_collision();
    }
    const int result=leave(s);if(result)s->box_prefix_failed=1;return result;
}

void recvx_actor_push_vibration(int attribute,int pattern)
{
    RecvxActorSourceState *s=recvx_actor_source_active;
    if(attribute!=0 || (pattern!=7 && pattern!=8))stop(RECVX_ACTOR_SOURCE_INVALID,"player.traversal.vibration-operand");
    if(!s->vibration_request || s->vibration_request(s->vibration_context,attribute,pattern))
        stop(RECVX_ACTOR_SOURCE_REQUIRED,"player.push.vibration-owner");
}
