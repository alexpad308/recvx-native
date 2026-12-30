#include "versions/ps2/runtime/effect_runtime.h"

#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <math.h>

/* O_WRK's reservation domain remains exactly 512 slots. The native slot
 * extent includes pointer-bearing derived views, so clear its native sizeof. */
_Static_assert(RECVX_EFFECT_INSTANCE_CAPACITY == 512, "original extra-work slot domain");
#include "effect_extra_work.inc"

int recvx_effect_set_extra_work(RecvxEffectInstancePool *pool)
{
    if (!pool) return -2;
    RecvxEffectInstance *work=source_bhSetExtraEffectWork(pool->instances);
    return work ? (int)(work-pool->instances) : -1;
}

static int effect_instance_pool_attach(RecvxEffectInstancePool *pool,
    const RecvxEffectRuntimeManifest *manifest, const RecvxEffectObjectGraph *graph)
{
    if (!manifest || !graph || !manifest->block_count ||
        manifest->block_count > RECVX_EFFECT_RUNTIME_MAX_BLOCKS ||
        manifest->block_count != graph->block_count ||
        manifest->object_count != graph->object_count)
        return RECVX_EFFECT_BAD_OBJECT;
    unsigned first = 0;
    for (unsigned b = 0; b < manifest->block_count; ++b) {
        const unsigned count = manifest->blocks[b].object_count;
        if (!count || first+count > RECVX_EFFECT_RUNTIME_MAX_OBJECTS ||
            first+count > graph->object_count || graph->roots[b] != &graph->nodes[first])
            return RECVX_EFFECT_BAD_OBJECT;
        first += count;
    }
    if (first != graph->object_count) return RECVX_EFFECT_BAD_OBJECT;
    pool->manifest = manifest;
    pool->graph = graph;
    return RECVX_EFFECT_OK;
}

int recvx_effect_instance_pool_bind(RecvxEffectInstancePool *pool,
    const RecvxEffectRuntimeManifest *manifest, const RecvxEffectObjectGraph *graph)
{
    if (!pool) return RECVX_EFFECT_BAD_ARGUMENT;
    memset(pool, 0, sizeof(*pool));
    return effect_instance_pool_attach(pool, manifest, graph);
}

int recvx_effect_instance_pool_bind_initialized(RecvxEffectInstancePool *pool,
    const RecvxEffectRuntimeManifest *manifest, const RecvxEffectObjectGraph *graph)
{
    if (!pool || pool->manifest || pool->graph || pool->actor_slot_owner ||
        pool->actor_slot_generation || pool->bg_opaque_count ||
        pool->bg_opaque_generation || pool->trs2d_count ||
        pool->trs2d_generation || pool->trs3d_count ||
        pool->trs3d_generation) return RECVX_EFFECT_BAD_ARGUMENT;
    for (unsigned i = 0; i < RECVX_EFFECT_INSTANCE_CAPACITY; ++i)
        if (pool->instances[i].flags || pool->instances[i].native_owner)
            return RECVX_EFFECT_BAD_OBJECT;
    /* Source case4 already wrote casing_cursor. Preserve the actual scalar;
     * initialization is not permission to erase a live instance owner. */
    return effect_instance_pool_attach(pool, manifest, graph);
}

static int effect_table_root(const RecvxEffectInstancePool *pool,const RecvxEffectSpawn *spawn,
    const RecvxEffectObjectNode **output)
{
    if (!pool || !pool->manifest || !pool->graph || !spawn || spawn->id >= 450u ||
        pool->manifest->block_count > RECVX_EFFECT_RUNTIME_MAX_BLOCKS ||
        pool->manifest->block_count != pool->graph->block_count) return -2;
    for (unsigned axis = 0; axis < 3; ++axis)
        if (!isfinite(spawn->position[axis]) || !isfinite(spawn->scale[axis])) return -2;
    const RecvxEffectObjectNode *root = NULL;
    for (unsigned b = 0; b < pool->manifest->block_count; ++b)
        if (pool->manifest->blocks[b].effect_index == spawn->id) {
            if (root || !pool->graph->roots[b]) return -2;
            root = pool->graph->roots[b];
        }
    /* bhInitEffect only populates flagged efm entries (0,1,7,13). Other
     * indices remain zero model work; procedural effects still allocate. */
    if (!root && (spawn->id == 0 || spawn->id == 1 || spawn->id == 7 || spawn->id == 13)) return -2;
    *output=root;
    return 0;
}

int recvx_effect_validate_table(const RecvxEffectInstancePool *pool,const RecvxEffectSpawn *spawn)
{
    const RecvxEffectObjectNode *root;
    return effect_table_root(pool,spawn,&root);
}

int recvx_effect_set_table(RecvxEffectInstancePool *pool, const RecvxEffectSpawn *spawn)
{
    const RecvxEffectObjectNode *root;
    if(effect_table_root(pool,spawn,&root))return -2;
    for (unsigned i = 0; i < RECVX_EFFECT_INSTANCE_CAPACITY; ++i) {
        RecvxEffectInstance *instance = &pool->instances[i];
        if (instance->flags & 3u) continue;
        memset(instance, 0, sizeof(*instance));
        instance->flags = spawn->flags;
        instance->id = spawn->id; instance->type = spawn->type;
        instance->model_version = (uint8_t)spawn->model_version;
        instance->floor = (int8_t)(uint8_t)spawn->floor;
        instance->texture_id = -1;
        instance->enemy_slot = UINT32_MAX;
        memcpy(instance->position, spawn->position, sizeof(instance->position));
        memcpy(instance->scale, spawn->scale, sizeof(instance->scale));
        memcpy(instance->base_scale, spawn->scale, sizeof(instance->base_scale));
        instance->angle[0] = spawn->angle_x; instance->angle[1] = spawn->angle_y;
        instance->model_root = root;
        instance->polygon_count = 4;
        for (unsigned corner = 0; corner < 4; ++corner) {
            instance->quad_position[corner][0] = (corner & 1) ? 1.0f : -1.0f;
            instance->quad_position[corner][1] = (corner & 2) ? 1.0f : -1.0f;
            instance->quad_uv[corner][0] = (corner & 1) ? 1.0f : 0;
            instance->quad_uv[corner][1] = (corner & 2) ? 1.0f : 0;
        }
        return (int)i;
    }
    return -1;
}

int recvx_effect_set_lighter(RecvxEffectInstancePool *pool, const float offset[3])
{
    if (!pool || !pool->manifest || !pool->graph || !offset) return -2;
    for (unsigned axis = 0; axis < 3; ++axis)
        if (!isfinite(offset[axis])) return -2;

    RecvxEffectSpawn spawn = {0};
    spawn.flags = 0x81u;
    spawn.id = 9u;
    spawn.type = 2u;
    for (unsigned axis = 0; axis < 3; ++axis) spawn.scale[axis] = 0.5f;
    const int slot = recvx_effect_set_table(pool, &spawn);
    if (slot < 0) return slot;
    RecvxEffectInstance *instance = &pool->instances[slot];
    instance->link_kind = 1u;
    instance->link_index = 0u;
    instance->link_node = 9u;
    memcpy(instance->link_offset, offset, sizeof(instance->link_offset));
    return slot;
}

int recvx_effect_set_cinematic_lighter(RecvxEffectInstancePool *pool,
    uint32_t object_index, const float position[3], const float offset[3])
{
    if (!position || !offset || object_index == UINT32_MAX) return -2;
    for (unsigned axis = 0; axis < 3; ++axis)
        if (!isfinite(position[axis]) || !isfinite(offset[axis])) return -2;
    RecvxEffectSpawn spawn = {0};
    spawn.flags = 0x4100081u; spawn.id = 9; spawn.type = 3;
    memcpy(spawn.position, position, sizeof(spawn.position));
    for (unsigned axis = 0; axis < 3; ++axis) spawn.scale[axis] = 0.5f;
    const int slot = recvx_effect_set_table(pool, &spawn);
    if (slot < 0) return slot;
    RecvxEffectInstance *instance = &pool->instances[slot];
    instance->link_kind = 3; instance->link_index = object_index;
    instance->link_node = 0;
    memcpy(instance->link_offset, offset, sizeof(instance->link_offset));
    return slot;
}

/* Stable refusal at the original reached operation; the direct native work
 * retains every source write preceding this point. No controller replay. */
static int screen_trs_required(RecvxEffectInstancePool *pool,
    const RecvxEffectInstance *op, const char *reason)
{
    fprintf(stderr,"Native boundary failure: boundary=effect.trs.screen caller=bhEff%u "
        "slot=%u generation=%llu owner=%u flags=0x%x type=%u mode=%u mode1=%u "
        "ct0=%d ct1=%d scale_z=%.9g queued=%u reason=%s "
        "partial_writes=retained replay=refused\n",
        (unsigned)op->id,(unsigned)(op-pool->instances),
        (unsigned long long)pool->trs3d_generation,(unsigned)op->native_owner,
        op->flags,(unsigned)op->type,(unsigned)op->mode,(unsigned)op->mode1,
        op->counters[0],op->counters[1],(double)op->scale[2],pool->trs3d_count,reason);
    return -2;
}

/* Called only where the original 110 body reached njSetAspect, after its
 * BHD_ASPECT_Y mapping was written. Never repair projection at tick end. */
static int screen_aspect(const RecvxScreenEffects *state,
    const RecvxEffectInstancePool *pool, const RecvxEffectInstance *op,
    RecvxEffectScreenAspectService service, void *context, float aspect_y)
{
    if(service && !service(context,aspect_y))return 0;
    fprintf(stderr,"Native boundary failure: boundary=effect.screen.aspect caller=bhEff110 "
        "generation=%llu slot=%u flags=0x%x type=%u mode=%u mode1=%u aspect_y=%.9g "
        "reason=NaView-service-required partial_writes=retained replay=refused\n",
        (unsigned long long)state->generation,(unsigned)(op-pool->instances),op->flags,
        (unsigned)op->type,(unsigned)op->mode,(unsigned)op->mode1,(double)aspect_y);
    return -2;
}

static float screen_sin(int angle) { return sinf((float)(angle & 65535) * 0.0000958738f); }
static float screen_cos(int angle) { return cosf((float)(angle & 65535) * 0.0000958738f); }
#pragma warning(push)
#pragma warning(disable:4244 4100)
#include "screen_effects.inc"
#pragma warning(pop)

int recvx_effect_screen_tick(RecvxScreenEffects *state, RecvxEffectInstancePool *pool,
    uint64_t generation, uint32_t *game_flags, uint32_t callback_flags,
    uint32_t effect_flags, uint32_t camera_flags,
    RecvxEffectScreenAspectService aspect_service, void *aspect_context)
{
    if(!state || !pool || !game_flags || !generation)return -2;
    if(state->generation!=generation) {
        memset(state,0,sizeof(*state));state->generation=generation;
        state->small_slot=-1;state->aspect_y=1.0f;
    }
    for(unsigned i=0;i<512;++i) {
        RecvxEffectInstance *op=&pool->instances[i];
        if(!(op->flags&1u) || (op->status_flags&0x1000000u))continue;
        if(op->id!=110u && op->id!=111u)continue;
        /* bhEff111 owns duplicate admission: case0 hides it and advances mode
         * without replacing ren_idx[0]. Do not reject before those source writes. */
        op->draw_enabled=0;
        if(op->id==110u) {
            if(source_bhEff110(op,state,pool,game_flags,callback_flags,effect_flags,camera_flags,
                    aspect_service,aspect_context))return -2;
        } else source_bhEff111(op,state,pool,game_flags,callback_flags,effect_flags,camera_flags);
    }
    return 0;
}

/* Narrow112 matrix services. Startup cmat is diag(1,-1,-1); these
 * call-local values cannot alter weather's separate matrix services. */
typedef struct {float x,y,z;} RecvxMirrorVector;
static _Thread_local float mirror_basis[9];
static void mirror_cmat(void)
{
    memset(mirror_basis,0,sizeof(mirror_basis));
    mirror_basis[0]=1.0f;mirror_basis[4]=mirror_basis[8]=-1.0f;
}
static void mirror_sincos(int angle,float *s,float *c)
{
    const unsigned bits=(unsigned)angle,index=bits&16383u;
    const float low=sinf(0.0000958738f*(float)index);
    const float high=sinf(0.0000958738f*(float)(16383u-index));
    *s=(bits&0x4000u)?high:low;*c=(bits&0x4000u)?-low:high;
    if(bits&0x8000u){*s=-*s;*c=-*c;}
}
static void mirror_rotate(const int32_t angle[3])
{
    for(int axis=2;axis>=0;--axis) {
        float s,c;mirror_sincos(angle[axis],&s,&c);
        const unsigned a=axis==0?1u:0u,b=axis==2?1u:2u;
        const float signed_s=axis==1?-s:s;
        for(unsigned row=0;row<3u;++row) {
            const float x=mirror_basis[a*3u+row],y=mirror_basis[b*3u+row];
            mirror_basis[a*3u+row]=x*c+y*signed_s;
            mirror_basis[b*3u+row]=-x*signed_s+y*c;
        }
    }
}
static void mirror_vector(const RecvxMirrorVector *v,float output[3])
{
    for(unsigned i=0;i<3u;++i)output[i]=
        (mirror_basis[i]*v->x+mirror_basis[3u+i]*v->y)+mirror_basis[6u+i]*v->z;
}
#include "effect_mirror.inc"
int recvx_effect_source_mirror(RecvxEffectInstance *instance,unsigned stage,
    RecvxMirrorPlane *plane,uint32_t *state_flags)
{
    if(!instance || instance->id!=112u || !plane || !state_flags ||
       instance->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE)return -2;
    source_bhEff112(instance,stage,plane,state_flags);return 0;
}

int recvx_effect_tick_room_animated(RecvxEffectInstancePool *pool,
    uint64_t generation, uint32_t special_flags, uint32_t effect_flags, uint32_t *random_state,
    RecvxEffectGidxService service, void *context, const RecvxEffectTextureOwner *textures,
    uint32_t *thunder,RecvxEffectBackgroundSoundService sound,void *sound_context,
    RecvxEffectParentService parent_service,void *parent_context,
    RecvxEffectScratchService scratch_service,void *scratch_context)
{
    return recvx_effect_tick_room_animated_owned(pool,generation,special_flags,effect_flags,random_state,
        service,context,textures,thunder,sound,sound_context,parent_service,parent_context,
        scratch_service,scratch_context,NULL);
}

int recvx_effect_tick_room_animated_owned(RecvxEffectInstancePool *pool,
    uint64_t generation, uint32_t special_flags, uint32_t effect_flags, uint32_t *random_state,
    RecvxEffectGidxService service, void *context, const RecvxEffectTextureOwner *textures,
    uint32_t *thunder,RecvxEffectBackgroundSoundService sound,void *sound_context,
    RecvxEffectParentService parent_service,void *parent_context,
    RecvxEffectScratchService scratch_service,void *scratch_context,const RecvxEffectMirrorOwner *mirror)
{
    if (!pool || !pool->manifest || !pool->graph) return -2;
    if (!(special_flags & 8u) && !(effect_flags & 1u)) return 0;
    if (!generation) return -2;
    /* Original active bhControlEffect clears these queues before its walk.
     * A later refusal retains accepted prefixes; frozen frames skip reset. */
    pool->bg_opaque_count=0;pool->bg_opaque_generation=generation;
    pool->trs2d_count=0;pool->trs2d_generation=generation;
    pool->trs3d_count=0;pool->trs3d_generation=generation;
    for (unsigned slot = 0; slot < RECVX_EFFECT_INSTANCE_CAPACITY; ++slot) {
        RecvxEffectInstance *instance = &pool->instances[slot];
        if (!(instance->flags & 1u) || (instance->status_flags & 0x1000000u)) continue;
        if(instance->id==9u && instance->type==1u && !instance->link_kind) {
            /* Fixed flames retain their authored world position. Linked
             * flames keep the existing post-parent update owner. */
            if(recvx_effect_room_lighter_frame(instance,NULL,0,special_flags,effect_flags))return -2;
        } else if(instance->id==112u) {
            if(instance->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE)continue;
            if(!mirror || !mirror->plane || !mirror->state_flags)
                return screen_trs_required(pool,instance,"mirror-live-system-owner");
            if(recvx_effect_source_mirror(instance,mirror->stage,mirror->plane,mirror->state_flags))return -2;
        } else if(instance->id==8u) {
            if(recvx_effect_source_flame(pool,slot,parent_service,parent_context))return -2;
        } else if(instance->id==145u || instance->id==146u) {
            if (instance->native_owner != RECVX_EFFECT_NATIVE_OWNER_NONE) continue;
            if (recvx_effect_source_eye(pool,slot,parent_service,parent_context)) return -2;
        } else if(instance->id==105u) {
            if(instance->native_owner!=RECVX_EFFECT_NATIVE_OWNER_NONE)continue;
            if(instance->flags&0x80u)return screen_trs_required(pool,instance,"thunder-linked-prefix-owner");
            if(recvx_effect_source_thunder(pool,slot,random_state,thunder,sound,sound_context))return -2;
        } else if (instance->id == 26u) {
            if (recvx_effect_source_gas(pool,slot,random_state,service,context)) return -2;
        } else if (instance->id == 20u) {
            if (recvx_effect_source_2d(pool, slot, service, context)) return -2;
        } else if (instance->id >= 93u && instance->id <= 99u) {
            if (recvx_effect_source_bg(pool, slot)) return -2;
        } else if (instance->id == 210u || instance->id == 211u ||
            instance->id == 212u || instance->id == 213u || instance->id == 235u) {
            /* These original controllers need no screen render-target owner.
             * Their authoritative NONE work shares the source slot walk. */
            if (instance->native_owner != RECVX_EFFECT_NATIVE_OWNER_NONE) continue;
            if (instance->flags & 0x80u)
                return screen_trs_required(pool,instance,"linked-prepass-owner");
            if (pool->trs3d_count > RECVX_EFFECT_INSTANCE_CAPACITY)
                return screen_trs_required(pool,instance,"queue-capacity-owner");
            const int result=instance->id==210u ? source_bhEff210(instance,pool) :
                instance->id==211u ? source_bhEff211(instance,pool) :
                instance->id==212u ? source_bhEff212(instance,pool) :
                instance->id==213u ? source_bhEff213(instance,pool) :
                source_bhEff235(instance,pool);
            if (result) return result;
        } else if (instance->id == 10u || instance->id == 103u || instance->id == 119u ||
            instance->id == 222u || instance->id == 223u) {
            if (instance->native_owner != RECVX_EFFECT_NATIVE_OWNER_NONE) continue;
            if (recvx_effect_source_particle(pool,slot,random_state,scratch_service,scratch_context)) return -2;
        } else if (instance->id == 201u || instance->id == 218u ||
            instance->id == 154u || instance->id == 155u ||
            instance->id == 162u || instance->id == 163u || instance->id == 176u ||
            instance->id == 177u || instance->id == 178u ||
            instance->id == 179u || instance->id == 180u ||
            instance->id == 181u || instance->id == 182u ||
            instance->id == 187u || instance->id == 188u ||
            instance->id == 231u || instance->id == 232u ||
            instance->id == 233u || instance->id == 234u) {
            /* Actor/fire projections keep their authoritative source caller.
             * Ordinary NONE emitters/children share this ascending slot walk;
             * a child runs this tick only when its allocated slot follows. */
            if (instance->native_owner != RECVX_EFFECT_NATIVE_OWNER_NONE) continue;
            if (recvx_effect_source_smoke(pool, slot, random_state, textures,parent_service,parent_context)) return -2;
        }
    }
    return 0;
}

int recvx_effect_tick_footsteps(RecvxEffectInstancePool *pool)
{
    static const uint8_t animation_counts[6] = {9, 10, 10, 5, 10, 8};
    if (!pool || !pool->manifest || !pool->graph) return -2;
    for (unsigned slot = 0; slot < RECVX_EFFECT_INSTANCE_CAPACITY; ++slot) {
        RecvxEffectInstance *instance = &pool->instances[slot];
        if (!(instance->flags & 1u) || (instance->status_flags & 0x1000000u) ||
            instance->native_owner != RECVX_EFFECT_NATIVE_OWNER_FOOTSTEP) continue;
        if (instance->id == 108u) {
            /* bhEff108 is a short-lived floor imprint. Native rendering does
             * not yet expose its water-height field, so retain the source
             * owner boundary with a bounded handler lifetime. */
            if (instance->animation_index >= 12u) {
                instance->flags = 0;
            } else {
                ++instance->animation_index;
                instance->mode = 1u;
            }
        } else if (instance->id == 11u) {
            const unsigned type = instance->type < 6u ? instance->type : 5u;
            if (instance->animation_index >= animation_counts[type]) {
                instance->flags = 0;
            } else {
                ++instance->animation_index;
                instance->mode = 1u;
            }
        }
    }
    return 0;
}

#include "effect_lighter.inc"

static int update_lighter(RecvxEffectInstance *instance, uint16_t type,
    uint32_t system_status,
    uint32_t player_flags, uint32_t player_status, uint32_t player_model_flags,
    uint32_t point_flags)
{
    if (!instance || instance->id != 9u || instance->type != type ||
        instance->mode > 1u || instance->animation_index > 8u) return -2;
    if (!(instance->flags & 3u)) return 0;
    instance->draw_enabled=0;
    source_bhEff009(instance,system_status,player_flags,player_status,
        player_model_flags,point_flags);
    instance->color=instance->quad_color[0];
    return 0;
}

int recvx_effect_update_lighter(RecvxEffectInstance *instance,
    uint32_t player_flags, uint32_t player_status, uint32_t player_model_flags,
    uint32_t point_flags)
{
    return update_lighter(instance, 2u, 0, player_flags, player_status,
        player_model_flags, point_flags);
}

int recvx_effect_cinematic_lighter_tick(RecvxEffectInstance *instance,
    uint32_t special_flags, uint32_t effect_flags, uint32_t system_status)
{
    if (!instance) return -2;
    if (!(special_flags & 8u) && !(effect_flags & 1u)) return 0;
    return update_lighter(instance, 3u, system_status, 0, 0, 0, 0);
}

int recvx_effect_lighter_frame(RecvxEffectInstance *instance, const float node_matrix[16],
    uint32_t player_flags, uint32_t player_status, uint32_t player_model_flags,
    uint32_t point_flags)
{
    if (!instance || instance->link_kind != 1u || instance->link_index != 0u ||
        instance->link_node != 9u) return -2;
    RecvxEffectInstance staged = *instance;
    if ((staged.flags & 1u) && !(staged.status_flags & 0x1000000u)) {
        if (player_flags & 1u) {
            if (!node_matrix) return -2;
            for (unsigned i = 0; i < 16; ++i)
                if (!isfinite(node_matrix[i])) return -2;
            for (unsigned axis = 0; axis < 3; ++axis) {
                if (!isfinite(staged.link_offset[axis])) return -2;
                staged.position[axis] = staged.link_offset[0] * node_matrix[axis] +
                    staged.link_offset[1] * node_matrix[4 + axis] +
                    staged.link_offset[2] * node_matrix[8 + axis] + node_matrix[12 + axis];
                if (!isfinite(staged.position[axis])) return -2;
            }
        }
        if (recvx_effect_update_lighter(&staged, player_flags, player_status,
                player_model_flags, point_flags)) return -2;
    } else staged.draw_enabled = 0;
    *instance = staged;
    return 0;
}

int recvx_effect_room_lighter_frame(RecvxEffectInstance *instance,
    const float node_matrix[16], uint32_t parent_flags, uint32_t special_flags,
    uint32_t effect_flags)
{
    if (!instance) return -2;
    if (!(special_flags & 8u) && !(effect_flags & 1u)) return 0;
    if (instance->id != 9u || instance->type != 1u ||
        (instance->link_kind != 0u && instance->link_kind != 3u) ||
        (!instance->link_kind && (instance->flags & 0x80u))) return -2;
    RecvxEffectInstance staged = *instance;
    staged.draw_enabled = 0;
    if ((staged.flags & 1u) && !(staged.status_flags & 0x1000000u)) {
        if ((staged.flags & 0x80u) && (parent_flags & 1u)) {
            if (!node_matrix) return -2;
            for (unsigned i = 0; i < 16; ++i)
                if (!isfinite(node_matrix[i])) return -2;
            for (unsigned axis = 0; axis < 3; ++axis) {
                if (!isfinite(staged.link_offset[axis])) return -2;
                staged.position[axis] = staged.link_offset[0]*node_matrix[axis] +
                    staged.link_offset[1]*node_matrix[4+axis] +
                    staged.link_offset[2]*node_matrix[8+axis] + node_matrix[12+axis];
                if (!isfinite(staged.position[axis])) return -2;
            }
        }
        if (update_lighter(&staged, 1u, 0, 0, 0, 0, 0)) return -2;
    }
    *instance = staged;
    return 0;
}

int recvx_effect_cinematic_lighter_frame(RecvxEffectInstance *instance,
    const float node_matrix[16], uint32_t parent_flags, uint32_t special_flags,
    uint32_t effect_flags, uint32_t system_status)
{
    if (!instance) return -2;
    if (!(special_flags & 8u) && !(effect_flags & 1u)) return 0;
    if (instance->link_kind != 3u || instance->link_index == UINT32_MAX ||
        instance->link_node != 0u || instance->id != 9u || instance->type != 3u)
        return -2;
    RecvxEffectInstance staged = *instance;
    staged.draw_enabled = 0;
    if ((staged.flags & 1u) && !(staged.status_flags & 0x1000000u)) {
        if ((staged.flags & 0x80u) && (parent_flags & 1u)) {
            if (!node_matrix) return -2;
            for (unsigned i = 0; i < 16; ++i)
                if (!isfinite(node_matrix[i])) return -2;
            for (unsigned axis = 0; axis < 3; ++axis) {
                if (!isfinite(staged.link_offset[axis])) return -2;
                staged.position[axis] = staged.link_offset[0]*node_matrix[axis] +
                    staged.link_offset[1]*node_matrix[4+axis] +
                    staged.link_offset[2]*node_matrix[8+axis] + node_matrix[12+axis];
                if (!isfinite(staged.position[axis])) return -2;
            }
        }
        if (recvx_effect_cinematic_lighter_tick(&staged, special_flags,
                effect_flags, system_status)) return -2;
    }
    *instance = staged;
    return 0;
}

int recvx_effect_lighter_tick(RecvxEffectInstance *instance, const float node_matrix[16],
    uint32_t special_flags, uint32_t effect_flags, uint32_t player_flags,
    uint32_t player_status, uint32_t player_model_flags, uint32_t point_flags)
{
    if (!instance) return -2;
    if (!(special_flags & 8u) && !(effect_flags & 1u)) return 0;
    return recvx_effect_lighter_frame(instance, node_matrix, player_flags,
        player_status, player_model_flags, point_flags);
}

typedef struct RecvxEffectInfo
{
    uint8_t flagged;
    uint8_t animation_count;
} RecvxEffectInfo;

/* Matches the 20 entries before the sentinel in pinned effect.c:ef_info. */
static const RecvxEffectInfo effect_info[] = {
    {1, 9}, {1, 0}, {0, 2}, {0, 4}, {0, 4}, {0, 4}, {0, 2},
    {1, 0}, {0, 1}, {0, 2}, {0, 3}, {0, 5}, {0, 0}, {1, 0},
    {0, 0}, {0, 0}, {0, 0}, {0, 2}, {0, 1}, {0, 1},
};

static uint32_t read_u32(const unsigned char *data)
{
    return (uint32_t)data[0] | ((uint32_t)data[1] << 8) | ((uint32_t)data[2] << 16) |
           ((uint32_t)data[3] << 24);
}

static uint16_t read_u16(const unsigned char *data)
{
    return (uint16_t)data[0] | (uint16_t)((uint16_t)data[1] << 8);
}

static float read_f32(const unsigned char *data)
{
    uint32_t bits = read_u32(data);
    float value;
    memcpy(&value, &bits, sizeof(value));
    return value;
}

uint32_t recvx_effect_texture_identity(uint32_t global_index, uint8_t bank)
{
    return (global_index & 0x03FFFFFFu) | ((uint32_t)(bank & 0x3Fu) << 26);
}

static uint32_t read_word(const unsigned char *data)
{
    return read_u32(data);
}

static int palette_destination_ok(uint16_t bank, uint16_t offset, uint16_t words)
{
    /* The upstream page base contributes (bank / 64) * 1024 words.
     * Together with the low six bits this is bank * 16, not (bank & 63) * 16. */
    uint32_t destination = (uint32_t)bank * 16u + offset;
    return destination <= RECVX_EFFECT_RUNTIME_PALETTE_WORDS &&
           words <= RECVX_EFFECT_RUNTIME_PALETTE_WORDS - destination;
}

static void stage_clut4(uint32_t *destination, const unsigned char *source)
{
    for (unsigned i = 0; i < 8; ++i)
        destination[i] = read_word(source + i * 4u);
    for (unsigned i = 8; i < 16; ++i)
        destination[i] = read_word(source + (i + 8u) * 4u);
}

static void stage_clut8(uint32_t *destination, const unsigned char *source)
{
    for (unsigned loop = 0; loop < 8; ++loop)
    {
        for (unsigned i = 0; i < 8; ++i)
            destination[i] = read_word(source + i * 4u);
        for (unsigned i = 8; i < 16; ++i)
            destination[i] = read_word(source + (i + 8u) * 4u);
        for (unsigned i = 16; i < 24; ++i)
            destination[i] = read_word(source + (i - 8u) * 4u);
        for (unsigned i = 24; i < 32; ++i)
            destination[i] = read_word(source + i * 4u);
        destination += 32;
        source += 32u * 4u;
    }
}

static int align32(size_t value, size_t *aligned)
{
    if (value > SIZE_MAX - 31u)
        return 0;
    *aligned = (value + 31u) & ~(size_t)31u;
    return 1;
}

static int append_model(const RecvxMldBlockView *view, unsigned block_index,
                        unsigned object_index, RecvxEffectRuntimeManifest *manifest)
{
    RecvxMldObjectView object;
    RecvxCnkModelView model;
    RecvxEffectRuntimeModel *dst;
    if (manifest->model_count >= RECVX_EFFECT_RUNTIME_MAX_MODELS ||
        recvx_effect_mld_object(view, object_index, &object) != RECVX_EFFECT_OK ||
        recvx_effect_mld_model(view, &object, &model) != RECVX_EFFECT_OK)
        return 0;
    dst = &manifest->models[manifest->model_count++];
    dst->block_index = (uint16_t)block_index;
    dst->object_index = (uint16_t)object_index;
    dst->vlist_offset = model.vlist_offset;
    dst->plist_offset = model.plist_offset;
    dst->center_x = model.center_x;
    dst->center_y = model.center_y;
    dst->center_z = model.center_z;
    dst->radius = model.radius;
    dst->relative_data = model.relative_data;
    return 1;
}

static uint16_t object_index_for_offset(const RecvxMldBlockView *view, uint32_t offset)
{
    uint32_t relative;
    if (offset == UINT32_MAX || view->object_offset == UINT32_MAX ||
        offset < view->object_offset)
        return UINT16_MAX;
    relative = offset - view->object_offset;
    if (relative % 0x34u != 0 || relative / 0x34u >= view->object_count)
        return UINT16_MAX;
    return (uint16_t)(relative / 0x34u);
}

static uint8_t cnk_handler(uint8_t opcode)
{
    if (opcode == 0xFFu)
        return RECVX_CNK_TERMINATOR;
    if (opcode == 0x08u)
        return RECVX_CNK_TEXTURE_ID;
    if (opcode == 0x13u)
        return RECVX_CNK_MATERIAL;
    if (opcode == 0x29u || opcode == 0x33u)
        return RECVX_CNK_VERTEX;
    if (opcode == 0x22u)
        /* Generic dispatch skips this opcode. The modifier draw route calls
         * njCnkCvVMod directly; its three-float payload is decoded below. */
        return RECVX_CNK_DEFAULT_LONG;
    if (opcode >= 0x38u && opcode <= 0x3Au)
        return RECVX_CNK_POLYGON;
    if (opcode >= 0x40u && opcode <= 0x42u)
        return RECVX_CNK_STRIP;
    return RECVX_CNK_OTHER;
}

static int append_cnk_stream(const unsigned char *block_data, size_t block_size,
                             uint32_t resource_base, uint16_t model_index,
                             uint8_t stream, uint32_t stream_offset,
                             RecvxEffectRuntimeModel *model,
                             RecvxEffectRuntimeManifest *manifest)
{
    size_t cursor = 0x10u + stream_offset;
    uint16_t first;
    uint16_t count = 0;
    if (stream_offset == UINT32_MAX || cursor >= block_size)
        return RECVX_EFFECT_BAD_CHUNK;
    first = manifest->cnk_command_count;
    for (;;)
    {
        RecvxCnkChunkView chunk;
        size_t next;
        RecvxEffectCnkCommand *command;
        if (manifest->cnk_command_count >= RECVX_EFFECT_RUNTIME_MAX_CNK_COMMANDS ||
            recvx_effect_walk_cnk(block_data, block_size, cursor, &chunk, &next) !=
                RECVX_EFFECT_OK || chunk.step_bytes > UINT16_MAX ||
            chunk.offset > UINT32_MAX - resource_base)
            return RECVX_EFFECT_BAD_CHUNK;
        command = &manifest->cnk_commands[manifest->cnk_command_count++];
        command->resource_offset = resource_base + (uint32_t)chunk.offset;
        command->model_index = model_index;
        command->size_units = chunk.size_units;
        command->step_bytes = (uint16_t)chunk.step_bytes;
        command->stream = stream;
        command->opcode = chunk.opcode;
        command->handler = cnk_handler(chunk.opcode);
        command->head_bits = chunk.head_bits;
        command->value0 = 0;
        command->value1 = 0;
        command->diffuse_bgra = command->ambient_bgra = 0;
        if (chunk.opcode == 0x13u) {
            if (chunk.step_bytes < 12u) return RECVX_EFFECT_BAD_CHUNK;
            command->diffuse_bgra = read_u32(block_data + chunk.offset + 4u);
            command->ambient_bgra = read_u32(block_data + chunk.offset + 8u);
        }
        if (chunk.opcode == 0x08u)
            command->value0 = chunk.size_units & 0x0FFFu;
        else if (chunk.opcode == 0x22u || chunk.opcode == 0x29u || chunk.opcode == 0x33u)
        {
            if (chunk.step_bytes < 8u)
                return RECVX_EFFECT_BAD_CHUNK;
            command->value0 = read_u16(block_data + chunk.offset + 4u);
            command->value1 = read_u16(block_data + chunk.offset + 6u);
        }
        else if ((chunk.opcode >= 0x38u && chunk.opcode <= 0x3Au) ||
                 (chunk.opcode >= 0x40u && chunk.opcode <= 0x42u))
        {
            if (chunk.step_bytes < 6u)
                return RECVX_EFFECT_BAD_CHUNK;
            uint16_t packed = read_u16(block_data + chunk.offset + 4u);
            command->value0 = packed >> 14;
            command->value1 = packed & 0x3FFFu;
        }
        ++count;
        if (chunk.terminator)
            break;
        if (next <= cursor)
            return RECVX_EFFECT_BAD_CHUNK;
        cursor = next;
    }
    if (stream == 0)
    {
        model->vlist_command_first = first;
        model->vlist_command_count = count;
    }
    else
    {
        model->plist_command_first = first;
        model->plist_command_count = count;
    }
    return RECVX_EFFECT_OK;
}

int recvx_effect_build_cnk_view(const unsigned char *data, size_t size,
                                RecvxEffectRuntimeManifest *manifest)
{
    if (!data || !manifest || manifest->cnk_command_count != 0 ||
        manifest->cnk_vertex_count != 0 || manifest->cnk_triangle_count != 0 ||
        manifest->cnk_strip_count != 0 || manifest->cnk_strip_corner_count != 0 ||
        manifest->model_count > RECVX_EFFECT_RUNTIME_MAX_MODELS ||
        manifest->block_count > RECVX_EFFECT_RUNTIME_MAX_BLOCKS)
        return !data || !manifest ? RECVX_EFFECT_BAD_ARGUMENT : RECVX_EFFECT_BAD_CHUNK;
    for (uint16_t i = 0; i < manifest->model_count; ++i)
    {
        RecvxEffectRuntimeModel *model = &manifest->models[i];
        const RecvxEffectRuntimeBlock *block;
        if (model->block_index >= manifest->block_count)
            return RECVX_EFFECT_BAD_OBJECT;
        block = &manifest->blocks[model->block_index];
        if (block->resource_offset > size || block->size > size - block->resource_offset ||
            append_cnk_stream(data + block->resource_offset, block->size,
                              block->resource_offset, i, 0, model->vlist_offset,
                              model, manifest) != RECVX_EFFECT_OK ||
            append_cnk_stream(data + block->resource_offset, block->size,
                              block->resource_offset, i, 1, model->plist_offset,
                              model, manifest) != RECVX_EFFECT_OK)
            return RECVX_EFFECT_BAD_CHUNK;
    }
    for (uint16_t i = 0; i < manifest->model_count; ++i)
    {
        RecvxEffectRuntimeModel *model = &manifest->models[i];
        uint16_t first_vertex = manifest->cnk_vertex_count;
        uint16_t first_triangle = manifest->cnk_triangle_count;
        for (uint16_t c = model->vlist_command_first;
             c < model->vlist_command_first + model->vlist_command_count; ++c)
        {
            const RecvxEffectCnkCommand *command = &manifest->cnk_commands[c];
            unsigned components;
            if (command->opcode != 0x29u && command->opcode != 0x22u)
                continue;
            components = command->opcode == 0x29u ? 6u : 3u;
            if (command->value1 > RECVX_EFFECT_RUNTIME_MAX_CNK_VERTICES -
                    manifest->cnk_vertex_count ||
                (unsigned)command->value0 + command->value1 > 65536u ||
                command->step_bytes != 8u + (size_t)command->value1 * components * 4u)
                return RECVX_EFFECT_BAD_CHUNK;
            for (uint16_t v = 0; v < command->value1; ++v)
            {
                RecvxEffectCnkVertex *vertex =
                    &manifest->cnk_vertices[manifest->cnk_vertex_count++];
                const unsigned char *raw = data + command->resource_offset + 8u +
                    (size_t)v * components * sizeof(float);
                vertex->model_index = i;
                vertex->source_command = c;
                vertex->vertex_index = (uint16_t)(command->value0 + v);
                vertex->format = command->opcode == 0x29u ? 0x29u : 0x22u;
                vertex->reserved = 0;
                vertex->x = read_f32(raw);
                vertex->y = read_f32(raw + 4u);
                vertex->z = read_f32(raw + 8u);
                vertex->nx = components == 6u ? read_f32(raw + 12u) : 0.0f;
                vertex->ny = components == 6u ? read_f32(raw + 16u) : 0.0f;
                vertex->nz = components == 6u ? read_f32(raw + 20u) : 0.0f;
            }
        }
        for (uint16_t c = model->plist_command_first;
             c < model->plist_command_first + model->plist_command_count; ++c)
        {
            const RecvxEffectCnkCommand *command = &manifest->cnk_commands[c];
            if (command->opcode != 0x38u)
                continue;
            if (command->value1 > RECVX_EFFECT_RUNTIME_MAX_CNK_TRIANGLES -
                    manifest->cnk_triangle_count ||
                (size_t)command->value1 * (3u + command->value0) * 2u >
                    command->step_bytes - 6u)
                return RECVX_EFFECT_BAD_CHUNK;
            for (uint16_t p = 0; p < command->value1; ++p)
            {
                RecvxEffectCnkTriangle *triangle =
                    &manifest->cnk_triangles[manifest->cnk_triangle_count++];
                const unsigned char *raw = data + command->resource_offset + 6u +
                    (size_t)p * (3u + command->value0) * 2u;
                triangle->model_index = i;
                triangle->source_command = c;
                triangle->primitive_index = p;
                triangle->stride = command->value0;
                triangle->v0 = read_u16(raw);
                triangle->v1 = read_u16(raw + 2u);
                triangle->v2 = read_u16(raw + 4u);
                for (unsigned corner = 0; corner < 3; ++corner)
                {
                    uint16_t index = read_u16(raw + corner * 2u);
                    int found = 0;
                    for (uint16_t v = first_vertex; v < manifest->cnk_vertex_count; ++v)
                        if (manifest->cnk_vertices[v].vertex_index == index)
                            found = 1;
                    if (!found)
                        return RECVX_EFFECT_BAD_CHUNK;
                }
            }
        }
        {
            uint16_t first_strip = manifest->cnk_strip_count;
            uint16_t first_corner = manifest->cnk_strip_corner_count;
            for (uint16_t c = model->plist_command_first;
                 c < model->plist_command_first + model->plist_command_count; ++c)
            {
                const RecvxEffectCnkCommand *command = &manifest->cnk_commands[c];
                size_t cursor;
                size_t end;
                uint16_t strip_count;
                if (command->opcode != 0x42u)
                    continue;
                if (command->step_bytes < 6u ||
                    command->value1 > RECVX_EFFECT_RUNTIME_MAX_CNK_STRIPS -
                        manifest->cnk_strip_count)
                    return RECVX_EFFECT_BAD_CHUNK;
                strip_count = command->value1;
                cursor = (size_t)command->resource_offset + 6u;
                end = (size_t)command->resource_offset + command->step_bytes;
                for (uint16_t strip = 0; strip < strip_count; ++strip)
                {
                    uint16_t raw_count;
                    int16_t signed_count;
                    RecvxEffectCnkStrip *dst;
                    if (cursor > end || end - cursor < 2u)
                        return RECVX_EFFECT_BAD_CHUNK;
                    raw_count = read_u16(data + cursor);
                    signed_count = (int16_t)(raw_count < 0x8000u ? (int)raw_count :
                                            (int)raw_count - 65536);
                    cursor += 2u;
                    if (signed_count == INT16_MIN ||
                        (signed_count < 0 ? -signed_count : signed_count) >
                            RECVX_EFFECT_RUNTIME_MAX_CNK_STRIP_CORNERS -
                                manifest->cnk_strip_corner_count)
                        return RECVX_EFFECT_BAD_CHUNK;
                    dst = &manifest->cnk_strips[manifest->cnk_strip_count++];
                    dst->model_index = i;
                    dst->source_command = c;
                    dst->strip_index = strip;
                    dst->corner_count = signed_count;
                    dst->corner_first = manifest->cnk_strip_corner_count;
                    dst->reserved = 0;
                    for (uint16_t corner = 0; corner <
                         (uint16_t)(signed_count < 0 ? -signed_count : signed_count);
                         ++corner)
                    {
                        RecvxEffectCnkStripCorner *corner_dst;
                        int found = 0;
                        if (cursor > end || end - cursor < 6u)
                            return RECVX_EFFECT_BAD_CHUNK;
                        corner_dst = &manifest->cnk_strip_corners[
                            manifest->cnk_strip_corner_count++];
                        corner_dst->model_index = i;
                        corner_dst->source_command = c;
                        corner_dst->strip_index = strip;
                        corner_dst->corner_index = corner;
                        corner_dst->vertex_index = read_u16(data + cursor);
                        corner_dst->u = read_u16(data + cursor + 2u);
                        corner_dst->v = read_u16(data + cursor + 4u);
                        for (uint16_t v = first_vertex; v < manifest->cnk_vertex_count; ++v)
                            if (manifest->cnk_vertices[v].vertex_index == corner_dst->vertex_index)
                                found = 1;
                        if (!found)
                            return RECVX_EFFECT_BAD_CHUNK;
                        cursor += 6u;
                    }
                }
                /* Some disk chunks include one alignment short after the
                 * consumed payload. Keep it out of the corner stream. */
                if (cursor > end || end - cursor > 2u)
                    return RECVX_EFFECT_BAD_CHUNK;
            }
            model->strip_first = first_strip;
            model->strip_count = manifest->cnk_strip_count - first_strip;
            model->strip_corner_first = first_corner;
            model->strip_corner_count = manifest->cnk_strip_corner_count - first_corner;
        }
        model->vertex_first = first_vertex;
        model->vertex_count = manifest->cnk_vertex_count - first_vertex;
        model->triangle_first = first_triangle;
        model->triangle_count = manifest->cnk_triangle_count - first_triangle;
    }
    return RECVX_EFFECT_OK;
}

int recvx_effect_build_runtime_manifest(const unsigned char *data, size_t size,
                                        RecvxEffectRuntimeManifest *manifest)
{
    size_t cursor;
    size_t texture_start;
    uint16_t animation_cursor = 0;

    if (!data || !manifest || size < 4)
        return RECVX_EFFECT_BAD_ARGUMENT;
    memset(manifest, 0, sizeof(*manifest));
    manifest->resource_size = size;

    /* bhInitEffect reads a size word, then consumes only flagged MLD blocks.
     * Reproduce that cursor contract without constructing ML_WORK pointers. */
    cursor = 4;
    if (cursor > size)
        return RECVX_EFFECT_TRUNCATED;
    for (size_t effect = 0; effect < sizeof(effect_info) / sizeof(effect_info[0]); ++effect)
    {
        uint32_t block_size;
        manifest->effect_texture_first[effect] = animation_cursor;
        animation_cursor += effect_info[effect].animation_count;
        if (!effect_info[effect].flagged)
            continue;
        if (cursor < 4 || size - cursor < 16)
        {
            fprintf(stderr, "runtime block header truncated effect=%zu cursor=0x%zX size=0x%zX\n", effect, cursor, size);
            return RECVX_EFFECT_TRUNCATED;
        }
        block_size = read_u32(data + cursor - 4);
        if (block_size < 16 || block_size > size - cursor)
            return RECVX_EFFECT_BAD_OFFSET;
        if (manifest->block_count >= RECVX_EFFECT_RUNTIME_MAX_BLOCKS)
            return RECVX_EFFECT_BAD_OBJECT;
        {
            RecvxMldBlockView view;
            RecvxEffectRuntimeBlock *block =
                &manifest->blocks[manifest->block_count];
            if (recvx_effect_parse_mld(data + cursor, block_size, &view) != RECVX_EFFECT_OK)
                return RECVX_EFFECT_BAD_HEADER;
            block->resource_offset = (uint32_t)cursor;
            block->size = block_size;
            block->object_count = view.object_count;
            block->texture_offset = view.texture_offset;
            block->object_offset = view.object_offset;
            block->first_model = manifest->model_count;
            block->effect_index = (uint16_t)effect;
            for (uint32_t object = 0; object < view.object_count; ++object)
            {
                RecvxMldObjectView raw;
                RecvxEffectRuntimeObject *runtime_object;
                uint16_t model_index;
                if (manifest->object_count >= RECVX_EFFECT_RUNTIME_MAX_OBJECTS ||
                    recvx_effect_mld_object(&view, object, &raw) != RECVX_EFFECT_OK)
                    return RECVX_EFFECT_BAD_OBJECT;
                model_index = manifest->model_count;
                if (!append_model(&view, manifest->block_count, object, manifest))
                    return RECVX_EFFECT_BAD_OBJECT;
                runtime_object = &manifest->objects[manifest->object_count++];
                runtime_object->block_index = (uint16_t)manifest->block_count;
                runtime_object->object_index = (uint16_t)object;
                runtime_object->eval_flags = raw.eval_flags;
                runtime_object->model_index = model_index;
                runtime_object->child_offset = raw.child_offset;
                runtime_object->sibling_offset = raw.sibling_offset;
                runtime_object->child_index = object_index_for_offset(&view, raw.child_offset);
                runtime_object->sibling_index = object_index_for_offset(&view, raw.sibling_offset);
                runtime_object->reserved = 0;
                {
                    const unsigned char *transform = view.data + 16u +
                        view.object_offset + object * 52u + 8u;
                    for (unsigned axis = 0; axis < 3; ++axis)
                    {
                        uint32_t pos = read_u32(transform + axis * 4u);
                        uint32_t angle = read_u32(transform + 12u + axis * 4u);
                        uint32_t scale = read_u32(transform + 24u + axis * 4u);
                        memcpy(&runtime_object->position[axis], &pos, 4);
                        memcpy(&runtime_object->angle[axis], &angle, 4);
                        memcpy(&runtime_object->scale[axis], &scale, 4);
                    }
                }
                if ((raw.child_offset != UINT32_MAX && runtime_object->child_index == UINT16_MAX) ||
                    (raw.sibling_offset != UINT32_MAX && runtime_object->sibling_index == UINT16_MAX))
                    return RECVX_EFFECT_BAD_OBJECT;
            }
            ++manifest->block_count;
        }
        cursor += block_size;
        if (cursor > size || size - cursor < 4)
        {
            fprintf(stderr, "runtime next size truncated effect=%zu cursor=0x%zX size=0x%zX\n", effect, cursor, size);
            return RECVX_EFFECT_TRUNCATED;
        }
        block_size = read_u32(data + cursor);
        (void)block_size;
        cursor += 4;
    }
    if (!align32(cursor, &texture_start) || texture_start > size)
        return RECVX_EFFECT_BAD_OFFSET;
    manifest->texture_stream_offset = texture_start;

    int result = recvx_effect_append_texture_stream(data, size, texture_start, manifest);
    if (result) return result;
    return recvx_effect_build_cnk_view(data, size, manifest);
}

static int texture_is_indexed_non_vq(const RecvxEffectRuntimeTexture *texture);

/* Fixed-width TIM2 bytes only: native ADMIN links live in RegistrySurface.
 * PS2 TIM2_PICTUREHEADER_EX is0xD0, including its24 raw ADMIN bytes. */
typedef struct TextureAlphaHeader_DISK {
    unsigned char FileId[4], FormatVersion, FormatId;
    uint16_t Pictures;
    uint32_t Gindex;
    unsigned char OrgColorType, OrgTexType;
    uint16_t ClutChange;
    uint32_t PalNum, PalData[27], TotalSize, ClutSize, ImageSize;
    uint16_t HeaderSize, ClutColors;
    unsigned char PictFormat, MipMapTextures, ClutType, ImageType;
    uint16_t ImageWidth, ImageHeight;
    uint64_t GsTex0, GsTex1;
    uint32_t GsRegs, GsTexClut;
    unsigned char admin_raw[24];
    uint32_t TpFlag, ClampFlag;
} TextureAlphaHeader_DISK;
_Static_assert(sizeof(TextureAlphaHeader_DISK)==0xD0,"PS2 alpha header extent");
_Static_assert(offsetof(TextureAlphaHeader_DISK,ClutChange)==0xE,"PS2 alpha credential");
_Static_assert(offsetof(TextureAlphaHeader_DISK,TotalSize)==0x80,"PS2 picture header");
_Static_assert(offsetof(TextureAlphaHeader_DISK,ClampFlag)==0xCC,"PS2 clamp operand");
static int source_Ps2CheckTextureAlpha(unsigned char *pp);
static int texture_alpha_linear_pixels(unsigned char *pp);
typedef struct TextureAlphaPrepared {
    unsigned char *data;
    size_t size;
    RecvxEffectRuntimeTexture texture;
    unsigned attempted, failed; /* ClutChange alone cannot certify a refused tail. */
    struct TextureAlphaPrepared *next;
} TextureAlphaPrepared;
static TextureAlphaPrepared *texture_alpha_prepare(const unsigned char *data,size_t size,
    const RecvxEffectRuntimeTexture *texture);
static void texture_alpha_destroy(TextureAlphaPrepared *prepared);

/* The parser reaches this seam after source bank allocation and before the
 * corresponding texture registration. All destinations are the real palbuf. */
static int effect_source_palette_write(const unsigned char *data, size_t size,
    const RecvxEffectRuntimeTexture *texture, size_t palette_index,
    const RecvxEffectRuntimePalette *palette, RecvxEffectPaletteOwner *owner)
{
    const unsigned word_count = texture->image_type == 4u ? 16u : 256u;
    const size_t stride = texture->image_type == 4u ? 128u : 1024u;
    const size_t source_offset = (size_t)texture->clut_offset + palette_index * stride;
    if (!palette_destination_ok(palette->resolved_bank, palette->offset, (uint16_t)word_count) ||
        source_offset > size || stride > size - source_offset ||
        palette_index >= texture->clut_size / stride || texture->payload_offset > size ||
        size - texture->payload_offset < 16u)
        return RECVX_EFFECT_BAD_CHUNK;
    uint32_t colors[256];
    if (word_count == 16u) stage_clut4(colors, data + source_offset);
    else stage_clut8(colors, data + source_offset);
    const uint32_t destination = (uint32_t)palette->resolved_bank * 16u + palette->offset;
    for (unsigned i = 0; i < word_count; ++i) {
        owner->words[destination + i] = colors[i];
        owner->known[destination + i] = 1;
    }
    return RECVX_EFFECT_OK;
}

#include "room_effect_palette_cursor.inc"

/* Native storage for source TEXMEMLIST control. No disk-pointer overlays. */
typedef struct RegistrySurface RegistrySurface;
typedef struct RegistryInput {
    const unsigned char *data;
    size_t size;
    const RecvxEffectRuntimeTexture *texture;
} RegistryInput;
typedef struct RegistrySurfaceView {
    uint32_t Type, BitDepth, PixelFormat, nWidth, nHeight, TextureSize, fSurfaceFlags;
    RegistrySurface *pSurface;
    void *pVirtual, *pPhysical;
} RegistrySurfaceView;
typedef struct RegistryInfo { const void *texaddr; RegistrySurfaceView texsurface; } RegistryInfo;
typedef struct RegistryEntry {
    uint32_t globalIndex, bank;
    uint16_t count;
    uint32_t tspparambuffer, texparambuffer, texaddr, dummy;
    RegistryInfo texinfo;
} RegistryEntry;
typedef struct RegistryName { void *filename; uint32_t attr; uintptr_t texaddr; } RegistryName;
/* A model owns its own TEXNAME array; it must not consume SYS ef_tex[450].
 * Keep this sidecar storage stable until the registry retires: an aliased
 * source entry can copy texinfo.texaddr even after the original list releases. */
typedef struct RegistryNameStorage {
    RegistryName *names;
    RegistryInput *inputs;
    uint8_t *published;
    unsigned capacity, count;
    struct RegistryNameStorage *allocated_next;
} RegistryNameStorage;
enum { REGISTRY_SURFACE_BUCKETS = 4096 };
struct RegistrySurface {
    struct { uint32_t count, size, gindex; unsigned char *addr; } admin;
    RegistrySurface *before, *after, *allocated_next;
    RegistrySurface *bucket_next;
    unsigned char *data;
    size_t size;
    RecvxEffectRuntimeTexture texture;
    unsigned linked, budget_charged; /* Original debit tail accepted; retained on partial refusal. */
};
typedef struct RegistrySavedSlot {
    RegistryEntry entry;
    RegistryInput input;
    RecvxEffectRuntimeTexture texture;
    unsigned char *data;
    size_t byte_offset, copied_bytes; /* Source address/word-copy extent, not host pointers. */
} RegistrySavedSlot;
/* Retain input identities until registry destruction, like model TEXNAME storage. */
struct RecvxTextureRegistrySave {
    RecvxTextureRegistryList *list;
    RegistrySavedSlot *slots;
    unsigned num, count, copied, suspend_cursor, suspended, restore_attempted, restored, failed;
    size_t bytes; /* Complete source byte cursor, consumed before suspend/restore. */
    struct RecvxTextureRegistrySave *allocated_next;
};
struct RecvxTextureRegistry {
    RegistryEntry entries[256];
    RegistryName names[450];
    RegistryInput inputs[450];
    uint8_t name_published[450];
    unsigned name_count, texbreak, surface_count, continue_no, live_lists;
    size_t arena_cursor; /* PS2 10MiB bump admission, not live malloc bytes. */
    uint32_t backing_free_bytes; /* Native allocated surface bytes; source free tail returns them. */
    RegistrySurface *first, *last, *allocated;
    /* The index and allocated list share the same lifetime, including across resets. */
    RegistrySurface *surface_buckets[REGISTRY_SURFACE_BUCKETS];
    size_t surface_bytes; /* Retained data buffers including framing, separate from PS2 admission. */
    RegistryNameStorage *model_names;
    RecvxTextureRegistrySave *saves;
    TextureAlphaPrepared *prepared; /* Actual source mutation operands retained on failure. */
    RecvxTextureRegistryList *loading_list; /* Synchronous source-call context. */
    RecvxTextureRegistryList *saving_list; /* Synchronous copy credential; selected_list owns selection. */
    RecvxTextureRegistryList *selected_list; /* Reached source texture-bank consumer; cleared on release. */
};
struct RecvxTextureRegistryList {
    RecvxTextureRegistry *registry;
    RegistryNameStorage *model_names; /* NULL borrows the shared effect array. */
    unsigned first, count, released, attempted, failed, release_failed;
};

static RegistryEntry *registry_entry_checked(RecvxTextureRegistry *r, uintptr_t address)
{
    const uintptr_t base=(uintptr_t)r->entries;
    if(address<base || address-base>=sizeof(r->entries) ||
       (address-base)%sizeof(r->entries[0]))return NULL;
    return &r->entries[(address-base)/sizeof(r->entries[0])];
}
static RegistryEntry *registry_name_predecessor(RecvxTextureRegistry *r,
    const RegistryName *name, const RegistryName *names, const uint8_t *published,
    unsigned count)
{
    const uintptr_t address=(uintptr_t)name,base=(uintptr_t)names;
    if(address<base || address-base>=(size_t)count*sizeof(*names) ||
       (address-base)%sizeof(*names))return NULL;
    const unsigned index=(unsigned)((address-base)/sizeof(*names));
    if(!published[index])return NULL;
    return registry_entry_checked(r,name->texaddr);
}
static RegistryEntry *registry_predecessor(RecvxTextureRegistry *r, const RegistryName *name)
{
    const RecvxTextureRegistryList *list=r->loading_list;
    if(!list)return NULL;
    if(list->model_names) {
        const RegistryNameStorage *p=list->model_names;
        return registry_name_predecessor(r,name,p->names,p->published,p->count);
    }
    /* Effect stream slices deliberately share a global SYS TEXNAME array;
     * the actual predecessor can lie in SYSTEM or the prior effect stream. */
    return registry_name_predecessor(r,name,r->names,r->name_published,r->name_count);
}
static RegistryName *registry_list_name(const RecvxTextureRegistryList *list, unsigned slot)
{
    return list->model_names?&list->model_names->names[slot]:
        &list->registry->names[list->first+slot];
}
static uint8_t *registry_list_published(const RecvxTextureRegistryList *list, unsigned slot)
{
    return list->model_names?&list->model_names->published[slot]:
        &list->registry->name_published[list->first+slot];
}
static size_t registry_surface_bucket(const RegistrySurface *surface)
{
    const uintptr_t address = (uintptr_t)surface;
    return ((address >> 4) ^ (address >> 16) ^ (address >> 28)) & (REGISTRY_SURFACE_BUCKETS - 1u);
}
static int registry_surface_known(const RecvxTextureRegistry *r, const RegistrySurface *surface)
{
    /* Only follow owned links. An unverified candidate may come from a stale alias. */
    const size_t bucket = registry_surface_bucket(surface);
    for (const RegistrySurface *p = r->surface_buckets[bucket]; p; p = p->bucket_next)
        if (p == surface) return 1;
    return 0;
}
static int registry_ring_check(RecvxTextureRegistry *r)
{
    RegistrySurface *before=NULL,*p=r->first;
    unsigned visits=0;
    while(p) {
        if(++visits>r->surface_count || !registry_surface_known(r,p) || !p->linked || !p->budget_charged ||
           p->before!=before || !p->data || p->admin.addr!=p->data+32u ||
           p->size<36 || memcmp(p->data+32u,"TIM2",4))return 0;
        before=p;p=p->after;
    }
    return before==r->last;
}
static int registry_surface_count(RecvxTextureRegistry *r, RegistrySurface *surface, int delta)
{
    if(!surface || !registry_surface_known(r,surface))return 0;
    /* Keep authored unsigned arithmetic, including the alias asymmetry. */
    if(delta>0)++surface->admin.count;else --surface->admin.count;
    return 1;
}
/* Raw input is checked once before the original TotalSize arithmetic. A
 * RegistryInfo texaddr can later name a Type11 surface, so no binary overlay
 * or unvalidated mixed pointer is dereferenced here. */
static const RegistryInput *registry_allocation_input(const RegistryEntry *entry)
{
    const RegistryInput *input=entry->texinfo.texaddr;
    if(!input || !input->texture || !input->data)return NULL;
    const RecvxEffectRuntimeTexture *t=input->texture;
    if(t->payload_offset>input->size || input->size-t->payload_offset<0x98u ||
       read_u32(input->data+t->payload_offset+0x80u)>UINT32_MAX-128u ||
       t->chunk_offset>t->payload_offset || t->payload_offset-t->chunk_offset!=32u ||
       t->image_offset<t->payload_offset || t->clut_offset<t->payload_offset)return NULL;
    return input;
}

static RegistrySurface *registry_surface_backing(RecvxTextureRegistry *r,
    const RegistryInput *input,unsigned size)
{
    const RecvxEffectRuntimeTexture *t=input->texture;
    if(!registry_ring_check(r) || size<0x98u || size>input->size-t->payload_offset ||
       size>=10485760u || r->arena_cursor>=10485760u-size)return NULL;
    RegistrySurface *surface=calloc(1,sizeof(*surface));
    if(!surface)return NULL;
    surface->data=calloc(1,(size_t)size+32u);
    if(!surface->data){free(surface);return NULL;}
    /* Framing and immutable parsed metadata are native backing identity.
     * Source owns every live ADMIN/link/entry/budget/cursor write below. */
    memcpy(surface->data,input->data+t->chunk_offset,32u);
    surface->size=(size_t)size+32u;surface->texture=*t;
    surface->texture.chunk_offset=0;surface->texture.payload_offset=32u;
    surface->texture.image_offset-=t->chunk_offset;
    surface->texture.clut_offset-=t->chunk_offset;
    surface->texture.palette_first=0;
    const size_t bucket = registry_surface_bucket(surface);
    surface->bucket_next = r->surface_buckets[bucket];
    r->surface_buckets[bucket] = surface;
    r->surface_bytes += surface->size;
    surface->allocated_next=r->allocated;r->allocated=surface;++r->surface_count;
    return surface;
}

static int registry_surface_copy_words(RecvxTextureRegistry *r,RegistrySurface *surface,
    const RegistryInput *input,unsigned words)
{
    const size_t bytes=(size_t)words*sizeof(uint32_t);
    if (!registry_surface_known(r, surface)) return 0;
    const size_t size=surface->size-32u;
    if(!surface->linked ||
       surface->admin.size!=size || surface->admin.addr!=surface->data+32u ||
       bytes>size || bytes>input->size-input->texture->payload_offset)return 0;
    memcpy(surface->data+32u,input->data+input->texture->payload_offset,bytes);
    /* Keep source floor-word prefix; do not fabricate the missing byte tail. */
    return bytes==size;
}

static int registry_surface_alpha(RegistrySurface *surface,uint32_t *parameter)
{
    const int result=source_Ps2CheckTextureAlpha(surface->data+32u);
    if(result<0)return 0;
    *parameter=(uint32_t)result;
    return 1;
}

static int registry_render_texture_capture_required(RecvxTextureRegistry *r,unsigned size,
    RegistrySurface **surface)
{
    (void)surface;
    fprintf(stderr,"Texture registry boundary=MON-TEXTURE-RENDER-CAPTURE-01 "
        "caller=Ps2TextureMalloc type=11 size=%u cursor=%llu service=required\n",
        size,(unsigned long long)r->arena_cursor);
    return 0;
}
static int registry_render_texture_publish_required(RecvxTextureRegistry *r,
    const RegistrySurface *surface)
{
    (void)r;(void)surface;
    fprintf(stderr,"Texture registry boundary=MON-TEXTURE-RENDER-PUBLISH-01 "
        "caller=Ps2TextureMalloc type=11 service=required\n");
    return 0;
}

/* Source njSetTexture selects the actual model TEXLIST for this synchronous
 * copy. Reads below consume that selection; no device submission is implied. */
static int registry_save_select(RecvxTextureRegistry *r, const RecvxTextureRegistrySave *saved)
{
    RecvxTextureRegistryList *list=saved->list;
    if(r->saving_list || r->loading_list || !list || list->registry!=r ||
       !list->model_names || list->count!=saved->count || list->released ||
       list->failed || list->release_failed)return 0;
    if(!recvx_texture_registry_select(list))return 0;
    r->saving_list=list;
    return 1;
}
static RegistryEntry *registry_save_entry(RecvxTextureRegistry *r,
    const RecvxTextureRegistrySave *saved, unsigned index)
{
    const RecvxTextureRegistryList *list=r->saving_list;
    if(!list || r->selected_list!=list || list!=saved->list || index>=saved->count || index!=saved->copied ||
       !*registry_list_published(list,index))return NULL;
    RegistryEntry *entry=registry_entry_checked(r,registry_list_name(list,index)->texaddr);
    return entry && entry->count ? entry : NULL;
}
static int registry_save_copy_words(RecvxTextureRegistry *r, RecvxTextureRegistrySave *saved,
    unsigned index, size_t offset, const RegistryEntry *entry, unsigned words)
{
    if(registry_save_entry(r,saved,index)!=entry)return 0;
    RegistrySavedSlot *slot=&saved->slots[index];
    const RegistrySurface *surface=entry->texinfo.texsurface.pSurface;
    const size_t size=entry->texinfo.texsurface.TextureSize;
    const size_t bytes=(size_t)words*sizeof(uint32_t);
    if(slot->data || slot->byte_offset!=offset || !size || size>10485760u ||
       offset>SIZE_MAX-size || !surface || !registry_surface_known(r,surface) ||
       !surface->linked || !surface->budget_charged || surface->size<32u || surface->admin.size!=size ||
       size!=surface->size-32u || surface->admin.addr!=surface->data+32u || bytes>size)return 0;
    slot->texture=surface->texture;
    slot->data=malloc(size+32u);
    if(!slot->data)return 0;
    /*32 bytes are native parser framing, not part of source TextureSize.
     * Publish the typed destination before copying the original floor words. */
    memcpy(slot->data,surface->data,32u);
    slot->input=(RegistryInput){slot->data,size+32u,&slot->texture};
    memcpy(slot->data+32u,surface->data+32u,bytes);
    slot->copied_bytes=bytes;
    if(bytes!=size)return 0; /* Preserve copied prefix; unknown tail cannot restore. */
    ++saved->copied;
    return 1;
}
static int registry_save_complete(const RecvxTextureRegistrySave *saved)
{
    if(!saved || !saved->list || saved->failed || !saved->count || saved->copied!=saved->count)return 0;
    const RegistrySavedSlot *last=&saved->slots[saved->count-1u];
    return last->copied_bytes && last->byte_offset<=SIZE_MAX-last->copied_bytes &&
        saved->bytes==last->byte_offset+last->copied_bytes;
}

#include "texture_registry.inc"

/* Direct model lanes decode immutable TIM2 data without a live registry.
 * Reuse the same source ClampFlag producer; ClutChange's early-return path
 * keeps an already-authored header value and still rejects unknown modes. */
int recvx_effect_model_texture_address_mode(const RecvxTextureChunkView *chunk,
    RecvxTextureAddressMode *mode)
{
    if(!chunk || !chunk->payload || !mode || chunk->size<0xD0u)
        return 0;
    const uint32_t clamp=read_u16(chunk->payload+14u) ?
        read_u32(chunk->payload+0xCCu) :
        source_texture_clamp(read_u32(chunk->payload+8u));
    if(clamp==UINT32_C(0xFF000FF0))*mode=RECVX_TEXTURE_ADDRESS_REPEAT;
    else if(clamp==UINT32_C(0xFF000FF5))*mode=RECVX_TEXTURE_ADDRESS_CLAMP;
    else return 0;
    return 1;
}

/* The native consumer samples linear indices; GS Conv4/8to32 is an upload
 * representation change. Validate its operands, retain linear bytes and let
 * the existing native sampler consume that same representation. */
static int texture_alpha_linear_pixels(unsigned char *pp)
{
    const TextureAlphaHeader_DISK *h=(const TextureAlphaHeader_DISK*)pp;
    const size_t pixels=(size_t)h->ImageWidth*h->ImageHeight;
    return h->FormatId==1u && h->HeaderSize==128u &&
        (h->ImageType==4u || h->ImageType==5u) && h->ImageWidth && h->ImageHeight &&
        h->ImageSize==(h->ImageType==4u ? (pixels+1u)/2u : pixels);
}
static void texture_alpha_destroy(TextureAlphaPrepared *p)
{
    if(p){free(p->data);free(p);}
}
static TextureAlphaPrepared *texture_alpha_prepare(const unsigned char *data,size_t size,
    const RecvxEffectRuntimeTexture *t)
{
    if(!data || !t || t->payload_offset>size || size-t->payload_offset<256u ||
       t->chunk_offset>t->payload_offset || t->payload_offset-t->chunk_offset!=32u ||
       t->header_size!=128u || t->image_offset<t->payload_offset ||
       t->image_offset-t->payload_offset!=256u || (t->image_size&3u) ||
       t->clut_offset<t->image_offset || t->clut_offset-t->image_offset!=t->image_size ||
       t->clut_offset>size || t->clut_size>size-t->clut_offset)return NULL;
    /* Imported ClutChange does not prove whether GS image rearrangement ran.
     * Only this owner produces linear-layout conversion credentials. Internal
     * allocator/save/restore copies retain those actual accepted bytes. */
    if(read_u16(data+t->payload_offset+14u)) {
        fprintf(stderr,"Texture alpha boundary=MON-TEXTURE-ALPHA-LAYOUT-01 "
            "global=%u imported_conversion=required\n",t->global_index);
        return NULL;
    }
    const unsigned char *header=data+t->payload_offset;
    if(memcmp(header,"TIM2",4) || header[5]!=1u ||
       read_u32(header+8u)!=t->global_index || header[12]!=t->org_color_type ||
       read_u32(header+0x84u)!=t->clut_size || read_u32(header+0x88u)!=t->image_size ||
       read_u16(header+0x8Cu)!=t->header_size || read_u16(header+0x8Eu)!=t->clut_colors ||
       header[0x90u]!=t->pict_format || header[0x92u]!=t->clut_type ||
       header[0x93u]!=t->image_type || read_u16(header+0x94u)!=t->width ||
       read_u16(header+0x96u)!=t->height)return NULL;
    const uint32_t total=read_u32(header+0x80u);
    if(total>UINT32_MAX-128u || (size_t)total+128u>size-t->payload_offset ||
       total<128u || (size_t)t->image_size+t->clut_size>total-128u)return NULL;
    const size_t bytes=(size_t)total+128u;
    TextureAlphaPrepared *p=calloc(1,sizeof(*p));
    if(!p)return NULL;
    p->data=malloc(bytes+32u);
    if(!p->data){free(p);return NULL;}
    memcpy(p->data,data+t->chunk_offset,bytes+32u);
    p->size=bytes+32u;p->texture=*t;
    p->texture.chunk_offset=0;p->texture.payload_offset=32u;
    p->texture.image_offset-=t->chunk_offset;p->texture.clut_offset-=t->chunk_offset;
    return p;
}
static int texture_alpha_accept(TextureAlphaPrepared *p)
{
    if(!p || p->attempted)return 0;
    p->attempted=1;
    if(source_Ps2CheckTextureAlpha(p->data+32u)<0){p->failed=1;return 0;}
    return 1;
}
/* 调色板只在本次解码内有效。先排好索引顺序，再按像素展开，避免跨帧借用活动色表。
 * 稀疏色表只在实际取到缺色索引时失败，保留此前已经写入的全部像素。 */
static int texture_expand_indices(const unsigned char *image, size_t pixels, int packed,
    const uint32_t *colors, const uint8_t *valid, unsigned char *rgba)
{
    for (size_t i = 0; i < pixels; ++i) {
        const unsigned index = packed ? (image[i / 2u] >> ((i & 1u) * 4u)) & 15u : image[i];
        if (valid && !valid[index]) return 0;
        const uint32_t color = colors[index];
        rgba[0] = (unsigned char)color;
        rgba[1] = (unsigned char)(color >> 8);
        rgba[2] = (unsigned char)(color >> 16);
        rgba[3] = (unsigned char)(color >> 24);
        rgba += 4;
    }
    return 1;
}

static int texture_alpha_decode(const unsigned char *data,size_t size,
    const RecvxEffectRuntimeTexture *t,size_t palette,unsigned char *rgba,size_t rgba_size)
{
    const size_t pixels=(size_t)t->width*t->height;
    const size_t stride=t->image_type==4u?128u:1024u;
    if(!data || !rgba || t->clut_type!=3u || pixels>SIZE_MAX/4u || rgba_size!=pixels*4u ||
       t->payload_offset>size || size-t->payload_offset<16u ||
       t->image_size!=(t->image_type==4u?(pixels+1u)/2u:pixels) ||
       (t->image_type!=4u && t->image_type!=5u) || t->image_offset>size ||
       t->image_size>size-t->image_offset || t->clut_offset>size ||
       t->clut_size>size-t->clut_offset || palette>=t->clut_size/stride ||
       !read_u16(data+t->payload_offset+14u))return 0;
    const unsigned char *image=data+t->image_offset;
    const unsigned char *clut = data + t->clut_offset + palette * stride;
    uint32_t colors[256];
    if (t->image_type == 4u) stage_clut4(colors, clut);
    else stage_clut8(colors, clut);
    return texture_expand_indices(image, pixels, t->image_type == 4u, colors, NULL, rgba);
}

RecvxTextureRegistry *recvx_texture_registry_create(void)
{
    RecvxTextureRegistry *r=calloc(1,sizeof(*r));
    if(r) source_njInitTexture(r);
    return r;
}

int recvx_texture_registry_reset(RecvxTextureRegistry *r)
{
    /* Host callers retire GPU/decoded borrowers before this source gate.
     * Empty lists count as live credentials too; never infer lifetime from
     * published slots alone. No write occurs before all checks accept. */
    if (!r || r->live_lists || r->loading_list || r->saving_list || r->selected_list ||
        r->prepared || r->name_count || !registry_ring_check(r) || r->first || r->last ||
        r->arena_cursor || r->backing_free_bytes != 10485760u) return 0;
    for (unsigned i = 0; i < 256u; ++i)
        if (r->entries[i].count || r->entries[i].globalIndex != UINT32_MAX) return 0;
    for (RegistrySurface *surface = r->allocated; surface; surface = surface->allocated_next)
        if (surface->linked || surface->budget_charged) return 0;
    /* Source resets save credentials and entries on the same owner. Detached
     * surface/name/save identities remain allocated until cold destruction;
     * stale snapshots fail the shared validity gate after their list retires. */
    source_njInitTexture(r);
    return 1;
}
int recvx_texture_registry_collect(RecvxTextureRegistry *r)
{
    if (!r || r->loading_list || !registry_ring_check(r)) return 0;
    size_t compacted = 0;
    unsigned live = 0;
    /* Ps2TextureGarbageCollectionAll packs the linked ADMIN ring, then sets
     * Ps2_now_free to the end of its last allocation. Native surfaces already
     * have stable backing: moving bytes/rebinding raw PS2 addresses is not
     * necessary, but the same live extents must reclaim the bump budget.
     * Retained detached identities stay available for source alias diagnostics. */
    for (RegistrySurface *p = r->first; p; p = p->after) {
        if (!p->budget_charged || !p->admin.size || p->size < 32u || p->admin.size != p->size - 32u ||
            compacted >= 10485760u || p->admin.size >= 10485760u - compacted)
            return 0;
        compacted += p->admin.size;
        ++live;
    }
    if (compacted > r->arena_cursor || r->backing_free_bytes!=10485760u-compacted) return 0;
    const size_t before = r->arena_cursor;
    r->arena_cursor = compacted;
    fprintf(stderr,"Texture registry collection: caller=bhReleaseMainTexture/bhGarbageTexture before=%llu after=%llu reclaimed=%llu live=%u owner=shared-registry stable_surfaces=retained allocated=%u surface_bytes=%llu\n",
        (unsigned long long)before,(unsigned long long)compacted,
        (unsigned long long)(before-compacted),live,r->surface_count,
        (unsigned long long)r->surface_bytes);
    return 1;
}
void recvx_texture_registry_destroy(RecvxTextureRegistry *r)
{
    if(!r)return;
    RegistrySurface *p=r->allocated;
    while(p){RegistrySurface *next=p->allocated_next;free(p->data);free(p);p=next;}
    TextureAlphaPrepared *prepared=r->prepared;
    while(prepared){TextureAlphaPrepared *next=prepared->next;texture_alpha_destroy(prepared);prepared=next;}
    RecvxTextureRegistrySave *saved=r->saves;
    while(saved) {
        RecvxTextureRegistrySave *next=saved->allocated_next;
        for(unsigned i=0;i<saved->count;++i)free(saved->slots[i].data);
        free(saved->slots);free(saved);saved=next;
    }
    RegistryNameStorage *names=r->model_names;
    while(names) {
        RegistryNameStorage *next=names->allocated_next;
        free(names->names);free(names->inputs);free(names->published);free(names);
        names=next;
    }
    free(r);
}
RecvxTextureRegistryList *recvx_texture_registry_list_create(RecvxTextureRegistry *r,
    RecvxTextureRegistryList *previous)
{
    if(!r || (previous && (previous->registry!=r || previous->model_names ||
        previous->failed || previous->release_failed ||
        previous->first+previous->count!=r->name_count)))return NULL;
    RecvxTextureRegistryList *list=calloc(1,sizeof(*list));
    if(list){list->registry=r;list->first=r->name_count;++r->live_lists;}
    return list;
}
RecvxTextureRegistryList *recvx_texture_registry_model_list_create(RecvxTextureRegistry *r,
    unsigned capacity)
{
    if(!r || capacity>256u)return NULL;
    RecvxTextureRegistryList *list=calloc(1,sizeof(*list));
    RegistryNameStorage *storage=calloc(1,sizeof(*storage));
    if(!list || !storage){free(list);free(storage);return NULL;}
    if(capacity) {
        storage->names=calloc(capacity,sizeof(*storage->names));
        storage->inputs=calloc(capacity,sizeof(*storage->inputs));
        storage->published=calloc(capacity,sizeof(*storage->published));
        if(!storage->names || !storage->inputs || !storage->published) {
            free(storage->names);free(storage->inputs);free(storage->published);
            free(storage);free(list);return NULL;
        }
    }
    storage->capacity=capacity;storage->allocated_next=r->model_names;r->model_names=storage;
    list->registry=r;list->model_names=storage;++r->live_lists;
    return list;
}
RecvxTextureRegistrySave *recvx_texture_registry_save(RecvxTextureRegistryList *list)
{
    if(!list || !list->model_names || list->failed || list->release_failed ||
       list->released || !list->count || list->count>256u)return NULL;
    RecvxTextureRegistry *r=list->registry;
    RecvxTextureRegistrySave *saved=calloc(1,sizeof(*saved));
    if(!saved)return NULL;
    saved->slots=calloc(list->count,sizeof(*saved->slots));
    if(!saved->slots){free(saved);return NULL;}
    saved->list=list;saved->count=list->count;
    saved->allocated_next=r->saves;r->saves=saved;
    const size_t end=source_bhCopyTexmem2MainmemSub(r,saved,0);
    r->saving_list=NULL;
    if(end==SIZE_MAX) saved->failed=1;
    else saved->bytes=end;
    return saved;
}
int recvx_texture_registry_suspend(RecvxTextureRegistrySave *saved)
{
    if(!registry_save_complete(saved) || saved->suspended || saved->restore_attempted)return 0;
    RecvxTextureRegistryList *list=saved->list;
    if(!list || list->failed || list->release_failed || list->released ||
       list->count!=saved->count)return 0;
    while(saved->suspend_cursor<saved->count) {
        const unsigned i=saved->suspend_cursor;
        if(!source_njReleaseTexture(list->registry,registry_list_name(list,i),1u)) {
            saved->failed=1;list->release_failed=1;return 0;
        }
        *registry_list_published(list,i)=0;++saved->suspend_cursor;
    }
    saved->suspended=1;return 1;
}
int recvx_texture_registry_restore(RecvxTextureRegistrySave *saved)
{
    if(!registry_save_complete(saved) || !saved->suspended || saved->restore_attempted)return 0;
    RecvxTextureRegistryList *list=saved->list;
    if(!list || list->released || list->release_failed || list->count!=saved->count ||
       !registry_ring_check(list->registry))return 0;
    saved->restore_attempted=1;
    if(!source_bhCopyMainmem2Texmem(list->registry,list->model_names->names,list->count,saved)) {
        saved->failed=1;list->release_failed=1;return 0;
    }
    for(unsigned i=0;i<list->count;++i)*registry_list_published(list,i)=1;
    saved->restored=1;return 1;
}
int recvx_texture_registry_save_ready(const RecvxTextureRegistrySave *saved)
{
    return registry_save_complete(saved) && saved->num==saved->count && !saved->suspended;
}

unsigned recvx_texture_registry_list_count(const RecvxTextureRegistryList *list)
{
    return list?list->count:0;
}
static int registry_register(RecvxTextureRegistryList *list,const unsigned char *data,size_t size,
    const RecvxEffectRuntimeTexture *texture,const RecvxEffectTextureSlot *slot)
{
    if(!list || list->failed || list->release_failed || list->released)return 0;
    RecvxTextureRegistry *r=list->registry;
    RegistryName *name;
    RegistryInput *input;
    uint8_t *published;
    if(list->model_names) {
        RegistryNameStorage *storage=list->model_names;
        if(list->count>=storage->capacity || storage->count!=list->count)return 0;
        const unsigned index=storage->count++;
        name=&storage->names[index];input=&storage->inputs[index];
        published=&storage->published[index];
    } else {
        if(r->name_count>=450u || list->first+list->count!=r->name_count)return 0;
        const unsigned index=r->name_count++;
        name=&r->names[index];input=&r->inputs[index];published=&r->name_published[index];
    }
    *input=(RegistryInput){data,size,texture};
    RegistryInfo info={0};
    info.texaddr=input;info.texsurface.Type=texture->image_type==4u?0x5000000u:0x7000000u;
    info.texsurface.nWidth=texture->width;info.texsurface.nHeight=texture->height;
    name->filename=&info;name->attr=slot->load_attributes;name->texaddr=slot->runtime_identity;
    ++list->count;
    r->loading_list=list;
    const int ok=source_njLoadTexture(r,name,1u);
    r->loading_list=NULL;
    *published=(uint8_t)(registry_entry_checked(r,name->texaddr)!=NULL);
    name->filename=NULL; /* No stack info/manifest pointer escapes. */
    input->data=NULL;input->texture=NULL; /* Resolved surface owns all later reads. */
    if(!ok) {
        fprintf(stderr,"Texture registry boundary=texture.registry.load slot=%u model=%u global=0x%08x identity=0x%08x attr=0x%08x chunk=0x%08x image_type=%u format=%u org_color=%u count=%u arena=%llu continue=%u prefix=retained\n",
            list->count-1u,list->model_names!=NULL,texture->global_index,slot->runtime_identity,
            slot->load_attributes,texture->chunk_offset,texture->image_type,texture->pict_format,
            texture->org_color_type,r->surface_count,(unsigned long long)r->arena_cursor,r->continue_no);
        list->failed=1;
    }
    return ok;
}
int recvx_texture_registry_adv_append(RecvxTextureRegistryList *list,
    const unsigned char *tim2, size_t size)
{
    if(!list || !list->model_names || list->failed || list->release_failed || list->released ||
       !tim2 || size<0x98u || size>16u*1024u*1024u)return 0;
    /* The common allocator copies a 32-byte stream prefix with each surface.
     * ADV holds a bare TIM2: this private container supplies only that native
     * framing, never another source registration or a fake source chunk. */
    unsigned char *framed=calloc(1,size+32u);
    if(!framed){list->failed=1;return 0;}
    memcpy(framed+32u,tim2,size);
    RecvxTextureChunkView chunk={0};
    chunk.header=framed;chunk.payload=framed+32u;
    chunk.offset=0;chunk.code=0x324d4954u;chunk.size=(uint32_t)size;
    RecvxTim2View view={0};int ok=0;
    if(recvx_effect_parse_tim2(&chunk,&view) || view.clut_type!=3u || view.org_color_type!=6u ||
       (view.image_type!=4u && view.image_type!=5u) || !view.width || !view.height ||
       view.image_size!=(view.image_type==4u ? ((size_t)view.width*view.height+1u)/2u : (size_t)view.width*view.height) ||
       view.clut_size!=(view.image_type==4u ? 128u : 1024u))goto done;
    RecvxEffectRuntimeTexture texture={0};
    texture.payload_offset=32u;texture.global_index=view.global_index;
    texture.image_offset=(uint32_t)view.image_offset+32u;texture.clut_offset=(uint32_t)view.clut_offset+32u;
    texture.image_size=view.image_size;texture.clut_size=view.clut_size;
    texture.header_size=view.header_size;texture.clut_colors=view.clut_colors;
    texture.width=view.width;texture.height=view.height;texture.pict_format=0;
    texture.org_color_type=view.org_color_type;texture.clut_type=view.clut_type;texture.image_type=view.image_type;
    /* Source SetPvrInfo writes PictFormat=0 before Ps2CheckTextureAlpha.
     * Preserve immutable resource bytes; this copied surface owns that write. */
    framed[32u+0x90u]=0;
    RecvxEffectTextureSlot slot={0};slot.runtime_identity=view.global_index;
    slot.palette_index=UINT16_MAX;slot.load_attributes=0x40800000u;
    TextureAlphaPrepared *prepared=texture_alpha_prepare(framed,size+32u,&texture);
    if(!prepared)goto done;
    prepared->next=list->registry->prepared;list->registry->prepared=prepared;
    if(!texture_alpha_accept(prepared))goto done;
    ok=registry_register(list,prepared->data,prepared->size,&prepared->texture,&slot);
    if(ok){list->registry->prepared=prepared->next;texture_alpha_destroy(prepared);}
done:
    free(framed);
    if(!ok)list->failed=1;
    return ok;
}
int recvx_texture_registry_list_release(RecvxTextureRegistryList *list)
{
    if(!list)return 1;
    if(list->release_failed)return 0;
    RecvxTextureRegistry *r=list->registry;
    if(!r->live_lists || r->loading_list || r->saving_list)return 0;
    while(list->released<list->count) {
        RegistryName *name=registry_list_name(list,list->released);
        uint8_t *published=registry_list_published(list,list->released);
        if(*published && !source_njReleaseTexture(r,name,1u)) {
            list->release_failed=1;return 0; /* Never repeat a partial decrement. */
        }
        *published=0;++list->released;
    }
    /* All later lists retire first; the tail can then be reused without
     * moving an accepted earlier TEXNAME or manufacturing source capacity. */
    if(!list->model_names)
        while(r->name_count && !r->name_published[r->name_count-1u])--r->name_count;
    if(r->selected_list==list)r->selected_list=NULL;
    /* Snapshot identities outlive TEXLIST storage. Revoke the borrower before
     * freeing its list so save_ready/suspend/restore never dereference it. */
    for(RecvxTextureRegistrySave *saved=r->saves;saved;saved=saved->allocated_next)
        if(saved->list==list){saved->list=NULL;saved->num=0;}
    --r->live_lists;
    free(list);return 1;
}
static RegistryEntry *registry_live_entry(const RecvxTextureRegistryList *list,unsigned slot)
{
    if(!list || slot>=list->count || list->released || list->failed || list->release_failed)return NULL;
    RecvxTextureRegistry *r=list->registry;
    RegistryEntry *entry=registry_entry_checked(r,registry_list_name(list,slot)->texaddr);
    RegistrySurface *surface=entry?entry->texinfo.texsurface.pSurface:NULL;
    if(!*registry_list_published(list,slot) || !entry || !surface || !registry_surface_known(r,surface) ||
       !entry->count || !surface->budget_charged)return NULL;
    return entry;
}
int recvx_texture_registry_view(const RecvxTextureRegistryList *list,unsigned slot,
    const unsigned char **data,size_t *size,const RecvxEffectRuntimeTexture **texture,uint32_t *bank)
{
    if(!data || !size || !texture || !bank)return 0;
    RegistryEntry *entry=registry_live_entry(list,slot);
    if(!entry)return 0;
    const RegistrySurface *surface=entry->texinfo.texsurface.pSurface;
    *data=surface->data;*size=surface->size;*texture=&surface->texture;*bank=entry->bank;
    return 1;
}
int recvx_texture_registry_global_index(const RecvxTextureRegistryList *list,unsigned slot,uint32_t *gidx)
{
    if(!gidx)return 0;
    const RegistryEntry *entry=registry_live_entry(list,slot);
    if(!entry)return 0;
    *gidx=entry->globalIndex;return 1;
}
int recvx_texture_registry_address_mode(const RecvxTextureRegistryList *list,
    unsigned slot, RecvxTextureAddressMode *mode)
{
    const unsigned char *data = NULL; size_t size = 0;
    const RecvxEffectRuntimeTexture *texture = NULL; uint32_t bank = 0;
    uint32_t clamp;
    (void)texture; (void)bank;
    if (!mode || !recvx_texture_registry_view(list, slot, &data, &size, &texture, &bank) ||
        !data || size < 32u + 0xD0u)
        return 0;
    /* Ps2TexLoad consumes the source-owned normalized TIM2 picture header.
     * Repeat is a single authored value; deferred OT tags have their own
     * fixed clamp contract and never call this projection. */
    clamp = read_u32(data + 32u + 0xCCu);
    if (clamp == UINT32_C(0xFF000FF0)) {
        *mode = RECVX_TEXTURE_ADDRESS_REPEAT;
        return 1;
    }
    if (clamp == UINT32_C(0xFF000FF5)) {
        *mode = RECVX_TEXTURE_ADDRESS_CLAMP;
        return 1;
    }
    return 0;
}
int recvx_texture_registry_bank(RecvxTextureRegistryList *list,unsigned slot,uint32_t *bank,int set_bank)
{
    if(!list || !bank || slot>=list->count || list->failed || list->release_failed ||
       list->released || !*registry_list_published(list,slot))return 0;
    RegistryEntry *entry=registry_entry_checked(list->registry,registry_list_name(list,slot)->texaddr);
    if(!entry)return 0;
    if(set_bank)entry->bank=*bank;else *bank=entry->bank;
    return 1;
}
int recvx_texture_registry_select(RecvxTextureRegistryList *list)
{
    if(!list || list->registry->loading_list || list->released || list->failed ||
       list->release_failed)return 0;
    for(unsigned i=0;i<list->count;++i)
        if(!*registry_list_published(list,i))return 0;
    list->registry->selected_list=list;
    return 1;
}
int recvx_texture_registry_selected_bank(RecvxTextureRegistry *registry,
    unsigned slot,uint32_t *bank,int set_bank)
{
    if(!registry || !registry->selected_list)return 0;
    return recvx_texture_registry_bank(registry->selected_list,slot,bank,set_bank);
}
int recvx_texture_registry_decode(const RecvxTextureRegistryList *list,unsigned slot,
    const uint32_t *words,const uint8_t *known,unsigned char *rgba,size_t rgba_size,
    uint32_t *width,uint32_t *height)
{
    const unsigned char *data;size_t size;const RecvxEffectRuntimeTexture *t;uint32_t bank;
    if(!width || !height || !recvx_texture_registry_view(list,slot,&data,&size,&t,&bank) ||
       t->clut_type!=3u || (t->image_type!=4u && t->image_type!=5u))return 0;
    const int indexed=texture_is_indexed_non_vq(t);
    /* PictFormat9 also follows source isVQ: one embedded, normalized CLUT.
     * Its linear TIM2 layout is admitted above; PLI formats retain their bank owner. */
    if((indexed && bank>=64u) || (!indexed && t->pict_format!=0u && t->pict_format!=1u &&
       t->pict_format!=2u && t->pict_format!=3u && t->pict_format!=9u &&
       t->pict_format!=16u))return 0;
    const size_t pixels=(size_t)t->width*t->height;
    const size_t bytes=t->image_type==4u?(pixels+1u)/2u:pixels;
    const unsigned colors=t->image_type==4u?16u:256u;
    if(!t->width || !t->height || pixels>SIZE_MAX/4u || t->image_size!=bytes ||
       t->image_offset>size || bytes>size-t->image_offset ||
       (indexed ? bank*16u+colors>4096u :
           (t->clut_offset>size || (t->image_type==4u?128u:1024u)>size-t->clut_offset)))return 0;
    *width=t->width;*height=t->height;
    if(!rgba)return 1;
    if((indexed && (!words || !known)) || rgba_size!=pixels*4u || !data ||
       t->payload_offset>size || size-t->payload_offset<16u ||
       !read_u16(data+t->payload_offset+14u))return 0;
    if(!indexed)return texture_alpha_decode(data,size,t,0,rgba,rgba_size);

    const unsigned char *image = data + t->image_offset;
    const unsigned base = bank * 16u;
    /* PSMT4 只用一组。PSMT8 从页首开始时也能直接索引连续的 256 色。 */
    if (t->image_type == 4u || !(bank & 15u))
        return texture_expand_indices(image, pixels, t->image_type == 4u,
            words + base, known + base, rgba);

    /* TEX0 的 CSA 不能跨过当前页。超过第 15 组的索引仍取最后一组的同列。 */
    uint32_t page[256];
    uint8_t valid[256];
    const unsigned last = (bank | 15u) * 16u;
    for (unsigned group = 0; group < 16u; ++group) {
        const unsigned start = base + group * 16u;
        const unsigned source = start < last ? start : last;
        for (unsigned column = 0; column < 16u; ++column) {
            const unsigned index = group * 16u + column;
            valid[index] = known[source + column];
            if (valid[index]) page[index] = words[source + column];
        }
    }
    return texture_expand_indices(image, pixels, 0, page, valid, rgba);
}

int recvx_effect_append_texture_stream(const unsigned char *data, size_t size,
    size_t cursor, RecvxEffectRuntimeManifest *manifest)
{
    int32_t dynamic_bank = 32;
    RecvxEffectPaletteOwner owner = { &dynamic_bank, NULL, NULL, NULL, NULL };
    return recvx_effect_append_texture_stream_live(data, size, cursor, manifest, &owner);
}

static int effect_append_texture_stream_owner(const unsigned char *data, size_t size,
    size_t cursor, RecvxEffectRuntimeManifest *manifest, RecvxEffectPaletteOwner *owner,
    TextureAlphaPrepared **temporary)
{
    int32_t *dynamic_bank = owner ? owner->dynamic_bank : NULL;
    size_t pending_count = 0;
    RecvxPaletteDescriptorView pending[64];
    if (!data || !manifest || !owner || !dynamic_bank || *dynamic_bank < 32u || *dynamic_bank >= 64u ||
        cursor > size || size > UINT32_MAX || manifest->texture_count ||
        manifest->palette_count || manifest->texture_slot_count ||
        (owner->words && (!owner->known || !owner->game_flags)) ||
        (!owner->words && (owner->known || owner->game_flags)))
        return RECVX_EFFECT_BAD_ARGUMENT;
    if (owner->registrations) {
        if (owner->registrations->attempted) return RECVX_EFFECT_BAD_ARGUMENT;
        owner->registrations->attempted = 1;
    }
    manifest->dynamic_bank_begin = manifest->dynamic_bank_end = (uint16_t)*dynamic_bank;
    manifest->resource_size = size;
    manifest->texture_stream_offset = cursor;
    while (cursor < size)
    {
        RecvxTextureChunkView chunk;
        size_t next;
        if (size - cursor >= 4u && read_u32(data + cursor) == UINT32_MAX)
        {
            return RECVX_EFFECT_OK;
        }
        if (size - cursor < 32u)
        {
            /* The original stream ends with an 8-byte all-FF sentinel area
             * after the last 32-byte chunk; it is not another texture chunk. */
            for (size_t i = cursor; i < size; ++i)
                if (data[i] != 0xFFu)
                    return RECVX_EFFECT_TRUNCATED;
            break;
        }
        int error = recvx_effect_walk_chunk(data, size, cursor, &chunk, &next);
        if (error != RECVX_EFFECT_OK || next <= cursor)
            return error == RECVX_EFFECT_OK ? RECVX_EFFECT_BAD_CHUNK : error;
        ++manifest->texture_chunk_count;
        if (chunk.code == 0x00494C50u)
        {
            /* Source palnum/pal survive TIM2, VQ and zero-size PLI chunks. */
            if (chunk.size != 0u) {
                size_t count = 0;
                if (recvx_effect_parse_pli(&chunk, pending,
                        sizeof(pending) / sizeof(pending[0]), &count) != RECVX_EFFECT_OK)
                    return RECVX_EFFECT_BAD_CHUNK;
                pending_count = count;
            }
            ++manifest->pli_count;
        }
        else if (chunk.code == 0x324D4954u)
        {
            RecvxTim2View tim2;
            RecvxEffectRuntimeTexture *dst;
            if (recvx_effect_parse_tim2(&chunk, &tim2) != RECVX_EFFECT_OK ||
                manifest->texture_count >= RECVX_EFFECT_RUNTIME_MAX_TEXTURES)
                return RECVX_EFFECT_BAD_CHUNK;
            dst = &manifest->textures[manifest->texture_count++];
            dst->chunk_offset = (uint32_t)chunk.offset;
            if (chunk.offset + 32u > UINT32_MAX)
                return RECVX_EFFECT_BAD_OFFSET;
            dst->payload_offset = (uint32_t)(chunk.offset + 32u);
            dst->global_index = tim2.global_index;
            if (chunk.offset + 32u + tim2.image_offset > UINT32_MAX ||
                chunk.offset + 32u + tim2.clut_offset > UINT32_MAX)
                return RECVX_EFFECT_BAD_OFFSET;
            dst->image_offset = (uint32_t)(chunk.offset + 32u + tim2.image_offset);
            dst->clut_offset = (uint32_t)(chunk.offset + 32u + tim2.clut_offset);
            dst->image_size = tim2.image_size;
            dst->clut_size = tim2.clut_size;
            dst->header_size = tim2.header_size;
            dst->clut_colors = tim2.clut_colors;
            dst->width = tim2.width;
            dst->height = tim2.height;
            dst->pict_format = tim2.pict_format;
            dst->org_color_type = tim2.org_color_type;
            dst->clut_type = tim2.clut_type;
            dst->image_type = tim2.image_type;
            dst->palette_first = manifest->palette_count;
            dst->palette_count = 0;
            dst->uploadable_palette_count = 0;
            if (dst->pict_format >= 5u && dst->pict_format < 9u && !texture_is_indexed_non_vq(dst))
                return RECVX_EFFECT_BAD_CHUNK;
            if (dst->image_type != 4u && dst->image_type != 5u)
                return RECVX_EFFECT_BAD_CHUNK;
            TextureAlphaPrepared *prepared=texture_alpha_prepare(data,size,dst);
            if(!prepared)return RECVX_EFFECT_BAD_CHUNK;
            TextureAlphaPrepared **head=owner->registrations ?
                &owner->registrations->registry->prepared : temporary;
            prepared->next=*head;*head=prepared;
            if(!texture_alpha_accept(prepared))return RECVX_EFFECT_BAD_CHUNK;
            /* Execute each CLUT/dirty write immediately before its own
             * njLoadTexture call. A later failure cannot publish future CLUTs. */
            const int indexed = texture_is_indexed_non_vq(dst);
            const size_t descriptors = indexed ? pending_count : 1u;
            if (indexed && pending_count > RECVX_EFFECT_RUNTIME_MAX_PALETTES - manifest->palette_count)
                return RECVX_EFFECT_BAD_CHUNK;
            dst->palette_count = indexed ? (uint16_t)pending_count : 0u;
            prepared->texture.palette_count=dst->palette_count;
            for (size_t i = 0; i < descriptors; ++i)
            {
                uint32_t identity = tim2.global_index;
                if (indexed) {
                    uint16_t bank = pending[i].bank;
                    bank = source_effect_palette_bank(bank, dynamic_bank,
                        tim2.image_type == 4u ? 16u : 256u);
                    manifest->dynamic_bank_end = (uint16_t)*dynamic_bank;
                    RecvxEffectRuntimePalette *palette =
                        &manifest->palettes[manifest->palette_count++];
                    palette->descriptor = pending[i].descriptor;
                    palette->value = pending[i].value;
                    palette->flag = pending[i].flag;
                    palette->bank = pending[i].bank;
                    palette->offset = pending[i].offset;
                    palette->resolved_bank = bank;
                    if (owner->words) {
                        const int palette_result = effect_source_palette_write(prepared->data,
                            prepared->size,&prepared->texture,i,palette,owner);
                        if (palette_result) return palette_result;
                        *owner->game_flags |= 0x4u;
                    }
                    identity = palette->runtime_identity =
                        recvx_effect_texture_identity(tim2.global_index, (uint8_t)bank);
                    if (pending[i].flag != 0) continue;
                }
                if (manifest->texture_slot_count >= RECVX_EFFECT_RUNTIME_MAX_SLOTS)
                    return RECVX_EFFECT_BAD_CHUNK;
                RecvxEffectTextureSlot *slot = &manifest->slots[manifest->texture_slot_count++];
                slot->texture_index = manifest->texture_count - 1u;
                slot->palette_index = indexed ? (uint16_t)i : UINT16_MAX;
                slot->runtime_identity = identity;
                slot->load_attributes = !indexed ? 0x40800000u :
                    (i == 0 ? 0x41000000u : 0x41010000u);
                if (owner->registrations && !registry_register(owner->registrations,prepared->data,
                        prepared->size,&prepared->texture,slot))
                    return RECVX_EFFECT_BAD_CHUNK;
                if (indexed) { ++dst->uploadable_palette_count; ++manifest->texture_unit_count; }
            }
            *head=prepared->next;texture_alpha_destroy(prepared);
            ++manifest->tim2_count;
        }
        else
        {
            return RECVX_EFFECT_BAD_CHUNK;
        }
        cursor = next;
    }
    return RECVX_EFFECT_TRUNCATED;
}

int recvx_effect_append_texture_stream_live(const unsigned char *data, size_t size,
    size_t cursor, RecvxEffectRuntimeManifest *manifest, RecvxEffectPaletteOwner *owner)
{
    TextureAlphaPrepared *temporary=NULL;
    const int result=effect_append_texture_stream_owner(data,size,cursor,manifest,owner,&temporary);
    if(result && owner && owner->registrations)owner->registrations->failed=1;
    while(temporary){TextureAlphaPrepared *next=temporary->next;texture_alpha_destroy(temporary);temporary=next;}
    return result;
}

_Static_assert(sizeof(RecvxEffectObjectWork) == 80, "Original O_WORK size");
_Static_assert(offsetof(RecvxEffectObjectWork, matrix) == 16, "Original O_WORK matrix");
_Static_assert(offsetof(RecvxEffectObjectGraph, work) == 0, "Work shares graph alignment");

static int visit_object(const RecvxEffectRuntimeManifest *manifest, unsigned index,
                         unsigned first, unsigned count, unsigned char *marks)
{
    const RecvxEffectRuntimeObject *object = &manifest->objects[index];
    uint16_t edges[2] = {object->child_index, object->sibling_index};
    if (marks[index] == 1)
        return 0;
    if (marks[index] == 2)
        return 1;
    marks[index] = 1;
    for (unsigned i = 0; i < 2; ++i)
        if (edges[i] != UINT16_MAX &&
            (edges[i] >= count ||
             !visit_object(manifest, first + edges[i], first, count, marks)))
            return 0;
    marks[index] = 2;
    return 1;
}

static void effect_publish_object_graph_block(const RecvxEffectRuntimeManifest *manifest,
    RecvxEffectObjectGraph *graph,unsigned b,unsigned first,int local_work)
{
    const unsigned count=manifest->blocks[b].object_count;
    if(count)graph->roots[b]=&graph->nodes[first];
    for(unsigned j=0;j<count;++j) {
        const RecvxEffectRuntimeObject *object=&manifest->objects[first+j];
        RecvxEffectObjectNode *node=&graph->nodes[first+j];
        node->eval_flags=object->eval_flags;
        memcpy(node->position,object->position,sizeof(node->position));
        memcpy(node->angle,object->angle,sizeof(node->angle));
        memcpy(node->scale,object->scale,sizeof(node->scale));
        node->model=&manifest->models[object->model_index];
        node->child=object->child_index==UINT16_MAX ? NULL : &graph->nodes[first+object->child_index];
        node->sibling=object->sibling_index==UINT16_MAX ? NULL : &graph->nodes[first+object->sibling_index];
        node->work=local_work ? &graph->work[first+j] : NULL;
    }
    graph->block_count=(uint16_t)(b+1u);
    graph->object_count=(uint16_t)(first+count);
}

static int effect_build_object_graph(const RecvxEffectRuntimeManifest *manifest,
                                    RecvxEffectObjectGraph *graph, int local_work)
{
    unsigned first = 0;
    unsigned char marks[RECVX_EFFECT_RUNTIME_MAX_OBJECTS] = {0};
    if (!manifest || !graph || (uintptr_t)graph % 16u != 0)
        return RECVX_EFFECT_BAD_ARGUMENT;
    memset(graph, 0, sizeof(*graph));
    if (manifest->block_count > RECVX_EFFECT_RUNTIME_MAX_BLOCKS ||
        manifest->object_count > RECVX_EFFECT_RUNTIME_MAX_OBJECTS ||
        manifest->model_count > RECVX_EFFECT_RUNTIME_MAX_MODELS)
        return RECVX_EFFECT_BAD_OBJECT;
    /* Validate the whole graph before publishing pointers. */
    for (unsigned b = 0; b < manifest->block_count; ++b)
    {
        unsigned count = manifest->blocks[b].object_count;
        if (count > manifest->object_count - first)
            return RECVX_EFFECT_BAD_OBJECT;
        for (unsigned j = 0; j < count; ++j)
        {
            const RecvxEffectRuntimeObject *object = &manifest->objects[first + j];
            if (object->block_index != b || object->object_index != j ||
                object->model_index >= manifest->model_count ||
                manifest->models[object->model_index].block_index != b ||
                manifest->models[object->model_index].object_index != j ||
                !visit_object(manifest, first + j, first, count, marks))
                return RECVX_EFFECT_BAD_OBJECT;
        }
        first += count;
    }
    if (first != manifest->object_count)
        return RECVX_EFFECT_BAD_OBJECT;
    first = 0;
    for (unsigned b = 0; b < manifest->block_count; ++b)
    {
        unsigned count = manifest->blocks[b].object_count;
        effect_publish_object_graph_block(manifest,graph,b,first,local_work);
        first += count;
    }
    graph->block_count = manifest->block_count;
    graph->object_count = manifest->object_count;
    return RECVX_EFFECT_OK;
}

int recvx_effect_build_object_graph(const RecvxEffectRuntimeManifest *manifest,
                                    RecvxEffectObjectGraph *graph)
{
    return effect_build_object_graph(manifest,graph,1);
}

int recvx_effect_append_object_graph_links(const RecvxEffectRuntimeManifest *manifest,
    RecvxEffectObjectGraph *graph,unsigned block)
{
    unsigned char marks[RECVX_EFFECT_RUNTIME_MAX_OBJECTS]={0};
    if(!manifest || !graph || (uintptr_t)graph%16u ||
       manifest->block_count>RECVX_EFFECT_RUNTIME_MAX_BLOCKS ||
       manifest->object_count>RECVX_EFFECT_RUNTIME_MAX_OBJECTS ||
       manifest->model_count>RECVX_EFFECT_RUNTIME_MAX_MODELS ||
       block>=manifest->block_count || block!=graph->block_count)
        return RECVX_EFFECT_BAD_OBJECT;
    const unsigned first=graph->object_count,count=manifest->blocks[block].object_count;
    if(!count || first>manifest->object_count || count>manifest->object_count-first ||
       manifest->blocks[block].first_model!=first || graph->roots[block] ||
       (block+1u==manifest->block_count && first+count!=manifest->object_count))
        return RECVX_EFFECT_BAD_OBJECT;
    for(unsigned j=0;j<count;++j) {
        const RecvxEffectRuntimeObject *object=&manifest->objects[first+j];
        if(object->block_index!=block || object->object_index!=j ||
           object->model_index>=manifest->model_count ||
           manifest->models[object->model_index].block_index!=block ||
           manifest->models[object->model_index].object_index!=j ||
           graph->nodes[first+j].model || graph->nodes[first+j].work ||
           !visit_object(manifest,first+j,first,count,marks))
            return RECVX_EFFECT_BAD_OBJECT;
    }
    effect_publish_object_graph_block(manifest,graph,block,first,0);
    return RECVX_EFFECT_OK;
}

static int texture_is_indexed_non_vq(const RecvxEffectRuntimeTexture *texture)
{
    return texture && (texture->pict_format == 5u || texture->pict_format == 7u) && texture->clut_type == 3u &&
           (texture->image_type == 4u || texture->image_type == 5u);
}

int recvx_effect_runtime_texture_view(
    const unsigned char *data, size_t size,
    const RecvxEffectRuntimeManifest *manifest, size_t texture_index,
    size_t palette_index, RecvxEffectRuntimeTextureView *view)
{
    const RecvxEffectRuntimeTexture *texture;
    const RecvxEffectRuntimePalette *palette;
    size_t palette_absolute;
    size_t palette_stride;
    size_t expected_image;

    if (!data || !manifest || !view || texture_index >= manifest->texture_count)
        return RECVX_EFFECT_BAD_ARGUMENT;
    texture = &manifest->textures[texture_index];
    if (!texture_is_indexed_non_vq(texture) || palette_index >= texture->palette_count)
        return RECVX_EFFECT_BAD_CHUNK;
    if ((size_t)texture->image_offset > size || (size_t)texture->image_size >
            size - texture->image_offset ||
        (size_t)texture->clut_offset > size || (size_t)texture->clut_size >
            size - texture->clut_offset)
        return RECVX_EFFECT_BAD_CHUNK;
    expected_image = texture->image_type == 4u
                         ? ((size_t)texture->width * texture->height + 1u) / 2u
                         : (size_t)texture->width * texture->height;
    palette_stride = texture->image_type == 4u ? 128u : 1024u;
    if (texture->image_size != expected_image ||
        (palette_index + 1u) * palette_stride > texture->clut_size)
        return RECVX_EFFECT_BAD_CHUNK;
    palette_absolute = (size_t)texture->palette_first + palette_index;
    if (palette_absolute >= manifest->palette_count)
        return RECVX_EFFECT_BAD_CHUNK;
    palette = &manifest->palettes[palette_absolute];
    memset(view, 0, sizeof(*view));
    view->resource = data;
    view->resource_size = size;
    view->texture_index = texture_index;
    view->texture = texture;
    view->palette = palette;
    view->runtime_identity = palette->runtime_identity;
    view->palette_flag = palette->flag;
    view->palette_bank = palette->bank;
    view->palette_offset = palette->offset;
    view->uploadable = (uint8_t)(palette->flag == 0u);
    return RECVX_EFFECT_OK;
}

int recvx_effect_runtime_decode_source_palette(
    const unsigned char *data, size_t size,
    const RecvxEffectRuntimeManifest *manifest, size_t texture_index,
    size_t palette_index, unsigned char *rgba, size_t rgba_size)
{
    RecvxEffectRuntimeTextureView runtime_view;
    const RecvxEffectRuntimeTexture *texture;
    int error;

    error = recvx_effect_runtime_texture_view(data, size, manifest, texture_index,
                                              palette_index, &runtime_view);
    if (error != RECVX_EFFECT_OK)return error;
    texture = runtime_view.texture;
    if (texture->payload_offset > size || texture->chunk_offset > texture->payload_offset)
        return RECVX_EFFECT_BAD_CHUNK;
    TextureAlphaPrepared *prepared=texture_alpha_prepare(data,size,texture);
    if(!prepared)return RECVX_EFFECT_BAD_CHUNK;
    const int accepted=texture_alpha_accept(prepared) &&
        texture_alpha_decode(prepared->data,prepared->size,&prepared->texture,
            palette_index,rgba,rgba_size);
    texture_alpha_destroy(prepared);
    return accepted ? RECVX_EFFECT_OK : RECVX_EFFECT_BAD_CHUNK;
}

int recvx_effect_runtime_decode_indexed(const unsigned char *data,size_t size,
    const RecvxEffectRuntimeManifest *manifest,size_t texture_index,size_t palette_index,
    unsigned char *rgba,size_t rgba_size)
{
    RecvxEffectRuntimeTextureView view;
    const int result=recvx_effect_runtime_texture_view(data,size,manifest,
        texture_index,palette_index,&view);
    if(result || !view.uploadable)return result ? result : RECVX_EFFECT_BAD_CHUNK;
    return recvx_effect_runtime_decode_source_palette(data,size,manifest,
        texture_index,palette_index,rgba,rgba_size);
}

int recvx_effect_runtime_validate_indexed(
    const unsigned char *data, size_t size,
    const RecvxEffectRuntimeManifest *manifest)
{
    unsigned uploadable = 0;
    unsigned flagged = 0;
    if (!data || !manifest)
        return RECVX_EFFECT_BAD_ARGUMENT;
    for (size_t i = 0; i < manifest->texture_count; ++i)
    {
        const RecvxEffectRuntimeTexture *texture = &manifest->textures[i];
        if (!texture_is_indexed_non_vq(texture))
            continue;
        for (size_t palette = 0; palette < texture->palette_count; ++palette)
        {
            RecvxEffectRuntimeTextureView view;
            int error = recvx_effect_runtime_texture_view(data, size, manifest, i, palette,
                                                          &view);
            if (error != RECVX_EFFECT_OK)
                return error;
            if (view.uploadable)
                ++uploadable;
            else
                ++flagged;
        }
    }
    if (uploadable != manifest->texture_unit_count || flagged != 2u)
        return RECVX_EFFECT_BAD_CHUNK;
    return RECVX_EFFECT_OK;
}

int recvx_effect_runtime_stage_palette_banks(
    const unsigned char *data, size_t size,
    const RecvxEffectRuntimeManifest *manifest,
    RecvxEffectPaletteBankSnapshot *snapshot)
{
    if (!data || !manifest || !snapshot)
        return RECVX_EFFECT_BAD_ARGUMENT;
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->next_dynamic_bank = manifest->dynamic_bank_end;
    for (size_t i = 0; i < manifest->texture_count; ++i)
    {
        const RecvxEffectRuntimeTexture *texture = &manifest->textures[i];
        size_t stride;
        uint16_t word_count;
        if (!texture_is_indexed_non_vq(texture))
            continue;
        stride = texture->image_type == 4u ? 128u : 1024u;
        word_count = texture->image_type == 4u ? 16u : 256u;
        for (size_t palette_index = 0; palette_index < texture->palette_count;
             ++palette_index)
        {
            RecvxEffectRuntimeTextureView view;
            uint16_t bank;
            uint32_t destination;
            int error = recvx_effect_runtime_texture_view(data, size, manifest, i,
                                                          palette_index, &view);
            if (error != RECVX_EFFECT_OK ||
                snapshot->upload_count >= RECVX_EFFECT_RUNTIME_MAX_PALETTES)
                return error != RECVX_EFFECT_OK ? error : RECVX_EFFECT_BAD_CHUNK;
            /* Consume the parser's accepted result; never allocate banks a
             * second time or restart at32 for a later room stream. */
            bank = view.palette->resolved_bank;
            if (view.palette_bank == 255u) ++snapshot->dynamic_count;
            if (!palette_destination_ok(bank, view.palette_offset, word_count) ||
                (size_t)texture->clut_offset + (palette_index + 1u) * stride > size)
                return RECVX_EFFECT_BAD_CHUNK;
            destination = (uint32_t)bank * 16u + view.palette_offset;
            for (unsigned word = 0; word < word_count; ++word)
            {
                if (snapshot->written[destination + word])
                    ++snapshot->overlap_words;
                snapshot->written[destination + word] = 1;
            }
            if (texture->image_type == 4u)
                stage_clut4(&snapshot->words[destination],
                            data + texture->clut_offset + palette_index * stride);
            else
                stage_clut8(&snapshot->words[destination],
                            data + texture->clut_offset + palette_index * stride);
            {
                RecvxEffectPaletteBankUpload *upload =
                    &snapshot->uploads[snapshot->upload_count++];
                upload->global_index = texture->global_index;
                upload->runtime_identity = recvx_effect_texture_identity(
                    texture->global_index, (uint8_t)bank);
                upload->source_offset = texture->clut_offset +
                                        (uint32_t)(palette_index * stride);
                upload->destination_word = destination;
                upload->bank = bank;
                upload->offset = view.palette_offset;
                upload->word_count = word_count;
                upload->flag = view.palette_flag;
                upload->image_type = texture->image_type;
            }
        }
    }
    return RECVX_EFFECT_OK;
}

int recvx_effect_runtime_stage_source_palettes(
    const unsigned char *data, size_t size,
    const RecvxEffectRuntimeManifest *manifest,
    RecvxEffectPaletteBankSnapshot *snapshot)
{
    int result = recvx_effect_runtime_stage_palette_banks(data, size, manifest, snapshot);
    if (result) return result;
    RecvxEffectPaletteOwner owner = { NULL, snapshot->words, snapshot->written, NULL, NULL };
    for (unsigned t = 0; t < manifest->texture_count; ++t) {
        const RecvxEffectRuntimeTexture *texture = &manifest->textures[t];
        if (!texture_is_indexed_non_vq(texture)) continue;
        TextureAlphaPrepared *prepared=texture_alpha_prepare(data,size,texture);
        if(!prepared)return RECVX_EFFECT_BAD_CHUNK;
        if(!texture_alpha_accept(prepared)){texture_alpha_destroy(prepared);return RECVX_EFFECT_BAD_CHUNK;}
        for (unsigned p = 0; p < texture->palette_count; ++p) {
            const size_t index = (size_t)texture->palette_first + p;
            if (index >= manifest->palette_count){texture_alpha_destroy(prepared);return RECVX_EFFECT_BAD_CHUNK;}
            result = effect_source_palette_write(prepared->data,prepared->size,&prepared->texture,p,
                &manifest->palettes[index], &owner);
            if (result){texture_alpha_destroy(prepared);return result;}
        }
        texture_alpha_destroy(prepared);
    }
    return RECVX_EFFECT_OK;
}

unsigned recvx_effect_polygon_draws(const RecvxEffectRuntimeManifest *m,
    const RecvxEffectRuntimeModel *model,const float matrix[16],int texture_base,
    RecvxEffect3DDraw *draws,unsigned capacity)
{
    unsigned count=0;
    if(!m || !model || !matrix || (!draws && capacity) || model->triangle_count || !model->strip_count ||
       model->plist_command_first+model->plist_command_count>m->cnk_command_count ||
       model->vertex_first+model->vertex_count>m->cnk_vertex_count ||
       model->strip_first+model->strip_count>m->cnk_strip_count)return UINT32_MAX;
    uint32_t diffuse=UINT32_MAX;unsigned tex=UINT32_MAX;
    for(unsigned c=model->plist_command_first;c<(unsigned)model->plist_command_first+model->plist_command_count;++c) {
        const RecvxEffectCnkCommand *command=&m->cnk_commands[c];
        if(command->opcode==0x13)diffuse=command->diffuse_bgra;
        else if(command->opcode==8)tex=command->value0;
        else if(command->opcode==0x42) {
            if(tex==UINT32_MAX || texture_base<0 ||
               (unsigned)(texture_base)+tex>=m->texture_slot_count){return UINT32_MAX;}
            for(unsigned s=model->strip_first;s<(unsigned)model->strip_first+model->strip_count;++s) {
                const RecvxEffectCnkStrip *strip=&m->cnk_strips[s];
                if(strip->source_command!=c)continue;
                const unsigned n=strip->corner_count<0?-(int)strip->corner_count:strip->corner_count;
                if(n<3 || strip->corner_first+n>m->cnk_strip_corner_count){return UINT32_MAX;}
                for(unsigned k=2;k<n;++k) {
                    const unsigned flip=((k-2)&1u)^(strip->corner_count<0);
                    const unsigned order[4]={k-2+flip,k-1-flip,k,k};
                    RecvxEffect3DDraw scratch; RecvxEffect3DDraw *d=count<capacity?&draws[count]:&scratch;
                    ++count;memset(d,0,sizeof(*d));d->draw_enabled=1;d->color=UINT32_MAX;d->texture_stream=UINT32_MAX-1u;
                    d->scale[0]=d->scale[1]=d->scale[2]=1;
                    d->id=0;d->world_space=1;d->vertex_colors=1;
                    d->texture_slot=(uint16_t)(texture_base+tex);
                    d->blend_source=8;d->blend_destination=6;
                    for(unsigned j=0;j<4;++j) {
                        const RecvxEffectCnkStripCorner *corner=&m->cnk_strip_corners[strip->corner_first+order[j]];
                        const RecvxEffectCnkVertex *v=NULL;
                        for(unsigned i=model->vertex_first;i<(unsigned)model->vertex_first+model->vertex_count;++i)
                            if(m->cnk_vertices[i].vertex_index==corner->vertex_index){v=&m->cnk_vertices[i];break;}
                        if(!v){return UINT32_MAX;}
                        struct {float x,y,z;} p={v->x,v->y,v->z},out,normal={v->nx,v->ny,v->nz};
                        for(unsigned axis=0;axis<3;++axis)((float *)&out)[axis]=p.x*matrix[axis]+p.y*matrix[4+axis]+p.z*matrix[8+axis]+matrix[12+axis];memcpy(d->local_position[j],&out,12);
                        /* UVH uses the same unsigned 1/1023 conversion as the
                         * existing PS2 room CNK decoder. */
                        d->uv[j][0]=corner->u*0.0009775171f;d->uv[j][1]=corner->v*0.0009775171f;
                        for(unsigned axis=0;axis<3;++axis)((float *)&out)[axis]=normal.x*matrix[axis]+normal.y*matrix[4+axis]+normal.z*matrix[8+axis];
                        const float length=sqrtf(out.x*out.x+out.y*out.y+out.z*out.z);
                        const float dot=length>0?(out.y*0.3f+out.z*0.7f)/(length*sqrtf(0.58f)):0;
                        const float light=0.2f+0.7f*fmaxf(0,dot);
                        uint32_t color=0x80000000u;
                        for(unsigned shift=0;shift<24;shift+=8)
                            color|=(uint32_t)(light*((diffuse>>shift)&255u))<<shift;
                        d->corner_color[j]=color;
                    }
                }
            }
        } else if(command->opcode!=255){return UINT32_MAX;}
    }
    return count;
}
