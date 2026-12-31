#include "versions/ps2/runtime/room_resource.h"
#include "versions/ps2/runtime/actor_graph_room_api.h"
#include "versions/ps2/runtime/camera.h"
#include "versions/ps2/runtime/player_control.h"
#include "game/camera_target.h"

#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <limits.h>
#include <stddef.h>

#include "camera_view_host.inc"

static int range_ok(size_t offset, size_t bytes, size_t size);
static int fail(char *error, size_t error_size, const char *message, int code);
static uint32_t u32(const unsigned char *p);
static float f32(const unsigned char *p);
static RecvxRoomEnemyModel *recvx_room_parent_model(RecvxRoomRuntimeView *room, uint32_t slot);

int recvx_room_project_rdt_header(const unsigned char *data, size_t size,
                                  RecvxRoomRdtHeaderProjection *header,
                                  char *error, size_t error_size)
{
    RecvxRoomRdtHeaderProjection staged;
    if (error && error_size) *error = 0;
    if (!data || !header)
        return fail(error, error_size, "invalid RDT header arguments", RECVX_ROOM_BAD_ARGUMENT);
    if (size < 36u)
        return fail(error, error_size, "RDT header truncated", RECVX_ROOM_TRUNCATED);
    memset(&staged, 0, sizeof(staged));
    staged.version = f32(data);
    staged.root_offset = u32(data + 16u);
    staged.data_offset = u32(data + 20u);
    staged.motion_offset = u32(data + 24u);
    staged.event_offset = u32(data + 28u);
    staged.texture_offset = u32(data + 32u);
    if (!(staged.version >= 1.72f && staged.version < 100.0f))
        return fail(error, error_size, "unsupported RDT version", RECVX_ROOM_BAD_VERSION);
    if (!range_ok(staged.root_offset, 1004u, size) ||
        !range_ok(staged.data_offset, 4u, size) ||
        !range_ok(staged.event_offset, 4u, size) ||
        !range_ok(staged.texture_offset, 4u, size))
        return fail(error, error_size, "RDT required offset out of bounds", RECVX_ROOM_BAD_OFFSET);
    /* bhFinishRoom consumes hed02 as the shared motion-table owner. A zero
     * offset cannot form that source view and remains an explicit rejection. */
    if (!staged.motion_offset || !range_ok(staged.motion_offset, 4u, size))
        return fail(error, error_size, "RDT motion offset out of bounds", RECVX_ROOM_BAD_OFFSET);
    *header = staged;
    return RECVX_ROOM_OK;
}

static int room_enemy_texture_stream(const RecvxRoomRuntimeView *runtime,
    unsigned enemy_index, unsigned model_variant, uint32_t *stream,
    RecvxMldBlockView *texture_model, RecvxRoomRuntimeView *building,
    char *error, size_t error_size)
{
    struct {
        uint16_t id;
        uint8_t version;
        unsigned ordinal;
        uint32_t stream;
        RecvxMldBlockView model;
    } owners[256];
    unsigned owner_count = 0, next = 1;
    if (error && error_size) *error = 0;
    if (!runtime || !runtime->resource || !runtime->resource->data || !stream ||
        runtime->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        (enemy_index != UINT32_MAX && (enemy_index >= runtime->enemy_count ||
            model_variant >= RECVX_ROOM_ENEMY_MAX_MODELS ||
            model_variant >= runtime->enemy_models[enemy_index].model_count)))
        return fail(error,error_size,"invalid enemy texture owner",RECVX_ROOM_BAD_ARGUMENT);
    if (runtime->model_texture_owner_map_valid && enemy_index != UINT32_MAX) {
        const uint32_t cached = runtime->enemy_texture_stream[enemy_index][model_variant];
        if (cached != UINT32_MAX && (cached >= runtime->texture_owner_stream_count ||
            cached >= RECVX_ROOM_RUNTIME_MAX_TEXTURES ||
            !runtime->model_texture_owner[cached].data))
            return fail(error,error_size,"enemy texture owner map invalid",RECVX_ROOM_BAD_OFFSET);
        *stream = cached; /* UINT32_MAX is a legal source NULL TEXLIST. */
        if (texture_model) {
            if (cached == UINT32_MAX) memset(texture_model, 0, sizeof(*texture_model));
            else *texture_model = runtime->model_texture_owner[cached];
        }
        return RECVX_ROOM_OK;
    }
    const RecvxRoomResourceView *room = runtime->resource;
    for (unsigned e=0; e<runtime->enemy_count; ++e) {
        const RecvxRoomEnemyContainer *enemy = &runtime->enemy_models[e];
        unsigned ordinal = 0;
        unsigned inherited_stream = UINT32_MAX;
        RecvxMldBlockView inherited_model = {0};
        if (enemy->model_count > RECVX_ROOM_ENEMY_MAX_MODELS)
            return fail(error,error_size,"enemy texture model count invalid",RECVX_ROOM_BAD_ARGUMENT);
        for (unsigned m=0; m<enemy->model_count; ++m) {
            RecvxMldBlockView block = {0};
            if (!range_ok(enemy->models[m].offset, enemy->models[m].size, room->size) ||
                recvx_effect_parse_mld(room->data + enemy->models[m].offset,
                                       enemy->models[m].size, &block))
                return fail(error,error_size,"enemy texture model invalid",RECVX_ROOM_BAD_MODEL);
            uint32_t selected_stream = UINT32_MAX;
            RecvxMldBlockView selected_model = {0};
            if (block.texture_offset != UINT32_MAX) {
                unsigned owner = 0;
                for (; owner < owner_count; ++owner)
                    if (owners[owner].id == runtime->enemies[e].id &&
                        owners[owner].version == runtime->enemies[e].model_version &&
                        owners[owner].ordinal == ordinal) break;
                if (owner == owner_count) {
                    if (owner_count >= 256u || next >= runtime->texture_count)
                        return fail(error,error_size,"enemy texture stream unavailable",RECVX_ROOM_BAD_OFFSET);
                    owners[owner_count].id = runtime->enemies[e].id;
                    owners[owner_count].version = runtime->enemies[e].model_version;
                    owners[owner_count].ordinal = ordinal;
                    owners[owner_count].model = block;
                    owners[owner_count++].stream = next;
                    if (building) building->model_texture_owner[next] = block;
                    ++next;
                }
                selected_stream = owners[owner].stream;
                /* bhSetEneMdl aliases texP to the first registered owner. */
                selected_model = owners[owner].model;
                inherited_stream = selected_stream;
                inherited_model = selected_model;
                ++ordinal;
            } else {
                selected_stream = inherited_stream;
                selected_model = inherited_model;
            }
            if (building) building->enemy_texture_stream[e][m] = selected_stream;
            if (e == enemy_index && m == model_variant) {
                /* bhSetEneMdl leaves leading texture-less parts unbound.
                 * Registration accepts that absence; drawable requests below
                 * still require a real owner and never fabricate a stream. */
                *stream = selected_stream;
                if (texture_model) *texture_model = selected_model;
                return RECVX_ROOM_OK;
            }
        }
    }
    if (enemy_index == UINT32_MAX) {
        *stream = next;
        return RECVX_ROOM_OK;
    }
    return fail(error,error_size,"enemy texture owner not found",RECVX_ROOM_REQUIRED);
}

int recvx_room_enemy_texture_owner(const RecvxRoomRuntimeView *runtime,
    unsigned enemy_index, unsigned model_variant, uint32_t *stream,
    RecvxMldBlockView *texture_model, char *error, size_t error_size)
{
    if (!stream || enemy_index == UINT32_MAX)
        return fail(error,error_size,"invalid enemy texture owner",RECVX_ROOM_BAD_ARGUMENT);
    return room_enemy_texture_stream(runtime, enemy_index, model_variant,
        stream, texture_model, NULL, error, error_size);
}

int recvx_room_enemy_texture_stream(const RecvxRoomRuntimeView *runtime,
    unsigned enemy_index, unsigned model_variant, uint32_t *stream,
    RecvxMldBlockView *texture_model, char *error, size_t error_size)
{
    uint32_t selected_stream = UINT32_MAX;
    RecvxMldBlockView selected_model = {0};
    if (!stream || enemy_index == UINT32_MAX)
        return fail(error,error_size,"invalid enemy texture owner",RECVX_ROOM_BAD_ARGUMENT);
    const int result = room_enemy_texture_stream(runtime, enemy_index, model_variant,
        &selected_stream, texture_model ? &selected_model : NULL, NULL, error, error_size);
    if (result != RECVX_ROOM_OK) return result;
    if (selected_stream == UINT32_MAX)
        return fail(error,error_size,"enemy model has no texture owner",RECVX_ROOM_REQUIRED);
    *stream = selected_stream;
    if (texture_model) *texture_model = selected_model;
    return RECVX_ROOM_OK;
}

static int room_entity_texture_stream(const RecvxRoomRuntimeView *runtime,
    int item, unsigned index, uint32_t *stream, char *error, size_t error_size);

static int room_entity_texture_walk(const RecvxRoomRuntimeView *runtime,
    int item, unsigned index, uint32_t *stream, RecvxRoomRuntimeView *building,
    uint32_t next, char *error, size_t error_size);

/* Project the source alias/order walk once. Stream identities and first
 * TEXLIST models share one room owner; CPU pixels/GPU resources stay with
 * Monitor. Failed construction retains its prefix with validity unpublished. */
static int room_build_texture_owner_map(RecvxRoomRuntimeView *runtime,
    char *error, size_t error_size)
{
    if (!runtime || !runtime->resource || !runtime->resource->data)
        return fail(error, error_size, "room texture owner map arguments invalid", RECVX_ROOM_BAD_ARGUMENT);
    for (unsigned e = 0; e < RECVX_ROOM_RUNTIME_MAX_ENEMIES; ++e)
        for (unsigned m = 0; m < RECVX_ROOM_ENEMY_MAX_MODELS; ++m)
            runtime->enemy_texture_stream[e][m] = UINT32_MAX;
    for (unsigned i = 0; i < RECVX_ROOM_RUNTIME_MAX_OBJECTS; ++i)
        runtime->object_texture_stream[i] = UINT32_MAX;
    for (unsigned i = 0; i < RECVX_ROOM_RUNTIME_MAX_ITEMS; ++i)
        runtime->item_texture_stream[i] = UINT32_MAX;
    for (unsigned i = 0; i < 450u; ++i)
        runtime->effect_texture_stream[i] = UINT32_MAX;
    memset(runtime->model_texture_owner, 0, sizeof(runtime->model_texture_owner));
    runtime->texture_owner_stream_count = 0;
    runtime->effect_texture_first = runtime->effect_texture_total = 0;
    runtime->model_texture_owner_map_valid = 0;
    runtime->effect_texture_owner_map_valid = 0;
    runtime->effect_texture_attempted = 0;
    runtime->effect_texture_accepted = 0;
    runtime->effect_textures = NULL;

    /* The source consumes main stream0 even when its TEXLIST is NULL.
     * Validate the empty stream at plan and publication time. */
    runtime->model_texture_owner[0] = runtime->resource->model;
    uint32_t next = 1;
    int result = room_enemy_texture_stream(runtime, UINT32_MAX, 0, &next,
        NULL, runtime, error, error_size);
    if (result != RECVX_ROOM_OK) return result;
    result = room_entity_texture_walk(runtime, 2, 0, &next, runtime, next,
        error, error_size);
    if (result != RECVX_ROOM_OK) return result;
    runtime->texture_owner_stream_count = next;
    runtime->model_texture_owner_map_valid = 1;
    return RECVX_ROOM_OK;
}

int recvx_room_light_project(const float point[3], const float aspect[2],
    float distance, const float offset[2], float screen[2])
{
    if (!point || !aspect || !offset || !screen || !isfinite(distance) ||
        !isfinite(point[2]) || point[2] == 0) return RECVX_ROOM_BAD_ARGUMENT;
    const float quotient = distance / point[2];
    if (!isfinite(quotient)) return RECVX_ROOM_BAD_MODEL;
    float staged[2];
    for (unsigned axis = 0; axis < 2; ++axis) {
        const float scaled = aspect[axis] * point[axis];
        if (!isfinite(point[axis]) || !isfinite(aspect[axis]) || !isfinite(offset[axis]) ||
            !isfinite(scaled)) return RECVX_ROOM_BAD_MODEL;
        staged[axis] = scaled * quotient + offset[axis];
        if (!isfinite(staged[axis])) return RECVX_ROOM_BAD_MODEL;
    }
    memcpy(screen, staged, sizeof(staged));
    return RECVX_ROOM_OK;
}

int recvx_room_light_screen_visible(uint32_t cut_flags, int32_t cut_frame,
    float screen_x, float screen_y, float offset_x, float offset_y, int *visible)
{
    if (!visible) return RECVX_ROOM_BAD_ARGUMENT;
    if (!(cut_flags & 0x10u)) { *visible = 1; return RECVX_ROOM_OK; }
    if (!isfinite(screen_x) || !isfinite(screen_y) || !isfinite(offset_x) || !isfinite(offset_y))
        return RECVX_ROOM_BAD_ARGUMENT;
    const float margin = 2.0f * (uint8_t)cut_frame;
    const float left = (-margin + offset_x) - 320.0f;
    const float right = ((640.0f + margin) + offset_x) - 320.0f;
    const float top = (-margin + offset_y) - 240.0f;
    const float bottom = ((480.0f + margin) + offset_y) - 240.0f;
    if (!isfinite(left) || !isfinite(right) || !isfinite(top) || !isfinite(bottom))
        return RECVX_ROOM_BAD_ARGUMENT;
    *visible = screen_x >= left && screen_x <= right && screen_y >= top && screen_y <= bottom;
    return RECVX_ROOM_OK;
}

int recvx_room_select_light(const RecvxRoomLightView *light, int eligible,
    int point_visible, RecvxRoomLightSelection *selection)
{
    if (!light || !selection || (eligible != 0 && eligible != 1) ||
        (point_visible != 0 && point_visible != 1) || selection->point_count > 3u)
        return RECVX_ROOM_BAD_ARGUMENT;
    if (!eligible) return RECVX_ROOM_OK;
    if (light->source == 2 && !selection->directional) selection->directional = light;
    if (light->source == 4 && selection->point_count < 3u && point_visible)
        selection->points[selection->point_count++] = light;
    return RECVX_ROOM_OK;
}

int recvx_room_select_lights(const RecvxRoomRuntimeView *room, int event_camera,
    const uint8_t *room_point_visible, RecvxRoomLightSelection *selection)
{
    if (!room || !selection || (event_camera != 0 && event_camera != 1) ||
        room->light_count > RECVX_ROOM_RUNTIME_MAX_LIGHTS ||
        room->event_light_count > RECVX_ROOM_RUNTIME_MAX_LIGHTS ||
        (!event_camera && room->light_count && !room_point_visible)) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomLightSelection staged = {0};
    if (event_camera && room->light_count < 4u) return RECVX_ROOM_REQUIRED;
    if (!event_camera)
        for (uint32_t i = 0; i < room->light_count; ++i)
            if (room_point_visible[i] > 1u) return RECVX_ROOM_BAD_ARGUMENT;
    const uint32_t base_count = event_camera ? 4u : room->light_count;
    const uint32_t count = base_count + (event_camera ? room->event_light_count : 0u);
    for (uint32_t i = 0; i < count; ++i) {
        const RecvxRoomLightView *light = i < base_count ? &room->lights[i] : &room->event_lights[i - base_count];
        if (recvx_room_select_light(light, (light->flags & 3u) == 3u,
            event_camera || room_point_visible[i], &staged)) return RECVX_ROOM_BAD_ARGUMENT;
    }
    *selection = staged;
    return RECVX_ROOM_OK;
}

int recvx_room_light_link_enemy(RecvxRoomLightView *light, uint32_t special_flags,
    const RecvxRoomRuntimeView *room)
{
    if (!light || !room) return RECVX_ROOM_BAD_ARGUMENT;
    if ((light->flags & 3u) != 3u || light->link_flags != 2) return RECVX_ROOM_OK;
    if (light->link_number < 0 || (uint32_t)light->link_number >= room->enemy_count ||
        room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES) return RECVX_ROOM_BAD_ARGUMENT;
    const uint32_t record = (uint32_t)light->link_number;
    const uint32_t slot = room->enemy_pool_slot[record];
    if (slot >= room->enemy_pool_count || slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES)
        return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxRoomEntityState *parent = &room->enemy_state[slot];
    RecvxRoomLightView staged = *light;
    if (!(parent->flags & 1u)) {
        staged.flags &= ~3u;
    } else {
        const float *matrix = parent->matrix;
        if (light->link_object < 0) return RECVX_ROOM_BAD_ARGUMENT;
        if (light->link_object) {
            const RecvxRoomEnemyContainer *container = &room->enemy_models[record];
            const uint32_t model = room->actor_state[slot].model_number;
            if (model >= container->model_count || model >= RECVX_ROOM_ENEMY_MAX_MODELS)
                return RECVX_ROOM_REQUIRED;
            const RecvxRoomEnemyModel *active = &container->models[model];
            RecvxRoomObjectWork *work = active->face_hierarchy ?
                RECVX_ROOM_FACE_WORK(active->face_hierarchy) : active->object_work;
            const uint32_t work_count = active->face_hierarchy ? active->face_hierarchy->count : active->object_count;
            if (!work || (uint32_t)light->link_object >= work_count)
                return RECVX_ROOM_REQUIRED;
            matrix = work[light->link_object].matrix;
        }
        staged.link_flags = 1;
        const int result = recvx_room_light_link_player(&staged, parent->flags, special_flags, matrix);
        if (result) return result;
        staged.link_flags = 2;
    }
    *light = staged;
    return RECVX_ROOM_OK;
}

int recvx_room_light_link_object(RecvxRoomLightView *light,uint32_t special_flags,
    const RecvxRoomRuntimeView *room)
{
    if(!light || !room)return RECVX_ROOM_BAD_ARGUMENT;
    if((light->flags&3u)!=3u || (light->link_flags!=3 && light->link_flags!=4))return RECVX_ROOM_OK;
    const unsigned item=light->link_flags==4;
    const uint32_t count=item?room->item_count:room->object_count;
    if(light->link_number<0 || (uint32_t)light->link_number>=count)return RECVX_ROOM_BAD_ARGUMENT;
    const unsigned index=(unsigned)light->link_number;
    const RecvxRoomEntityState *parent=item?room->item_state+index:room->object_state+index;
    const RecvxRoomEntityView *model=item?room->items+index:room->objects+index;
    RecvxRoomLightView staged=*light;
    if(!(parent->flags&1u))staged.flags&=~3u;
    else {
        const float *matrix=parent->matrix;
        if(light->link_object<0)return RECVX_ROOM_BAD_ARGUMENT;
        if(light->link_object) {
            if(!model->object_work || (uint32_t)light->link_object>=model->model_object_count)return RECVX_ROOM_REQUIRED;
            matrix=model->object_work[light->link_object].matrix;
        }
        staged.link_flags=1;
        const int result=recvx_room_light_link_player(&staged,parent->flags,special_flags,matrix);
        if(result)return result;
        staged.link_flags=light->link_flags;
    }
    *light=staged;return RECVX_ROOM_OK;
}

int recvx_room_light_flicker_sys(RecvxRoomLightView *light, uint32_t special_flags,
    uint32_t *random_state,const uint32_t *thunder)
{
    if (!light) return RECVX_ROOM_BAD_ARGUMENT;
    if ((light->flags & 3u) != 3u || !(special_flags & 0x80u)) return RECVX_ROOM_OK;
    if(light->type==101u)return recvx_room_light101_source(light);
    if(light->type<=6u || (light->type>=8u && light->type<=13u) || light->type==100u)
        return recvx_room_light_lamp_source(light,random_state);
    if(light->type==7u)return recvx_room_light_thunder_source(light,thunder);
    /* No matching source case: retain the base color and do not touch the
     * mode/counters or consume RNG. Link/selection still follow in Monitor. */
    const float base[3] = {light->r, light->g, light->b};
    for (unsigned axis = 0; axis < 3; ++axis)
        if (!isfinite(base[axis])) return RECVX_ROOM_BAD_MODEL;
    memcpy(light->work_color,base,sizeof(base));
    return RECVX_ROOM_OK;
}
int recvx_room_light_flicker(RecvxRoomLightView *light,uint32_t special_flags,
    uint32_t *random_state)
{
    return recvx_room_light_flicker_sys(light,special_flags,random_state,NULL);
}
int recvx_room_light_link_player(RecvxRoomLightView *light, uint32_t player_flags,
    uint32_t special_flags, const float matrix[16])
{
    if (!light) return RECVX_ROOM_BAD_ARGUMENT;
    if ((light->flags & 3u) != 3u || light->link_flags != 1) return RECVX_ROOM_OK;
    if (!(player_flags & 1u)) {
        light->flags &= ~3u;
        return RECVX_ROOM_OK;
    }
    if (!matrix) return RECVX_ROOM_BAD_ARGUMENT;
    float position[3];
    for (unsigned axis = 0; axis < 3; ++axis) {
        position[axis] = matrix[axis] * light->lx + matrix[4 + axis] * light->ly +
            matrix[8 + axis] * light->lz + matrix[12 + axis];
        if (!isfinite(position[axis])) return RECVX_ROOM_BAD_ARGUMENT;
    }
    light->px = position[0]; light->py = position[1]; light->pz = position[2];
    if (special_flags & 0x80u) memcpy(light->work_position, position, sizeof(position));
    return RECVX_ROOM_OK;
}

static uint16_t u16(const unsigned char *p) { return (uint16_t)p[0] | (uint16_t)p[1] << 8; }
static uint32_t u32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static float f32(const unsigned char *p)
{
    uint32_t bits = u32(p); float value; memcpy(&value, &bits, sizeof(value)); return value;
}
static int range_ok(size_t offset, size_t bytes, size_t size)
{ return offset <= size && bytes <= size - offset; }
static int fail(char *error, size_t error_size, const char *message, int code)
{
    if (error && error_size) snprintf(error, error_size, "%s", message);
    return code;
}

typedef char RecvxCollisionHostSizeCheck[sizeof(RecvxRoomCollisionRecord) == 36 ? 1 : -1];
_Static_assert(sizeof(void *) != 8 || sizeof(RecvxRoomActorState) == 432,
               "Audited host actor subset, never a serialized BH_PWORK");

#include "room_collision_reset.inc"

int recvx_room_bind_collision(const RecvxRoomResourceView *room,
                               RecvxRoomCollisionRecord *storage, size_t capacity,
                               RecvxRoomCollisionView *out, char *error, size_t error_size)
{
    RecvxRoomCollisionView parsed = {0};
    uint32_t offsets[3];
    size_t total = 0;
    if (error && error_size) *error = 0;
    if (!room || !room->data || !out || !range_ok(room->root_offset, 36, room->size))
        return fail(error, error_size, "collision root invalid", RECVX_ROOM_BAD_ARGUMENT);
    for (unsigned group = 0; group < 3; ++group) {
        if (out->counts[group] || out->records[group]) return RECVX_ROOM_BAD_ARGUMENT;
        parsed.counts[group] = room->counts[6+group];
        offsets[group] = u32(room->data+room->root_offset+24+group*4);
        if (parsed.counts[group] > room->size/36 ||
            !range_ok(offsets[group], (size_t)parsed.counts[group]*36, room->size))
            return fail(error, error_size, "collision records truncated", RECVX_ROOM_BAD_OFFSET);
        total += parsed.counts[group];
    }
    if (total > INT_MAX || total > capacity || (total && !storage))
        return fail(error, error_size, "collision storage too small", RECVX_ROOM_BAD_ARGUMENT);
    /* Validate the whole import before mutating caller storage. */
    for (unsigned pass = 0; pass < 2; ++pass) {
        size_t cursor = 0;
        for (unsigned group = 0; group < 3; ++group) {
            for (unsigned i = 0; i < parsed.counts[group]; ++i) {
                const unsigned char *raw = room->data+offsets[group]+(size_t)i*36;
                RecvxRoomCollisionRecord record = {0};
                record.flags = raw[0]; record.type = raw[1]; record.id = raw[2];
                record.floor = (int8_t)raw[3];
                record.attributes = u32(raw+4);
                for (unsigned axis = 0; axis < 3; ++axis) {
                    record.position[axis] = f32(raw+8+axis*4);
                    record.extent[axis] = f32(raw+20+axis*4);
                    if (!isfinite(record.position[axis]) || !isfinite(record.extent[axis]))
                        return fail(error, error_size, "collision scalar nonfinite", RECVX_ROOM_BAD_MODEL);
                }
                memcpy(record.parameters, raw+32, 4);
                if (!pass) {
                    /* Validate source rounding on a local record before any
                     * caller storage changes; pass1 retains raw decoded fields. */
                    RecvxRoomCollisionView single = {0}, empty = {0};
                    single.counts[group] = 1;
                    single.records[group] = &record;
                    source_bhResetAtariAttr(&single, &empty);
                    if (!isfinite(record.extent[0]) || !isfinite(record.extent[2]))
                        return fail(error, error_size, "collision rounded extent nonfinite", RECVX_ROOM_BAD_MODEL);
                }
                if (pass) storage[cursor+i] = record;
            }
            parsed.records[group] = parsed.counts[group] ? storage+cursor : NULL;
            cursor += parsed.counts[group];
        }
    }
    RecvxRoomCollisionView dynamic = {0};
    /* Current entry has no dynamic producers; actor source owns later tables.
     * Execute the complete source body once on accepted decoded room work. */
    source_bhResetAtariAttr(&parsed, &dynamic);
    *out = parsed;
    return RECVX_ROOM_OK;
}

int recvx_room_collision_resolve(RecvxRoomRuntimeView *room, unsigned group,
    unsigned index, RecvxRoomCollisionRecord **record)
{
    if (!record) return RECVX_ROOM_BAD_ARGUMENT;
    *record = NULL;
    if (!room || group >= 3u) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomCollisionView *collision = &room->collision;
    if (index < collision->counts[group]) {
        if (!collision->records[group]) return RECVX_ROOM_REQUIRED;
        *record = &collision->records[group][index];
        return RECVX_ROOM_OK;
    }
    /* Original rom->etcp/walp/flrp arithmetic uses RDX addresses, not the
     * host allocation's group order. Only an exact owned record can alias. */
    const RecvxRoomResourceView *resource = room->resource;
    if (!resource || !resource->data) return RECVX_ROOM_REQUIRED;
    if (!range_ok(resource->root_offset, 36u, resource->size))
        return RECVX_ROOM_BAD_OFFSET;
    if (collision->counts[group] != resource->counts[6u + group])
        return RECVX_ROOM_REQUIRED;
    const unsigned char *root = resource->data + resource->root_offset;
    const uint32_t base = u32(root + 24u + group * 4u);
    const uint64_t address = (uint64_t)base + (uint64_t)index * 36u;
    if (!base || address > resource->size || 36u > resource->size - (size_t)address)
        return RECVX_ROOM_BAD_OFFSET;
    RecvxRoomCollisionRecord *resolved = NULL;
    unsigned owner_group = 0, owner_index = 0;
    for (unsigned candidate = 0; candidate < 3u; ++candidate) {
        const uint32_t candidate_base = u32(root + 24u + candidate * 4u);
        const uint32_t count = resource->counts[6u + candidate];
        if (!candidate_base || address < candidate_base) continue;
        const uint64_t delta = address - candidate_base;
        if (delta % 36u || delta / 36u >= count) continue;
        if (!range_ok(candidate_base, (size_t)count * 36u, resource->size))
            return RECVX_ROOM_BAD_OFFSET;
        if (collision->counts[candidate] != count || !collision->records[candidate])
            return RECVX_ROOM_REQUIRED;
        RecvxRoomCollisionRecord *borrow = &collision->records[candidate][(size_t)(delta / 36u)];
        if (resolved && resolved != borrow) return RECVX_ROOM_REQUIRED;
        resolved = borrow; owner_group = candidate; owner_index = (unsigned)(delta / 36u);
    }
    if (!resolved) return RECVX_ROOM_BAD_OFFSET;
    fprintf(stderr, "Room collision address alias: source_group=%u index=%u offset=0x%llx "
        "owner_group=%u owner_index=%u generation=%llu owner=existing-mutable-record\n",
        group, index, (unsigned long long)address, owner_group, owner_index,
        (unsigned long long)room->actor_graph_generation);
    *record = resolved;
    return RECVX_ROOM_OK;
}

int recvx_room_item_set_collision_flag(RecvxRoomRuntimeView *room, unsigned index,
    int enabled, const unsigned char *instruction)
{
    RecvxRoomCollisionRecord *record = NULL;
    const int result = recvx_room_collision_resolve(room, 1u, index, &record);
    if (!result) {
        record->flags = (uint8_t)((record->flags & 0xfeu) | (enabled != 0 ? 1u : 0u));
        return RECVX_ROOM_OK;
    }
    if (result != RECVX_ROOM_BAD_OFFSET || !room || !room->resource)
        return result;

    const RecvxRoomResourceView *view = room->resource;
    if (index == 0xffu && enabled && view->text_archive_entry == 65u) {
        /* RM3140 on both discs: the uncollected branch sets bit 0 at
         * ETC + 255 * 36, inside EVC[3].keyf[12].prm_2. Only three keys
         * play. Keep this byte in room work without exposing a new key. */
        static const unsigned char item_set[] = {0x23, 0, 0x67, 0, 0xff, 1};
        if (!view->data || !range_ok(view->root_offset, 36u, view->size) ||
            view->counts[7] != 16u || !room->collision.records[1] ||
            view->event_camera_offset != 0x3300u || view->event_camera_count != 9u ||
            !range_ok(view->event_camera_offset, 9u * 0x808u, view->size) ||
            !range_ok(view->event_offset, 0x3eu + sizeof(item_set), view->size) ||
            room->event.scd0_offset != 0x38u ||
            instruction != view->data + view->event_offset + 0x3eu ||
            memcmp(instruction, item_set, sizeof(item_set)) != 0)
            return result;

        const uint32_t etc = u32(view->data + view->root_offset + 28u);
        const size_t camera = (size_t)view->event_camera_offset + 3u * 0x808u;
        const size_t target = camera + 8u + 12u * 0x80u + 0x70u;
        if ((uint64_t)etc + index * 36u != target ||
            u16(view->data + camera + 6u) != 3u)
            return result;

        room->event_camera_unused_prm2_low = (uint8_t)(view->data[target] | 1u);
        fprintf(stderr, "Room item address alias: index=%u offset=0x%zx "
            "value=%u generation=%llu owner=inactive-camera-key\n", index, target,
            (unsigned)room->event_camera_unused_prm2_low,
            (unsigned long long)room->actor_graph_generation);
        return RECVX_ROOM_OK;
    }

    /* In both RM7030 discs the source ETC pointer is 0x58 bytes before
     * EVC0. The three authored indices touch bit 0 of key1 hidlgt[2],
     * key1 lz, and key2 py, respectively. Keep the source bytes immutable. */
    if (index < 8u || index > 10u || view->text_archive_entry != 128u ||
        view->counts[7] != 1u ||
        view->event_camera_count != 4u ||
        !range_ok(view->event_camera_offset, 4u * 0x808u, view->size))
        return result;
    const uint32_t etc_offset = u32(view->data + view->root_offset + 28u);
    if ((uint64_t)etc_offset + 0x58u != view->event_camera_offset)
        return result;

    room->event_camera_item_flag_overrides[index - 8u] = enabled ? 2u : 1u;
    return RECVX_ROOM_OK;
}

int recvx_room_bind_routes(const RecvxRoomResourceView *room,
                           RecvxRoomCollisionRecord *storage, size_t capacity,
                           RecvxRoomRouteView *out, char *error, size_t error_size)
{
    RecvxRoomRouteView parsed = {0};
    if (error && error_size) *error = 0;
    if (!room || !room->data || !out || !range_ok(room->root_offset, 48, room->size))
        return fail(error, error_size, "route root invalid", RECVX_ROOM_BAD_ARGUMENT);
    if (out->count || out->records || out->transitions)
        return fail(error, error_size, "route view already bound", RECVX_ROOM_BAD_ARGUMENT);
    /* ROMH pointer table: rutp = ptr[10], ruttp = ptr[11]; count = cnt[10]. */
    const uint32_t record_offset = u32(room->data+room->root_offset+40);
    const uint32_t table_offset = u32(room->data+room->root_offset+44);
    parsed.count = room->counts[10];
    if (parsed.count > room->size/36 ||
        !range_ok(record_offset, (size_t)parsed.count*36, room->size))
        return fail(error, error_size, "route records truncated", RECVX_ROOM_BAD_OFFSET);
    if (parsed.count > 0xFFF ||
        !range_ok(table_offset, (size_t)parsed.count*parsed.count, room->size))
        return fail(error, error_size, "route transition table truncated", RECVX_ROOM_BAD_OFFSET);
    if (parsed.count > capacity || (parsed.count && !storage))
        return fail(error, error_size, "route storage too small", RECVX_ROOM_BAD_ARGUMENT);
    for (uint32_t i = 0; i < parsed.count; ++i) {
        const unsigned char *raw = room->data+record_offset+(size_t)i*36;
        RecvxRoomCollisionRecord record = {0};
        record.flags = raw[0]; record.type = raw[1]; record.id = raw[2];
        record.floor = (int8_t)raw[3];
        record.attributes = u32(raw+4);
        for (unsigned axis = 0; axis < 3; ++axis) {
            record.position[axis] = f32(raw+8+axis*4);
            record.extent[axis] = f32(raw+20+axis*4);
            if (!isfinite(record.position[axis]) || !isfinite(record.extent[axis]))
                return fail(error, error_size, "route scalar nonfinite", RECVX_ROOM_BAD_MODEL);
        }
        memcpy(record.parameters, raw+32, 4);
        storage[i] = record;
    }
    parsed.records = parsed.count ? storage : NULL;
    parsed.transitions = parsed.count ? room->data+table_offset : NULL;
    parsed.transition_bytes = parsed.count*parsed.count;
    *out = parsed;
    return RECVX_ROOM_OK;
}

int recvx_room_place_player(const RecvxRoomStateView *room, uint32_t position,
                             RecvxRoomPlayerPlacement *player, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || !player || room->position_count > RECVX_ROOM_RUNTIME_MAX_POSITIONS ||
        position >= room->position_count)
        return fail(error, error_size, "player room position invalid", RECVX_ROOM_BAD_ARGUMENT);
    const RecvxRoomPositionView *pos = &room->positions[position];
    if (!isfinite(pos->x) || !isfinite(pos->y) || !isfinite(pos->z) || !isfinite(pos->y+12.5f))
        return fail(error, error_size, "player room position nonfinite", RECVX_ROOM_BAD_MODEL);
    int floor_index = 2;
    for (unsigned i = 0; i < 31; ++i) {
        if (!isfinite(room->grand[i])) return RECVX_ROOM_BAD_MODEL;
        /* Source chooses the last qualifying index, not the nearest height. */
        if ((room->grand[i] != 0 || i == 2) && pos->y >= room->grand[i]) floor_index = i;
    }
    RecvxRoomPlayerPlacement placed = *player;
    placed.floor = (int8_t)(floor_index-2);
    if (placed.floor != player->floor) placed.previous_floor = player->floor;
    const float source[3] = {pos->x, pos->y, pos->z};
    memcpy(placed.start_position, source, sizeof(source));
    memcpy(placed.exp_player_position, source, sizeof(source));
    memcpy(placed.body_position, source, sizeof(source));
    placed.body_position[1] += 12.5f;
    memcpy(placed.previous_body_position, placed.body_position, sizeof(source));
    memcpy(placed.position, source, sizeof(source));
    placed.position[1] = room->grand[floor_index];
    memcpy(placed.global_position, placed.position, sizeof(source));
    placed.angle_y = pos->angle_y;
    placed.valid = 1;
    *player = placed;
    return RECVX_ROOM_OK;
}

static int room_effect_texture_stream_at(const RecvxRoomResourceView *view,
    uint32_t stream, uint32_t *offset, char *error, size_t error_size)
{
    const uint32_t count = u32(view->data + view->texture_offset);
    if (stream >= count)
        return fail(error, error_size, "room effect texture owner table missing", RECVX_ROOM_REQUIRED);
    const uint32_t selected = u32(view->data + (size_t)view->texture_offset + 4u + (size_t)stream * 4u);
    if (!range_ok(selected, 4u, view->size))
        return fail(error, error_size, "room effect texture stream offset invalid", RECVX_ROOM_BAD_OFFSET);
    *offset = selected;
    return RECVX_ROOM_OK;
}

#include "room_effect_registration.inc"

int recvx_room_publish_effect_texture_map(RecvxRoomRuntimeView *room, uint32_t first,
    RecvxEffectTextureOwner *owner, RecvxRoomEffectTextureStep step, void *context, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || !room->resource || !owner || !step || !room->model_texture_owner_map_valid ||
        first != room->texture_owner_stream_count)
        return fail(error, error_size, "room effect registration owner invalid", RECVX_ROOM_BAD_ARGUMENT);
    if (owner->first_slot)
        return fail(error, error_size, "room effect retirement view retained", RECVX_ROOM_REQUIRED);
    if (room->effect_texture_owner_map_valid)
        return first == room->effect_texture_first && owner == room->effect_textures ? RECVX_ROOM_OK :
            fail(error, error_size, "room effect registration first changed", RECVX_ROOM_REQUIRED);
    if (room->effect_texture_attempted)
        return fail(error, error_size, "room effect registration prefix retained; retirement required before replay", RECVX_ROOM_REQUIRED);
    const RecvxRoomResourceView *view = room->resource;
    if (!view->data || !range_ok(view->root_offset, 24u, view->size) || view->counts[5] > 256u ||
        !range_ok(view->texture_offset, 4u, view->size))
        return fail(error, error_size, "room effect registration root/table invalid", RECVX_ROOM_BAD_OFFSET);
    const uint32_t offset = u32(view->data + view->root_offset + 20u);
    const uint32_t count = u32(view->data + view->texture_offset);
    if (!range_ok(offset, (size_t)view->counts[5] * 68u, view->size) || count > 256u ||
        !range_ok((size_t)view->texture_offset + 4u, (size_t)count * 4u, view->size))
        return fail(error, error_size, "room effect registration records/table truncated", RECVX_ROOM_BAD_OFFSET);
    if (first > count)
        return fail(error, error_size, "room effect prior texture owners invalid", RECVX_ROOM_REQUIRED);
    if (owner->ef_ctb <= 0 || owner->ef_ctb > 450 || owner->ef_ct != owner->ef_ctb ||
        owner->ef_extn != 0 || owner->nbTexture != owner->ef_ctb)
        return fail(error, error_size, "room effect SYS slot baseline required", RECVX_ROOM_REQUIRED);
    room->effect_textures = owner;
    room->effect_texture_attempted = 1;
    room->effect_texture_first = first;
    const int result = source_bhSetRoomEffectTextures(room, offset, first, step, context, error, error_size);
    if (result) return result; /* Source ID and accepted CPU/GPU prefixes survive. */
    room->effect_texture_owner_map_valid = 1;
    return RECVX_ROOM_OK;
}

uint32_t recvx_room_effect_texture_stream(const RecvxRoomRuntimeView *room, uint32_t id)
{
    if (!room || !room->effect_texture_owner_map_valid || id >= 450u) return UINT32_MAX;
    const RecvxEffectTextureOwner *owner = room->effect_textures;
    if (!owner || owner->first_slot || owner->ef_ctb <= 0 || owner->ef_ct > 450 || owner->nbTexture != owner->ef_ct ||
        owner->ef_tn[id] < owner->ef_ctb || owner->ef_tn[id] > owner->ef_ct ||
        !owner->slot_count[id] || owner->slot_count[id] > (uint32_t)(owner->ef_ct - owner->ef_tn[id]))
        return UINT32_MAX;
    return room->effect_texture_stream[id];
}

int recvx_room_effect_texture_selector(const RecvxRoomRuntimeView *room, uint32_t id,
    uint32_t animation, uint32_t *stream, uint32_t *slot)
{
    if (!stream || !slot) return RECVX_ROOM_BAD_ARGUMENT;
    const uint32_t selected = recvx_room_effect_texture_stream(room, id);
    if (selected == UINT32_MAX || animation >= room->effect_textures->slot_count[id])
        return RECVX_ROOM_REQUIRED;
    const uint32_t first = (uint32_t)room->effect_textures->ef_tn[id];
    const uint32_t global = first + animation; /* ef_tn + ani_ct in original draws. */
    *stream = selected;
    *slot = global - first; /* Native list boundary; never treat stream as ef_tn. */
    return RECVX_ROOM_OK;
}

int recvx_room_effect_texture_owners(const RecvxRoomRuntimeView *room,
    uint32_t effect_stream_by_id[450], uint32_t *first, uint32_t *total,
    char *error, size_t error_size)
{
    unsigned registered_count = 0;
    uint32_t stream_count = 0;
    if (error && error_size) *error = 0;
    if (!room || !room->resource || !effect_stream_by_id || !first || !total ||
        room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS || room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS)
        return fail(error, error_size, "room effect binding invalid", RECVX_ROOM_BAD_ARGUMENT);
    if (room->effect_texture_owner_map_valid) {
        if (!room->effect_textures || room->effect_textures->first_slot)
            return fail(error, error_size, "room effect retirement view retained", RECVX_ROOM_REQUIRED);
        memcpy(effect_stream_by_id, room->effect_texture_stream, 450u * sizeof(uint32_t));
        *first = room->effect_texture_first;
        *total = room->effect_texture_total;
        return RECVX_ROOM_OK;
    }
    if (room->effect_texture_attempted)
        return fail(error, error_size, "room effect registration incomplete; retirement required", RECVX_ROOM_REQUIRED);
    for (unsigned i = 0; i < 450u; ++i) effect_stream_by_id[i] = UINT32_MAX;
    const RecvxRoomResourceView *view = room->resource;
    if (!view->data || !range_ok(view->root_offset, 24, view->size) || view->counts[5] > 256)
        return fail(error, error_size, "room effect root/count invalid", RECVX_ROOM_BAD_OFFSET);
    const uint32_t offset = u32(view->data+view->root_offset+20);
    const uint32_t count = view->counts[5];
    if (!range_ok(offset, (size_t)count*68, view->size))
        return fail(error, error_size, "room effect records truncated", RECVX_ROOM_BAD_OFFSET);
    if (!range_ok(view->texture_offset, 4u, view->size))
        return fail(error, error_size, "room effect texture table invalid", RECVX_ROOM_BAD_OFFSET);
    {
        stream_count = u32(view->data + view->texture_offset);
        if (stream_count > 256u ||
            !range_ok(view->texture_offset + 4u, (size_t)stream_count * 4u, view->size))
            return fail(error, error_size, "room effect texture stream table invalid", RECVX_ROOM_BAD_OFFSET);
        for (unsigned stream = 0; stream < stream_count; ++stream) {
            const uint32_t stream_offset = u32(view->data + view->texture_offset + 4u + stream * 4u);
            if (!range_ok(stream_offset, 4u, view->size))
                return fail(error, error_size, "room effect texture stream offset invalid", RECVX_ROOM_BAD_OFFSET);
        }
    }
    for (unsigned i = 0; i < count; ++i) {
        const unsigned id = u16(view->data + offset + (size_t)i * 68u + 4u);
        if ((id >= 30u && id < 100u) || id >= 400u) {
            if (id >= 450u)
                return fail(error,error_size,"room effect texture id invalid",RECVX_ROOM_BAD_CHUNK);
            if (effect_stream_by_id[id] != UINT32_MAX) continue;
            effect_stream_by_id[id] = registered_count++;
        }
    }
    /* bhSetRoom consumes main/enemy/object/item streams first, then one
     * stream per unique effect registration in authored order. Direct TIM2
     * registrations consume a stream too (RM_0020 id32), not just PLI. */
    uint32_t first_effect_stream = 0;
    if (room_entity_texture_stream(room, 2, 0, &first_effect_stream, error, error_size))
        return fail(error, error_size, "room effect prior texture owners invalid", RECVX_ROOM_REQUIRED);
    if (first_effect_stream > stream_count || registered_count > stream_count - first_effect_stream)
        return fail(error, error_size, "room effect texture owner table missing", RECVX_ROOM_REQUIRED);
    for (unsigned id = 0; id < 450u; ++id)
        if (effect_stream_by_id[id] != UINT32_MAX)
            effect_stream_by_id[id] += first_effect_stream;
    *first = first_effect_stream; *total = registered_count;
    return RECVX_ROOM_OK;
}

typedef struct RecvxRoomEffectBinding {
    RecvxRoomRuntimeView *room;
    RecvxEffectInstancePool *pool;
    RecvxRoomEffectRecord *records;
    uint32_t *created;
    uint32_t count, offset;
    const uint32_t *effect_stream_by_id;
    char *error;
    size_t error_size;
} RecvxRoomEffectBinding;

/* Only these unlinked, one-shot records have an unwanted entry pulse.
 * Match the authored record before allocation, never a recycled pool slot.
 * Archive indices below are zero-based. Event writes still own every replay. */
static int room_effect_starts_idle(const RecvxRoomEffectBinding *binding,
    const RecvxRoomEffectRecord *record, unsigned index)
{
    static const struct {
        unsigned archive, count, first, last, id, type;
        int32_t min_node, max_node;
    } rules[] = {
        /* RM1100: event 2 flashes the two pairs and then the tower. */
        { 31, 11, 6, 6, 233, 2, 0, 0 },
        { 31, 11, 7, 10, 233, 1, 0, 0 },
        /* RM1130: events 16/17 start the splash groups via EffTypeSet. */
        { 36, 37, 6, 35, 249, 1, 16, 20 },
        /* RM6080/9080: event 57 starts 59, which writes 2 via Common50. */
        { 121, 25, 5, 5, 164, 30, 0, 0 },
        { 172, 26, 5, 5, 164, 30, 0, 0 },
        /* RM9060: ten scripted ice bursts and the unused tail, never 206. */
        { 170, 25, 1, 1, 220, 11, 60, 60 },
        { 170, 25, 2, 5, 220, 11, 50, 50 },
        { 170, 25, 6, 11, 220, 16, 50, 50 },
        /* RM9270: events 33/34 own the walls and dust. Record 2 is unused. */
        { 192, 12, 2, 2, 241, 65, 64, 64 },
        { 192, 12, 3, 3, 241, 32, 21, 21 },
        { 192, 12, 7, 7, 215, 4, 0, 0 },
        { 192, 12, 8, 8, 241, 32, 21, 21 },
        { 192, 12, 9, 9, 215, 4, 0, 0 },
        { 192, 12, 10, 11, 241, 32, 21, 21 },
    };
    const RecvxEffectSpawn *spawn = &record->spawn;
    if (!spawn->type || spawn->flags != 1u || record->link_kind) return 0;
    for (size_t i = 0; i < sizeof(rules) / sizeof(rules[0]); ++i) {
        if (binding->room->resource->text_archive_entry == rules[i].archive + 1u &&
            binding->count == rules[i].count && index >= rules[i].first && index <= rules[i].last &&
            spawn->id == rules[i].id && spawn->type == rules[i].type &&
            record->link_node >= rules[i].min_node && record->link_node <= rules[i].max_node)
            return 1;
    }
    return 0;
}

static int room_effect_create(RecvxRoomEffectBinding *binding,
    RecvxRoomEffectRecord *record, unsigned i)
{
    const RecvxRoomResourceView *view = binding->room->resource;
    const char *reason;
        const unsigned char *raw = view->data+binding->offset+(size_t)i*68u;
        memset(record, 0, sizeof(*record));
        record->slot = -1;
        RecvxEffectSpawn *spawn = &record->spawn;
        record->texture_stream = UINT32_MAX;
        spawn->flags = u32(raw); spawn->id = u16(raw+4); spawn->type = u16(raw+6);
        spawn->floor = (int16_t)u16(raw+8); spawn->model_version = u16(raw+10);
        spawn->angle_y = (int16_t)u16(raw+36); spawn->angle_x = (int16_t)u16(raw+38);
        record->link_kind = (int32_t)u32(raw+40); record->link_index = (int32_t)u32(raw+44);
        record->link_node = (int32_t)u32(raw+48); record->parameter = (int32_t)u32(raw+64);
        if (spawn->id >= 450u) { reason = "room effect id invalid"; goto invalid; }
        if (room_effect_starts_idle(binding, record, i)) spawn->type = 0;
        for (unsigned axis = 0; axis < 3; ++axis) {
            spawn->position[axis] = f32(raw+12+axis*4);
            spawn->scale[axis] = f32(raw+24+axis*4);
            record->link_offset[axis] = f32(raw+52+axis*4);
        }
        /* bhEff2D uses O_WRK.type as tex_id. The room texture registration is
         * owned by the distinct EF_WORK whose id equals that type, not by
         * the 2D instance id (RM_0000 uses id=20,type=45). */
        if (spawn->type < 450u)
            record->texture_stream = binding->effect_stream_by_id[spawn->type];
        if ((spawn->id >= 30u && spawn->id < 100u) || spawn->id >= 400u)
            record->texture_stream = binding->effect_stream_by_id[spawn->id];
        record->slot = recvx_effect_set_table(binding->pool, spawn);
        if (record->slot < 0) {
            reason = record->slot == -1 ? "room effect pool exhausted before link" : "room effect creation resource/operand invalid";
            goto invalid;
        }
        *binding->created = i + 1u; /* SYS efid publishes before a later service refusal. */
        RecvxEffectInstance *instance = &binding->pool->instances[record->slot];
        instance->link_node=(uint32_t)record->link_node;
        if (spawn->id == 154u || spawn->id == 155u) {
            record->texture_stream = binding->effect_stream_by_id[52u];
            if (record->texture_stream == UINT32_MAX) { reason = "room spark texture owner missing"; goto required; }
        } else if (spawn->id == 179u || spawn->id == 180u) {
            record->texture_stream = binding->effect_stream_by_id[408u];
            if (record->texture_stream == UINT32_MAX) { reason = "room electric texture owner missing"; goto required; }
        } else if (spawn->id == 187u || spawn->id == 188u) {
            record->texture_stream = binding->effect_stream_by_id[412u];
            if (record->texture_stream == UINT32_MAX) { reason = "room discharge texture owner missing"; goto required; }
        } else if (spawn->id == 201u) {
            record->texture_stream = binding->effect_stream_by_id[59u];
            if (record->texture_stream == UINT32_MAX) { reason = "room effect 201 texture owner missing"; goto required; }
            instance->texture_id = 59;
            instance->room_texture_stream = record->texture_stream;
        } else if (spawn->id == 218u) {
            static const uint16_t fire_texture_ids[17] = {
                70, 70, 70, 71, 71, 71, 72, 72, 73, 73, 74, 75, 76, 77, 78, 78, 79
            };
            const unsigned kind = spawn->type ? (unsigned)(spawn->type - 1u) % 17u : 0u;
            record->texture_stream = binding->effect_stream_by_id[fire_texture_ids[kind]];
            if (record->texture_stream == UINT32_MAX) { reason = "room effect 218 texture owner missing"; goto required; }
            instance->texture_id = fire_texture_ids[kind];
            instance->room_texture_stream = record->texture_stream;
        } else if (spawn->id == 182u) {
            /* Smoke child type already contains the source sheet selector. */
            static const uint16_t smoke_texture_ids[10] = {
                400,400,401,402,403,404,405,406,407,400
            };
            const unsigned kind = (unsigned)spawn->type % 10u;
            record->texture_stream = binding->effect_stream_by_id[smoke_texture_ids[kind]];
            if (record->texture_stream == UINT32_MAX) {
                reason = "room smoke texture owner missing";
                goto required;
            }
            instance->texture_id = smoke_texture_ids[kind];
            instance->room_texture_stream = record->texture_stream;
        }

    return RECVX_ROOM_OK;
required:
    return fail(binding->error, binding->error_size, reason, RECVX_ROOM_REQUIRED);
invalid:
    return fail(binding->error, binding->error_size, reason, RECVX_ROOM_BAD_MODEL);
}

/* Call-local borrowed target view; no duplicate gameplay state or ownership. */
typedef struct RecvxRoomEffectTarget {
    const RecvxRoomEntityState *state;
    const RecvxRoomObjectWork *work;
    uint32_t count, index;
    unsigned kind;
} RecvxRoomEffectTarget;

static int room_effect_target(RecvxRoomEffectBinding *binding,
    const RecvxRoomEffectRecord *record, unsigned kind, RecvxRoomEffectTarget *target)
{
    RecvxRoomRuntimeView *room = binding->room;
    if (kind == 1u) {
        /* bhSetEffectLink names the session player, not an ETTY record.
         * Model work is required only after the source active-parent gate. */
        target->kind = kind; target->index = 0u;
        target->state = &room->player_state;
        return RECVX_ROOM_OK;
    }
    /* EF model obj_num is a texture offset here, not a native node count. */
    if (kind == 5u)
        return fail(binding->error, binding->error_size, "room effect-to-effect model link pending", RECVX_ROOM_BAD_MODEL);
    if (record->link_index < 0)
        return fail(binding->error, binding->error_size, "room effect link operand invalid", RECVX_ROOM_BAD_MODEL);
    const unsigned index = (unsigned)record->link_index;
    target->kind = kind; target->index = index;
    const unsigned count = kind == 2u ? room->enemy_count : kind == 3u ? room->object_count : room->item_count;
    if (!count)
        return fail(binding->error, binding->error_size, "room effect target table empty", RECVX_ROOM_BAD_MODEL);
    if (kind == 2u && index < RECVX_ROOM_RUNTIME_MAX_ENEMIES) {
        /* Source lkno indexes ene[], never the immutable room ETTY record. */
        target->state = &room->enemy_state[index];
    } else if (kind == 3u && index < RECVX_ROOM_RUNTIME_MAX_OBJECTS) {
        target->state = &room->object_state[index];
    } else if (kind == 4u && index < RECVX_ROOM_RUNTIME_MAX_ITEMS) {
        target->state = &room->item_state[index];
    } else {
        return fail(binding->error, binding->error_size, "room effect target index invalid", RECVX_ROOM_BAD_MODEL);
    }
    return RECVX_ROOM_OK;
}

static int room_effect_target_model(RecvxRoomEffectBinding *binding,
    RecvxRoomEffectTarget *target, const RecvxRoomEffectRecord *record)
{
    const RecvxRoomNodeFlags *active_nodes = NULL;
    if (record->link_node < 0)
        return fail(binding->error, binding->error_size, "room effect link operand invalid", RECVX_ROOM_BAD_MODEL);
    if (target->kind == 1u) {
        target->work = binding->room->player_model_work;
        target->count = binding->room->player_model_work_count;
        if (!target->work || !target->count)
            return fail(binding->error, binding->error_size, "room effect accepted player model missing", RECVX_ROOM_BAD_MODEL);
        return RECVX_ROOM_OK;
    }
    if (target->kind == 2u) {
        RecvxRoomEnemyModel *model = recvx_room_parent_model(binding->room, target->index);
        if (!model)
            return fail(binding->error, binding->error_size, "room effect current enemy model missing", RECVX_ROOM_BAD_MODEL);
        target->work = model->face_hierarchy ? RECVX_ROOM_FACE_WORK(model->face_hierarchy) : model->object_work;
        target->count = model->face_hierarchy ? model->face_hierarchy->count : model->object_count;
        /* bhSetEffectLink consumes pwp->mlwP, which is the active model. The
         * room state sidecar may still point at model0's node flags after a
         * variant switch; use the active model's published flags instead. */
        active_nodes = model->face_hierarchy ? &model->mask_nodes : &model->node_flags;
    } else {
        const RecvxRoomEntityView *entity = target->kind == 3u ?
            &binding->room->objects[target->index] : &binding->room->items[target->index];
        target->work = entity->object_work;
        target->count = entity->model_object_count;
        active_nodes = &entity->node_flags;
    }
    if (!active_nodes || !active_nodes->values)
        return fail(binding->error, binding->error_size, "room effect active target model missing", RECVX_ROOM_BAD_MODEL);
    if (target->count != active_nodes->count)
        return fail(binding->error, binding->error_size, "room effect target node owner mismatch", RECVX_ROOM_BAD_MODEL);
    return RECVX_ROOM_OK;
}

static int room_effect_point(RecvxRoomEffectBinding *binding,
    const RecvxRoomEffectTarget *target, unsigned node, RecvxRoomEffectRecord *record)
{
    const float *matrix = target->state->matrix;
    if (node) {
        if (!target->work || node >= target->count)
            return fail(binding->error, binding->error_size, "room effect target node work missing", RECVX_ROOM_BAD_MODEL);
        matrix = target->work[node].matrix;
    }
    for (unsigned axis = 0; axis < 3; ++axis)
        if (!isfinite(record->link_offset[axis]))
            return fail(binding->error, binding->error_size, "room effect link nonfinite", RECVX_ROOM_BAD_MODEL);
    for (unsigned axis = 0; axis < 3; ++axis) {
        record->spawn.position[axis] = matrix[axis]*record->link_offset[0] +
            matrix[4+axis]*record->link_offset[1] + matrix[8+axis]*record->link_offset[2] + matrix[12+axis];
        if (!isfinite(record->spawn.position[axis]))
            return fail(binding->error, binding->error_size, "room effect linked position nonfinite", RECVX_ROOM_BAD_MODEL);
    }
    return RECVX_ROOM_OK;
}

int recvx_room_effect_parent(const RecvxRoomRuntimeView *room,
    const RecvxEffectInstance *instance,unsigned matrix_read,uint32_t *flags,float matrix[16])
{
    if(!room || !instance || matrix_read>1u)return RECVX_ROOM_BAD_ARGUMENT;
    const unsigned kind=instance->link_kind,index=instance->link_index;
    if(kind==1u) {
        if(index)return RECVX_ROOM_REQUIRED;
        if(!matrix_read) {
            if(!flags)return RECVX_ROOM_BAD_ARGUMENT;
            *flags=room->player_state.flags;return RECVX_ROOM_OK;
        }
        /* Continuous bhControlEffect reads owP[lkono], including node zero;
         * initial bhSetEffectLink uses the player root for node zero. */
        if(!matrix || !room->player_model_work ||
           instance->link_node>=room->player_model_work_count)return RECVX_ROOM_REQUIRED;
        memcpy(matrix,room->player_model_work[instance->link_node].matrix,16u*sizeof(float));
        for(unsigned i=0;i<16u;++i)if(!isfinite(matrix[i]))return RECVX_ROOM_BAD_MODEL;
        return RECVX_ROOM_OK;
    }
    if(kind==2u) {
        /* link_index names the original ene[] allocation, never an ETTY record.
         * Its witness was captured after FinishRoom at actor graph attachment. */
        const RecvxRoomActorSourceIdentity identity={instance->link_room_generation,
            instance->link_slot_generation,index};
        if(!matrix_read) {
            if(!flags)return RECVX_ROOM_BAD_ARGUMENT;
            return recvx_room_actor_graph_parent_scalar(room,identity,0u,flags);
        }
        if(!matrix)return RECVX_ROOM_BAD_ARGUMENT;
        const int result=recvx_room_actor_graph_parent_joint(room,identity,instance->link_node,matrix);
        if(result)return result;
        for(unsigned i=0;i<16u;++i)if(!isfinite(matrix[i]))return RECVX_ROOM_BAD_MODEL;
        return RECVX_ROOM_OK;
    }
    /* Effect-to-effect links retain their separate model/identity boundary. */
    if((kind!=3u && kind!=4u) || (kind==3u && index<4u) ||
       index>=(kind==3u?room->object_count:room->item_count))return RECVX_ROOM_REQUIRED;
    const RecvxRoomEntityState *state=kind==3u?&room->object_state[index]:&room->item_state[index];
    if(!matrix_read) {
        if(!flags)return RECVX_ROOM_BAD_ARGUMENT;
        *flags=state->flags;return RECVX_ROOM_OK;
    }
    const RecvxRoomEntityView *entity=kind==3u?&room->objects[index]:&room->items[index];
    if(!matrix || !entity->object_work || !entity->model_header_valid ||
       instance->link_node>=entity->model_object_count)return RECVX_ROOM_REQUIRED;
    memcpy(matrix,entity->object_work[instance->link_node].matrix,16u*sizeof(float));
    for(unsigned i=0;i<16u;++i)if(!isfinite(matrix[i]))return RECVX_ROOM_BAD_MODEL;
    return RECVX_ROOM_OK;
}

#include "room_effect_link.inc"

static int room_effect_link(RecvxRoomEffectBinding *binding,
    RecvxRoomEffectRecord *record, unsigned i)
{
    if (i >= binding->count || record != &binding->records[i] || record->slot < 0 ||
        (unsigned)record->slot >= RECVX_EFFECT_INSTANCE_CAPACITY)
        return fail(binding->error, binding->error_size, "room effect link slot invalid", RECVX_ROOM_BAD_MODEL);
    return source_bhSetEffectLink(binding, record, i);
}

#include "room_effect_table.inc"

static int room_bind_effect_table(RecvxRoomRuntimeView *room, RecvxEffectInstancePool *pool,
    RecvxRoomEffectRecord *records, uint32_t *created, const uint32_t streams[450],
    char *error, size_t error_size)
{
    const RecvxRoomResourceView *view = room->resource;
    if (!view || !view->data || !range_ok(view->root_offset, 24u, view->size) ||
        view->counts[5] > 256u)
        return fail(error, error_size, "room effect root/count invalid", RECVX_ROOM_BAD_OFFSET);
    const uint32_t offset = u32(view->data + view->root_offset + 20u);
    if (!range_ok(offset, (size_t)view->counts[5] * 68u, view->size))
        return fail(error, error_size, "room effect records truncated", RECVX_ROOM_BAD_OFFSET);
    RecvxRoomEffectBinding binding = {room, pool, records, created,
        view->counts[5], offset, streams, error, error_size};
    return source_bhSetEffectTable(&binding);
}

int recvx_room_bind_effects_published(RecvxRoomRuntimeView *room, RecvxEffectInstancePool *pool,
    char *error, size_t error_size)
{
    if (!room || !pool || !pool->manifest || !pool->graph || room->effects_bound ||
        room->effects_attempted || room->effect_count)
        return fail(error, error_size, "room effect published binding/replay invalid", RECVX_ROOM_BAD_ARGUMENT);
    if (!room->effect_texture_owner_map_valid || !room->effect_textures ||
        room->effect_textures->first_slot)
        return fail(error, error_size, "room effect accepted texture owner required", RECVX_ROOM_REQUIRED);
    room->effects_attempted = 1;
    const int result = room_bind_effect_table(room, pool, room->effects, &room->effect_count,
        room->effect_texture_stream, error, error_size);
    if (result) return result; /* Retain accepted slots and any link-write prefix. */
    room->effects_bound = 1;
    return RECVX_ROOM_OK;
}

int recvx_room_bind_effects(RecvxRoomRuntimeView *room, RecvxEffectInstancePool *pool,
    char *error, size_t error_size)
{
    RecvxRoomEffectRecord records[256] = {0};
    uint32_t streams[450], first = 0, total = 0, created = 0;
    if (!room || !pool || !pool->manifest || !pool->graph || room->effects_bound || room->effects_attempted)
        return fail(error, error_size, "room effect binding invalid", RECVX_ROOM_BAD_ARGUMENT);
    const int owners = recvx_room_effect_texture_owners(room, streams, &first, &total, error, error_size);
    if (owners) return owners;
    RecvxEffectInstancePool *staged = malloc(sizeof(*staged));
    if (!staged) return fail(error, error_size, "room effect staging allocation failed", RECVX_ROOM_BAD_ARGUMENT);
    memcpy(staged, pool, sizeof(*staged));
    const int result = room_bind_effect_table(room, staged, records, &created, streams, error, error_size);
    if (!result) {
        memcpy(pool, staged, sizeof(*pool));
        memcpy(room->effects, records, created * sizeof(records[0]));
        room->effect_count = created;
        room->effects_bound = 1;
    }
    free(staged);
    return result;
}

int recvx_room_event_view(const RecvxRoomResourceView *view, RecvxRoomEventView *event,
                          char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!event) return RECVX_ROOM_BAD_ARGUMENT;
    memset(event, 0, sizeof(*event));
    if (!view || !view->data || !range_ok(view->event_offset, 8u, view->size))
        return fail(error, error_size, "room event record out of bounds", RECVX_ROOM_BAD_OFFSET);
    uint32_t offsets[3] = {0};
    for (unsigned i = 0; i < 2; ++i) {
        offsets[i] = u32(view->data + view->event_offset + i*4u);
        if (offsets[i] && !range_ok(offsets[i], 2u, view->size - view->event_offset))
            return fail(error, error_size, "room event-relative script out of bounds", RECVX_ROOM_BAD_OFFSET);
    }
    /* Some real rooms have only scd0/scd1 (first script offset8). The next
     * word is then instructions, not an event0 table entry. */
    const uint32_t first = offsets[0] < offsets[1] ? offsets[0] : offsets[1];
    if (first >= 12u) {
        if (!range_ok(view->event_offset, 12u, view->size))
            return fail(error, error_size, "room event table truncated", RECVX_ROOM_BAD_OFFSET);
        offsets[2] = u32(view->data + view->event_offset + 8u);
        if (offsets[2] && !range_ok(offsets[2], 2u, view->size - view->event_offset))
            return fail(error, error_size, "room event-relative script out of bounds", RECVX_ROOM_BAD_OFFSET);
    }
    event->scd0_offset = offsets[0];
    event->scd1_offset = offsets[1];
    event->evd_offset = offsets[2];
    return RECVX_ROOM_OK;
}

static float camera_bilinear(const float v[4], float x, float z)
{
    const float a = v[0] + z * (v[2] - v[0]);
    return a + x * (v[1] + z * (v[3] - v[1]) - a);
}

static int camera_short_angle(int angle)
{
    const unsigned low = (unsigned)angle & 65535u;
    return low >= 32768u ? (int)low - 65536 : (int)low;
}

/* njSetPerspective consumes the full signed Angle, not a 16-bit FOV.
 * Some authored CUTs retain a packed-looking positive CAM_WRK::pers word
 * without dynamic-perspective flag 0x20 (RM_0050 CUT9). Preserve that word
 * and the source integer half-angle before float multiplication/tanf.
 * Require a finite forward projection; never clamp or substitute a FOV. */
static int camera_projection_scale(int32_t perspective, float *scale)
{
    if (!scale || perspective < 2) return 0;
    const float tangent = tanf(0.0000958738f * (float)(perspective / 2));
    if (!isfinite(tangent) || tangent <= 0.0f) return 0;
    const float value = 1.0f / tangent;
    if (!isfinite(value) || value <= 0.0f || !isfinite(320.0f * value)) return 0;
    *scale = value;
    return 1;
}

static int camera_limit_angle(int angle, int base, int limit)
{
    const int delta = camera_short_angle(angle - base);
    if (delta < -limit) return camera_short_angle(base - limit);
    if (delta > limit) return camera_short_angle(base + limit);
    return camera_short_angle(angle);
}

/* Same basis updates as ps2_NaMatrix::njRotateX/Y/Z, using host libm.
 * Rotation order is bhControlCamera's Z, X, Y. */
static void camera_rotate(float m[16], unsigned a, unsigned b, int angle)
{
    const float radians = (float)camera_short_angle(angle) * 0.00009587379924f;
    const float s = sinf(radians), c = cosf(radians);
    for (unsigned j = 0; j < 3; ++j) {
        const float va = m[a * 4u + j], vb = m[b * 4u + j];
        m[a * 4u + j] = va * c + vb * s;
        m[b * 4u + j] = vb * c - va * s;
    }
}

/* Source bhGetCameraPosition/bhMakeCameraVector basis used by the dynamic
 * CAM_WRK fog branch. The authored camera point is retained separately from
 * the current pose so per-frame updates remain transactional. */
static int camera_apply_dynamic_fog(RecvxRoomCameraView *camera)
{
    if (!camera || !(camera->flags & 0xC0u)) return RECVX_ROOM_OK;
    float basis[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    /* bhGetCameraPosition/bhMakeCameraVector build the source basis as
     * njRotateY -> njRotateX -> njRotateZ. This is distinct from the
     * bhControlCamera projection order (Z -> X -> Y) below. */
    camera_rotate(basis, 2, 0, camera->ay);
    camera_rotate(basis, 1, 2, camera->ax);
    camera_rotate(basis, 0, 1, camera->az);
    const float world_point[3] = {
        camera->px - camera->lens * basis[8],
        camera->py - camera->lens * basis[9],
        camera->pz - camera->lens * basis[10]
    };
    const float direction[3] = { basis[8], basis[9], -basis[10] };
    const float delta[3] = {
        world_point[0] - camera->authored_fog_point[0],
        world_point[1] - camera->authored_fog_point[1],
        world_point[2] - camera->authored_fog_point[2]
    };
    const float length = sqrtf(delta[0]*delta[0] + delta[1]*delta[1] + delta[2]*delta[2]);
    const float inner = length > 0.0f ?
        (direction[0]*delta[0] + direction[1]*delta[1] + direction[2]*delta[2]) / length : 1.0f;
    if (!isfinite(length) || !isfinite(inner)) return RECVX_ROOM_BAD_MODEL;
    if (camera->flags & 0x40u) camera->fog_near = camera->authored_fog_near + length * inner;
    if (camera->flags & 0x80u) camera->fog_far = camera->authored_fog_far + length * inner;
    return isfinite(camera->fog_near) && isfinite(camera->fog_far) ? RECVX_ROOM_OK : RECVX_ROOM_BAD_MODEL;
}

static int source__fmCnkSetJaw(RecvxRoomFaceHierarchy *fm,
    const RecvxRoomSkinVertex *vertices, unsigned int v0, unsigned int v1,
    char *error, size_t error_size);

static void mask_jaw_unit(float matrix[16])
{
    memset(matrix, 0, 16u * sizeof(float));
    matrix[0] = matrix[5] = matrix[10] = matrix[15] = 1;
}

/* njTranslate explicit-matrix xyz multiply/add order (VU bit parity unproven).
 * Write accepted rows directly; an overflow retains the source prefix. */
static int mask_jaw_translate(float matrix[16], float x, float y, float z)
{
    for (unsigned axis = 0; axis < 3u; ++axis) {
        matrix[12u + axis] = ((x * matrix[axis] + y * matrix[4u + axis]) +
            z * matrix[8u + axis]) + matrix[12u + axis];
        if (!isfinite(matrix[12u + axis])) return RECVX_ROOM_BAD_MODEL;
    }
    return RECVX_ROOM_OK;
}

int recvx_room_face_init_jaw(RecvxRoomFaceHierarchy *face,
                             const RecvxRoomSkinVertex *vertices, size_t count,
                             char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!face || !vertices || face->jaw_initialized || !face->count || face->count > 256 ||
        count != face->mask.vertex_count || face->mask.jaw_vertices[0] >= count ||
        face->mask.jaw_vertices[1] >= count ||
        (face->tooth_node != UINT32_MAX && face->tooth_node >= face->count) ||
        (face->tongue_node != UINT32_MAX && face->tongue_node >= face->count))
        return fail(error, error_size, "jaw source vertices/nodes invalid", RECVX_ROOM_BAD_ARGUMENT);
    const float *pivot = vertices[face->mask.jaw_vertices[0]].position;
    const float *end = vertices[face->mask.jaw_vertices[1]].position;
    for (unsigned axis = 0; axis < 3; ++axis)
        if (!isfinite(pivot[axis]) || !isfinite(end[axis]))
            return fail(error, error_size, "jaw source nonfinite", RECVX_ROOM_BAD_MODEL);
    const float x = end[0]-pivot[0], y = end[1]-pivot[1], z = end[2]-pivot[2];
    const float planar = x*x+y*y;
    if (!(planar > 0) || !isfinite(planar) || !isfinite(z))
        return fail(error, error_size, "jaw axis degenerate", RECVX_ROOM_BAD_MODEL);
    /* atanf results are finite and bounded by pi/2 after the checked axis
     * admission above; explicit source float-to-int conversions fit int32. */
    return source__fmCnkSetJaw(face, vertices, face->mask.jaw_vertices[0],
        face->mask.jaw_vertices[1], error, error_size);
}

/* Typed scalar projection only; never overlay the on-disc CUT_WRK layout. */
typedef struct { float minx,minz,maxx,maxz; unsigned atr_tp; } RoomCutTriangle;
typedef struct { float x,y,z; } RoomCutPoint3;
#include "cut_area_triangle.inc"

/* bhCheckCutArea/InnerTriangle. Rectangle upper edges are exclusive; the
 * triangular bounding box is inclusive and its diagonal is excluded. Keep
 * the source division order, including IEEE zero/infinity behavior. */
static int room_cut_contains(const unsigned char *ct, float x, float z, int *inside,
    char *error, size_t error_size)
{
    const float minx=f32(ct+16), minz=f32(ct+20), maxx=f32(ct+24), maxz=f32(ct+28);
    if (!isfinite(minx) || !isfinite(minz) || !isfinite(maxx) || !isfinite(maxz) ||
        minx > maxx || minz > maxz)
        return fail(error,error_size,"CUT area bounds invalid",RECVX_ROOM_BAD_MODEL);
    *inside=0;
    if (!ct[7]) {
        *inside=minx<=x && x<maxx && minz<=z && z<maxz;
        return RECVX_ROOM_OK;
    }
    if (ct[7]>4u)
        return fail(error,error_size,"CUT triangle type unsupported",RECVX_ROOM_REQUIRED);
    RoomCutTriangle source={minx,minz,maxx,maxz,ct[7]};
    *inside=source_cut_triangle(x,z,&source);
    return RECVX_ROOM_OK;
}

/* bhCheckNearAttrOffCutRange: source camera attributes pin a dynamic camera
 * component to the nearest edge of an attribute-free rectangular CUT area. */
static int room_cut_nearest_unmasked(const RecvxRoomResourceView *view,
    const unsigned char *cp, int floor, float x, float z, uint32_t mask,
    float *out_x, float *out_z)
{
    const uint32_t area = u32(cp + 4u);
    const unsigned count = cp[3];
    float best = 10000.0f;
    int found = 0;
    if (!range_ok(area, (size_t)count * 0x20u, view->size)) return 0;
    for (unsigned i = 0; i < count; ++i) {
        const unsigned char *ct = view->data + area + (size_t)i * 0x20u;
        if ((int)(int8_t)ct[4] != floor || (u32(ct) & mask) || ct[7] != 0u) continue;
        const float minx = f32(ct + 16u), minz = f32(ct + 20u);
        const float maxx = f32(ct + 24u), maxz = f32(ct + 28u);
        if (!isfinite(minx) || !isfinite(minz) || !isfinite(maxx) || !isfinite(maxz) ||
            minx > maxx || minz > maxz) continue;
        const float mx = 0.5f * (minx + maxx), mz = 0.5f * (minz + maxz);
        const float dx[4] = {x - mx, x - minx, x - maxx, x - mx};
        const float dz[4] = {z - minz, z - mz, z - mz, z - maxz};
        const float px[4] = {mx, minx, maxx, mx};
        const float pz[4] = {minz, mz, mz, maxz};
        for (unsigned edge = 0; edge < 4u; ++edge) {
            const float distance = sqrtf(dx[edge] * dx[edge] + dz[edge] * dz[edge]);
            if (distance < best) {
                best = distance; *out_x = px[edge]; *out_z = pz[edge]; found = 1;
            }
        }
    }
    return found;
}

RecvxRoomResourceView recvx_room_camera_resource(const RecvxRoomRuntimeView *room)
{
    RecvxRoomResourceView view = {0};
    if (room && room->resource) {
        view = *room->resource;
        view.cut_enabled_override = room->cut_enabled_override;
        view.cut_override_count = sizeof(room->cut_enabled_override);
        view.event_camera_item_flag_overrides = room->event_camera_item_flag_overrides;
    }
    return view;
}

int recvx_room_camera_cut_at(const RecvxRoomResourceView *view, float x, float z,
    int floor, int32_t *cut, char *error, size_t error_size)
{
    if (!view || !view->data || !cut || !isfinite(x) || !isfinite(z) ||
        !range_ok(view->root_offset, 4u, view->size))
        return fail(error, error_size, "CUT area selector arguments invalid", RECVX_ROOM_BAD_ARGUMENT);
    const uint32_t table = u32(view->data + view->root_offset);
    if (view->counts[0] > INT32_MAX || view->counts[0] > view->size / 0x2a8u ||
        !range_ok(table, (size_t)view->counts[0] * 0x2a8u, view->size))
        return fail(error, error_size, "CUT area table truncated", RECVX_ROOM_BAD_OFFSET);
    for (uint32_t index = 0; index < view->counts[0]; ++index) {
        const unsigned char *cp = view->data + table + (size_t)index * 0x2a8u;
        const unsigned enabled = view->cut_enabled_override && index < view->cut_override_count ?
            view->cut_enabled_override[index] : 0u;
        if (enabled == 1u || (!enabled && !(cp[0] & 1u))) continue;
        const uint32_t area = u32(cp + 4);
        if (!range_ok(area, (size_t)cp[3] * 32u, view->size))
            return fail(error, error_size, "CUT area records truncated", RECVX_ROOM_BAD_OFFSET);
        for (unsigned record = 0; record < cp[3]; ++record) {
            const unsigned char *ct = view->data + area + record * 32u;
            if ((int8_t)ct[4] != floor) continue;
            int inside=0;
            const int status=room_cut_contains(ct,x,z,&inside,error,error_size);
            if (status) return status;
            if (inside) {
                *cut = (int32_t)index;
                return RECVX_ROOM_OK;
            }
        }
    }
    *cut = -1;
    return RECVX_ROOM_OK;
}

/* Shared complete source producer. Admission/publication belongs to callers:
 * project_pose/event stage atomically; parser preserves its late matrix prefix. */
static void camera_project_source(const RecvxRoomCameraView *input,
                                   const float offset[3], float width, float height,
                                   const float aspect[2], RecvxRoomCameraView *staged)
{
    const float near_z = input->clip_near ? input->clip_near : 2.0f;
    const float far_z = input->clip_far ? input->clip_far : 20000.0f;
    CameraViewContext context = {0};
    context.derived = &staged->source_view;
    context.screen_width = width;
    memcpy(context.aspect, aspect, sizeof(context.aspect));
    context.work.mtx = staged->view_matrix;
    context.work.pers = input->perspective;
    context.work.px = input->px; context.work.py = input->py; context.work.pz = input->pz;
    context.work.ofx = offset[0]; context.work.ofy = offset[1]; context.work.ofz = offset[2];
    context.work.ax = input->ax; context.work.ay = input->ay; context.work.az = input->az;
    context.work.ln = input->lens;
    source_bhControlCamera(&context);
    staged->px = input->px + offset[0]; staged->py = input->py + offset[1];
    staged->pz = input->pz + offset[2];
    staged->screen_distance = context.distance;
    staged->source_view.direction[0] = context.work.direction.x;
    staged->source_view.direction[1] = context.work.direction.y;
    staged->source_view.direction[2] = context.work.direction.z;
    staged->source_view.eye[0] = context.work.eye.x;
    staged->source_view.eye[1] = context.work.eye.y;
    staged->source_view.eye[2] = context.work.eye.z;
    memcpy(staged->source_view.current_matrix, context.matrix, sizeof(context.matrix));
    const float *m = staged->view_matrix;
    const float scale = staged->screen_distance / (width / 2.0f);
    for (unsigned row = 0; row < 4; ++row) {
        staged->view_projection[row*4] = m[row*4] * scale * staged->source_view.screen_matrix[0];
        staged->view_projection[row*4+1] = -m[row*4+1] * scale * (width/height) *
            staged->source_view.screen_matrix[5];
        staged->view_projection[row*4+2] = -m[row*4+2] * near_z / (far_z-near_z) +
            (row == 3 ? near_z*far_z/(far_z-near_z) : 0.0f);
        staged->view_projection[row*4+3] = m[row*4+2];
    }
}

static int camera_projection_result_valid(const RecvxRoomCameraView *staged)
{
    if (!isfinite(staged->px) || !isfinite(staged->py) || !isfinite(staged->pz) ||
        !isfinite(staged->screen_distance) || staged->screen_distance <= 0.0f)
        return 0;
    for (unsigned i = 0; i < 16; ++i)
        if (!isfinite(staged->view_matrix[i]) || !isfinite(staged->view_projection[i]) ||
            !isfinite(staged->source_view.current_matrix[i]) ||
            !isfinite(staged->source_view.screen_matrix[i])) return 0;
    for (unsigned j = 0; j < 3; ++j) {
        if (!isfinite(staged->source_view.direction[j]) || !isfinite(staged->source_view.eye[j]))
            return 0;
        for (unsigned i = 0; i < 4; ++i)
            if (!isfinite(staged->source_view.cone_normal[i][j]) ||
                !isfinite(staged->source_view.cone_position[i][j])) return 0;
    }
    return 1;
}

static int room_camera_at(const RecvxRoomResourceView *view, float x, float y, float z,
                         int floor, RecvxRoomCameraView *camera,
                         char *error, size_t error_size, const RecvxRoomCameraView *eye, int32_t retained_cut)
{
    const unsigned char *cut = NULL, *selected_area = NULL, *raw;
    uint32_t cut_offset, selected = 0;
    float tx = 0, tz = 0, cw, cd, ys[4], zs[4];
    if (error && error_size) *error = 0;
    if (!view || !view->data || !camera)
        return fail(error, error_size, "invalid room camera arguments", RECVX_ROOM_BAD_ARGUMENT);
    memset(camera, 0, sizeof(*camera));
    if (!isfinite(x) || !isfinite(y) || !isfinite(z) ||
        !range_ok(view->root_offset, 4u, view->size))
        return fail(error, error_size, "invalid room camera position/root", RECVX_ROOM_BAD_OFFSET);
    cut_offset = u32(view->data + view->root_offset);
    if (view->counts[0] > view->size / 0x2A8u ||
        !range_ok(cut_offset, (size_t)view->counts[0] * 0x2A8u, view->size))
        return fail(error, error_size, "room camera CUT table truncated", RECVX_ROOM_BAD_OFFSET);
    for (uint32_t i = 0; i < view->counts[0] && !cut; ++i) {
        const unsigned char *cp = view->data + cut_offset + (size_t)i * 0x2A8u;
        const unsigned enabled = view->cut_enabled_override && i < view->cut_override_count ?
            view->cut_enabled_override[i] : 0u;
        if (enabled == 1u || (!enabled && !(cp[0] & 1u))) continue;
        const uint32_t area = u32(cp + 4u);
        if (!range_ok(area, (size_t)cp[3] * 0x20u, view->size))
            return fail(error, error_size, "room camera CUT areas truncated", RECVX_ROOM_BAD_OFFSET);
        for (unsigned j = 0; j < cp[3]; ++j) {
            const unsigned char *ct = view->data + area + (size_t)j * 0x20u;
            if ((int)(int8_t)ct[4] != floor) continue;
            int inside=0;
            const int status=room_cut_contains(ct,x,z,&inside,error,error_size);
            if (status) return status;
            if (inside) {
                if (u32(ct) != 0u)
                    selected_area = ct;
                cut = cp;
                selected = i;
                break;
            }
        }
    }
    /* bhCheckCut(1) keeps cam.ncut when POS is outside every enabled area.
     * Door entrances can lie beyond the first area until Claire walks in.
     * Retain only the caller's initialized CUT identity; malformed area data
     * has already rejected above and cannot enter this path. */
    if (!cut && retained_cut >= 0 && (uint32_t)retained_cut < view->counts[0]) {
        selected = (uint32_t)retained_cut;
        cut = view->data + cut_offset + (size_t)selected * 0x2A8u;
    }
    if (!cut)
        return fail(error, error_size, "room camera position outside CUT areas", RECVX_ROOM_BAD_OFFSET);
    raw = cut + 0x20u;
    camera->flags = u16(raw);
    camera->area_attributes = selected_area ? u32(selected_area) : 0u;
    camera->light_clip_margin = raw[2];
    /* bhInitActiveCamera keeps these CAM_WRK bits on the live camera while
     * applying the authored base pose. Bit 0 selects the source's alternate
     * angular-follow branch; bits 0x40/0x80 adjust fog from the current
     * camera-to-target distance. The static room owner cannot evaluate the
     * latter without a per-frame target, but it must still publish a valid
     * base camera and retain the flags for the runtime camera owner. */
    for (unsigned off = 4u; off <= 0x30u; off += 4u)
        if (!isfinite(f32(raw + off)))
            return fail(error, error_size, "room camera non-finite scalar", RECVX_ROOM_BAD_MODEL);
    for (unsigned off = 8u; off <= 0x1Cu; off += 4u)
        if (!isfinite(f32(cut + off)))
            return fail(error, error_size, "room camera non-finite CUT bounds", RECVX_ROOM_BAD_MODEL);
    camera->cut_index = selected;
    camera->movement_speed = (int8_t)raw[3];
    camera->angular_speed = (int8_t)raw[0x50u];
    camera->filter_number = (int8_t)raw[0x51u];
    camera->filter_rate = (int8_t)raw[0x52u];
    camera->angle_motion_speed = f32(raw + 0x30u);
    camera->region_x = f32(cut + 8u);
    camera->region_z = f32(cut + 16u);
    camera->region_width = f32(cut + 0x14u);
    camera->region_depth = f32(cut + 0x1Cu);
    camera->px = f32(raw + 4u); camera->py = f32(raw + 8u); camera->pz = f32(raw + 12u);
    camera->lens = f32(raw + 0x10u);
    camera->width = f32(raw + 0x14u); camera->height = f32(raw + 0x18u);
    camera->depth = f32(raw + 0x1Cu);
    for (unsigned i = 0; i < 4u; ++i) {
        ys[i] = f32(raw + 0x20u + i * 4u);
        zs[i] = (float)camera_short_angle(u16(raw + 0x48u + i * 2u));
    }
    camera->y0 = ys[0]; camera->y1 = ys[1]; camera->y2 = ys[2]; camera->y3 = ys[3];
    camera->ax = camera_short_angle(u32(raw + 0x34u));
    camera->ay = camera_short_angle(u32(raw + 0x38u));
    camera->az = camera_short_angle(u32(raw + 0x3Cu));
    camera->lax = camera_short_angle(u32(raw + 0x40u));
    camera->lay = camera_short_angle(u32(raw + 0x44u));
    if (camera->lax < 0 || camera->lay < 0)
        return fail(error, error_size, "room camera negative angle limit", RECVX_ROOM_BAD_MODEL);
    camera->perspective_raw = u32(raw + 0x54u);
    camera->perspective = (int32_t)camera->perspective_raw;
    for (unsigned i = 0; i < 16u; ++i)
        camera->hidden_objects[i] = u32(raw + 0x58u + i * 4u);
    for (unsigned i = 0; i < 8u; ++i)
        camera->hidden_lights[i] = u32(raw + 0x98u + i * 4u);
    camera->fog_color = u32(raw + 0xB8u);
    camera->fog_near = f32(raw + 0xBCu); camera->fog_far = f32(raw + 0xC0u);
    camera->authored_fog_near = camera->fog_near;
    camera->authored_fog_far = camera->fog_far;
    camera->authored_fog_point[0] = camera->px;
    camera->authored_fog_point[1] = camera->py;
    camera->authored_fog_point[2] = camera->pz;
    cw = f32(cut + 0x14u); cd = f32(cut + 0x1Cu);
    /* A fixed CUT with no areas (Battle selection) has no interpolation
     * domain. Only the original Y, roll and variable FOV paths divide. */
    if (cw == 0.0f || cd == 0.0f) {
        if (cut[3] || camera->width || camera->depth || (camera->flags & 0x20u))
            return fail(error, error_size, "room camera degenerate CUT bounds", RECVX_ROOM_BAD_MODEL);
        for (unsigned i = 0; i < 4u; ++i)
            if (ys[i] || zs[i])
                return fail(error, error_size, "room camera missing interpolation domain", RECVX_ROOM_BAD_MODEL);
    }
    float active_x = x, active_z = z, target_x = x, target_z = z;
    if ((camera->area_attributes & 0x20u) && camera->width &&
        room_cut_nearest_unmasked(view, cut, floor, x, z, 0x20u, &active_x, &active_z)) {}
    if ((camera->area_attributes & 0x8u) && camera->depth &&
        room_cut_nearest_unmasked(view, cut, floor, x, z, 0x8u, &active_x, &active_z)) {}
    if ((camera->area_attributes & 0x10u) &&
        room_cut_nearest_unmasked(view, cut, floor, x, z, 0x10u, &active_x, &active_z)) {}
    if ((camera->area_attributes & 0x1u) &&
        room_cut_nearest_unmasked(view, cut, floor, x, z, 0x1u, &active_x, &active_z)) {}
    if ((camera->area_attributes & 0x40u) && (camera->flags & 0x20u) &&
        room_cut_nearest_unmasked(view, cut, floor, x, z, 0x40u, &active_x, &active_z)) {}
    if ((camera->area_attributes & 0x4u) &&
        room_cut_nearest_unmasked(view, cut, floor, x, z, 0x4u, &target_x, &target_z)) {}
    if ((camera->area_attributes & 0x2u) &&
        room_cut_nearest_unmasked(view, cut, floor, x, z, 0x2u, &target_x, &target_z)) {}
    tx = cw ? (active_x - f32(cut + 8u)) / cw : 0.0f;
    tz = cd ? (active_z - f32(cut + 16u)) / cd : 0.0f;
    camera->px += (active_x - f32(cut + 8u) - 0.5f * cw) * 0.01f * camera->width;
    camera->pz += (active_z - f32(cut + 16u) - 0.5f * cd) * 0.01f * camera->depth;
    camera->py += camera_bilinear(ys, tx, tz);
    camera->az = camera_short_angle(camera->az + (int)camera_bilinear(zs, tx, tz));
    if (camera->flags & 0x20u) {
        float ps[4];
        for (unsigned i = 0; i < 4u; ++i)
            ps[i] = (float)(int)(182.04445f * raw[0x54u + i]);
        camera->perspective = (int)camera_bilinear(ps, tx, tz);
    }
    float projection_scale;
    if (!camera_projection_scale(camera->perspective, &projection_scale)) {
        if (error && error_size) snprintf(error,error_size,
            "room camera projection invalid: cut=%u flags=0x%x raw=0x%08x perspective=%d position=%.4f/%.4f/%.4f",
            selected,camera->flags,camera->perspective_raw,camera->perspective,x,y,z);
        return RECVX_ROOM_BAD_MODEL;
    }
    if (camera_apply_dynamic_fog(camera) != RECVX_ROOM_OK)
        return fail(error, error_size, "room camera dynamic fog non-finite", RECVX_ROOM_BAD_MODEL);
    {
        const float dx = target_x - (eye ? eye->px : camera->px);
        const float dz = target_z - (eye ? eye->pz : camera->pz);
        const float dy = y + camera->height - (eye ? eye->py : camera->py);
        const int ax = camera_short_angle((int)(-atan2f(dy, sqrtf(dx * dx + dz * dz)) * 10430.37835f));
        const int ay = camera_short_angle(32768 - (int)(atan2f(dx, dz) * 10430.37835f));
        if (camera->flags & 4u) { camera->ax = ax; camera->ay = ay; }
        else {
            if (camera->lax) camera->ax = camera_limit_angle(ax, camera->ax, camera->lax);
            if (camera->lay) camera->ay = camera_limit_angle(ay, camera->ay, camera->lay);
        }
    }
    RecvxRoomCameraView pose = *camera, projected;
    pose.valid = 1u;
    const float offset[3] = {0, 0, 0};
    projected = pose;
    const float aspect[2] = {1.174f, 1.0f};
    camera_project_source(&pose, offset, 640.0f, 480.0f, aspect, &projected);
    memcpy(camera->view_matrix, projected.view_matrix, sizeof(camera->view_matrix));
    memcpy(camera->view_projection, projected.view_projection, sizeof(camera->view_projection));
    camera->screen_distance = projected.screen_distance;
    camera->source_view = projected.source_view;
    if (!camera_projection_result_valid(&projected))
        return fail(error, error_size, "room camera matrix non-finite", RECVX_ROOM_BAD_MODEL);
    /* njInitView/_Make_ClipVolume startup state: a room camera begins with
     * the default 320x240 authored volume and full display crop. The source
     * clip selector is applied atomically by the camera owner once the CUT is
     * known, so this snapshot remains valid for callers that do not use the
     * event clip table. */
    camera->clip_volume_x = 320.0f;
    camera->clip_volume_y = 240.0f;
    camera->clip_display_width = 2047.0f;
    camera->clip_display_height = 2047.0f;
    camera->clip_volume_valid = 1u;
    camera->clip_ice = 0u;
    camera->clip_volume_reserved = 0u;
    camera->valid = 1u;
    return RECVX_ROOM_OK;
}

int recvx_room_camera_at(const RecvxRoomResourceView *view, float x, float y, float z,
    int floor, RecvxRoomCameraView *camera, char *error, size_t error_size)
{
    return room_camera_at(view, x, y, z, floor, camera, error, error_size, NULL, -1);
}

int recvx_room_camera_initial_at(const RecvxRoomResourceView *view, float x, float y, float z,
    int floor, int32_t retained_cut, RecvxRoomCameraView *camera, char *error, size_t error_size)
{
    if (retained_cut < 0 || !view || (uint32_t)retained_cut >= view->counts[0])
        return fail(error, error_size, "room initial CUT identity invalid", RECVX_ROOM_BAD_ARGUMENT);
    return room_camera_at(view, x, y, z, floor, camera, error, error_size, NULL, retained_cut);
}

int recvx_camera_follow_target(const RecvxRoomResourceView *view,
    const RecvxRoomCameraView *current, float x, float ground, float z,
    int floor, RecvxRoomCameraView *output, char *error, size_t error_size)
{
    if (!current || !current->valid || !output || !isfinite(current->px) ||
        !isfinite(current->py) || !isfinite(current->pz)) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomCameraView staged;
    int result = room_camera_at(view, x, ground, z, floor, &staged, error, error_size, current, (int32_t)current->cut_index);
    if (result) return result;
    if (staged.cut_index != current->cut_index) return RECVX_ROOM_BAD_ARGUMENT;
    if (!staged.width) staged.px = current->px;
    if (!staged.depth) staged.pz = current->pz;
    if (!staged.y0 && !staged.y1 && !staged.y2 && !staged.y3) staged.py = current->py;
    staged.clip_near = current->clip_near;
    staged.clip_far = current->clip_far;
    result = recvx_room_camera_active_pose(current, &staged, output);
    return result;
}

int recvx_room_camera_target_step(const float current[3], const float workspace[3],
                                  float ground, float output[3])
{
    const int result = recvx_game_camera_target_step(current, workspace, ground, output);
    if (result == RECVX_GAME_CAMERA_TARGET_INVALID) return RECVX_ROOM_BAD_ARGUMENT;
    if (result == RECVX_GAME_CAMERA_TARGET_OVERFLOW) return RECVX_ROOM_BAD_MODEL;
    return RECVX_ROOM_OK;
}

int recvx_room_camera_active_pose(const RecvxRoomCameraView *current,
                                 const RecvxRoomCameraView *target,
                                 RecvxRoomCameraView *output)
{
    if (!current || !target || !output || !current->valid || !target->valid ||
        current->cut_index == UINT32_MAX || current->cut_index != target->cut_index)
        return RECVX_ROOM_BAD_ARGUMENT;
    const float speed = target->angle_motion_speed;
    const float angular = 0.01f * target->angular_speed;
    if (!isfinite(speed) || !isfinite(current->px) || !isfinite(current->py) ||
        !isfinite(current->pz) || !isfinite(current->lens) ||
        !isfinite(target->px) || !isfinite(target->py) ||
        !isfinite(target->pz) || !isfinite(target->lens))
        return RECVX_ROOM_BAD_ARGUMENT;
    float projection_scale;
    if (!camera_projection_scale(current->perspective, &projection_scale) ||
        !camera_projection_scale(target->perspective, &projection_scale))
        return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomCameraView staged = *current;
    staged.px += speed * (target->px - staged.px);
    staged.py += speed * (target->py - staged.py);
    staged.pz += speed * (target->pz - staged.pz);
    staged.lens += speed * (target->lens - staged.lens);
    /* Source assigns target/current and their difference to short before
     * converting through NJM_ANG_DEG / NJM_DEG_ANG. Preserve wrap and truncation. */
    const int32_t from[4] = {current->ax, current->ay, current->az, current->perspective};
    const int32_t to[4] = {target->ax, target->ay, target->az, target->perspective};
    int32_t angles[4];
    for (unsigned i = 0; i < 4; ++i) {
        const int start = camera_short_angle(from[i]);
        const int delta = camera_short_angle(camera_short_angle(to[i]) - start);
        float degrees = start * (360.0f / 65536.0f);
        degrees += delta * (360.0f / 65536.0f) * angular;
        angles[i] = camera_short_angle((int)(degrees * (65536.0f / 360.0f)));
    }
    staged.ax = angles[0]; staged.ay = angles[1]; staged.az = angles[2];
    /* bhControlActiveCamera gates FOV interpolation on authored ci->pers,
     * even when cam.ppers was calculated from the dynamic perspective corners. */
    if (target->perspective_raw != (uint32_t)current->perspective)
        staged.perspective = angles[3];
    if (camera_apply_dynamic_fog(&staged) != RECVX_ROOM_OK)
        return RECVX_ROOM_BAD_MODEL;
    if (!isfinite(staged.px) || !isfinite(staged.py) || !isfinite(staged.pz) ||
        !isfinite(staged.lens) || !camera_projection_scale(staged.perspective, &projection_scale))
        return RECVX_ROOM_BAD_MODEL;
    return recvx_room_camera_project_pose(&staged, output);
}

int recvx_room_camera_project_offset(const RecvxRoomCameraView *input,
                                    const float offset[3], RecvxRoomCameraView *output)
{
    const float aspect[2] = {1.174f, 1.0f};
    return recvx_room_camera_project_screen(input, offset, 640.0f, 480.0f, aspect, output);
}

int recvx_room_camera_project_screen(const RecvxRoomCameraView *input,
    const float offset[3], float width, float height, const float aspect[2],
    RecvxRoomCameraView *output)
{
    float scale;
    if (!input || !output || !input->valid || !offset || !aspect ||
        !isfinite(width) || !isfinite(height) || width <= 0.0f || height <= 0.0f ||
        !isfinite(aspect[0]) || !isfinite(aspect[1]) || aspect[0] <= 0.0f || aspect[1] <= 0.0f ||
        !camera_projection_scale(input->perspective, &scale) ||
        !isfinite(input->px) || !isfinite(input->py) || !isfinite(input->pz) ||
        !isfinite(input->lens) || !isfinite(offset[0]) || !isfinite(offset[1]) ||
        !isfinite(offset[2])) return RECVX_ROOM_BAD_ARGUMENT;
    const float near_z = input->clip_near ? input->clip_near : 2.0f;
    const float far_z = input->clip_far ? input->clip_far : 20000.0f;
    if (!isfinite(near_z) || !isfinite(far_z) || near_z <= 0 || far_z <= near_z)
        return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomCameraView staged = *input;
    camera_project_source(input, offset, width, height, aspect, &staged);
    if (!camera_projection_result_valid(&staged)) return RECVX_ROOM_BAD_MODEL;
    *output = staged;
    return RECVX_ROOM_OK;
}

int recvx_room_camera_project_pose(const RecvxRoomCameraView *input,
                                  RecvxRoomCameraView *output)
{
    const float offset[3] = {0, 0, 0};
    return recvx_room_camera_project_offset(input, offset, output);
}

/* njGenerateFogTable3 uses EE SLLV (low five shift bits), SRA and the
 * signed low 32 bits of MULT before CVT.S.W. Spell those operations without
 * host negative shifts, signed overflow or out-of-range unsigned casts.
 * Original SLUS_201.84 0x2d6178..0x2d61cc; ps2_NaFog.c, pinned MIT source. */
static int32_t fog_ee_signed32(uint32_t bits)
{
    return bits <= 0x7FFFFFFFu ? (int32_t)bits : -1 - (int32_t)~bits;
}

int recvx_room_mean_cut_fog(const RecvxRoomResourceView *room, RecvxRoomFogState *fog,
                            uint32_t *enabled, char *error, size_t error_size)
{
    if (!room || !room->data || !fog || !enabled || !range_ok(room->root_offset,4u,room->size))
        return fail(error,error_size,"invalid CUT fog arguments",RECVX_ROOM_BAD_ARGUMENT);
    const uint32_t table=u32(room->data+room->root_offset), count=room->counts[0];
    if (count>room->size/0x2A8u || !range_ok(table,(size_t)count*0x2A8u,room->size))
        return fail(error,error_size,"CUT fog table truncated",RECVX_ROOM_BAD_OFFSET);
    double near_sum=0, far_sum=0;
    uint64_t red=0, green=0, blue=0;
    uint32_t samples=0;
    for (uint32_t i=0;i<count;++i) {
        /* Base CAM_WRK only, before active-camera follow or script overrides. */
        const unsigned char *raw=room->data+table+(size_t)i*0x2A8u+0x20u;
        if (!(u16(raw)&8u)) continue;
        const uint32_t rgb=u32(raw+0xB8u);
        const float nr=f32(raw+0xBCu), fr=f32(raw+0xC0u);
        if (!isfinite(nr) || !isfinite(fr))
            return fail(error,error_size,"nonfinite CUT fog",RECVX_ROOM_BAD_MODEL);
        near_sum+=nr; far_sum+=fr;
        red+=(rgb>>16)&255u; green+=(rgb>>8)&255u; blue+=rgb&255u;
        ++samples;
    }
    if (samples) {
        const uint32_t rgb=0xff000000u | ((uint32_t)((red+samples/2u)/samples)<<16) |
            ((uint32_t)((green+samples/2u)/samples)<<8) | (uint32_t)((blue+samples/2u)/samples);
        const int status=recvx_room_fog_generate((float)(near_sum/samples),(float)(far_sum/samples),
            rgb,fog,error,error_size);
        if (status!=RECVX_ROOM_OK) return status;
    } else memset(fog,0,sizeof(*fog));
    *enabled=samples;
    return RECVX_ROOM_OK;
}

int recvx_room_fog_generate(float fog_near, float fog_far, uint32_t color,
                            RecvxRoomFogState *output, char *error, size_t error_size)
{
    RecvxRoomFogState staged={0};
    float *table=staged.table, density = 0.0f;
    float fr0, fr1, x, k, m;
    int expv = 0, count, i = 0;
    if (error && error_size) *error = 0;
    if (!output || !isfinite(fog_near) || !isfinite(fog_far))
        return fail(error, error_size, "invalid fog scalar", RECVX_ROOM_BAD_ARGUMENT);
    if (-65535.0f > fog_near) density = 65536.0f;
    else {
        fr0 = frexpf(-fog_far, &expv);
        count = expv - 1;
        k = fr0 * 65536.0f;
        const uint32_t tmp = ((uint32_t)(int32_t)k & 0xFF00u) | (uint32_t)count;
        const uint32_t l_bits = 1u << ((uint32_t)count & 31u);
        const int32_t l = fog_ee_signed32(l_bits);
        int32_t high = (int32_t)(tmp >> 15);
        if (tmp & 0x80000000u) high -= 0x20000;
        k = (tmp & 0x7F00u) / 32768.0f;
        m = (float)fog_ee_signed32((uint32_t)high * l_bits);
        density = k * (float)l + m;
    }
    fr0 = (fog_far / 256.0f > fog_near) ? -fog_far : 1.0f;
    for (count = 0; count < 128; ++count) {
        const int group = count / 16;
        fr1 = (float)(group < 0 ? 1 : (1 << group));
        x = (float)(count & 15) + 16.0f;
        table[count] = fr0 / ((fr1 * x) / 16.0f);
        if (table[count] >= -fog_near) ++i;
    }
    if (-fog_far == fr0) {
        if (i > 1) {
            fr1 = fog_far + table[i - 1];
            for (count = 0; count < i; ++count)
                table[count] = 1.0f - ((fog_far + table[count]) / fr1);
        } else if (i == 1) table[0] = 1.0f;
        for (; i < 128; ++i) table[i] = 0.0f;
    }
    for (count = 0; count < 128; ++count) table[count] = 255.0f - 255.0f * table[count];
    for (unsigned j=0;j<128;++j)
        if (!isfinite(table[j])) return fail(error,error_size,"fog table nonfinite",RECVX_ROOM_BAD_MODEL);
    if (!isfinite(density)) return RECVX_ROOM_BAD_MODEL;
    staged.density=density; staged.near_z=fog_near; staged.far_z=fog_far;
    staged.color=color; staged.valid=1;
    *output=staged;
    return RECVX_ROOM_OK;
}

int recvx_room_camera_reclip(const RecvxRoomCameraView *input, float near_z,
                             float far_z, RecvxRoomCameraView *output)
{
    if (!input || !output || !input->valid || !isfinite(near_z) || !isfinite(far_z) ||
        near_z <= 0.0f || far_z <= near_z) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomCameraView prepared = *input;
    for (unsigned index = 0; index < 16; ++index)
        if (!isfinite(prepared.view_projection[index])) return RECVX_ROOM_BAD_MODEL;
    for (unsigned row = 0; row < 4; ++row) {
        prepared.view_projection[row * 4 + 2] =
            -prepared.view_projection[row * 4 + 3] * near_z / (far_z - near_z) +
            (row == 3 ? near_z * far_z / (far_z - near_z) : 0.0f);
        if (!isfinite(prepared.view_projection[row * 4 + 2])) return RECVX_ROOM_BAD_MODEL;
    }
    prepared.clip_near = near_z;
    prepared.clip_far = far_z;
    *output = prepared;
    return RECVX_ROOM_OK;
}

int recvx_room_camera_apply_clip(const RecvxRoomCameraView *input,
                                 float volume_x, float volume_y, int ice,
                                 RecvxRoomCameraView *output,
                                 char *error, size_t error_size)
{
    RecvxRoomCameraView prepared;
    float authored_x, authored_y, display_w, display_h;
    if (error && error_size) *error = 0;
    if (!input || !output || !input->valid)
        return fail(error, error_size, "camera clip owner arguments invalid", RECVX_ROOM_BAD_ARGUMENT);
    if (ice != 0 && ice != 1)
        return fail(error, error_size, "camera ice flag malformed", RECVX_ROOM_BAD_MODEL);
    if (!isfinite(volume_x) || !isfinite(volume_y))
        return fail(error, error_size, "camera clip volume non-finite", RECVX_ROOM_BAD_MODEL);
    /* This is the complete source _Make_ClipVolume split. A negative pair is
     * a display crop request whose clip volume is normalized to 320x240;
     * positive authored values retain their own volume and reset the display
     * crop to the full 2047-space extent. Zero and mixed-sign pairs have no
     * source branch and therefore remain malformed. */
    if (volume_x < 0.0f && volume_y < 0.0f) {
        authored_x = 320.0f;
        authored_y = 240.0f;
        display_w = -volume_x * 0.5f;
        display_h = -volume_y * 0.5f;
    } else if (volume_x > 0.0f && volume_y > 0.0f) {
        authored_x = volume_x;
        authored_y = volume_y;
        display_w = 2047.0f;
        display_h = 2047.0f;
    } else {
        return fail(error, error_size, "camera clip volume sign pair malformed", RECVX_ROOM_BAD_MODEL);
    }
    if (!isfinite(display_w) || !isfinite(display_h) ||
        display_w <= 0.0f || display_h <= 0.0f)
        return fail(error, error_size, "camera clip display crop malformed", RECVX_ROOM_BAD_MODEL);
    prepared = *input;
    prepared.clip_volume_x = authored_x;
    prepared.clip_volume_y = authored_y;
    prepared.clip_display_width = display_w;
    prepared.clip_display_height = display_h;
    prepared.clip_volume_valid = 1u;
    prepared.clip_ice = (uint8_t)ice;
    prepared.clip_volume_reserved = 0u;
    *output = prepared;
    return RECVX_ROOM_OK;
}

int recvx_room_fog_sample(const RecvxRoomFogState *fog, float view_z, int enabled,
                          float *power, char *error, size_t error_size)
{
    if (error && error_size) *error=0;
    if (!power || !isfinite(view_z)) return RECVX_ROOM_BAD_ARGUMENT;
    if (!enabled) { *power=255; return RECVX_ROOM_OK; }
    if (!fog || !fog->valid) return fail(error,error_size,"fog table unpublished",RECVX_ROOM_REQUIRED);
    const float *table=fog->table;
    const float density=fog->density;
    /* IEEE division retains the source distinction between +0 and -0. */
    float ftmp = view_z < 0.0f ? 255.9999f : density / view_z;
    if (ftmp < 1.0f) ftmp = 1.0f;
    else if (ftmp > 255.9999f) ftmp = 255.9999f;
    uint32_t bits = 0; memcpy(&bits, &ftmp, sizeof(bits));
    int idx = (int)(((bits >> 19) & 0xFu) | (((bits >> 23) - 127u) * 16u));
    if (idx < 0) idx = 0; else if (idx > 127) idx = 127;
    if (idx == 127) ftmp = table[127];
    else {
        uint32_t vbits = (uint32_t)(((idx / 16) + 127) << 23) | (uint32_t)((idx & 15) << 19);
        float v0; memcpy(&v0, &vbits, sizeof(v0));
        static const float inv[8] = {16,8,4,2,1,.5f,.25f,.125f};
        const float vb = inv[idx / 16] * (ftmp - v0);
        ftmp = (1.0f-vb)*table[idx] + vb*table[idx+1];
    }
    if (!isfinite(ftmp)) return fail(error, error_size, "fog power nonfinite", RECVX_ROOM_BAD_MODEL);
    *power = ftmp;
    return RECVX_ROOM_OK;
}

int recvx_room_fog_power(float fog_near, float fog_far, float view_z, int enabled,
                         float *power, char *error, size_t error_size)
{
    if (!power || !isfinite(view_z) || !isfinite(fog_near) || !isfinite(fog_far)) return RECVX_ROOM_BAD_ARGUMENT;
    if (!enabled) { *power=255; return RECVX_ROOM_OK; }
    RecvxRoomFogState fog;
    const int result=recvx_room_fog_generate(fog_near,fog_far,0,&fog,error,error_size);
    if (result) return result;
    return recvx_room_fog_sample(&fog,view_z,enabled,power,error,error_size);
}

int recvx_room_apply_event_camera(const RecvxRoomCameraView *base,
                                  const RecvxRoomEventCameraSelection *selection,
                                  RecvxRoomCameraView *camera,
                                  char *error, size_t error_size)
{
    RecvxRoomCameraView applied;
    const RecvxRoomEventCameraKeyframe *key;
    if (error && error_size) *error = 0;
    if (!base || !selection || !camera || !base->valid || !selection->valid)
        return fail(error, error_size, "event camera apply arguments invalid", RECVX_ROOM_BAD_ARGUMENT);
    if (selection->mode != 0)
        return fail(error, error_size, "event camera release has no projection", RECVX_ROOM_BAD_ARGUMENT);
    key = &selection->keyframe;
    if (key->lock_flags != 0)
        return fail(error, error_size, "event camera lock target pending", RECVX_ROOM_BAD_MODEL);
    if (key->perspective <= 0 || key->perspective >= 32768)
        return fail(error, error_size, "event camera perspective outside range", RECVX_ROOM_BAD_MODEL);
    for (unsigned i = 0; i < 3; ++i)
        if (!isfinite(key->position[i]))
            return fail(error, error_size, "event camera position nonfinite", RECVX_ROOM_BAD_MODEL);
    applied = *base;
    if (base->clip_near != 0.0f || base->clip_far != 0.0f) {
        if (!isfinite(base->clip_near) || !isfinite(base->clip_far) ||
            base->clip_near <= 0.0f || base->clip_far <= base->clip_near)
            return fail(error, error_size, "event camera clip range invalid", RECVX_ROOM_BAD_ARGUMENT);
    }
    applied.cut_index = UINT32_MAX;
    applied.px = key->position[0]; applied.py = key->position[1]; applied.pz = key->position[2];
    applied.ax = key->angles[0]; applied.ay = key->angles[1]; applied.az = key->angles[2];
    applied.lens = 0.0f;
    applied.perspective = key->perspective;
    applied.perspective_raw = (uint32_t)(uint16_t)key->perspective;
    applied.flags = key->flags;
    /* bhSetEventHideObjLgt applies the selected keyframe's MSB-first object
     * bitmap to the mutable room visibility state. Keep this host projection
     * separate from the disk record and clear the unused upper words. */
    memset(applied.hidden_objects, 0, sizeof(applied.hidden_objects));
    memcpy(applied.hidden_objects, key->hidden_objects,
           sizeof(key->hidden_objects));
    applied.fog_color = key->fog_color;
    applied.fog_near = key->fog_near; applied.fog_far = key->fog_far;
    if (!isfinite(applied.fog_near) || !isfinite(applied.fog_far))
        return fail(error, error_size, "event camera fog nonfinite", RECVX_ROOM_BAD_MODEL);
    if (recvx_room_camera_project_pose(&applied, &applied))
        return fail(error, error_size, "event camera matrix nonfinite", RECVX_ROOM_BAD_MODEL);
    applied.valid = 1;
    *camera = applied;
    return RECVX_ROOM_OK;
}

/* njOverhauserSpline is the PS2's uniform Catmull-Rom form.  The event-camera
 * initializer repeats the endpoint control points, so the first and last
 * segments have the same clamped tangent as the source arrays. */
static float event_camera_spline(float p0, float p1, float p2, float p3, float t)
{
    const float t2 = t * t, t3 = t2 * t;
    const float w0 = -0.5f * t + t2 - 0.5f * t3;
    const float w1 = 1.0f - 2.5f * t2 + 1.5f * t3;
    const float w2 = 0.5f * t + 2.0f * t2 - 1.5f * t3;
    const float w3 = -0.5f * t2 + 0.5f * t3;
    return p0 * w0 + p1 * w1 + p2 * w2 + p3 * w3;
}

/* High-level Ninja compatibility seam. Points are four packed xyz vectors;
 * no PS2 pointer or disk layout crosses this boundary. */
void recvx_room_overhauser_spline(const float *points, float answer[3], float frame)
{
    for (unsigned axis = 0; axis < 3; ++axis)
        answer[axis] = event_camera_spline(points[axis], points[3 + axis],
            points[6 + axis], points[9 + axis], frame);
}

// 雾距和雾色的相邻控制点相同时直接保留原值，避免舍入误差跨过雾表的量化边界。
static float event_fog_spline(float previous, float current, float next, float after, float t)
{
    if (previous == current && current == next && next == after) return current;
    return event_camera_spline(previous, current, next, after, t);
}

static uint32_t event_fog_color(uint32_t previous, uint32_t current,
                                uint32_t next, uint32_t after, float t)
{
    uint32_t rgb = 0;
    for (unsigned shift = 0; shift < 24u; shift += 8u) {
        const float value = event_fog_spline((float)((previous >> shift) & 255u),
            (float)((current >> shift) & 255u), (float)((next >> shift) & 255u),
            (float)((after >> shift) & 255u), t);
        const uint32_t channel = value <= 0.0f ? 0u : value >= 255.0f ? 255u : (uint32_t)value;
        rgb |= channel << shift;
    }
    return rgb;
}

static float event_camera_key_value(const RecvxRoomEventCameraKeyframe *previous,
                                    const RecvxRoomEventCameraKeyframe *current,
                                    const RecvxRoomEventCameraKeyframe *next,
                                    const RecvxRoomEventCameraKeyframe *after,
                                    unsigned field, float t)
{
    if (field < 3)
        return event_camera_spline(previous->position[field], current->position[field],
                                   next->position[field], after->position[field], t);
    if (field < 6) {
        /* bhCheckEvtCamLockPosition builds a continuous angle curve by
         * accumulating signed-short adjacent deltas before spline sampling.
         * A local equivalent differs only by whole turns from that curve. */
        const unsigned axis = field - 3;
        const float center = (float)current->angles[axis];
        const float before = center - camera_short_angle(
            current->angles[axis] - previous->angles[axis]);
        const float following = center + camera_short_angle(
            next->angles[axis] - current->angles[axis]);
        const float final = following + camera_short_angle(
            after->angles[axis] - next->angles[axis]);
        return event_camera_spline(before, center, following, final, t);
    }
    if (field == 6)
        return event_camera_spline((float)previous->perspective, (float)current->perspective,
                                   (float)next->perspective, (float)after->perspective, t);
    if (field == 7)
        return event_fog_spline(previous->fog_near, current->fog_near,
                                   next->fog_near, after->fog_near, t);
    return event_fog_spline(previous->fog_far, current->fog_far,
                               next->fog_far, after->fog_far, t);
}

/* Resolve CAM_KEYF_WORK lock targets into a temporary host key copy. Disk
 * records remain immutable; dynamic targets require an explicit runtime. */
static int event_camera_dynamic_target(const RecvxRoomRuntimeView *runtime,
                                       const RecvxRoomEventCameraKeyframe *key,
                                       float target[3], char *error, size_t error_size)
{
    const RecvxRoomEntityState *state = NULL;
    const RecvxRoomObjectWork *work = NULL;
    const RecvxEffectInstance *effect = NULL;
    const RecvxEffectObjectWork *effect_work = NULL;
    uint32_t work_count = 0;
    unsigned index = 0, node;
    if (!runtime || !key || !target)
        return fail(error, error_size, "event camera dynamic lock runtime missing",
                    RECVX_ROOM_REQUIRED);
    if (key->lock_object < 0)
        return fail(error, error_size, "event camera dynamic lock node malformed",
                    RECVX_ROOM_BAD_MODEL);
    node = (unsigned)key->lock_object;
    if (key->lock_flags == 1) {
        /* cut.c clamps lkono to root when the requested node is outside the
         * active player model.  Reuse the player work borrowed by Monitor;
         * root still uses the authoritative player matrix. */
        state = &runtime->player_state;
        work = runtime->player_model_work;
        work_count = runtime->player_model_work_count;
    } else if (key->lock_flags == 2) {
        if (runtime->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
            runtime->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES)
            return fail(error, error_size, "event camera enemy lock target invalid",
                        RECVX_ROOM_BAD_MODEL);
        /* cut.c indexes ene[] directly and clamps lkno against rom->ene_n;
         * keep that identity separate from the light ETTY mapping. */
        if (key->lock_number < 0)
            return fail(error, error_size, "event camera enemy lock target invalid", RECVX_ROOM_BAD_MODEL);
        if ((unsigned)key->lock_number < runtime->enemy_count)
            index = (unsigned)key->lock_number;
        if (index >= runtime->enemy_pool_count)
            return fail(error, error_size, "event camera enemy lock pool invalid",
                        RECVX_ROOM_BAD_MODEL);
        state = &runtime->enemy_state[index];
        for (unsigned record = 0; record < runtime->enemy_count; ++record)
            if (node != 0 && runtime->enemy_pool_slot[record] == index &&
                runtime->enemy_models[record].model_count) {
                const RecvxRoomEnemyContainer *container = &runtime->enemy_models[record];
                const uint32_t model_number = runtime->actor_state[index].model_number;
                if (model_number >= container->model_count || model_number >= RECVX_ROOM_ENEMY_MAX_MODELS)
                    return fail(error, error_size, "event camera enemy model invalid", RECVX_ROOM_BAD_MODEL);
                const RecvxRoomEnemyModel *model = &container->models[model_number];
                work = model->face_hierarchy ? RECVX_ROOM_FACE_WORK(model->face_hierarchy) : model->object_work;
                work_count = model->face_hierarchy ? model->face_hierarchy->count : model->object_count;
                break;
            }
    } else if (key->lock_flags == 3) {
        if (runtime->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS)
            return fail(error, error_size, "event camera object lock target invalid",
                        RECVX_ROOM_BAD_MODEL);
        if (key->lock_number < 0)
            return fail(error, error_size, "event camera object lock target invalid", RECVX_ROOM_BAD_MODEL);
        if ((unsigned)key->lock_number < runtime->object_count)
            index = (unsigned)key->lock_number;
        state = &runtime->object_state[index];
        work = runtime->objects[index].object_work;
        work_count = runtime->objects[index].model_object_count;
    } else if (key->lock_flags == 4) {
        if (runtime->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS)
            return fail(error, error_size, "event camera item lock target invalid",
                        RECVX_ROOM_BAD_MODEL);
        if (key->lock_number < 0)
            return fail(error, error_size, "event camera item lock target invalid", RECVX_ROOM_BAD_MODEL);
        if ((unsigned)key->lock_number < runtime->item_count)
            index = (unsigned)key->lock_number;
        state = &runtime->item_state[index];
        work = runtime->items[index].object_work;
        work_count = runtime->items[index].model_object_count;
    } else if (key->lock_flags == 5) {
        if (!runtime->effect_pool || runtime->effect_pool->manifest == NULL ||
            runtime->effect_pool->graph == NULL || runtime->effect_count == 0u ||
            runtime->effect_count > 256u)
            return fail(error, error_size, "event camera effect lock target unavailable",
                        RECVX_ROOM_REQUIRED);
        if (key->lock_number < 0)
            return fail(error, error_size, "event camera effect lock target invalid",
                        RECVX_ROOM_BAD_MODEL);
        if ((unsigned)key->lock_number < runtime->effect_count)
            index = (unsigned)key->lock_number;
        if (index >= runtime->effect_count)
            return fail(error, error_size, "event camera effect lock target missing",
                        RECVX_ROOM_REQUIRED);
        const int32_t slot = runtime->effects[index].slot;
        if (slot < 0 || (unsigned)slot >= RECVX_EFFECT_INSTANCE_CAPACITY)
            return fail(error, error_size, "event camera effect lock slot invalid",
                        RECVX_ROOM_BAD_MODEL);
        effect = &runtime->effect_pool->instances[slot];
        if (!(effect->flags & 1u) || !effect->model_root)
            return fail(error, error_size, "event camera effect lock model unavailable",
                        RECVX_ROOM_REQUIRED);
        const RecvxEffectObjectGraph *graph = runtime->effect_pool->graph;
        const uintptr_t graph_begin = (uintptr_t)&graph->nodes[0];
        const uintptr_t graph_end = (uintptr_t)&graph->nodes[RECVX_EFFECT_RUNTIME_MAX_OBJECTS];
        const uintptr_t root_addr = (uintptr_t)effect->model_root;
        if (root_addr < graph_begin || root_addr >= graph_end ||
            (root_addr - graph_begin) % sizeof(graph->nodes[0]) != 0u)
            return fail(error, error_size, "event camera effect lock root invalid",
                        RECVX_ROOM_BAD_MODEL);
        const size_t root_index = (size_t)((root_addr - graph_begin) /
                                           sizeof(graph->nodes[0]));
        if (root_index >= graph->object_count)
            return fail(error, error_size, "event camera effect lock root invalid",
                        RECVX_ROOM_BAD_MODEL);
        unsigned block = 0;
        for (; block < graph->block_count; ++block)
            if (graph->roots[block] == effect->model_root) break;
        if (block >= graph->block_count || block >= runtime->effect_pool->manifest->block_count)
            return fail(error, error_size, "event camera effect lock block invalid",
                        RECVX_ROOM_BAD_MODEL);
        work_count = runtime->effect_pool->manifest->blocks[block].object_count;
        if (!work_count || (size_t)root_index + work_count > graph->object_count)
            return fail(error, error_size, "event camera effect lock work invalid",
                        RECVX_ROOM_BAD_MODEL);
        /* Bound each selected node through the actual graph work owner; the
         * production arena and isolated graph storage use the same consumer. */
        const unsigned selected=node<work_count ? node : 0u;
        effect_work = graph->nodes[root_index+selected].work;
    } else {
        return fail(error, error_size, "event camera effect lock target pending",
                    RECVX_ROOM_REQUIRED);
    }
    if (!state)
        if (!effect) return fail(error, error_size,
            "event camera dynamic lock state missing", RECVX_ROOM_REQUIRED);
    /* bhGetEvtCamLockPosition resets lkono to zero when obj_num <= lkono.
     * The disk key remains immutable; only this borrowed view is clamped. */
    if (node >= work_count)
        node = 0;
    const float *matrix = NULL;
    if (node == 0) {
        matrix = effect ? effect->matrix : state->matrix;
    } else {
        if (effect) {
            if (!effect_work)
                return fail(error, error_size, "event camera effect work owner unavailable",
                            RECVX_ROOM_REQUIRED);
            matrix = effect_work->matrix;
        } else if (!work) {
            return fail(error, error_size, "event camera dynamic lock node missing",
                        RECVX_ROOM_REQUIRED);
        } else {
            matrix = work[node].matrix;
        }
    }
    for (unsigned axis = 0; axis < 3; ++axis) {
        target[axis] = matrix[axis] * key->lock_position[0] +
            matrix[4u + axis] * key->lock_position[1] +
            matrix[8u + axis] * key->lock_position[2] + matrix[12u + axis];
        if (!isfinite(target[axis]))
            return fail(error, error_size, "event camera dynamic lock matrix nonfinite",
                        RECVX_ROOM_BAD_MODEL);
    }
    return RECVX_ROOM_OK;
}

static int event_camera_resolve_lock(const RecvxRoomResourceView *view,
                                     RecvxRoomEventCameraKeyframe *key,
                                     const RecvxRoomRuntimeView *runtime,
                                     char *error, size_t error_size)
{
    float target[3];
    if (key->lock_flags == 0)
        return RECVX_ROOM_OK;
    if (key->lock_flags != 6) {
        const int dynamic_result = event_camera_dynamic_target(runtime, key, target,
                                                               error, error_size);
        if (dynamic_result != RECVX_ROOM_OK)
            return dynamic_result;
        const float dx = target[0] - key->position[0];
        const float dy = target[1] - key->position[1];
        const float dz = target[2] - key->position[2];
        const float horizontal = sqrtf(dx * dx + dz * dz);
        if (!isfinite(horizontal))
            return fail(error, error_size, "event camera dynamic lock distance nonfinite",
                        RECVX_ROOM_BAD_MODEL);
        key->angles[0] = (int16_t)(-(int)(10430.381f * atan2f(dy, horizontal)));
        key->angles[1] = (int16_t)(-(int)(10430.381f * atan2f(dx, dz)) + 32768);
        key->lock_flags = 0;
        return RECVX_ROOM_OK;
    }
    if (!view || !view->data || key->lock_number < 0 ||
        (uint32_t)key->lock_number >= view->counts[9])
        return fail(error, error_size, "event camera static lock POS invalid",
                    RECVX_ROOM_BAD_MODEL);
    const size_t offset = (size_t)view->root_offset + 0x24u +
        (size_t)(uint16_t)key->lock_number * 0x10u;
    if (!range_ok(offset, 0x10u, view->size))
        return fail(error, error_size, "event camera static lock POS out of bounds",
                    RECVX_ROOM_BAD_OFFSET);
    for (unsigned axis = 0; axis < 3; ++axis) {
        target[axis] = f32(view->data + offset + axis * 4u) + key->lock_position[axis];
        if (!isfinite(target[axis]))
            return fail(error, error_size, "event camera static lock POS nonfinite",
                        RECVX_ROOM_BAD_MODEL);
    }
    const float dx = target[0] - key->position[0];
    const float dy = target[1] - key->position[1];
    const float dz = target[2] - key->position[2];
    const float horizontal = sqrtf(dx * dx + dz * dz);
    if (!isfinite(horizontal))
        return fail(error, error_size, "event camera static lock distance nonfinite",
                    RECVX_ROOM_BAD_MODEL);
    const int ax = -(int)(10430.381f * atan2f(dy, horizontal));
    const int ay = -(int)(10430.381f * atan2f(dx, dz)) + 32768;
    key->angles[0] = (int16_t)ax;
    key->angles[1] = (int16_t)ay;
    key->lock_flags = 0;
    return RECVX_ROOM_OK;
}

int recvx_room_event_camera_prepare(const RecvxRoomRuntimeView *runtime,
                                    const RecvxRoomEventCameraSelection *selection,
                                    const RecvxRoomCameraView *base,
                                    RecvxRoomCameraView *output,
                                    char *error, size_t error_size)
{
    if (!runtime || !runtime->resource || !selection || !base || !output)
        return fail(error, error_size, "event camera setup arguments invalid", RECVX_ROOM_BAD_ARGUMENT);
    RecvxRoomEventCameraSelection resolved = *selection;
    const int result = event_camera_resolve_lock(runtime->resource, &resolved.keyframe,
                                                runtime, error, error_size);
    if (result != RECVX_ROOM_OK) return result;
    return recvx_room_apply_event_camera(base, &resolved, output, error, error_size);
}

int recvx_room_event_camera_step_runtime(const RecvxRoomResourceView *view,
                                         const RecvxRoomEventCameraSelection *selection,
                                         const RecvxRoomCameraView *base,
                                         const RecvxRoomRuntimeView *runtime,
                                         RecvxRoomEventCameraController *controller,
                                         RecvxRoomCameraView *camera,
                                         int paused,
                                         char *error, size_t error_size)
{
    RecvxRoomEventCameraController staged;
    RecvxRoomEventCameraSelection current, previous, after, interpolated;
    RecvxRoomEventCameraSelection next = {0};
    RecvxRoomCameraView output;
    if (error && error_size) *error = 0;
    if (!view || !selection || !base || !controller || !camera ||
        !base->valid || !selection->valid || selection->mode != 0)
        return fail(error, error_size, "event camera step arguments invalid", RECVX_ROOM_BAD_ARGUMENT);
    /* bhControlEventCamera has no mode3 case: preserve the retained pose,
     * cursor and visibility until bhCamPauseSet resumes mode1. */
    if (controller->mode == 3u) {
        if (!camera->valid) return RECVX_ROOM_BAD_ARGUMENT;
        return RECVX_ROOM_OK;
    }
    const unsigned selected_camera = controller->active ? controller->camera_number :
        selection->camera_number;
    const unsigned selected_key = controller->active ? controller->keyframe_number :
        selection->keyframe_number;
    const int result = recvx_room_event_camera_select(view, selected_camera,
        selected_key, &current, error, error_size);
    if (result != RECVX_ROOM_OK) return result;
    if (current.keyframe.frame < 0)
        return fail(error, error_size, "event camera frame negative", RECVX_ROOM_BAD_MODEL);
    if (current.next_number < 0 || (unsigned)current.next_number > view->event_camera_count)
        return fail(error, error_size, "event camera next chain invalid", RECVX_ROOM_BAD_MODEL);
    {
        const int lock_result = event_camera_resolve_lock(view, &current.keyframe, runtime,
                                                           error, error_size);
        if (lock_result != RECVX_ROOM_OK) return lock_result;
    }
    if (current.keyframe.next_number != 0)
        return fail(error, error_size, "event camera key next chain pending", RECVX_ROOM_REQUIRED);
    staged = *controller;
    staged.light_visibility_changed = 0;
    if (!staged.active || staged.camera_number != current.camera_number ||
        staged.keyframe_count != current.keyframe_count) {
        memset(&staged, 0, sizeof(staged));
        staged.active = 1;
        staged.light_visibility_changed = 1;
        staged.camera_number = current.camera_number;
        staged.keyframe_count = current.keyframe_count;
        staged.keyframe_number = (uint16_t)selected_key;
        staged.mode = 1;
        memcpy(staged.hidden_objects, current.keyframe.hidden_objects, sizeof(staged.hidden_objects));
        memcpy(staged.hidden_lights, current.keyframe.hidden_lights, sizeof(staged.hidden_lights));
    }
    if (staged.mode != 1 && staged.mode != 2)
        return fail(error, error_size, "event camera controller mode invalid", RECVX_ROOM_BAD_ARGUMENT);

    /* Mode 2 holds the final key. Mode 1 evaluates one source keyframe
     * segment, then advances the host-owned key index after its duration. */
    if (staged.keyframe_number >= current.keyframe_count)
        return fail(error, error_size, "event camera controller key invalid", RECVX_ROOM_BAD_ARGUMENT);
    if (staged.keyframe_number != current.keyframe_number) {
        const int selected_result = recvx_room_event_camera_select(view,
            current.camera_number, staged.keyframe_number, &current, error, error_size);
        if (selected_result != RECVX_ROOM_OK) return selected_result;
        if (current.keyframe.frame < 0 || current.keyframe.next_number != 0)
            return fail(error, error_size, "event camera key unsupported", RECVX_ROOM_REQUIRED);
        {
            const int lock_result = event_camera_resolve_lock(view, &current.keyframe, runtime,
                                                               error, error_size);
            if (lock_result != RECVX_ROOM_OK) return lock_result;
        }
    }
    interpolated = current;
    const unsigned key = staged.keyframe_number;
    const unsigned count = current.keyframe_count;
    const int has_chain = current.next_number != 0;
    const int at_chain_end = has_chain && key + 1u == count;
    const unsigned chain_camera = has_chain ? (unsigned)current.next_number - 1u : 0u;
    if (staged.mode == 1 && (key + 1u < count || at_chain_end)) {
        const unsigned next_camera = at_chain_end ? chain_camera : current.camera_number;
        const unsigned next_key = at_chain_end ? 0u : key + 1u;
        if (recvx_room_event_camera_select(view, next_camera, next_key,
                &next, error, error_size) != RECVX_ROOM_OK)
            return fail(error, error_size, "event camera next key unavailable", RECVX_ROOM_BAD_OFFSET);
        if (next.keyframe.frame < 0 || next.keyframe.next_number != 0)
            return fail(error, error_size, "event camera key unsupported", RECVX_ROOM_REQUIRED);
        {
            const int lock_result = event_camera_resolve_lock(view, &next.keyframe, runtime,
                                                               error, error_size);
            if (lock_result != RECVX_ROOM_OK) return lock_result;
        }
        /* bhInitEventCamera fills the leading point from the tail only for
         * a self-loop. The trailing points come from the authored next EVC. */
        if (key > 0 || (has_chain && chain_camera == current.camera_number)) {
            const unsigned previous_key = key > 0 ? key - 1u : count - 1u;
            if (recvx_room_event_camera_select(view, current.camera_number,
                    previous_key, &previous, error, error_size) != RECVX_ROOM_OK)
                return fail(error, error_size, "event camera previous key unavailable", RECVX_ROOM_BAD_OFFSET);
            {
                const int lock_result = event_camera_resolve_lock(view, &previous.keyframe, runtime,
                                                                   error, error_size);
                if (lock_result != RECVX_ROOM_OK) return lock_result;
            }
        } else previous = current;
        if (next_key + 1u < next.keyframe_count || (has_chain && !at_chain_end)) {
            const int past_end = next_key + 1u == next.keyframe_count;
            const unsigned after_camera = past_end ? chain_camera : next_camera;
            const unsigned after_key = past_end ? 0u : next_key + 1u;
            if (recvx_room_event_camera_select(view, after_camera,
                    after_key, &after, error, error_size) != RECVX_ROOM_OK)
                return fail(error, error_size, "event camera spline key unavailable", RECVX_ROOM_BAD_OFFSET);
            {
                const int lock_result = event_camera_resolve_lock(view, &after.keyframe, runtime,
                                                                   error, error_size);
                if (lock_result != RECVX_ROOM_OK) return lock_result;
            }
        } else after = next;
        const uint32_t frame = (uint32_t)current.keyframe.frame;
        const float fraction = frame ? (float)staged.ct0 / (float)frame : 0.0f;
        for (unsigned axis = 0; axis < 3; ++axis) {
            interpolated.keyframe.position[axis] = event_camera_key_value(
                &previous.keyframe, &current.keyframe, &next.keyframe, &after.keyframe, axis, fraction);
            interpolated.keyframe.angles[axis] = (int16_t)camera_short_angle((int)event_camera_key_value(
                &previous.keyframe, &current.keyframe, &next.keyframe, &after.keyframe, axis + 3, fraction));
        }
        interpolated.keyframe.perspective = (int16_t)event_camera_key_value(
            &previous.keyframe, &current.keyframe, &next.keyframe, &after.keyframe, 6, fraction);
        interpolated.keyframe.fog_near = event_camera_key_value(
            &previous.keyframe, &current.keyframe, &next.keyframe, &after.keyframe, 7, fraction);
        interpolated.keyframe.fog_far = event_camera_key_value(
            &previous.keyframe, &current.keyframe, &next.keyframe, &after.keyframe, 8, fraction);
        // 原版 bhControlEventCamera 对 RGB 三个通道分别插值、限幅，再截断成整数。
        interpolated.keyframe.fog_color = event_fog_color(previous.keyframe.fog_color,
            current.keyframe.fog_color, next.keyframe.fog_color, after.keyframe.fog_color, fraction);
        if (!isfinite(interpolated.keyframe.perspective) ||
            !isfinite(interpolated.keyframe.fog_near) || !isfinite(interpolated.keyframe.fog_far))
            return fail(error, error_size, "event camera spline nonfinite", RECVX_ROOM_BAD_MODEL);
    }
    const int projection = recvx_room_apply_event_camera(base, &interpolated, &output, error, error_size);
    if (projection != RECVX_ROOM_OK) return projection;
    /* Original mode2 breaks before bhSetEventHideObjLgt at the final key.
     * Its pose is held, but visibility remains the last published segment. */
    memset(output.hidden_objects, 0, sizeof(output.hidden_objects));
    memcpy(output.hidden_objects, staged.hidden_objects, sizeof(staged.hidden_objects));
    // 原控制器在本次求值后就可能进入下一段。先保存生成当前姿态的键和显隐表，供绘制使用。
    staged.pose_camera = current.camera_number;
    staged.pose_key = current.keyframe_number;
    memcpy(staged.pose_hidden_objects, staged.hidden_objects, sizeof(staged.pose_hidden_objects));
    const uint32_t frame = (uint32_t)current.keyframe.frame;
    if (staged.mode == 1) {
        staged.frame_fraction = frame ? (1.0f / (float)frame) * staged.ct0 : 0.0f;
        if (!paused) ++staged.ct0;
        if (frame <= staged.ct0) {
            staged.ct0 = 0;
            staged.frame_fraction = 0;
            if (staged.keyframe_number + 1u < staged.keyframe_count) {
                ++staged.keyframe_number;
                if (recvx_room_event_camera_select(view, current.camera_number,
                        staged.keyframe_number, &next, error, error_size) != RECVX_ROOM_OK)
                    return fail(error, error_size, "event camera light key unavailable", RECVX_ROOM_BAD_OFFSET);
                if (!current.next_number && staged.keyframe_number >= staged.keyframe_count - 1u) {
                    staged.completed = 1;
                    staged.mode = 2;
                } else {
                    memcpy(staged.hidden_lights, next.keyframe.hidden_lights, sizeof(staged.hidden_lights));
                    memcpy(staged.hidden_objects, next.keyframe.hidden_objects, sizeof(staged.hidden_objects));
                    memcpy(output.hidden_objects, staged.hidden_objects, sizeof(staged.hidden_objects));
                    staged.light_visibility_changed = 1;
                }
            } else if (at_chain_end) {
                /* next is the same checked key used to finish this segment. */
                staged.camera_number = next.camera_number;
                staged.keyframe_number = 0;
                staged.keyframe_count = next.keyframe_count;
                staged.completed = 0;
                staged.mode = 1;
                memcpy(staged.hidden_objects, next.keyframe.hidden_objects, sizeof(staged.hidden_objects));
                memcpy(staged.hidden_lights, next.keyframe.hidden_lights,
                       sizeof(staged.hidden_lights));
                staged.light_visibility_changed = 1;
                /* bhSetEventHideObjLgt runs immediately after the source
                 * camera chain advances, while the current camera transform
                 * remains the frame's projected output. */
                memset(output.hidden_objects, 0, sizeof(output.hidden_objects));
                memcpy(output.hidden_objects, next.keyframe.hidden_objects,
                       sizeof(next.keyframe.hidden_objects));
            } else {
                staged.completed = 1;
                staged.mode = 2;
            }
        }
    } else {
        staged.frame_fraction = 0;
    }
    /* Source mode 2 holds the final event key. Only bhCamSet(mode=1)
     * releases it; reaching the duration must not restore static CUT. */
    *controller = staged;
    *camera = output;
    return RECVX_ROOM_OK;
}

int recvx_room_event_camera_step(const RecvxRoomResourceView *view,
                                 const RecvxRoomEventCameraSelection *selection,
                                 const RecvxRoomCameraView *base,
                                 RecvxRoomEventCameraController *controller,
                                 RecvxRoomCameraView *camera,
                                 int paused,
                                 char *error, size_t error_size)
{
    return recvx_room_event_camera_step_runtime(view, selection, base, NULL,
                                                controller, camera, paused,
                                                error, error_size);
}

int recvx_room_parse(const unsigned char *data, size_t size,
                     RecvxRoomResourceView *view, char *error, size_t error_size)
{
    RecvxRoomRdtHeaderProjection header;
    uint32_t next_model = UINT32_MAX;
    size_t pointer_count;
    if (error && error_size) *error = 0;
    if (!data || !view) return fail(error, error_size, "invalid room arguments", RECVX_ROOM_BAD_ARGUMENT);
    memset(view, 0, sizeof(*view));
    {
        const int header_result = recvx_room_project_rdt_header(data, size, &header, error, error_size);
        if (header_result != RECVX_ROOM_OK) return header_result;
    }
    view->version = header.version;
    view->root_offset = header.root_offset;
    view->data_offset = header.data_offset;
    view->motion_offset = header.motion_offset;
    view->event_offset = header.event_offset;
    view->texture_offset = header.texture_offset;
    for (unsigned i = 0; i < 14; ++i) view->counts[i] = u32(data + view->root_offset + 0x80u + i * 4u);
    /* ROM_WORK::evcp and ::evlp are PS2 pointers at +0x34/+0x3c. The RDT
     * stores the event-camera records immediately before the message area;
     * retain only the fixed-width disk offset/count projection here. */
    view->event_camera_offset = u32(data + view->root_offset + 0x34u);
    view->event_camera_count = u32(data + view->root_offset + 0xACu);
    if (view->event_camera_count > 256u ||
        !range_ok(view->event_camera_offset,
                  (size_t)view->event_camera_count * 0x808u, size))
        return fail(error, error_size, "room event camera records out of bounds", RECVX_ROOM_BAD_OFFSET);
    view->model_offset = u32(data + view->data_offset);
    if (!range_ok(view->model_offset, 16, size) || memcmp(data + view->model_offset, "MDL", 3) != 0)
        return fail(error, error_size, "room model header invalid", RECVX_ROOM_BAD_MODEL);
    /* bhSetRoom consumes an enemy model pointer only for ETTY flg bit0.
     * Match the later runtime walk so inactive records cannot make model
     * extent discovery read beyond the authored pointer table. */
    const uint32_t enemy_offset = u32(data + view->root_offset + 8u);
    if (view->counts[2] > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        !range_ok(enemy_offset, (size_t)view->counts[2] * 0x24u, size))
        return fail(error, error_size, "room enemy model records out of bounds", RECVX_ROOM_BAD_OFFSET);
    pointer_count = 1u + (size_t)(view->counts[3] > 4u ? view->counts[3] - 4u : 0u) + view->counts[4];
    for (uint32_t i = 0; i < view->counts[2]; ++i)
        if (u32(data + enemy_offset + (size_t)i * 0x24u) & 1u) ++pointer_count;
    if (pointer_count > 256u) return fail(error, error_size, "room model pointer count invalid", RECVX_ROOM_BAD_MODEL);
    for (size_t i = 1; i < pointer_count; ++i) {
        size_t at = (size_t)view->data_offset + i * 4u;
        if (!range_ok(at, 4, size)) return fail(error, error_size, "room model table truncated", RECVX_ROOM_TRUNCATED);
        uint32_t candidate = u32(data + at);
        if (candidate > view->model_offset && candidate < next_model) next_model = candidate;
    }
    if (next_model == UINT32_MAX) next_model = (uint32_t)size;
    if (next_model <= view->model_offset || !range_ok(view->model_offset, next_model - view->model_offset, size))
        return fail(error, error_size, "room model extent invalid", RECVX_ROOM_BAD_MODEL);
    view->model_size = next_model - view->model_offset;
    if (recvx_effect_parse_mld(data + view->model_offset, view->model_size, &view->model) != RECVX_EFFECT_OK)
        return fail(error, error_size, "room MLD header or object table invalid", RECVX_ROOM_BAD_MODEL);
    view->data = data; view->size = size;
    return RECVX_ROOM_OK;
}

int recvx_room_event_camera_select(const RecvxRoomResourceView *view,
                                   unsigned camera_number, unsigned keyframe_number,
                                   RecvxRoomEventCameraSelection *selection,
                                   char *error, size_t error_size)
{
    RecvxRoomEventCameraSelection parsed = {0};
    const unsigned char *record, *keyf;
    uint16_t keyframe_count;
    if (error && error_size) *error = 0;
    if (!view || !selection || !view->data)
        return fail(error, error_size, "event camera selection arguments invalid", RECVX_ROOM_BAD_ARGUMENT);
    if (camera_number >= view->event_camera_count)
        return fail(error, error_size, "event camera number out of bounds", RECVX_ROOM_BAD_ARGUMENT);
    if (!range_ok(view->event_camera_offset + (size_t)camera_number * 0x808u,
                  0x808u, view->size))
        return fail(error, error_size, "event camera record out of bounds", RECVX_ROOM_BAD_OFFSET);
    record = view->data + view->event_camera_offset + (size_t)camera_number * 0x808u;
    keyframe_count = u16(record + 6u);
    if (!keyframe_count || keyframe_count > 16u || keyframe_number >= keyframe_count)
        return fail(error, error_size, "event camera keyframe invalid", RECVX_ROOM_BAD_ARGUMENT);
    keyf = record + 8u + (size_t)keyframe_number * 0x80u;
    unsigned char patched_key[0x80];
    if (view->event_camera_item_flag_overrides && camera_number == 0u &&
        (keyframe_number == 1u || keyframe_number == 2u)) {
        const uint8_t *overrides = view->event_camera_item_flag_overrides;
        static const unsigned fields[3] = {0x40u, 0x64u, 0x08u};
        const unsigned first = keyframe_number == 1u ? 0u : 2u;
        const unsigned end = keyframe_number == 1u ? 2u : 3u;
        memcpy(patched_key, keyf, sizeof(patched_key));
        for (unsigned i = first; i < end; ++i) {
            if (overrides[i])
                patched_key[fields[i]] = (uint8_t)((patched_key[fields[i]] & 0xfeu) |
                    (overrides[i] == 2u ? 1u : 0u));
        }
        keyf = patched_key;
    }
    parsed.mode = 0;
    parsed.camera_number = (uint16_t)camera_number;
    parsed.keyframe_number = (uint16_t)keyframe_number;
    parsed.keyframe_count = keyframe_count;
    parsed.flags = u16(record);
    parsed.type = u16(record + 2u);
    parsed.next_number = (int16_t)u16(record + 4u);
    parsed.keyframe.flags = u16(keyf);
    parsed.keyframe.frame = (int16_t)u16(keyf + 2u);
    for (unsigned axis = 0; axis < 3u; ++axis) {
        parsed.keyframe.position[axis] = f32(keyf + 4u + axis * 4u);
        parsed.keyframe.angles[axis] = (int16_t)u16(keyf + 0x10u + axis * 2u);
        parsed.keyframe.lock_position[axis] = f32(keyf + 0x5Cu + axis * 4u);
        if (!isfinite(parsed.keyframe.position[axis]) ||
            !isfinite(parsed.keyframe.lock_position[axis]))
            return fail(error, error_size, "event camera keyframe position nonfinite", RECVX_ROOM_BAD_MODEL);
    }
    parsed.keyframe.perspective = (int16_t)u16(keyf + 0x16u);
    for (unsigned i = 0; i < 8u; ++i)
        parsed.keyframe.hidden_objects[i] = u32(keyf + 0x18u + i * 4u);
    for (unsigned i = 0; i < 4u; ++i)
        parsed.keyframe.hidden_lights[i] = u32(keyf + 0x38u + i * 4u);
    parsed.keyframe.lock_flags = (int16_t)u16(keyf + 0x54u);
    parsed.keyframe.lock_number = (int16_t)u16(keyf + 0x56u);
    parsed.keyframe.lock_object = (int16_t)u16(keyf + 0x58u);
    parsed.keyframe.next_number = (int16_t)u16(keyf + 0x5Au);
    parsed.keyframe.fog_color = u32(keyf + 0x48u);
    parsed.keyframe.fog_near = f32(keyf + 0x4Cu);
    parsed.keyframe.fog_far = f32(keyf + 0x50u);
    if (!isfinite(parsed.keyframe.fog_near) || !isfinite(parsed.keyframe.fog_far))
        return fail(error, error_size, "event camera fog nonfinite", RECVX_ROOM_BAD_MODEL);
    parsed.valid = 1;
    *selection = parsed;
    return RECVX_ROOM_OK;
}

int recvx_room_apply_event_light_visibility(const RecvxRoomEventCameraSelection *selection,
                                            const uint32_t *base_flags,
                                            RecvxRoomLightView *lights, uint32_t count,
                                            char *error, size_t error_size)
{
    uint32_t staged[RECVX_ROOM_RUNTIME_MAX_LIGHTS];
    if (error && error_size) *error = 0;
    if (!selection || !selection->valid || !base_flags || !lights ||
        count > RECVX_ROOM_RUNTIME_MAX_LIGHTS)
        return fail(error, error_size, "event light visibility arguments invalid", RECVX_ROOM_BAD_ARGUMENT);
    if (count > 128u)
        return fail(error, error_size, "event light bitmap capacity exceeded", RECVX_ROOM_BAD_MODEL);
    for (uint32_t i = 0; i < count; ++i) {
        staged[i] = base_flags[i];
        if (selection->keyframe.hidden_lights[i / 32u] & (0x80000000u >> (i & 31u)))
            staged[i] &= ~0x2u;
        else
            staged[i] |= 0x2u;
    }
    for (uint32_t i = 0; i < count; ++i)
        lights[i].flags = staged[i];
    return RECVX_ROOM_OK;
}


/* The main MLD is a mutable room-generation copy. RDX/cache bytes remain
 * immutable. bhSetDoor uses the same source service on its owned MPAC copy. */
typedef struct RecvxRoomFlatContext {
    RecvxMldBlockView block;
    unsigned char *data;
    unsigned char visited[256];
    int failure;
    char *error;
    size_t error_size;
} RecvxRoomFlatContext;

static int room_flat_fail(RecvxRoomFlatContext *work, const char *message, int result)
{
    work->failure = fail(work->error, work->error_size, message, result);
    return work->failure;
}
static int room_flat_object(RecvxRoomFlatContext *work, uint32_t offset, RecvxMldObjectView *object)
{
    uint32_t index;
    if (offset < work->block.object_offset || (offset-work->block.object_offset) % 52u ||
        (index=(offset-work->block.object_offset)/52u) >= work->block.object_count ||
        work->visited[index] || recvx_effect_mld_object(&work->block,index,object))
        return room_flat_fail(work,"room flat-off object link invalid/cyclic; prefix retained",RECVX_ROOM_BAD_MODEL);
    work->visited[index] = 1;
    return RECVX_ROOM_OK;
}
static int room_flat_plist(RecvxRoomFlatContext *work, const RecvxMldObjectView *object, size_t *offset)
{
    RecvxCnkModelView model;
    if (recvx_effect_mld_model(&work->block,object,&model) || !model.relative_data ||
        model.plist_offset == UINT32_MAX ||
        !range_ok(16u+(size_t)model.plist_offset,2u,work->block.size))
        return room_flat_fail(work,"room flat-off plist offset invalid; prefix retained",RECVX_ROOM_BAD_MODEL);
    *offset = 16u+(size_t)model.plist_offset;
    return RECVX_ROOM_OK;
}
static int room_flat_read(RecvxRoomFlatContext *work, size_t offset, uint16_t *word)
{
    if (!range_ok(offset,2u,work->block.size))
        return room_flat_fail(work,"room flat-off primitive truncated; prefix retained",RECVX_ROOM_BAD_CHUNK);
    *word = u16(work->data+offset);
    return RECVX_ROOM_OK;
}
static int room_flat_advance(RecvxRoomFlatContext *work, size_t *offset, int halfwords)
{
    if (halfwords < 0 || !range_ok(*offset,(size_t)halfwords*2u,work->block.size))
        return room_flat_fail(work,"room flat-off primitive size malformed; prefix retained",RECVX_ROOM_BAD_CHUNK);
    *offset += (size_t)halfwords*2u;
    return RECVX_ROOM_OK;
}
static void room_flat_clear(RecvxRoomFlatContext *work, size_t offset)
{
    /* The preceding checked source header read guarantees these two bytes. */
    work->data[offset+1u] &= 0xdfu;
}
#include "room_cnk_flat_off.inc"

int recvx_room_model_flat_off(unsigned char *data, size_t size, RecvxMldBlockView *model,
    char *error, size_t error_size)
{
    RecvxRoomFlatContext work = {0};
    if (error && error_size) *error = 0;
    if (!data || !model || recvx_effect_parse_mld(data,size,&work.block) ||
        !work.block.object_count || work.block.object_count > 256u ||
        work.block.object_offset == UINT32_MAX)
        return fail(error,error_size,"room flat-off main MLD invalid",RECVX_ROOM_BAD_MODEL);
    work.data=data; work.error=error; work.error_size=error_size;
    *model=work.block;
    return source_npCnkFlatOff(&work,work.block.object_offset);
}

int recvx_room_summarize_model(const RecvxRoomResourceView *view,
                               RecvxRoomModelSummary *summary,
                               char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!view || !summary) return fail(error, error_size, "invalid model summary arguments", RECVX_ROOM_BAD_ARGUMENT);
    memset(summary, 0, sizeof(*summary));
    summary->object_count = view->model.object_count;
    for (uint32_t i = 0; i < view->model.object_count; ++i) {
        RecvxMldObjectView object; RecvxCnkModelView model;
        if (recvx_effect_mld_object(&view->model, i, &object) != RECVX_EFFECT_OK)
            return fail(error, error_size, "room object link out of bounds", RECVX_ROOM_BAD_MODEL);
        if (object.child_offset != UINT32_MAX || object.sibling_offset != UINT32_MAX) ++summary->linked_objects;
        /* CNK object links are offsets from the MLD data area.  They are
         * aligned relative to the object table, not relative to byte zero. */
        for (unsigned link = 0; link < 2; ++link) {
            uint32_t offset = link == 0 ? object.child_offset : object.sibling_offset;
            if (offset == UINT32_MAX) continue;
            if (offset < view->model.object_offset ||
                offset - view->model.object_offset >= (uint32_t)view->model.object_count * 0x34u ||
                (offset - view->model.object_offset) % 0x34u)
                ++summary->invalid_links;
        }
        if (object.model_offset == UINT32_MAX) continue;
        if (recvx_effect_mld_model(&view->model, &object, &model) != RECVX_EFFECT_OK)
            return fail(error, error_size, "room CNK model out of bounds", RECVX_ROOM_BAD_MODEL);
        ++summary->model_count;
        for (unsigned stream = 0; stream < 2; ++stream) {
            uint32_t stream_offset = stream ? model.plist_offset : model.vlist_offset;
            size_t cursor = 0x10u + stream_offset;
            unsigned guard = 0;
            for (;;) {
                RecvxCnkChunkView chunk; size_t next;
                if (++guard > 10000 || recvx_effect_walk_cnk(view->model.data, view->model.size, cursor, &chunk, &next) != RECVX_EFFECT_OK)
                    return fail(error, error_size, "room CNK stream invalid", RECVX_ROOM_BAD_CHUNK);
                if (stream == 0) { ++summary->vlist_commands; if (chunk.opcode == 0x29u || chunk.opcode == 0x33u || chunk.opcode == 0x22u) ++summary->vertex_commands; }
                else { ++summary->plist_commands; if (chunk.opcode == 0x38u || chunk.opcode == 0x39u || chunk.opcode == 0x3Au) ++summary->triangle_commands; if (chunk.opcode >= 0x40u && chunk.opcode <= 0x42u) ++summary->strip_commands; }
                if (chunk.terminator) break;
                cursor = next;
            }
        }
    }
    return RECVX_ROOM_OK;
}

int recvx_room_summarize_records(const RecvxRoomResourceView *view,
                                 RecvxRoomRecordSummary *summary,
                                 char *error, size_t error_size)
{
    const unsigned char *p;
    const uint32_t sizes[] = {0x2A8u, 0xE0u, 0x24u, 0x24u, 0x24u, 0x44u,
                              0x24u, 0x24u, 0x24u, 0x10u, 0x808u, 0u, 0u, 0xE0u};
    const uint32_t pointer_index[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u,
                                      13u, 13u, 14u, 15u};
    const uint32_t count_index[] = {0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u, 9u,
                                    11u, 12u, 13u, 13u};
    uint32_t *offsets;
    uint32_t *bytes;
    if (error && error_size) *error = 0;
    if (!view || !summary) return fail(error, error_size, "invalid room record arguments", RECVX_ROOM_BAD_ARGUMENT);
    memset(summary, 0, sizeof(*summary));
    offsets = &summary->cut_offset;
    bytes = &summary->cut_bytes;
    p = view->data + view->root_offset;
    /* These are the fixed-width records whose layouts are explicit in the
     * pinned types.h. Event script data has a separate variable layout and is
     * reported only as an offset-range check. */
    for (unsigned i = 0; i < 14; ++i) {
        offsets[i] = u32(p + pointer_index[i] * 4u);
        if(sizes[i] && view->counts[count_index[i]]>UINT32_MAX/sizes[i])
            return fail(error,error_size,"room fixed record byte count overflow",RECVX_ROOM_BAD_OFFSET);
        bytes[i] = sizes[i] ? view->counts[count_index[i]] * sizes[i] : 0;
        if (bytes[i] && (!range_ok(offsets[i], bytes[i], view->size) || offsets[i] < view->root_offset))
            return fail(error, error_size, "room fixed record range invalid", RECVX_ROOM_BAD_OFFSET);
    }
    summary->fixed_records_in_bounds = 1;
    /* `bhSetRoom` takes the event script pointer from the RDT header at
     * +0x1c, rather than the pointer-looking ROM_WORK slot at +0x30. */
    summary->event_pointer_in_bounds = (uint8_t)(range_ok(view->event_offset, 8, view->size) ? 1 : 0);
    summary->camera_fields_valid = 0;
    if (view->counts[0] && range_ok(offsets[0], 0x2A8u, view->size)) {
        const unsigned char *cam = view->data + offsets[0] + 0x20u;
        float x = f32(cam + 4u), y = f32(cam + 8u), z = f32(cam + 12u);
        float w = f32(cam + 20u), h = f32(cam + 24u), d = f32(cam + 28u);
        if (x == x && y == y && z == z && w == w && h == h && d == d) {
            summary->first_camera_x = x; summary->first_camera_y = y; summary->first_camera_z = z;
            summary->first_camera_w = w; summary->first_camera_h = h; summary->first_camera_d = d;
            summary->camera_fields_valid = 1;
        }
    }
    return RECVX_ROOM_OK;
}


static int geometry_error(char *error, size_t error_size, const char *message)
{
    if (error && error_size)
        snprintf(error, error_size, "%s", message);
    return RECVX_ROOM_BAD_CHUNK;
}

/* First decoded vertex wins, including overlapping chunks and uint16 wrap.
 * UINT16_MAX is outside the admitted output vertex domain. */
_Static_assert(RECVX_ROOM_GEOMETRY_MAX_VERTICES < UINT16_MAX,"geometry lookup sentinel");
typedef struct GeometryVertexLookup {
    const uint16_t *indices;
    uint32_t count;
    uint16_t first;
} GeometryVertexLookup;

static int geometry_find_vertex(const GeometryVertexLookup *lookup, uint16_t source_index,
                               uint16_t *index)
{
    /* For a contiguous stream, subtraction wraps exactly like the source index.
     * The admitted count is smaller than a full turn, so each match is unique. */
    uint16_t found;
    if (lookup->indices) found = lookup->indices[source_index];
    else found = (uint16_t)(source_index - lookup->first);
    if (found >= lookup->count) return 0;
    *index = found;
    return 1;
}

static void geometry_bounds(RecvxRoomGeometry *geometry, float x, float y, float z)
{
    if (geometry->vertex_count == 0)
    {
        geometry->min_x = geometry->max_x = x;
        geometry->min_y = geometry->max_y = y;
        geometry->min_z = geometry->max_z = z;
        return;
    }
    if (x < geometry->min_x) geometry->min_x = x;
    if (y < geometry->min_y) geometry->min_y = y;
    if (z < geometry->min_z) geometry->min_z = z;
    if (x > geometry->max_x) geometry->max_x = x;
    if (y > geometry->max_y) geometry->max_y = y;
    if (z > geometry->max_z) geometry->max_z = z;
}

static int geometry_add_triangle(RecvxRoomGeometry *geometry, uint16_t a, uint16_t b,
                                 uint16_t c, char *error, size_t error_size)
{
    if (geometry->index_count > RECVX_ROOM_GEOMETRY_MAX_INDICES - 3u) {
        if (error && error_size)
            snprintf(error, error_size,
                "room geometry index capacity exceeded: decoded=%u incoming=3 capacity=%u vertices=%u batches=%u",
                geometry->index_count, RECVX_ROOM_GEOMETRY_MAX_INDICES,
                geometry->vertex_count, geometry->batch_count);
        return RECVX_ROOM_BAD_CHUNK;
    }
    geometry->indices[geometry->index_count++] = a;
    geometry->indices[geometry->index_count++] = b;
    geometry->indices[geometry->index_count++] = c;
    return RECVX_ROOM_OK;
}

/* One call-local material owner for the existing per-model decoder contract.
 * Original process-wide Ninja inheritance is not established by this decoder. */
typedef struct GeometryMaterialColor {float fR,fG,fB,fA;} GeometryMaterialColor;
typedef struct GeometryMaterialWork {
    GeometryMaterialColor diffuse,ambient,specular;
    GeometryMaterialColor ambient_function_em,ambient_function_sm,ambient_em,ambient_sm;
    float alpha,exponent;
    uint32_t control;
    int source_blend,destination_blend;
} GeometryMaterialWork;
_Static_assert(sizeof(GeometryMaterialColor)==16u,"Original VU1_COLOR scalar size");
_Static_assert(offsetof(GeometryMaterialColor,fR)==0u && offsetof(GeometryMaterialColor,fG)==4u &&
    offsetof(GeometryMaterialColor,fB)==8u && offsetof(GeometryMaterialColor,fA)==12u,
    "Original VU1_COLOR scalar offsets; no serialized host struct overlay");
static void geometry_material_blend(GeometryMaterialWork *work,int source_mode,int destination_mode)
{
    /* Retain the original requested modes; PS2 GS/D3D blend conversion stays
     * with the existing material_blend batch consumer, not this CPU owner. */
    work->source_blend=source_mode;work->destination_blend=destination_mode;
}
#include "cnk_geometry_material.inc"
static uint32_t geometry_material_pack(const GeometryMaterialColor *color,uint8_t alpha)
{
    /* Source byte/255 is reversible over the admitted byte domain. Packing
     * is a derived disk-compatible batch view, never source state copyback. */
    const uint32_t red=(uint32_t)(color->fR*255.0f+0.5f);
    const uint32_t green=(uint32_t)(color->fG*255.0f+0.5f);
    const uint32_t blue=(uint32_t)(color->fB*255.0f+0.5f);
    return blue | (green<<8) | (red<<16) | ((uint32_t)alpha<<24);
}
static int geometry_material_apply(GeometryMaterialWork *work,const unsigned char *command,
    const RecvxCnkChunkView *chunk,uint8_t *ambient_reserved,char *error,size_t error_size)
{
    const size_t widths[7]={4u,4u,8u,4u,8u,8u,12u};
    if(chunk->opcode<0x11u || chunk->opcode>0x17u ||
        chunk->step_bytes!=4u+widths[chunk->opcode-0x11u])
        return geometry_error(error,error_size,"room material command size invalid");
    const unsigned char *next=NULL;
    switch(chunk->opcode) {
    case 0x11:next=gcm_njCnkCmD(work,command);break;
    case 0x12:next=gcm_njCnkCmA(work,command);break;
    case 0x13:next=gcm_njCnkCmDa(work,command);break;
    case 0x14:next=gcm_njCnkCmS(work,command);break;
    case 0x15:next=gcm_njCnkCmDs(work,command);break;
    case 0x16:next=gcm_njCnkCmAs(work,command);break;
    case 0x17:next=gcm_njCnkCmDas(work,command);break;
    }
    if(next!=command+chunk->step_bytes ||
       work->source_blend!=lNaCnkSrcAlphaMode[(chunk->head_bits>>3)&7u] ||
       work->destination_blend!=lNaCnkDstAlphaMode[chunk->head_bits&7u])
        return geometry_error(error,error_size,"room source material advance/blend invalid");
    /* Ambient's fourth disk byte is unused by the source leaf. Retain it only
     * as existing batch metadata, not as the runtime VU1_COLOR alpha. */
    if(chunk->opcode==0x12u || chunk->opcode==0x16u)*ambient_reserved=command[7];
    if(chunk->opcode==0x13u || chunk->opcode==0x17u)*ambient_reserved=command[11];
    return RECVX_ROOM_OK;
}

static int geometry_decode_primitives(const unsigned char *block, size_t block_size, uint32_t plist_offset,
    RecvxRoomGeometry *geometry, char *error, size_t error_size, int raw_uvh,
    const GeometryVertexLookup *vertex_lookup);

/* Keep the 128 KiB scratch local to the non-contiguous path. Rebuild from
 * accepted vertices in decode order so overlaps retain the first occurrence. */
static int geometry_decode_sparse_primitives(const unsigned char *block, size_t block_size,
    uint32_t plist_offset, RecvxRoomGeometry *geometry, char *error, size_t error_size, int raw_uvh)
{
    uint16_t indices[UINT16_MAX + 1u];
    memset(indices, 0xff, sizeof(indices));
    for (uint32_t i = 0; i < geometry->vertex_count; ++i) {
        const uint16_t source = geometry->vertices[i].source_index;
        if (indices[source] == UINT16_MAX) indices[source] = (uint16_t)i;
    }
    const GeometryVertexLookup lookup = {indices, geometry->vertex_count, 0};
    return geometry_decode_primitives(block, block_size, plist_offset, geometry, error, error_size,
                                      raw_uvh, &lookup);
}

static int room_decode_geometry(const RecvxRoomResourceView *view, uint32_t object_index,
    RecvxRoomGeometry *geometry, char *error, size_t error_size, int raw_uvh)
{
    RecvxMldObjectView object;
    RecvxCnkModelView model;
    const unsigned char *block;
    size_t block_size;
    if (error && error_size) *error = 0;
    if (!view || !geometry || object_index >= view->model.object_count)
        return geometry_error(error, error_size, "invalid room geometry arguments");
    memset(geometry, 0, sizeof(*geometry));
    if (recvx_effect_mld_object(&view->model, object_index, &object) != RECVX_EFFECT_OK ||
        recvx_effect_mld_model(&view->model, &object, &model) != RECVX_EFFECT_OK)
        return geometry_error(error, error_size, "room geometry model link invalid");
    block = view->model.data;
    block_size = view->model.size;
    uint16_t first_source = 0;
    int contiguous = 1;
    /* The first pass decodes vertex records. Room CNK uses 0x33 (PS2
     * position+normal) in addition to the effect 0x29 route. */
    {
        size_t cursor = 0x10u + model.vlist_offset;
        for (;;) {
            RecvxCnkChunkView chunk;
            size_t next;
            if (recvx_effect_walk_cnk(block, block_size, cursor, &chunk, &next) != RECVX_EFFECT_OK)
                return geometry_error(error, error_size, "room vertex stream invalid");
            if (chunk.opcode == 0x29u || chunk.opcode == 0x33u || chunk.opcode == 0x22u) {
                unsigned components = chunk.opcode == 0x22u ? 3u : 6u;
                size_t expected_step = 8u;
                size_t vertex_base = chunk.offset + 8u;
                uint16_t first = u16(block + chunk.offset + 4u);
                uint16_t count = u16(block + chunk.offset + 6u);
                if (chunk.opcode == 0x33u) {
                    /* njCnkCvVnPs2 reserves 14 float words for the VU
                     * setup, then stores eight floats per vertex. The size
                     * field is in 32-bit words, not a vertex count. */
                    if (chunk.size_units < 15u || ((chunk.size_units - 15u) % 8u) != 0u)
                        return geometry_error(error, error_size, "room PS2 vertex header invalid");
                    expected_step = 4u + (size_t)chunk.size_units * 4u;
                    vertex_base += 15u * 4u - 4u;
                    components = 8u;
                    count = (uint16_t)((chunk.size_units - 15u) / 8u);
                }
                if (chunk.opcode != 0x33u)
                    expected_step = 8u + (size_t)count * components * 4u;
                if (chunk.step_bytes != expected_step)
                    return geometry_error(error, error_size, "room vertex payload invalid");
                if (count > RECVX_ROOM_GEOMETRY_MAX_VERTICES - geometry->vertex_count) {
                    if (error && error_size)
                        snprintf(error, error_size,
                            "room vertex capacity exceeded: node=%u chunk=0x%zx decoded=%u incoming=%u capacity=%u",
                            object_index, chunk.offset, geometry->vertex_count,
                            (unsigned)count, RECVX_ROOM_GEOMETRY_MAX_VERTICES);
                    return RECVX_ROOM_BAD_CHUNK;
                }
                if (count) {
                    if (!geometry->vertex_count) first_source = first;
                    else if (first != (uint16_t)(first_source + geometry->vertex_count)) contiguous = 0;
                }
                for (uint16_t v = 0; v < count; ++v) {
                    const unsigned char *raw = block + vertex_base +
                        (size_t)v * components * sizeof(float);
                    RecvxRoomGeometryVertex *dst = &geometry->vertices[geometry->vertex_count++];
                    dst->source_index = (uint16_t)(first + v);
                    dst->format = chunk.opcode;
                    dst->x = f32(raw); dst->y = f32(raw + 4u); dst->z = f32(raw + 8u);
                    /* PS2 0x33 is two float4 records: position, normal. */
                    dst->nx = components == 8u ? f32(raw + 16u) : components == 6u ? f32(raw + 12u) : 0.0f;
                    dst->ny = components == 8u ? f32(raw + 20u) : components == 6u ? f32(raw + 16u) : 0.0f;
                    dst->nz = components == 8u ? f32(raw + 24u) : components == 6u ? f32(raw + 20u) : 0.0f;
                    geometry_bounds(geometry, dst->x, dst->y, dst->z);
                }
            }
            if (chunk.terminator) break;
            if (next <= cursor) return geometry_error(error, error_size, "room vertex stream did not advance");
            cursor = next;
        }
    }
    if (!contiguous)
        return geometry_decode_sparse_primitives(block, block_size, model.plist_offset, geometry,
                                                 error, error_size, raw_uvh);
    const GeometryVertexLookup lookup = {NULL, geometry->vertex_count, first_source};
    return geometry_decode_primitives(block, block_size, model.plist_offset, geometry, error, error_size,
                                      raw_uvh, &lookup);
}

static int geometry_decode_primitives(const unsigned char *block, size_t block_size, uint32_t plist_offset,
    RecvxRoomGeometry *geometry, char *error, size_t error_size, int raw_uvh,
    const GeometryVertexLookup *vertex_lookup)
{
    /* Preserve texture/material state and per-corner UVs across strip batches. */
    {
        uint16_t texture_word = UINT16_MAX;
        uint8_t material_blend = 0;
        GeometryMaterialWork material={0};
        material.diffuse=(GeometryMaterialColor){1,1,1,1};
        material.specular=(GeometryMaterialColor){1,1,1,1};
        material.ambient_function_em=material.ambient_function_sm=(GeometryMaterialColor){1,1,1,1};
        material.alpha=1;material.exponent=17;
        /* Keep the existing decode contract's zero ambient, rather than
         * claiming original process initialization or cross-model parity. */
        uint8_t ambient_reserved=0;
        size_t cursor = 0x10u + plist_offset;
        for (;;) {
            RecvxCnkChunkView chunk;
            size_t next;
            if (recvx_effect_walk_cnk(block, block_size, cursor, &chunk, &next) != RECVX_EFFECT_OK)
                return geometry_error(error, error_size, "room primitive stream invalid");
            if (chunk.opcode == 8u) {
                /* PS2 njCnkCtTid only diagnoses flip bits in the command header.
                 * It still selects the texture and filter from the next word. */
                texture_word = u16(block + cursor + 2u);
            } else if (chunk.opcode >= 0x11u && chunk.opcode <= 0x17u) {
                if(geometry_material_apply(&material,block+cursor,&chunk,&ambient_reserved,error,error_size))
                    return RECVX_ROOM_BAD_CHUNK;
                material_blend = chunk.head_bits;
            } else if (chunk.opcode == 0x38u) {
                /* NJD_CO_P3 (NJD_VOLOFF=56): modifier-volume triangles,
                 * not a textured surface strip. Retain indices for bounded
                 * resource inspection; do not fabricate UV/material batches.
                 * Cross-version format evidence: NGC include/ninjacnk.h. */
                uint16_t packed = u16(block + chunk.offset + 4u);
                uint16_t stride = packed >> 14, count = packed & 0x3FFFu;
                if (chunk.step_bytes < 6u || (size_t)count * (3u + stride) * 2u > chunk.step_bytes - 6u)
                    return geometry_error(error, error_size, "room triangle payload invalid");
                const unsigned char *raw = block + chunk.offset + 6u;
                for (uint16_t p = 0; p < count; ++p) {
                    uint16_t a, b, c, ia, ib, ic;
                    a = u16(raw); b = u16(raw + 2u); c = u16(raw + 4u);
                    if (!geometry_find_vertex(vertex_lookup, a, &ia) || !geometry_find_vertex(vertex_lookup, b, &ib) ||
                        !geometry_find_vertex(vertex_lookup, c, &ic) ||
                        geometry_add_triangle(geometry, ia, ib, ic, error, error_size) != RECVX_ROOM_OK)
                        return geometry_error(error, error_size, "room triangle index invalid");
                    raw += (size_t)(3u + stride) * 2u;
                }
            } else if (chunk.opcode >= 0x40u && chunk.opcode <= 0x42u) {
                const int textured = recvx_room_primitive_textured(chunk.opcode);
                const size_t corner_bytes = textured ? 6u : 2u;
                const uint32_t batch = geometry->batch_count;
                if (batch >= 256u || (textured && texture_word == UINT16_MAX))
                    return geometry_error(error, error_size, "room strip batch/texture invalid");
                ++geometry->batch_count;
                geometry->batches[batch].primitive_opcode = chunk.opcode;
                geometry->batches[batch].first_index = geometry->index_count;
                geometry->batches[batch].texture_word = textured ? texture_word : UINT16_MAX;
                geometry->batches[batch].strip_flags = chunk.head_bits;
                geometry->batches[batch].material_blend = material_blend;
                geometry->batches[batch].diffuse_bgra = geometry_material_pack(&material.diffuse,(uint8_t)(material.alpha*255.0f+0.5f));
                geometry->batches[batch].ambient_bgra = geometry_material_pack(&material.ambient,ambient_reserved);
                if (chunk.step_bytes < 6u) return geometry_error(error, error_size, "room strip header invalid");
                uint16_t packed = u16(block + chunk.offset + 4u);
                uint16_t strip_count = packed & 0x3FFFu;
                const size_t user_bytes = (size_t)(packed >> 14) * 2u;
                if (textured && user_bytes)
                    return geometry_error(error, error_size, "room textured strip user data unsupported");
                size_t at = chunk.offset + 6u;
                size_t end = chunk.offset + chunk.step_bytes;
                if (strip_count > RECVX_ROOM_GEOMETRY_MAX_INDICES)
                    return geometry_error(error, error_size, "room strip count invalid");
                geometry->strip_count += strip_count;
                for (uint16_t strip = 0; strip < strip_count; ++strip) {
                    if (at + 2u > end) return geometry_error(error, error_size, "room strip count truncated");
                    int16_t signed_count = (int16_t)u16(block + at); at += 2u;
                    unsigned count = signed_count < 0 ? (unsigned)(-signed_count) : (unsigned)signed_count;
                    if (count < 3u || count > RECVX_ROOM_GEOMETRY_MAX_INDICES ||
                        (size_t)count * corner_bytes + (size_t)(count - 2u) * user_bytes > end - at)
                        return geometry_error(error, error_size, "room strip payload invalid");
                    uint16_t previous = 0, last = 0;
                    float previous_uv[2] = {0}, last_uv[2] = {0};
                    for (unsigned corner = 0; corner < count; ++corner) {
                        /* njCnkCsUvn uses 1/255; njCnkCsUvh uses 1/1023.
                         * Both read unsigned UV words with identical strip topology. */
                        const float scale = raw_uvh ? 1.0f :
                            chunk.opcode == 0x41u ? 0.003921569f : 0.0009775171f;
                        const float uv[2] = {textured ? u16(block+at+2u) * scale : 0.0f,
                                             textured ? u16(block+at+4u) * scale : 0.0f};
                        uint16_t source = u16(block + at); at += corner_bytes;
                        /* PS2 njCnkCs advances user data after each
                         * corner starting with the first completed triangle. */
                        if (corner >= 2u) at += user_bytes;
                        uint16_t mapped;
                        if (!geometry_find_vertex(vertex_lookup, source, &mapped))
                            return geometry_error(error, error_size, "room strip vertex index invalid");
                        ++geometry->strip_corner_count;
                        if (corner == 0u) { previous = mapped; memcpy(previous_uv, uv, sizeof(uv)); }
                        else if (corner == 1u) { last = mapped; memcpy(last_uv, uv, sizeof(uv)); }
                        else {
                            uint16_t a = previous, b = last, c = mapped;
                            const int flip = (((corner - 2u) & 1u) != 0u) ^ (signed_count < 0);
                            const uint32_t first_index = geometry->index_count;
                            if (flip) { uint16_t t = a; a = b; b = t; }
                            if (geometry_add_triangle(geometry, a, b, c, error, error_size) != RECVX_ROOM_OK)
                                return RECVX_ROOM_BAD_CHUNK;
                            /* Publish provenance only after the original vertex/index
                             * admission. Each accepted strip owns at least3 indices,
                             * so this array cannot add an earlier capacity refusal. */
                            if (corner == 2u) {
                                RecvxRoomStrip *record = &geometry->strips[geometry->strip_record_count++];
                                record->first_index = first_index;
                                record->index_count = 3u;
                                record->source_count = signed_count;
                                record->batch_index = batch;
                            } else geometry->strips[geometry->strip_record_count - 1u].index_count += 3u;
                            memcpy(geometry->corner_uv[first_index], flip ? last_uv : previous_uv, sizeof(uv));
                            memcpy(geometry->corner_uv[first_index+1u], flip ? previous_uv : last_uv, sizeof(uv));
                            memcpy(geometry->corner_uv[first_index+2u], uv, sizeof(uv));
                            previous = last;
                            last = mapped;
                            memcpy(previous_uv, last_uv, sizeof(uv));
                            memcpy(last_uv, uv, sizeof(uv));
                        }
                    }
                }
                geometry->batches[batch].index_count = geometry->index_count - geometry->batches[batch].first_index;
                /* Disk chunks may include one zero halfword for 4-byte alignment. */
                if (at != end && !(end-at == 2u && (end & 3u) == 0u && u16(block+at) == 0u))
                    return geometry_error(error, error_size, "room strip trailing data unsupported");
            } else if (!chunk.terminator) {
                if (error && error_size)
                    snprintf(error, error_size,
                             "room primitive command unsupported opcode=0x%02x offset=0x%zx step=%zu head=0x%02x bytes=%02x%02x%02x%02x%02x%02x%02x%02x",
                             chunk.opcode, chunk.offset, chunk.step_bytes, chunk.head_bits,
                             block[chunk.offset + 0u], block[chunk.offset + 1u],
                             block[chunk.offset + 2u], block[chunk.offset + 3u],
                             block[chunk.offset + 4u], block[chunk.offset + 5u],
                             block[chunk.offset + 6u], block[chunk.offset + 7u]);
                return RECVX_ROOM_BAD_CHUNK;
            }
            if (chunk.terminator) break;
            if (next <= cursor) return geometry_error(error, error_size, "room primitive stream did not advance");
            cursor = next;
        }
    }
    return RECVX_ROOM_OK;
}

static void water_refresh_uvs(const unsigned char *raw, RecvxRoomGeometry *geometry)
{
    for (uint32_t i = 0; i < geometry->strip_record_count; ++i) {
        const RecvxRoomStrip *strip = &geometry->strips[i];
        unsigned flip = strip->source_count < 0;
        const float scale = 0.0009775171f; /* Same unsigned UVH scale as full decode. */
        float a[2] = {u16(raw + 4u) * scale, u16(raw + 6u) * scale};
        float b[2] = {u16(raw + 10u) * scale, u16(raw + 12u) * scale};
        raw += 14u;
        float (*uvs)[2] = geometry->corner_uv + strip->first_index;
        for (uint32_t j = 0; j < strip->index_count; j += 3u, raw += 6u) {
            const float c[2] = {u16(raw + 2u) * scale, u16(raw + 4u) * scale};
            memcpy(uvs[j], flip ? b : a, sizeof(a));
            memcpy(uvs[j + 1u], flip ? a : b, sizeof(a));
            memcpy(uvs[j + 2u], c, sizeof(c));
            memcpy(a, b, sizeof(a));
            memcpy(b, c, sizeof(b));
            flip ^= 1u;
        }
    }
}

int recvx_room_refresh_water_geometry(const RecvxRoomResourceView *view,
    const unsigned char *previous, size_t previous_size, RecvxRoomGeometry *geometry)
{
    if (!view || !previous || !geometry || view->model.object_count != 1u ||
        previous_size != view->model.size || geometry->batch_count != 1u ||
        geometry->batches[0].primitive_opcode != 0x42u ||
        !geometry->strip_record_count || geometry->strip_record_count > RECVX_ROOM_GEOMETRY_MAX_STRIPS ||
        geometry->index_count > RECVX_ROOM_GEOMETRY_MAX_INDICES)
        return 0;

    const unsigned char *block = view->model.data;
    const size_t size = view->model.size;
    RecvxMldBlockView parsed;
    RecvxMldObjectView object;
    RecvxCnkModelView model;
    if (recvx_effect_parse_mld(block, size, &parsed) || parsed.object_count != 1u ||
        recvx_effect_mld_object(&parsed, 0, &object) ||
        recvx_effect_mld_model(&parsed, &object, &model) || !model.relative_data)
        return 0;

    size_t vertex = 0x10u + (size_t)model.vlist_offset;
    const size_t plist = 0x10u + (size_t)model.plist_offset;
    /* Neither descriptor may alias a mutable vertex or UV range. */
    if (0x10u + (size_t)parsed.object_offset + 0x34u > vertex ||
        0x10u + (size_t)object.model_offset + 24u > vertex)
        return 0;

    size_t vertex_end, next;
    RecvxCnkChunkView chunk;
    if (recvx_effect_walk_cnk(block, size, vertex, &chunk, &vertex_end) ||
        chunk.opcode != 0x33u || chunk.size_units < 15u || (chunk.size_units - 15u) % 8u ||
        vertex_end > plist || plist - vertex_end < 4u)
        return 0;
    const unsigned count = (chunk.size_units - 15u) / 8u;
    if (!count || count != geometry->vertex_count ||
        recvx_effect_walk_cnk(block, size, vertex_end, &chunk, &next) || !chunk.terminator)
        return 0;

    /* Recognize the shared water stream shape. For other shapes the full
     * decoder still checks the same current bytes, including error handling. */
    size_t strip = plist;
    for (;;) {
        if (recvx_effect_walk_cnk(block, size, strip, &chunk, &next)) return 0;
        if (chunk.opcode == 0x42u) break;
        if (chunk.opcode != 8u && (chunk.opcode < 0x11u || chunk.opcode > 0x17u)) return 0;
        strip = next;
    }
    vertex += 64u;
    const size_t strip_end = next;
    size_t at = strip + 6u;
    if (chunk.step_bytes < 6u || u16(block + strip + 4u) != geometry->strip_record_count ||
        memcmp(block, previous, vertex) != 0 ||
        memcmp(block + vertex_end, previous + vertex_end, at - vertex_end) != 0 ||
        recvx_effect_walk_cnk(block, size, strip_end, &chunk, &next) || !chunk.terminator)
        return 0;

    /* Prove the previous decode still describes this stream. Only point
     * payload floats and strip UVs may differ. The rest, including material
     * commands, vertex index words and unused bytes, must match exactly. */
    const size_t uv_start = at;
    uint32_t first_index = 0;
    for (uint32_t i = 0; i < geometry->strip_record_count; ++i) {
        const RecvxRoomStrip *record = &geometry->strips[i];
        if (strip_end - at < 2u || u16(block + at) != u16(previous + at)) return 0;
        const int signed_count = (int16_t)u16(block + at);
        const unsigned corners = (unsigned)(signed_count < 0 ? -signed_count : signed_count);
        at += 2u;
        if (corners < 3u || (size_t)corners > (strip_end - at) / 6u ||
            record->source_count != signed_count || record->batch_index != 0u ||
            record->first_index != first_index || record->index_count != 3u * (corners - 2u) ||
            record->index_count > geometry->index_count - first_index)
            return 0;
        for (unsigned corner = 0; corner < corners; ++corner, at += 6u)
            if (u16(block + at) != u16(previous + at)) return 0;
        first_index += record->index_count;
    }
    if (first_index != geometry->index_count ||
        (at != strip_end && (strip_end - at != 2u || (strip_end & 3u) || u16(block + at))) ||
        memcmp(block + at, previous + at, size - at) != 0)
        return 0;

    if (memcmp(block + vertex, previous + vertex, vertex_end - vertex) != 0) {
        /* The full decoder starts its bounds at zero before reading vertices. */
        geometry->min_x = geometry->min_y = geometry->min_z = 0.0f;
        geometry->max_x = geometry->max_y = geometry->max_z = 0.0f;
        const unsigned char *raw = block + vertex;
        for (unsigned i = 0; i < count; ++i, raw += 32u) {
            RecvxRoomGeometryVertex *dst = &geometry->vertices[i];
            dst->x = f32(raw); dst->y = f32(raw + 4u); dst->z = f32(raw + 8u);
            dst->nx = f32(raw + 16u); dst->ny = f32(raw + 20u); dst->nz = f32(raw + 24u);
            geometry_bounds(geometry, dst->x, dst->y, dst->z);
        }
    }
    if (memcmp(block + uv_start, previous + uv_start, at - uv_start) != 0)
        water_refresh_uvs(block + uv_start, geometry);
    return 1;
}

int recvx_room_decode_geometry(const RecvxRoomResourceView *view, uint32_t object_index,
    RecvxRoomGeometry *geometry, char *error, size_t error_size)
{
    return room_decode_geometry(view, object_index, geometry, error, error_size, 0);
}

int recvx_room_decode_geometry_raw_uvh(const RecvxRoomResourceView *view, uint32_t object_index,
    RecvxRoomGeometry *geometry, char *error, size_t error_size)
{
    return room_decode_geometry(view, object_index, geometry, error, error_size, 1);
}

int recvx_room_decode_entity_geometry(const RecvxRoomResourceView *room,
                                      const RecvxRoomEntityView *entity,
                                      RecvxRoomGeometry *geometry,
                                      char *error, size_t error_size)
{
    RecvxRoomResourceView model = {0};
    RecvxMldBlockView block = {0};
    RecvxMldObjectView object = {0};
    uint32_t model_index = UINT32_MAX;
    if (error && error_size) *error = 0;
    if (!room || !entity || !geometry || !room->data ||
        entity->model_data_offset == 0u || entity->model_data_offset == UINT32_MAX ||
        !entity->model_size ||
        !range_ok(entity->model_data_offset, entity->model_size, room->size))
        return geometry_error(error, error_size, "invalid room entity geometry arguments");
    model = *room;
    model.data = entity->material_data ? entity->material_data : room->data + entity->model_data_offset;
    model.size = entity->material_data ? entity->material_size : entity->model_size;
    if (model.size != entity->model_size)
        return geometry_error(error, error_size, "entity material extent mismatch");
    if (recvx_effect_parse_mld(model.data, model.size, &model.model) != RECVX_EFFECT_OK)
        return geometry_error(error, error_size, "room entity model block invalid");
    block = model.model;
    /* Item MDLs may use object zero as a transform-only root. The original
     * bhMlbBinRealize links the complete tree and rendering walks child nodes;
     * do not require the root itself to carry a CNK model. */
    for (uint32_t i = 0; i < block.object_count; ++i) {
        if (recvx_effect_mld_object(&block, i, &object) != RECVX_EFFECT_OK)
            return geometry_error(error, error_size, "room entity model object invalid");
        if (object.model_offset != UINT32_MAX) {
            model_index = i;
            break;
        }
    }
    if (model_index == UINT32_MAX)
        return geometry_error(error, error_size, "room entity model has no CNK node");
    return recvx_room_decode_geometry(&model, model_index, geometry, error, error_size);
}

static int room_draw_branch(const RecvxMldBlockView *block, uint32_t offset,
                             const float parent[16], const RecvxRoomCameraView *camera,
                             RecvxRoomDrawList *list, unsigned char visited[256],
                             char *error, size_t error_size)
{
    while (offset != UINT32_MAX) {
        RecvxMldObjectView object;
        float world[16];
        uint32_t index, flags;
        const unsigned char *raw;
        if (offset < block->object_offset || (offset - block->object_offset) % 0x34u ||
            (index = (offset - block->object_offset) / 0x34u) >= block->object_count ||
            visited[index])
            return fail(error, error_size, "room draw link invalid or cyclic", RECVX_ROOM_BAD_MODEL);
        visited[index] = 1;
        ++list->visited_count;
        if (recvx_effect_mld_object(block, index, &object) != RECVX_EFFECT_OK)
            return fail(error, error_size, "room draw object invalid", RECVX_ROOM_BAD_MODEL);
        raw = block->data + 16u + offset;
        flags = object.eval_flags;
        memcpy(world, parent, sizeof(world));
        if (!(flags & 1u)) {
            const float x = f32(raw+8), y = f32(raw+12), z = f32(raw+16);
            for (unsigned j = 0; j < 3u; ++j)
                world[12+j] += x*world[j] + y*world[4+j] + z*world[8+j];
        }
        if (!(flags & 2u)) {
            const int ax = camera_short_angle(u32(raw+20));
            const int ay = camera_short_angle(u32(raw+24));
            const int az = camera_short_angle(u32(raw+28));
            /* njRotateEx: Z/Y/X normally, Y/X/Z with evalflags & 0x20. */
            if (!(flags & 0x20u)) camera_rotate(world, 0, 1, az);
            camera_rotate(world, 2, 0, ay);
            camera_rotate(world, 1, 2, ax);
            if (flags & 0x20u) camera_rotate(world, 0, 1, az);
        }
        if (!(flags & 4u))
            for (unsigned i = 0; i < 3u; ++i)
                for (unsigned j = 0; j < 3u; ++j)
                    world[i*4+j] *= f32(raw+32+i*4);
        for (unsigned i = 0; i < 16u; ++i)
            if (!isfinite(world[i]))
                return fail(error, error_size, "room draw transform non-finite", RECVX_ROOM_BAD_MODEL);
        if (object.model_offset != UINT32_MAX) {
            /* Validate only reached model reads; event hide4 has four words,
             * ordinary hide4 has twelve. Missing words are never zero-filled. */
            if(camera->hidden_object_words && (camera->hidden_object_words>16u ||
               index/32u>=camera->hidden_object_words))
                return fail(error,error_size,"room mirror hide window exhausted",RECVX_ROOM_REQUIRED);
            /* bhSetCut overwrites the disk hide bit for each model. */
            if (camera->hidden_objects[index/32u] & (0x80000000u >> (index & 31u))) {
                ++list->hidden_count;
            } else {
                RecvxRoomDrawObject *draw = &list->objects[list->count++];
                draw->object_index = index;
                memcpy(draw->world, world, sizeof(world));
            }
        }
        if (!(flags & 0x10u) && object.child_offset != UINT32_MAX) {
            if (flags & 0x100u)
                return fail(error, error_size, "room draw result-dependent child pending", RECVX_ROOM_BAD_MODEL);
            if (room_draw_branch(block, object.child_offset, world, camera, list,
                                  visited, error, error_size) != RECVX_ROOM_OK)
                return RECVX_ROOM_BAD_MODEL;
        }
        offset = object.sibling_offset;
    }
    return RECVX_ROOM_OK;
}

int recvx_room_build_draw_list(const RecvxRoomResourceView *view,
                               const RecvxRoomCameraView *camera,
                               RecvxRoomDrawList *list, char *error, size_t error_size)
{
    RecvxMldBlockView block;
    unsigned char visited[256] = {0};
    const float identity[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    int result;
    if (error && error_size) *error = 0;
    if (!list) return RECVX_ROOM_BAD_ARGUMENT;
    memset(list, 0, sizeof(*list));
    if (!view || !camera || !camera->valid ||
        recvx_effect_parse_mld(view->model.data, view->model.size, &block) != RECVX_EFFECT_OK ||
        !block.object_count || block.object_count > 256u || block.object_offset == UINT32_MAX)
        return fail(error, error_size, "invalid room draw list inputs", RECVX_ROOM_BAD_MODEL);
    result = room_draw_branch(&block, block.object_offset, identity, camera, list,
                               visited, error, error_size);
    if (result != RECVX_ROOM_OK) memset(list, 0, sizeof(*list));
    return result;
}

_Static_assert(sizeof(RecvxRoomObjectWork) == 0x50u, "Host O_WORK scalar size must remain 80 bytes");
_Static_assert(offsetof(RecvxRoomObjectWork, matrix) == 0x10u, "Host O_WORK matrix offset");

/* bhCalcTree processes records in preorder, using links only as stack cues.
 * Validate that disk order really has that layout before using those cues. */
static int pose_preorder(const RecvxRoomObjectPose *pose, uint32_t count)
{
    uint32_t pending[256], depth = 0;
    for (uint32_t i = 0; i < count; ++i) {
        if (pose[i].sibling != UINT32_MAX) {
            if (pose[i].sibling <= i || pose[i].sibling >= count) return 0;
            pending[depth++] = pose[i].sibling;
        }
        uint32_t next = UINT32_MAX;
        if (pose[i].child != UINT32_MAX) next = pose[i].child;
        else if (depth) next = pending[--depth];
        if (next != (i + 1u < count ? i + 1u : UINT32_MAX)) return 0;
    }
    return depth == 0;
}

int recvx_room_model_pose(const RecvxMldBlockView *model, RecvxRoomObjectPose *pose,
                           size_t capacity, char *error, size_t error_size)
{
    RecvxMldBlockView block;
    RecvxRoomObjectPose parsed[256] = {0};
    if (error && error_size) *error = 0;
    if (!model || !pose ||
        recvx_effect_parse_mld(model->data, model->size, &block) != RECVX_EFFECT_OK ||
        !block.object_count || block.object_count > 256u || capacity < block.object_count ||
        block.object_offset == UINT32_MAX)
        return fail(error, error_size, "invalid model pose input", RECVX_ROOM_BAD_MODEL);
    for (uint32_t i = 0; i < block.object_count; ++i) {
        RecvxMldObjectView object;
        if (recvx_effect_mld_object(&block, i, &object) != RECVX_EFFECT_OK)
            return fail(error, error_size, "invalid pose object", RECVX_ROOM_BAD_MODEL);
        const unsigned char *raw = block.data + 16u + block.object_offset + i * 52u;
        for (unsigned axis = 0; axis < 3u; ++axis) {
            parsed[i].position[axis] = f32(raw + 8u + axis * 4u);
            parsed[i].angles[axis] = camera_short_angle(u32(raw + 20u + axis * 4u));
            if (!isfinite(parsed[i].position[axis]))
                return fail(error, error_size, "nonfinite pose position", RECVX_ROOM_BAD_MODEL);
        }
        const uint32_t links[] = {object.child_offset, object.sibling_offset};
        uint32_t *dest[] = {&parsed[i].child, &parsed[i].sibling};
        for (unsigned j = 0; j < 2u; ++j) {
            *dest[j] = UINT32_MAX;
            if (links[j] == UINT32_MAX) continue;
            if (links[j] < block.object_offset || (links[j] - block.object_offset) % 52u ||
                (links[j] - block.object_offset) / 52u >= block.object_count)
                return fail(error, error_size, "invalid pose link", RECVX_ROOM_BAD_MODEL);
            *dest[j] = (links[j] - block.object_offset) / 52u;
        }
    }
    if (!pose_preorder(parsed, block.object_count))
        return fail(error, error_size, "pose is not sequential preorder", RECVX_ROOM_BAD_MODEL);
    memcpy(pose, parsed, block.object_count * sizeof(*pose));
    return RECVX_ROOM_OK;
}

static int room_tree_matrix_finite(const float matrix[16], char *error, size_t error_size)
{
    for (unsigned i = 0; i < 16u; ++i)
        if (!isfinite(matrix[i])) {
            fail(error, error_size, "tree matrix nonfinite", RECVX_ROOM_BAD_MODEL);
            return 0;
        }
    return 1;
}

#include "room_calc_tree.inc"

int recvx_room_calc_tree_empty(const RecvxMldBlockView *model, const float base[16],
    char *error, size_t error_size)
{
    RecvxMldBlockView block;
    if (error && error_size) *error = 0;
    if (!model || recvx_effect_parse_mld(model->data, model->size, &block) ||
        block.object_count || block.object_offset != UINT32_MAX)
        return fail(error, error_size, "empty tree requires authored NULL root", RECVX_ROOM_BAD_MODEL);
    /* Execute the original balanced push/pop and zero-iteration node loop.
     * The caller has already performed bhCalcModel's root writes. */
    return source_bhCalcTree(base, NULL, 0, NULL, error, error_size);
}

int recvx_room_calc_tree_borrowed(const RecvxRoomObjectPose *pose, uint32_t count,
    const RecvxRoomTreeWorkBorrow *work, const float base[16], char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!pose || !work || !count || count > 256u || !pose_preorder(pose, count))
        return fail(error, error_size, "invalid tree pose/order", RECVX_ROOM_BAD_MODEL);
    for (uint32_t i = 0; i < count; ++i)
        if (!work[i].flags || !work[i].matrix)
            return fail(error, error_size, "tree work borrow missing", RECVX_ROOM_REQUIRED);
    /* Structural admission protects the local stack. Matrix checks occur at
     * each original read/write so a later refusal retains earlier O_WORK. */
    return source_bhCalcTree(base, pose, count, work, error, error_size);
}

int recvx_room_calc_tree_ordered(const RecvxRoomObjectPose *pose, uint32_t count,
    RecvxRoomObjectWork *work, const float base[16], char *error, size_t error_size)
{
    RecvxRoomTreeWorkBorrow borrowed[256];
    if (error && error_size) *error = 0;
    if (!work || !count || count > 256u)
        return fail(error, error_size, "invalid tree work", RECVX_ROOM_BAD_MODEL);
    for (uint32_t i = 0; i < count; ++i) {
        borrowed[i].flags = &work[i].flags;
        borrowed[i].matrix = work[i].matrix;
    }
    return recvx_room_calc_tree_borrowed(pose, count, borrowed, base, error, error_size);
}

int recvx_room_calc_tree(const RecvxRoomObjectPose *pose, uint32_t count,
                          RecvxRoomObjectWork *work, const float base[16],
                          char *error, size_t error_size)
{
    RecvxRoomObjectWork staged[256];
    if (error && error_size) *error = 0;
    if (!work || !count || count > 256u)
        return fail(error, error_size, "invalid tree pose/order", RECVX_ROOM_BAD_MODEL);
    /* Existing independent import/model transactions retain atomic writes. */
    memcpy(staged, work, (size_t)count * sizeof(*work));
    const int result = recvx_room_calc_tree_ordered(pose, count, staged, base, error, error_size);
    if (!result)
        for (uint32_t i = 0; i < count; ++i)
            if (!(work[i].flags & 1u))
                memcpy(work[i].matrix, staged[i].matrix, sizeof(work[i].matrix));
    return result;
}

int recvx_room_skin_parse(const RecvxMldBlockView *model, const unsigned char *data, size_t size,
                           RecvxRoomSkinView *skin, char *error, size_t error_size)
{
    RecvxRoomSkinView parsed = {0};
    RecvxMldBlockView block;
    RecvxRoomObjectPose pose[256];
    float origin[3] = {0}, stack[257][3];
    unsigned depth = 1;
    size_t cursor = 0;
    if (error && error_size) *error = 0;
    if (!skin) return RECVX_ROOM_BAD_ARGUMENT;
    memset(skin, 0, sizeof(*skin));
    if (!model || !data || size > UINT32_MAX ||
        recvx_effect_parse_mld(model->data, model->size, &block) ||
        recvx_room_model_pose(&block, pose, 256, error, error_size))
        return fail(error, error_size, "SKIN model input invalid", RECVX_ROOM_BAD_MODEL);
    parsed.data = data; parsed.size = size; parsed.node_count = block.object_count;
    memset(stack[0], 0, sizeof(stack[0]));
    for (uint32_t i = 0; i < block.object_count; ++i) {
        RecvxMldObjectView object;
        if (recvx_effect_mld_object(&block, i, &object)) return RECVX_ROOM_BAD_MODEL;
        if (pose[i].sibling != UINT32_MAX) memcpy(stack[depth++], origin, sizeof(origin));
        parsed.group_ids[i] = UINT32_MAX;
        if (!(object.eval_flags & 0x20000000u)) {
            if (!range_ok(cursor, 4u, size))
                return fail(error, error_size, "SKIN node flag truncated", RECVX_ROOM_TRUNCATED);
            const uint32_t flags = u32(data + cursor); cursor += 4u;
            if (flags & ~3u)
                return fail(error, error_size, "SKIN node flags unsupported", RECVX_ROOM_BAD_CHUNK);
            parsed.flags[i] = flags;
            parsed.bone_nodes[parsed.bone_count++] = i;
            for (unsigned axis = 0; axis < 3; ++axis) {
                origin[axis] += pose[i].position[axis];
                if (!isfinite(origin[axis]))
                    return fail(error, error_size, "SKIN bind origin nonfinite", RECVX_ROOM_BAD_MODEL);
            }
            if (flags) {
                if (!range_ok(cursor, 4u, size))
                    return fail(error, error_size, "SKIN group ID truncated", RECVX_ROOM_TRUNCATED);
                const uint32_t group_id = u32(data + cursor); cursor += 4u;
                if (group_id >= 128u)
                    return fail(error, error_size, "SKIN group ID invalid", RECVX_ROOM_BAD_OFFSET);
                parsed.group_ids[i] = group_id;
                if (flags & 2u) {
                    RecvxCnkModelView cnk;
                    RecvxRoomSkinGroup *group = &parsed.groups[group_id];
                    if (group->vertex_count || !range_ok(cursor, 4u, size) ||
                        recvx_effect_mld_model(&block, &object, &cnk) || !cnk.relative_data)
                        return fail(error, error_size, "SKIN owner/model invalid", RECVX_ROOM_BAD_MODEL);
                    const uint32_t count = u32(data + cursor); cursor += 4u;
                    if (!count || !range_ok(cursor, (size_t)count * 4u, size) ||
                        !range_ok(16u + (size_t)cnk.vlist_offset, 64u, block.size))
                        return fail(error, error_size, "SKIN weights/vertex header truncated", RECVX_ROOM_TRUNCATED);
                    const unsigned char *header = block.data + 16u + cnk.vlist_offset;
                    if (u16(header) != 0x33u || count != u16(header + 6u) ||
                        u16(header + 2u) != 15u + count * 8u ||
                        !range_ok(16u + (size_t)cnk.vlist_offset + 64u, (size_t)count * 32u, block.size))
                        return fail(error, error_size, "SKIN CNK vertex format/count invalid", RECVX_ROOM_BAD_CHUNK);
                    group->owner_node = i; group->vertex_count = count;
                    group->first_vertex = parsed.vertex_count;
                    group->weights_offset = (uint32_t)cursor;
                    group->vertex_offset = 16u + cnk.vlist_offset + 64u;
                    parsed.vertex_count += count; ++parsed.group_count;
                    cursor += (size_t)count * 4u;
                }
            }
        }
        memcpy(parsed.origins[i], origin, sizeof(origin));
        if (pose[i].child == UINT32_MAX) memcpy(origin, stack[--depth], sizeof(origin));
    }
    if (!range_ok(cursor, 4u, size) || u32(data + cursor) != UINT32_MAX || cursor + 4u != size)
        return fail(error, error_size, "SKIN terminator/extent invalid", RECVX_ROOM_BAD_CHUNK);
    for (uint32_t i = 0; i < parsed.node_count; ++i)
        if (parsed.flags[i] && !parsed.groups[parsed.group_ids[i]].vertex_count)
            return fail(error, error_size, "SKIN group owner missing", RECVX_ROOM_BAD_MODEL);
    for (unsigned g = 0; g < 128u; ++g) {
        const RecvxRoomSkinGroup *group = &parsed.groups[g];
        for (uint32_t v = 0; v < group->vertex_count; ++v) {
            const uint32_t word = u32(data + group->weights_offset + v * 4u);
            const uint32_t bone = word >> 24;
            if (bone >= parsed.bone_count || ((word >> 16) & 255u) > 9u ||
                !(parsed.flags[parsed.bone_nodes[bone]] & 1u) || parsed.group_ids[parsed.bone_nodes[bone]] != g)
                return fail(error, error_size, "SKIN vertex bone/weight invalid", RECVX_ROOM_BAD_OFFSET);
        }
    }
    *skin = parsed;
    return RECVX_ROOM_OK;
}

static void source_npSkinConvSubPosition(float position[4], const float owner[3], const float bone[3]);

int recvx_room_skin_convert(const RecvxMldBlockView *model, const RecvxRoomSkinView *skin,
                             RecvxRoomSkinVertex *vertices, size_t capacity,
                             char *error, size_t error_size)
{
    RecvxRoomSkinView checked;
    if (!skin || !vertices || recvx_room_skin_parse(model, skin->data, skin->size, &checked, error, error_size))
        return fail(error, error_size, "SKIN conversion input invalid", RECVX_ROOM_BAD_ARGUMENT);
    if (capacity < checked.vertex_count)
        return fail(error, error_size, "SKIN vertex capacity insufficient", RECVX_ROOM_BAD_ARGUMENT);
    /* Validate the whole conversion before publishing any caller-owned vertex. */
    for (unsigned pass = 0; pass < 2u; ++pass) {
        for (unsigned g = 0; g < 128u; ++g) {
            const RecvxRoomSkinGroup *group = &checked.groups[g];
            for (uint32_t v = 0; v < group->vertex_count; ++v) {
                RecvxRoomSkinVertex vertex;
                const unsigned char *raw = model->data + group->vertex_offset + v * 32u;
                vertex.packed_weight = u32(checked.data + group->weights_offset + v * 4u);
                const uint32_t bone = checked.bone_nodes[vertex.packed_weight >> 24];
                for (unsigned axis = 0; axis < 4u; ++axis) {
                    vertex.position[axis] = f32(raw + axis * 4u);
                    vertex.normal[axis] = f32(raw + 16u + axis * 4u);
                    if (!isfinite(vertex.position[axis]) || !isfinite(vertex.normal[axis]))
                        return fail(error, error_size, "SKIN vertex nonfinite", RECVX_ROOM_BAD_CHUNK);
                }
                source_npSkinConvSubPosition(vertex.position, checked.origins[group->owner_node], checked.origins[bone]);
                for (unsigned axis = 0; axis < 3u; ++axis)
                    if (!isfinite(vertex.position[axis]))
                        return fail(error, error_size, "SKIN vertex nonfinite", RECVX_ROOM_BAD_CHUNK);
                if (pass) vertices[group->first_vertex + v] = vertex;
            }
        }
    }
    return RECVX_ROOM_OK;
}

int recvx_room_skin_evaluate(const RecvxRoomSkinView *skin,
                              const RecvxRoomSkinVertex *bind_vertices,
                              const RecvxRoomObjectPose *pose, const RecvxRoomObjectWork *work,
                              uint32_t node_count, int face_mode, const float entity_position[3],
                              RecvxRoomSkinVertex *output, size_t capacity,
                              char *error, size_t error_size)
{
    float matrices[256][2][16];
    static const float levels[10] = {0.1f,0.2f,0.3f,0.4f,0.5f,0.6f,0.7f,0.8f,0.9f,1.0f};
    if (error && error_size) *error = 0;
    if (!skin || !bind_vertices || !pose || !work || !entity_position || !output ||
        !skin->vertex_count || skin->vertex_count > 128u * 8190u ||
        !skin->node_count || skin->node_count > 256u || skin->bone_count != skin->node_count ||
        node_count > 256u || (face_mode != 0 && face_mode != 1) ||
        node_count != skin->node_count + (face_mode ? 4u : 0u) || capacity < skin->vertex_count)
        return fail(error, error_size, "skin evaluation shape/capacity invalid", RECVX_ROOM_BAD_ARGUMENT);
    const uintptr_t input_address = (uintptr_t)bind_vertices, output_address = (uintptr_t)output;
    const size_t bytes = (size_t)skin->vertex_count * sizeof(*output);
    if ((input_address <= output_address ? output_address - input_address : input_address - output_address) < bytes)
        return fail(error, error_size, "skin evaluation buffers overlap", RECVX_ROOM_BAD_ARGUMENT);
    for (unsigned axis = 0; axis < 3u; ++axis)
        if (!isfinite(entity_position[axis]))
            return fail(error, error_size, "skin entity position nonfinite", RECVX_ROOM_BAD_ARGUMENT);
    for (uint32_t bone = 0; bone < skin->bone_count; ++bone) {
        if (skin->bone_nodes[bone] != bone)
            return fail(error, error_size, "skin dummy-node remapping pending", RECVX_ROOM_BAD_MODEL);
        if (!skin->flags[bone]) continue;
        const uint32_t index = bone + (face_mode && bone > 10u ? 4u : 0u);
        for (unsigned j = 0; j < 16u; ++j)
            if (!isfinite(work[index].matrix[j]))
                return fail(error, error_size, "skin node matrix nonfinite", RECVX_ROOM_BAD_MODEL);
        memcpy(matrices[bone][1], work[index].matrix, sizeof(matrices[bone][1]));
        for (unsigned axis = 0; axis < 3u; ++axis)
            matrices[bone][1][12u + axis] -= entity_position[axis];
        memcpy(matrices[bone][0], matrices[bone][1], sizeof(matrices[bone][0]));
        /* njRotXYZ is X/Y/Z, unlike njRotateXYZ's Z/Y/X. */
        camera_rotate(matrices[bone][0], 1, 2, -camera_short_angle(pose[index].angles[0]));
        camera_rotate(matrices[bone][0], 2, 0, -camera_short_angle(pose[index].angles[1]));
        camera_rotate(matrices[bone][0], 0, 1, -camera_short_angle(pose[index].angles[2]));
    }
    /* The RM9321 actors fit in 2048 vertices each. Stage one full mesh
     * per calling thread so publication still follows the last finite
     * result. No callbacks or borrows escape this loop. Larger meshes
     * retain the validate-then-write path without a new allocation gate. */
    static _Thread_local RecvxRoomSkinVertex staged_skin[2048];
    const int stage_mesh = skin->vertex_count <= sizeof(staged_skin) / sizeof(staged_skin[0]);
    RecvxRoomSkinVertex *destination = stage_mesh ? staged_skin : output;
    for (unsigned pass = stage_mesh ? 1u : 0u; pass < 2u; ++pass) {
        for (uint32_t v = 0; v < skin->vertex_count; ++v) {
            const RecvxRoomSkinVertex *input = &bind_vertices[v];
            const uint32_t bone = input->packed_weight >> 24;
            const uint32_t level = (input->packed_weight >> 16) & 255u;
            if (bone >= skin->bone_count || !skin->flags[bone] || level >= 10u)
                return fail(error, error_size, "skin evaluation bone/weight invalid", RECVX_ROOM_BAD_OFFSET);
            RecvxRoomSkinVertex vertex = *input;
            for (unsigned component = 0; component < 4u; ++component)
                if (!isfinite(input->position[component]) || !isfinite(input->normal[component]))
                    return fail(error, error_size, "skin evaluation vertex nonfinite", RECVX_ROOM_BAD_CHUNK);
            for (unsigned axis = 0; axis < 3u; ++axis) {
                float positions[2], normals[2];
                for (unsigned variant = 0; variant < 2u; ++variant) {
                    const float *matrix = matrices[bone][variant];
                    positions[variant] = input->position[0] * matrix[axis] +
                        input->position[1] * matrix[4u + axis] + input->position[2] * matrix[8u + axis] + matrix[12u + axis];
                    normals[variant] = input->normal[0] * matrix[axis] +
                        input->normal[1] * matrix[4u + axis] + input->normal[2] * matrix[8u + axis];
                }
                vertex.position[axis] = level == 9u ? positions[1] : positions[0] + levels[level] * (positions[1] - positions[0]);
                vertex.normal[axis] = level == 9u ? normals[1] : normals[0] + levels[level] * (normals[1] - normals[0]);
                if (!isfinite(vertex.position[axis]) || !isfinite(vertex.normal[axis]))
                    return fail(error, error_size, "skin evaluation arithmetic overflow", RECVX_ROOM_BAD_CHUNK);
            }
            if (pass) destination[v] = vertex;
        }
    }
    if (stage_mesh) memcpy(output, staged_skin, bytes);
    return RECVX_ROOM_OK;
}

static float mask_parameter_value(const unsigned char *key, unsigned slot, int lip_bank)
{
    const unsigned char *field = key + (size_t)slot * 4u;
    /* fmCnkSetParamLip reads these three columns as signed NINJA angles.
     * The MASK contains the lip bank. External MSP expression keys use floats. */
    if (lip_bank && (slot == 32u || slot == 37u || slot == 38u))
        return 0.005493164f * (float)(int32_t)u32(field);
    return f32(field);
}

int recvx_room_mask_parse(const unsigned char *data, size_t size, RecvxRoomMaskView *mask,
                           char *error, size_t error_size)
{
    RecvxRoomMaskView parsed = {0};
    size_t cursor;
    uint64_t references = 0, connections = 0;
    if (error && error_size) *error = 0;
    if (!mask) return RECVX_ROOM_BAD_ARGUMENT;
    memset(mask, 0, sizeof(*mask));
    if (!data || size < 64u || size > UINT32_MAX || memcmp(data, "MASK", 4) || u16(data + 4) != 1)
        return fail(error, error_size, "MASK header/version invalid", RECVX_ROOM_BAD_CHUNK);
    parsed.data = data; parsed.size = size; parsed.flags = u16(data + 6);
    parsed.jaw_vertices[0] = u16(data + 8); parsed.jaw_vertices[1] = u16(data + 10);
    parsed.vertex_count = u32(data + 12); parsed.list_count = u32(data + 16);
    parsed.connection_count = u32(data + 20); parsed.jaw_count = u32(data + 24);
    parsed.tongue_count = u32(data + 28); parsed.face_count = u32(data + 32);
    parsed.face_id = (int8_t)data[52]; parsed.tongue_id = (int8_t)data[53];
    parsed.tooth_id = (int8_t)data[54]; memcpy(parsed.eye_ids, data + 55, 9);
    if (!parsed.vertex_count || parsed.jaw_vertices[0] >= parsed.vertex_count ||
        parsed.jaw_vertices[1] >= parsed.vertex_count || parsed.face_id < 0 ||
        parsed.tongue_id < -1 || parsed.tooth_id < -1 ||
        !range_ok(64u, (size_t)parsed.list_count * 4u, size))
        return fail(error, error_size, "MASK vertex/list range invalid", RECVX_ROOM_BAD_OFFSET);
    for (unsigned i = 0; i < 9u; ++i) if (parsed.eye_ids[i] < -1)
        return fail(error, error_size, "MASK eye ID invalid", RECVX_ROOM_BAD_OFFSET);
    for (uint32_t i = 0; i < parsed.list_count; ++i) {
        const unsigned char *entry = data + 64u + i * 4u;
        if (u16(entry) >= parsed.vertex_count || entry[2] > 127u || entry[3] > 127u)
            return fail(error, error_size, "MASK vertex list invalid", RECVX_ROOM_BAD_OFFSET);
        connections += entry[2]; references += entry[3];
    }
    cursor = 64u + (size_t)parsed.list_count * 4u;
    if (connections != parsed.connection_count || references > UINT32_MAX ||
        !range_ok(cursor, (size_t)references * 4u, size))
        return fail(error, error_size, "MASK reference table invalid", RECVX_ROOM_BAD_OFFSET);
    parsed.references_offset = (uint32_t)cursor; parsed.references_count = (uint32_t)references;
    for (uint32_t i = 0; i < parsed.references_count; ++i)
        if (u32(data + cursor + i * 4u) >= parsed.vertex_count)
            return fail(error, error_size, "MASK vertex reference invalid", RECVX_ROOM_BAD_OFFSET);
    cursor += (size_t)references * 4u;
    parsed.connections_offset = (uint32_t)cursor;
    if (!range_ok(cursor, (size_t)parsed.connection_count * 20u, size))
        return fail(error, error_size, "MASK connection table truncated", RECVX_ROOM_TRUNCATED);
    for (uint32_t i = 0; i < parsed.connection_count; ++i) {
        const unsigned char *entry = data + cursor + i * 20u;
        if (u32(entry) >= 32u)
            return fail(error, error_size, "MASK muscle parameter invalid", RECVX_ROOM_BAD_OFFSET);
        for (unsigned j = 1; j < 5u; ++j) if (!isfinite(f32(entry + j * 4u)))
            return fail(error, error_size, "MASK connection nonfinite", RECVX_ROOM_BAD_CHUNK);
    }
    cursor += (size_t)parsed.connection_count * 20u;
    parsed.jaw_offset = (uint32_t)cursor;
    if (!range_ok(cursor, (size_t)parsed.jaw_count * 8u, size))
        return fail(error, error_size, "MASK jaw table truncated", RECVX_ROOM_TRUNCATED);
    for (uint32_t i = 0; i < parsed.jaw_count; ++i)
        if (u32(data + cursor + i * 8u) >= parsed.vertex_count ||
            !isfinite(f32(data + cursor + i * 8u + 4u)))
            return fail(error, error_size, "MASK jaw vertex/rate invalid", RECVX_ROOM_BAD_OFFSET);
    cursor += (size_t)parsed.jaw_count * 8u;
    parsed.tongue_offset = (uint32_t)cursor;
    if (!range_ok(cursor, (size_t)parsed.tongue_count * 8u, size))
        return fail(error, error_size, "MASK tongue table truncated", RECVX_ROOM_TRUNCATED);
    /* Tongue vertex IDs belong to the tongue model, validated when linking. */
    for (uint32_t i = 0; i < parsed.tongue_count; ++i)
        if (!isfinite(f32(data + cursor + i * 8u + 4u)))
            return fail(error, error_size, "MASK tongue rate nonfinite", RECVX_ROOM_BAD_CHUNK);
    cursor += (size_t)parsed.tongue_count * 8u;
    parsed.parameters_offset = (uint32_t)cursor;
    if (!range_ok(cursor, (size_t)parsed.face_count * 164u, size) ||
        cursor + (size_t)parsed.face_count * 164u != size)
        return fail(error, error_size, "MASK parameter table extent invalid", RECVX_ROOM_TRUNCATED);
    for (uint32_t i = 0; i < parsed.face_count; ++i)
        for (unsigned j = 0; j < 40u; ++j)
            if (!isfinite(mask_parameter_value(data + cursor + (size_t)i * 164u, j, 1)))
                return fail(error, error_size, "MASK parameter nonfinite", RECVX_ROOM_BAD_CHUNK);
    *mask = parsed;
    return RECVX_ROOM_OK;
}

#include "room_mask_mode.inc"

static int face_buffer_admit(const RecvxRoomMaskView *mask,
    const RecvxRoomSkinVertex *source, RecvxRoomSkinVertex *destination, size_t capacity,
    uint32_t *count, char *error, size_t error_size)
{
    RecvxRoomMaskView checked;
    if (error && error_size) *error = 0;
    if (!mask || !source || !destination || !count ||
        recvx_room_mask_parse(mask->data, mask->size, &checked, error, error_size) ||
        capacity < checked.vertex_count || checked.vertex_count > INT_MAX)
        return fail(error, error_size, "face buffer binding invalid", RECVX_ROOM_BAD_ARGUMENT);
    const size_t bytes = (size_t)checked.vertex_count*sizeof(*source);
    const uintptr_t a = (uintptr_t)source, b = (uintptr_t)destination;
    if ((a < b ? b-a : a-b) < bytes)
        return fail(error, error_size, "face buffers overlap", RECVX_ROOM_BAD_ARGUMENT);
    for (unsigned i = 0; i < checked.vertex_count; ++i)
        for (unsigned j = 0; j < 4; ++j)
            if (!isfinite(source[i].position[j]) || !isfinite(source[i].normal[j]))
                return fail(error, error_size, "face source vertex nonfinite", RECVX_ROOM_BAD_MODEL);
    *count = checked.vertex_count;
    return RECVX_ROOM_OK;
}

int recvx_room_face_prepare_buffers(const RecvxRoomMaskView *mask,
    const RecvxRoomSkinVertex *source, RecvxRoomSkinVertex *destination, size_t capacity,
    RecvxRoomFaceBuffers *buffers, char *error, size_t error_size)
{
    uint32_t count;
    if (error && error_size) *error = 0;
    if (!buffers || buffers->source || buffers->destination)
        return fail(error, error_size, "face buffer binding invalid", RECVX_ROOM_BAD_ARGUMENT);
    const int result = face_buffer_admit(mask, source, destination, capacity, &count, error, error_size);
    if (result) return result;
    const size_t bytes = (size_t)count * sizeof(*source);
    /* Detached native binder retains its historical clone and mode seed. */
    memcpy(destination, source, bytes);
    *buffers = (RecvxRoomFaceBuffers){source, destination, count, 1};
    return RECVX_ROOM_OK;
}

int recvx_room_face_set_mode(RecvxRoomFaceBuffers *buffers, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!buffers || !buffers->source || !buffers->destination || !buffers->count || buffers->count > INT_MAX)
        return fail(error, error_size, "MASK mode buffers required", RECVX_ROOM_REQUIRED);
    source_fmCnkSetMode(buffers, 1u);
    return RECVX_ROOM_OK;
}

/* Detached API retains its prepare-and-mode contract. Production defers mode
 * until the complete current context step has returned. */
int recvx_room_face_bind_buffers(const RecvxRoomMaskView *mask,
    const RecvxRoomSkinVertex *source, RecvxRoomSkinVertex *destination, size_t capacity,
    RecvxRoomFaceBuffers *buffers, char *error, size_t error_size)
{
    const int result = recvx_room_face_prepare_buffers(mask, source, destination, capacity, buffers, error, error_size);
    if (result) return result;
    return recvx_room_face_set_mode(buffers, error, error_size);
}


/* Ephemeral references only: ordinary control writes the real exp0 parameter
 * fields, while the independent atomic API binds its own output workspace. */
typedef struct RecvxMaskSampleContext {
    const unsigned char *keys;
    uint32_t count;
    float *values;
    int16_t *frame, *flag;
    int lip_bank;
} RecvxMaskSampleContext;

_Static_assert(sizeof(float) == 4u && sizeof(RecvxRoomFaceParameters) == 164u &&
    offsetof(RecvxRoomFaceParameters, frame) == 160u &&
    offsetof(RecvxRoomFaceParameters, flag) == 162u, "Native PARAM_WORK scalar projection");

static float mask_sample_value(const RecvxMaskSampleContext *work,
                               const unsigned char *key, unsigned slot)
{
    return mask_parameter_value(key, slot, work->lip_bank);
}

static int16_t mask_sample_frame(const unsigned char *key)
{
    return (int16_t)u16(key + 160u);
}

static int16_t mask_sample_frame_at(const RecvxMaskSampleContext *work, unsigned index)
{
    return mask_sample_frame(work->keys + (size_t)index * 164u);
}

static int16_t mask_sample_flag(const unsigned char *key)
{
    return (int16_t)u16(key + 162u);
}

static void mask_sample_copy(RecvxMaskSampleContext *work, const unsigned char *key)
{
    for (unsigned i = 0; i < 40u; ++i) work->values[i] = mask_sample_value(work, key, i);
    *work->frame = mask_sample_frame(key);
    *work->flag = mask_sample_flag(key);
}

#include "room_mask_sample.inc"

static int face_sample_parameters(RecvxMaskSampleContext *work, size_t size,
    float frame, char *error, size_t error_size)
{
    if (!work || !work->keys || !work->values || !work->frame || !work->flag ||
        !work->count || work->count > INT_MAX || work->count > size/164u || !isfinite(frame) ||
        frame < 0 || frame >= 4294967296.0f)
        return fail(error, error_size, "face parameter input invalid", RECVX_ROOM_BAD_ARGUMENT);
    const size_t key_bytes = (size_t)work->count * 164u;
    const uintptr_t keys_begin = (uintptr_t)work->keys;
    const uintptr_t outputs[3] = {(uintptr_t)work->values, (uintptr_t)work->frame, (uintptr_t)work->flag};
    const size_t output_bytes[3] = {40u * sizeof(float), sizeof(*work->frame), sizeof(*work->flag)};
    for (unsigned i = 0; i < 3u; ++i) {
        const uintptr_t output = outputs[i];
        if ((output >= keys_begin && output - keys_begin < key_bytes) ||
            (output < keys_begin && keys_begin - output < output_bytes[i]))
            return fail(error, error_size, "face parameter immutable keys overlap output", RECVX_ROOM_BAD_ARGUMENT);
    }
    int previous = -1;
    for (uint32_t i = 0; i < work->count; ++i) {
        const unsigned char *record = work->keys + (size_t)i * 164u;
        const int key = mask_sample_frame(record);
        if (key < 0 || key < previous)
            return fail(error, error_size, "face key order/negative frame unsupported", RECVX_ROOM_BAD_MODEL);
        for (unsigned j = 0; j < 40; ++j)
            if (!isfinite(mask_sample_value(work, record, j)))
                return fail(error, error_size, "face parameter nonfinite", RECVX_ROOM_BAD_MODEL);
        previous = key;
    }
    const int result = source_fmCnkSetCurrentFrame(work, frame);
    if (result)
        return fail(error, error_size, "face parameter overflow; source prefix retained", result);
    return RECVX_ROOM_OK;
}

int recvx_room_face_sample(const RecvxRoomMaskView *mask, float frame,
                            RecvxRoomFaceParameters *parameters, char *error, size_t error_size)
{
    RecvxRoomMaskView checked;
    if (error && error_size) *error = 0;
    if (!mask || !parameters || recvx_room_mask_parse(mask->data, mask->size, &checked, error, error_size))
        return fail(error, error_size, "face parameter input invalid", RECVX_ROOM_BAD_ARGUMENT);
    RecvxRoomFaceParameters staged = *parameters;
    RecvxMaskSampleContext work = {checked.data + checked.parameters_offset, checked.face_count,
        staged.values, &staged.frame, &staged.flag, 1};
    const int result = face_sample_parameters(&work, checked.size - checked.parameters_offset,
        frame, error, error_size);
    if (result) return result;
    *parameters = staged;
    return RECVX_ROOM_OK;
}

/* PS2 arithmetic block seam: reverse collected vector/rate order. */
static void mask_muscle_accumulate(float position[4], const unsigned char *const vectors[32],
    const float rates[32], int count, float inverse)
{
    while (count > 0) {
        --count;
        const float weight = rates[count] * inverse;
        for (unsigned axis = 0; axis < 3u; ++axis)
            position[axis] += f32(vectors[count] + axis * 4u) * weight;
    }
}

static int source__fmCnkCalcMuscleCollect(uint32_t list_count, uint32_t jaw_count,
    const unsigned char *vlist, const unsigned char *connections, const unsigned char *jaw,
    const RecvxRoomFaceParameters *parameters,
    RecvxRoomFaceBuffers *buffers, char *error, size_t error_size);

static int face_muscles_bound(const RecvxRoomMaskView *mask,
    const unsigned char *vlist, const unsigned char *connections, const unsigned char *jaw,
    const RecvxRoomFaceParameters *parameters, RecvxRoomFaceBuffers *buffers,
    char *error, size_t error_size)
{
    if (mask->list_count > INT_MAX) return RECVX_ROOM_BAD_MODEL;
    for (unsigned i = 0; i < 32; ++i) if (!isfinite(parameters->values[i])) return RECVX_ROOM_BAD_MODEL;
    const size_t bytes = (size_t)buffers->count*sizeof(RecvxRoomSkinVertex);
    const uintptr_t a = (uintptr_t)buffers->source, b = (uintptr_t)buffers->destination;
    if ((a < b ? b-a : a-b) < bytes) return RECVX_ROOM_BAD_ARGUMENT;
    /* Original jaw reset and listed-position writes are inside the generated
     * muscle body, before connection collection. */
    const int collected_result = source__fmCnkCalcMuscleCollect(mask->list_count, mask->jaw_count, vlist,
        connections, jaw, parameters, buffers, error, error_size);
    if (collected_result) return collected_result;
    for (unsigned i = 0; i < buffers->count; ++i)
        for (unsigned axis = 0; axis < 4; ++axis)
            if (!isfinite(buffers->destination[i].position[axis])) return RECVX_ROOM_BAD_MODEL;
    return RECVX_ROOM_OK;
}

int recvx_room_face_muscles(const RecvxRoomMaskView *mask,
                             const RecvxRoomFaceParameters *parameters,
                             RecvxRoomFaceBuffers *buffers, char *error, size_t error_size)
{
    RecvxRoomMaskView checked;
    if (error && error_size) *error = 0;
    if (!mask || !parameters || !buffers || !buffers->source || !buffers->destination ||
        recvx_room_mask_parse(mask->data, mask->size, &checked, error, error_size) ||
        buffers->count != checked.vertex_count)
        return fail(error, error_size, "face muscle input invalid", RECVX_ROOM_BAD_ARGUMENT);
    return face_muscles_bound(&checked, checked.data + 64u,
        checked.data + checked.connections_offset, checked.data + checked.jaw_offset,
        parameters, buffers, error, error_size);
}

static int face_angle(float degrees, int *angle)
{
    const float value = degrees*182.04445f;
    if (!isfinite(value) || value < -2147483648.0f || value >= 2147483648.0f) return 0;
    *angle = (int)value & 65535;
    return 1;
}

static void face_transform(const float matrix[16], const float input[3], float output[3])
{
    for (unsigned axis = 0; axis < 3; ++axis)
        output[axis] = input[0]*matrix[axis]+input[1]*matrix[4+axis]+
            input[2]*matrix[8+axis]+matrix[12+axis];
}

static int face_buffer_valid(const RecvxRoomFaceBuffers *buffer)
{
    if (!buffer || !buffer->source || !buffer->destination || !buffer->count ||
        buffer->count > 8190 || buffer->mode != 1) return 0;
    const uintptr_t a = (uintptr_t)buffer->source, b = (uintptr_t)buffer->destination;
    return (a < b ? b-a : a-b) >= buffer->count*sizeof(*buffer->source);
}

/* Validate immutable views against fresh checked extents. No staged destination
 * addresses are retained here, so fallback copies need no pointer rebasing. */
static int mask_tables_match(const RecvxRoomFaceHierarchy *face, const RecvxRoomMaskView *checked)
{
    return face->tables_bound && face->mask_vlist == checked->data + 64u &&
        face->mask_nvpt == checked->data + checked->references_offset &&
        face->mask_list == checked->data + checked->connections_offset &&
        face->mask_jaw == checked->data + checked->jaw_offset &&
        face->mask_tang == checked->data + checked->tongue_offset &&
        face->mask_face == checked->data + checked->parameters_offset;
}

typedef struct RecvxMaskDeformContext {
    RecvxRoomFaceHierarchy *face;
    const RecvxRoomMaskView *mask;
    const RecvxRoomFaceParameters *parameters;
    RecvxRoomFaceBuffers *buffers;
    RecvxRoomObjectPose *pose;
    RecvxRoomSkinVertex *vertices, *tongue;
    size_t tongue_bytes;
    char *error;
    size_t error_size;
} RecvxMaskDeformContext;

static int mask_deform_muscle(RecvxMaskDeformContext *work)
{
    return face_muscles_bound(work->mask, work->face->mask_vlist, work->face->mask_list,
        work->face->mask_jaw, work->parameters, work->buffers, work->error, work->error_size);
}

/* Compose source jmat1 * rotated jmat2 with translation before transform.
 * This is the existing typed arithmetic; PS2 VU bit precision is unverified. */
static void mask_jaw_compose(float matrix[16], const float local[16], float translation)
{
    float combined[16] = {0};
    for (unsigned axis = 0; axis < 3u; ++axis)
        matrix[12u + axis] += translation * matrix[axis];
    for (unsigned row = 0; row < 4u; ++row)
        for (unsigned axis = 0; axis < 3u; ++axis) {
            combined[row*4u+axis] = local[row*4u]*matrix[axis]+
                local[row*4u+1u]*matrix[4u+axis]+local[row*4u+2u]*matrix[8u+axis];
            if (row == 3u) combined[row*4u+axis] += matrix[12u+axis];
        }
    combined[15] = 1;
    memcpy(matrix, combined, sizeof(combined));
}

static int source__fmCnkCalcJaw(RecvxMaskDeformContext *work);

static int mask_deform_jaw(RecvxMaskDeformContext *work)
{
    if (work->mask->jaw_count > INT_MAX) return RECVX_ROOM_BAD_MODEL;
    return source__fmCnkCalcJaw(work);
}

/* Pinned tongue VU block scales the third basis, then transforms xyz. */
static void mask_tongue_transform(float matrix[16], float scale,
    const float source[4], float destination[4])
{
    for (unsigned axis = 0; axis < 3u; ++axis) matrix[8u + axis] *= scale;
    face_transform(matrix, source, destination);
}

static int source__fmCnkCalcTang(RecvxMaskDeformContext *work);

static int mask_deform_tongue(RecvxMaskDeformContext *work)
{
    if (work->mask->tongue_count > INT_MAX) return RECVX_ROOM_BAD_MODEL;
    return source__fmCnkCalcTang(work);
}
/* VU xyz bridge: retain translated-point cancellation order and forward Z.
 * Neither the typed bridge nor libm establishes VU bit parity. */
static int mask_eye_vectors(const RecvxMaskDeformContext *work, unsigned eye,
    const RecvxRoomObjectPose *object, const float forward[3], float delta[3], float direction[3])
{
    const float *matrix = work->face->eye_matrices[eye];
    for (unsigned axis = 0; axis < 3u; ++axis) {
        const float position = object->position[0]*matrix[axis]+
            object->position[1]*matrix[4u+axis]+object->position[2]*matrix[8u+axis]+matrix[12u+axis];
        delta[axis] = (position+work->parameters->values[34u+axis])-position;
        direction[axis] = forward[0]*matrix[axis]+forward[1]*matrix[4u+axis]+
            forward[2]*matrix[8u+axis]+matrix[12u+axis];
    }
    const float squared = delta[0]*delta[0]+delta[2]*delta[2];
    return squared > 0 && isfinite(squared) && isfinite(delta[1]) && isfinite(direction[2]);
}

static int source__fmCnkCalcEye(RecvxMaskDeformContext *work);

static int mask_deform_eye(RecvxMaskDeformContext *work)
{
    return source__fmCnkCalcEye(work);
}

static int mask_deform_normal(RecvxMaskDeformContext *work)
{
    return fail(work->error, work->error_size,
        "MASK normal reference stride unresolved; source caller requires normal service", RECVX_ROOM_REQUIRED);
}

static int source_fmCnkCalcFace(RecvxMaskDeformContext *work);

int recvx_room_face_deform(RecvxRoomFaceHierarchy *face,
                            const RecvxRoomFaceParameters *parameters,
                            char *error, size_t error_size)
{
    RecvxRoomMaskView mask;
    if (error && error_size) *error = 0;
    if (!face || !parameters || !face->jaw_initialized || !face->count || face->count > 256 ||
        !face_buffer_valid(face->buffers) ||
        (face->face_model && (face->face_node >= face->count ||
            face->node_models[face->face_node] != face->face_model ||
            face->buffers != &face->face_model->vertices)) ||
        recvx_room_mask_parse(face->mask.data, face->mask.size, &mask, error, error_size) ||
        !mask_tables_match(face, &mask) || face->buffers->count != mask.vertex_count ||
        (face->tongue_model && (face->tongue_node >= face->count ||
            face->node_models[face->tongue_node] != face->tongue_model ||
            face->tongue_buffers != &face->tongue_model->vertices)) ||
        (mask.tongue_count && !face_buffer_valid(face->tongue_buffers)))
        return fail(error, error_size, "face deformation binding invalid", RECVX_ROOM_BAD_ARGUMENT);
    for (unsigned i = 0; i < 40; ++i) if (!isfinite(parameters->values[i]))
        return fail(error, error_size, "face deformation parameter nonfinite", RECVX_ROOM_BAD_MODEL);
    const size_t bytes = mask.vertex_count*sizeof(*face->buffers->destination);
    const size_t tongue_bytes = mask.tongue_count ? face->tongue_buffers->count*sizeof(*face->tongue_buffers->destination) : 0;
    if (tongue_bytes) {
        /* Live writes must never overwrite either immutable source. */
        const uintptr_t starts[4] = {(uintptr_t)face->buffers->source, (uintptr_t)face->buffers->destination,
            (uintptr_t)face->tongue_buffers->source, (uintptr_t)face->tongue_buffers->destination};
        for (unsigned a = 0; a < 2; ++a) for (unsigned b = 2; b < 4; ++b)
            if (starts[a] < starts[b] ? starts[b]-starts[a] < bytes : starts[a]-starts[b] < tongue_bytes)
                return fail(error, error_size, "face/tongue buffers overlap", RECVX_ROOM_BAD_ARGUMENT);
    }
    RecvxRoomSkinVertex *vertices = face->buffers->destination;
    RecvxRoomSkinVertex *tongue = tongue_bytes ? face->tongue_buffers->destination : NULL;
    RecvxMaskDeformContext work = {face, &mask, parameters, face->buffers, RECVX_ROOM_FACE_POSE(face),
        vertices, tongue, tongue_bytes, error, error_size};
    const int result = source_fmCnkCalcFace(&work);
    if (result) return fail(error, error_size, "face deformation phase refused; source prefix retained", result);
    for (unsigned i = 0; i < mask.vertex_count; ++i)
        for (unsigned axis = 0; axis < 4; ++axis)
            if (!isfinite(vertices[i].position[axis]))
                return fail(error, error_size, "face deformation nonfinite; source prefix retained", RECVX_ROOM_BAD_MODEL);
    if (tongue_bytes) for (unsigned i = 0; i < face->tongue_buffers->count; ++i)
        for (unsigned axis = 0; axis < 4; ++axis)
            if (!isfinite(tongue[i].position[axis]))
                return fail(error, error_size, "tongue deformation nonfinite; source prefix retained", RECVX_ROOM_BAD_MODEL);
    return RECVX_ROOM_OK;
}
static int face_vertex_count(const RecvxMldBlockView *block, uint32_t object_index, uint32_t *count)
{
    RecvxMldObjectView object;
    RecvxCnkModelView model;
    if (recvx_effect_mld_object(block, object_index, &object) ||
        recvx_effect_mld_model(block, &object, &model) || !model.relative_data ||
        !range_ok(16u + (size_t)model.vlist_offset, 8u, block->size)) return 0;
    const unsigned char *raw = block->data + 16u + model.vlist_offset;
    /* Initial PS2 face implementation covers the observed CNK 0x33 format. */
    if (u16(raw) != 0x33u || !range_ok(16u + (size_t)model.vlist_offset,
                                       64u + (size_t)u16(raw + 6u) * 32u, block->size)) return 0;
    *count = u16(raw + 6u);
    return 1;
}

typedef struct RecvxMaskFaceResourceContext {
    RecvxRoomFaceHierarchy *face;
    const RecvxRoomSkinVertex *source, *all_source;
    RecvxRoomSkinVertex **destination;
    RecvxRoomMaskAllocator allocate;
    uint32_t first_vertex, group_count;
    const unsigned char *source_record;
    RecvxCnkModelView source_model;
    uint16_t type;
    int bytes;
    const RecvxMldBlockView *block;
    const RecvxRoomSkinView *skin;
    uint32_t source_node;
} RecvxMaskFaceResourceContext;

/* The PS2 source runs npSkinConvert before MASK clones its model. Prove the
 * native typed bridge has that same CNK/group/weight/converted position source. */
static int mask_face_skin_source(RecvxMaskFaceResourceContext *work, char *error, size_t error_size)
{
    RecvxRoomSkinView checked;
    if (!work->skin || recvx_room_skin_parse(work->block, work->skin->data, work->skin->size,
        &checked, error, error_size)) return RECVX_ROOM_BAD_MODEL;
    const RecvxRoomSkinGroup *group = NULL;
    for (unsigned g = 0; g < 128u; ++g)
        if (checked.groups[g].vertex_count && checked.groups[g].owner_node == work->source_node) {
            if (group) return fail(error, error_size, "MASK skin source owner ambiguous", RECVX_ROOM_BAD_MODEL);
            group = &checked.groups[g];
        }
    if (!group || group->first_vertex != work->first_vertex || group->vertex_count != work->group_count ||
        checked.vertex_count != (uint32_t)((size_t)work->bytes / sizeof(*work->source)) ||
        group->vertex_offset != 16u + work->source_model.vlist_offset + 64u)
        return fail(error, error_size, "MASK skin/CNK source identity mismatch; prefix retained", RECVX_ROOM_BAD_MODEL);
    for (uint32_t i = 0; i < group->vertex_count; ++i) {
        const unsigned char *raw = work->block->data + group->vertex_offset + (size_t)i * 32u;
        const uint32_t weight = u32(checked.data + group->weights_offset + (size_t)i * 4u);
        const uint32_t bone = checked.bone_nodes[weight >> 24];
        RecvxRoomSkinVertex expected;
        expected.packed_weight = weight;
        for (unsigned axis = 0; axis < 4u; ++axis) {
            expected.position[axis] = f32(raw + axis * 4u);
            expected.normal[axis] = f32(raw + 16u + axis * 4u);
        }
        source_npSkinConvSubPosition(expected.position, checked.origins[group->owner_node], checked.origins[bone]);
        if (work->source[i].packed_weight != expected.packed_weight ||
            memcmp(work->source[i].position, expected.position, sizeof(expected.position)) ||
            memcmp(work->source[i].normal, expected.normal, sizeof(expected.normal)))
            return fail(error, error_size, "MASK converted source differs from CNK/SKIN; prefix retained", RECVX_ROOM_BAD_MODEL);
    }
    return RECVX_ROOM_OK;
}

static int mask_face_resource_validate(RecvxMaskFaceResourceContext *work,
    char *error, size_t error_size)
{
    uint32_t count;
    const uintptr_t a = (uintptr_t)work->all_source, b = (uintptr_t)*work->destination;
    if ((a < b ? b-a : a-b) < (size_t)work->bytes)
        return fail(error, error_size, "MASK complete skin buffers overlap; allocation prefix retained", RECVX_ROOM_BAD_ARGUMENT);
    const int identity = mask_face_skin_source(work, error, error_size);
    if (identity) return identity;
    /* Shared checks consume actual published buffers without a second clone. */
    return face_buffer_admit(&work->face->mask, work->source,
        work->face->buffers->destination, work->group_count, &count, error, error_size);
}

/* Copy checked fields instead of PS2 pointer-sized memory. The raw source
 * record remains borrowed for provenance; no host pointer enters its bytes. */
static void mask_face_model_copy(RecvxMaskFaceResourceContext *work)
{
    RecvxRoomFaceModel *model = work->face->face_model;
    model->metadata = work->source_model;
    model->source_record = work->face->face_model_source;
    model->vertices = (RecvxRoomFaceBuffers){work->face->face_source, NULL,
        work->face->mask.vertex_count, 0};
    work->face->buffers = &model->vertices;
}

typedef struct RecvxMaskTongueResourceContext {
    RecvxRoomFaceHierarchy *face;
    const unsigned char *source_record;
    RecvxCnkModelView source_model;
    RecvxRoomMaskAllocator allocate;
    uint32_t count;
    int bytes;
} RecvxMaskTongueResourceContext;

static void mask_tongue_model_copy(RecvxMaskTongueResourceContext *work)
{
    RecvxRoomFaceModel *model = work->face->tongue_model;
    model->metadata = work->source_model;
    model->source_record = work->face->tongue_model_source;
    model->vertices = (RecvxRoomFaceBuffers){NULL, NULL, work->count, 1};
    work->face->tongue_buffers = &model->vertices;
}

static int mask_tongue_vertices_allocate(RecvxMaskTongueResourceContext *work)
{
    RecvxRoomFaceBuffers *buffer = &work->face->tongue_model->vertices;
    /* Native immutable typed bridge is additional to source dst allocation.
     * Publish each accepted pointer; room arena retains it on later refusal. */
    buffer->source = (const RecvxRoomSkinVertex *)work->allocate(work->bytes, 64);
    if (!buffer->source) return RECVX_ROOM_REQUIRED;
    buffer->destination = (RecvxRoomSkinVertex *)work->allocate(work->bytes, 64);
    return buffer->destination ? RECVX_ROOM_OK : RECVX_ROOM_REQUIRED;
}

#include "room_mask_face_resource.inc"

int recvx_room_face_construct_buffers(const RecvxMldBlockView *model,
    RecvxRoomFaceHierarchy *face, uint32_t node, const RecvxRoomSkinView *skin,
    const RecvxRoomSkinVertex *source,
    uint32_t total_count, uint32_t first_vertex, uint32_t group_count,
    RecvxRoomSkinVertex **destination, RecvxRoomMaskAllocator allocate,
    char *error, size_t error_size)
{
    RecvxMldBlockView block;
    RecvxMldObjectView object;
    RecvxCnkModelView cnk;
    uint32_t count;
    if (error && error_size) *error = 0;
    if (!model || !face || !skin || !source || !destination || *destination || !allocate ||
        face->buffers || face->face_source || face->face_model || face->face_model_source || face->count > 256u || node >= face->count ||
        first_vertex > total_count || group_count > total_count - first_vertex ||
        total_count > INT_MAX / sizeof(*source) ||
        recvx_effect_parse_mld(model->data, model->size, &block) ||
        !face_vertex_count(&block, face->source_nodes[node], &count) || count != face->mask.vertex_count ||
        recvx_effect_mld_object(&block, face->source_nodes[node], &object) ||
        recvx_effect_mld_model(&block, &object, &cnk))
        return fail(error, error_size, "MASK face resource input/replay invalid", RECVX_ROOM_BAD_ARGUMENT);
    RecvxMaskFaceResourceContext work = {face, source + first_vertex, source, destination,
        allocate, first_vertex, group_count, block.data + 16u + object.model_offset, cnk,
        u16(block.data + 16u + cnk.vlist_offset),
        (int)(total_count * sizeof(*source)), &block, skin, face->source_nodes[node]};
    return source__fmCnkSetFaceObject(&work, node, error, error_size);
}

int recvx_room_face_tongue_node_source(const RecvxMldBlockView *model,
                                   const RecvxRoomFaceHierarchy *face, uint32_t node,
                                   RecvxRoomSkinVertex *vertices, size_t capacity,
                                   uint32_t *count, char *error, size_t error_size)
{
    RecvxMldBlockView block;
    RecvxMldObjectView object;
    RecvxCnkModelView cnk;
    uint32_t total;
    if (error && error_size) *error = 0;
    if (!model || !face || !count || face->count > 256 || node >= face->count ||
        recvx_effect_parse_mld(model->data, model->size, &block) ||
        !face_vertex_count(&block, face->source_nodes[node], &total) ||
        recvx_effect_mld_object(&block, face->source_nodes[node], &object) ||
        recvx_effect_mld_model(&block, &object, &cnk) || (vertices && capacity < total))
        return fail(error, error_size, "tongue source invalid", RECVX_ROOM_BAD_ARGUMENT);
    for (unsigned pass = 0; pass < (vertices ? 2u : 1u); ++pass)
        for (unsigned i = 0; i < total; ++i) {
            const unsigned char *raw = block.data+16u+cnk.vlist_offset+64u+i*32u;
            RecvxRoomSkinVertex vertex = {0};
            for (unsigned axis = 0; axis < 4; ++axis) {
                vertex.position[axis] = f32(raw+axis*4);
                vertex.normal[axis] = f32(raw+16u+axis*4);
                if (!isfinite(vertex.position[axis]) || !isfinite(vertex.normal[axis]))
                    return fail(error, error_size, "tongue source nonfinite", RECVX_ROOM_BAD_MODEL);
            }
            if (pass) vertices[i] = vertex;
        }
    *count = total;
    return RECVX_ROOM_OK;
}

int recvx_room_face_tongue_source(const RecvxMldBlockView *model,
    const RecvxRoomFaceHierarchy *face, RecvxRoomSkinVertex *vertices, size_t capacity,
    uint32_t *count, char *error, size_t error_size)
{
    return recvx_room_face_tongue_node_source(model, face, face ? face->tongue_node : UINT32_MAX,
        vertices, capacity, count, error, error_size);
}

/* The original tongue model may share the already converted SKIN vlist.
 * Match by actual stream offset, not just the optional tongue node ordinal. */
static int mask_tongue_skin_source(const RecvxMldBlockView *block,
    RecvxRoomFaceHierarchy *face, const RecvxCnkModelView *cnk,
    const RecvxRoomSkinView *skin, const RecvxRoomSkinVertex *skin_source,
    uint32_t skin_count, uint32_t count, char *error, size_t error_size)
{
    RecvxRoomSkinView checked;
    if (!skin || !skin_source || recvx_room_skin_parse(block, skin->data, skin->size,
        &checked, error, error_size) || checked.vertex_count != skin_count ||
        skin_count > INT_MAX / sizeof(*skin_source))
        return fail(error, error_size, "MASK tongue SKIN source invalid; prefix retained", RECVX_ROOM_BAD_MODEL);
    const RecvxRoomSkinGroup *group = NULL;
    for (unsigned g = 0; g < 128u; ++g)
        if (checked.groups[g].vertex_count &&
            checked.groups[g].vertex_offset == 16u + cnk->vlist_offset + 64u) {
            if (group) return fail(error, error_size, "MASK tongue SKIN stream ambiguous; prefix retained", RECVX_ROOM_BAD_MODEL);
            group = &checked.groups[g];
        }
    /* No SKIN owner means npSkinConvert never rewrote this stream. Keep raw. */
    if (!group) return RECVX_ROOM_OK;
    if (group->vertex_count != count || group->first_vertex > skin_count ||
        count > skin_count - group->first_vertex)
        return fail(error, error_size, "MASK tongue SKIN extent mismatch; prefix retained", RECVX_ROOM_BAD_MODEL);
    RecvxMaskFaceResourceContext source = {0};
    source.block = block; source.skin = skin; source.source_model = *cnk;
    source.source_node = group->owner_node; source.first_vertex = group->first_vertex;
    source.group_count = count; source.bytes = (int)(skin_count * sizeof(*skin_source));
    source.source = skin_source + group->first_vertex;
    const int identity = mask_face_skin_source(&source, error, error_size);
    if (identity) return identity;
    /* Preserve raw w/normals and the same checked converted source/weight image. */
    memcpy((RecvxRoomSkinVertex *)face->tongue_buffers->source, source.source,
        (size_t)count * sizeof(*skin_source));
    return RECVX_ROOM_OK;
}

int recvx_room_face_construct_tongue(const RecvxMldBlockView *model,
    RecvxRoomFaceHierarchy *face, uint32_t node, const RecvxRoomSkinView *skin,
    const RecvxRoomSkinVertex *skin_source, uint32_t skin_count, RecvxRoomMaskAllocator allocate,
    char *error, size_t error_size)
{
    RecvxMldBlockView block;
    RecvxMldObjectView object;
    RecvxCnkModelView cnk;
    uint32_t count = 0;
    if (error && error_size) *error = 0;
    if (!model || !face || !allocate || face->count > 256u || node >= face->count ||
        face->tongue_node != UINT32_MAX || face->tongue_model || face->tongue_model_source ||
        face->tongue_buffers || face->node_models[node] ||
        recvx_effect_parse_mld(model->data, model->size, &block) ||
        recvx_effect_mld_object(&block, face->source_nodes[node], &object) ||
        recvx_effect_mld_model(&block, &object, &cnk))
        return fail(error, error_size, "MASK tongue resource input/replay invalid", RECVX_ROOM_BAD_ARGUMENT);
    const int checked = recvx_room_face_tongue_node_source(&block, face, node, NULL, 0,
        &count, error, error_size);
    if (checked) return checked;
    if (!count || count > INT_MAX / sizeof(RecvxRoomSkinVertex))
        return fail(error, error_size, "MASK tongue allocation size invalid", RECVX_ROOM_BAD_MODEL);
    RecvxMaskTongueResourceContext work = {face, block.data + 16u + object.model_offset,
        cnk, allocate, count, (int)(count * sizeof(RecvxRoomSkinVertex))};
    const int result = source__fmCnkSetTangObjectResource(&work, node, error, error_size);
    if (result) return result;
    RecvxRoomFaceBuffers *buffer = &face->tongue_model->vertices;
    const uintptr_t a = (uintptr_t)buffer->source, b = (uintptr_t)buffer->destination;
    if ((a < b ? b-a : a-b) < (size_t)work.bytes)
        return fail(error, error_size, "MASK tongue buffers overlap; prefix retained", RECVX_ROOM_BAD_ARGUMENT);
    if (!skin || !skin_source || skin_count > INT_MAX / sizeof(*skin_source))
        return fail(error, error_size, "MASK tongue SKIN source missing; prefix retained", RECVX_ROOM_BAD_MODEL);
    const uintptr_t input = (uintptr_t)skin_source;
    const size_t input_bytes = (size_t)skin_count * sizeof(*skin_source);
    const size_t tongue_bytes = (size_t)count * sizeof(*skin_source);
    const uintptr_t outputs[2] = {(uintptr_t)buffer->source,
        (uintptr_t)buffer->destination};
    for (unsigned i = 0; i < 2u; ++i)
        if (input <= outputs[i] ? outputs[i] - input < input_bytes : input - outputs[i] < tongue_bytes)
            return fail(error, error_size, "MASK tongue/SKIN source overlap; prefix retained", RECVX_ROOM_BAD_ARGUMENT);
    /* Original128-bit copy remains excluded. Decode immutable disk CNK once
     * into the typed source, then clone; successful semantics unchanged. */
    const int fill = recvx_room_face_tongue_node_source(&block, face, node,
        (RecvxRoomSkinVertex *)buffer->source, count, &count, error, error_size);
    if (fill) return fill;
    const int skin_result = mask_tongue_skin_source(&block, face, &cnk, skin, skin_source,
        skin_count, count, error, error_size);
    if (skin_result) return skin_result;
    memcpy(buffer->destination, buffer->source, (size_t)work.bytes);
    return RECVX_ROOM_OK;
}

/* Explicit scratch stack for the original eye traversal. All persistent
 * pose/scale/output fields belong to the same current face owner. */
typedef struct RecvxMaskEyeMatrixContext {
    const RecvxRoomObjectPose *nodes;
    const float (*scales)[3];
    uint32_t count, visits, depth;
    float current[16], matrices[257][16];
    float *output;
    int found;
} RecvxMaskEyeMatrixContext;

static int mask_eye_push(RecvxMaskEyeMatrixContext *work)
{
    if (work->depth >= 257u) return RECVX_ROOM_BAD_MODEL;
    memcpy(work->matrices[work->depth++], work->current, sizeof(work->current));
    return RECVX_ROOM_OK;
}

static int mask_eye_pop(RecvxMaskEyeMatrixContext *work)
{
    if (!work->depth) return RECVX_ROOM_BAD_MODEL;
    memcpy(work->current, work->matrices[--work->depth], sizeof(work->current));
    return RECVX_ROOM_OK;
}

static int mask_eye_translate(RecvxMaskEyeMatrixContext *work, uint32_t node)
{
    const float *position = work->nodes[node].position;
    return mask_jaw_translate(work->current, position[0], position[1], position[2]);
}

static void mask_eye_rotate(RecvxMaskEyeMatrixContext *work, uint32_t node)
{
    const int32_t *angles = work->nodes[node].angles;
    /* Pinned njRotateXYZ calls Z -> Y -> X. */
    camera_rotate(work->current, 0, 1, angles[2]);
    camera_rotate(work->current, 2, 0, angles[1]);
    camera_rotate(work->current, 1, 2, angles[0]);
}

static int mask_eye_scale(RecvxMaskEyeMatrixContext *work, uint32_t node)
{
    for (unsigned axis = 0; axis < 3u; ++axis) {
        const float scale = work->scales[node][axis];
        if (!isfinite(scale)) return RECVX_ROOM_BAD_MODEL;
        for (unsigned j = 0; j < 3u; ++j) work->current[axis * 4u + j] *= scale;
    }
    for (unsigned i = 0; i < 16u; ++i)
        if (!isfinite(work->current[i])) return RECVX_ROOM_BAD_MODEL;
    return RECVX_ROOM_OK;
}

/* Read-only pointer view for original tree traversal; all gameplay pose,
 * topology and resource identities remain in the checked indexed arrays. */
typedef struct RecvxMaskSearchObject {
    const unsigned char *model;
    struct RecvxMaskSearchObject *child, *sibling;
    uint32_t index;
} RecvxMaskSearchObject;
typedef struct RecvxMaskSearchContext {
    RecvxMaskSearchObject *tangorg, *toothsrc, *eyesrc[9];
} RecvxMaskSearchContext;
typedef struct RecvxMaskCopyContext {
    RecvxRoomFaceHierarchy *output;
    const RecvxRoomObjectPose *nodes;
    const float (*scales)[3];
    const uint32_t *source, *models, *flags;
    RecvxRoomFaceModel *const *node_models;
    uint32_t *remap;
    unsigned char visited[256];
    uint32_t copied;
    RecvxRoomMaskAllocator allocate;
    RecvxRoomObjectPose *destination_pose;
    RecvxRoomObjectWork *destination_work;
} RecvxMaskCopyContext;

static int mask_context_publish_pose(RecvxMaskCopyContext *copy, char *error, size_t error_size)
{
    /* Detached structural callers keep embedded storage. Production publishes
     * the actual first allocation before attempting O_WORK, as the source does. */
    copy->destination_pose = copy->allocate ?
        (copy->output->owned_pose = (RecvxRoomObjectPose *)copy->allocate(
            (int)(copy->output->count * sizeof(RecvxRoomObjectPose)), 64)) : copy->output->pose;
    return copy->destination_pose ? RECVX_ROOM_OK :
        fail(error, error_size, "MASK object allocation failed; prefix retained", RECVX_ROOM_REQUIRED);
}

static int mask_context_publish_work(RecvxMaskCopyContext *copy, char *error, size_t error_size)
{
    copy->destination_work = copy->allocate ?
        (copy->output->owned_work = (RecvxRoomObjectWork *)copy->allocate(
            (int)(copy->output->count * sizeof(RecvxRoomObjectWork)), 64)) : copy->output->work;
    return copy->destination_work ? RECVX_ROOM_OK :
        fail(error, error_size, "MASK O_WORK allocation failed; object prefix retained", RECVX_ROOM_REQUIRED);
}

static int mask_context_search_view(const RecvxRoomObjectPose *nodes, const uint32_t *models,
    uint32_t count, const RecvxMldBlockView *block, RecvxMaskSearchObject *view)
{
    if (!count || count > 256u) return 0;
    for (uint32_t i = 0; i < count; ++i) {
        if ((nodes[i].child != UINT32_MAX && nodes[i].child >= count) ||
            (nodes[i].sibling != UINT32_MAX && nodes[i].sibling >= count) ||
            (models[i] != UINT32_MAX && models[i] >= block->size)) return 0;
        view[i].model = models[i] == UINT32_MAX ? NULL : block->data + models[i];
        view[i].child = nodes[i].child == UINT32_MAX ? NULL : &view[nodes[i].child];
        view[i].sibling = nodes[i].sibling == UINT32_MAX ? NULL : &view[nodes[i].sibling];
        view[i].index = i;
    }
    return 1;
}

static int mask_context_copy_visit(RecvxMaskCopyContext *copy, uint32_t node, uint32_t ordinal,
    char *error, size_t error_size)
{
    if (node >= copy->output->count || ordinal >= copy->output->count ||
        ordinal != copy->copied || copy->visited[node])
        return fail(error, error_size, "MASK context copy cyclic/capacity; prefix retained", RECVX_ROOM_BAD_MODEL);
    copy->visited[node] = 1;
    copy->remap[node] = ordinal;
    copy->destination_pose[ordinal] = copy->nodes[node];
    memcpy(copy->output->scales[ordinal], copy->scales[node], sizeof(copy->scales[node]));
    copy->output->source_nodes[ordinal] = copy->source[node];
    copy->output->model_offsets[ordinal] = copy->models[node];
    copy->output->node_models[ordinal] = copy->node_models[node];
    copy->output->eval_flags[ordinal] = copy->flags[node];
    if (ordinal < 6u || ordinal > 14u) ++copy->output->body_channels;
    ++copy->copied;
    return RECVX_ROOM_OK;
}

typedef struct RecvxMaskPartContext {
    RecvxRoomFaceHierarchy *output;
    uint32_t added;
    char *error;
    size_t error_size;
} RecvxMaskPartContext;

static int mask_context_clone_part(RecvxMaskPartContext *fm, uint32_t node)
{
    RecvxRoomFaceHierarchy *face = fm->output;
    if (node >= face->count || face->count >= 256u)
        return fail(fm->error, fm->error_size, "MASK part clone capacity; prefix retained", RECVX_ROOM_BAD_MODEL);
    fm->added = face->count++;
    RECVX_ROOM_FACE_POSE(face)[fm->added] = RECVX_ROOM_FACE_POSE(face)[node];
    memcpy(face->scales[fm->added], face->scales[node], sizeof(face->scales[node]));
    face->source_nodes[fm->added] = face->source_nodes[node];
    face->model_offsets[fm->added] = face->model_offsets[node];
    face->node_models[fm->added] = face->node_models[node];
    face->eval_flags[fm->added] = face->eval_flags[node];
    return RECVX_ROOM_OK;
}

/* Invocation-local view; persistent state remains in the live exp1. */
typedef struct RecvxMaskInitPartsContext {
    RecvxRoomFaceHierarchy *face;
    const RecvxMldBlockView *block;
    uint32_t parts[12];
    unsigned char inserted[256];
    RecvxRoomFaceResourceStep prepare_part;
    void *context;
    char *error;
    size_t error_size;
} RecvxMaskInitPartsContext;

static int mask_context_find(RecvxMaskInitPartsContext *work, int id, unsigned slot, uint32_t *node);
static int mask_context_prepare_face(RecvxMaskInitPartsContext *work, uint32_t node);
static int mask_context_insert(RecvxMaskInitPartsContext *work, uint32_t node, unsigned slot);

#include "room_mask_context_walk.inc"

#include "room_mask_parts.inc"

static int mask_context_find(RecvxMaskInitPartsContext *work, int id, unsigned slot, uint32_t *node)
{
    RecvxRoomFaceHierarchy *parsed = work->face;
    RecvxMaskSearchObject search_nodes[256];
    RecvxMaskSearchContext search = {0};
    if (slot >= 12u || !node) return RECVX_ROOM_BAD_ARGUMENT;
    *node = work->parts[slot] = UINT32_MAX;
    if (!mask_context_search_view(RECVX_ROOM_FACE_POSE(parsed), parsed->model_offsets, parsed->count, work->block, search_nodes))
        return fail(work->error, work->error_size, "MASK source search view invalid", RECVX_ROOM_BAD_MODEL);
    search.toothsrc = parsed->tooth_node == UINT32_MAX ? NULL : &search_nodes[parsed->tooth_node];
    search.tangorg = parsed->tongue_node == UINT32_MAX ? NULL : &search_nodes[parsed->tongue_node];
    for (unsigned eye = 0; eye < 9u; ++eye)
        search.eyesrc[eye] = parsed->eye_nodes[eye] == UINT32_MAX ? NULL : &search_nodes[parsed->eye_nodes[eye]];
    RecvxMaskSearchObject *selected = source__fmCnkSearchObject(&search, &search_nodes[0], id);
    if (!selected) {
        if (!slot || (slot == 2u && parsed->mask.tongue_count))
            return fail(work->error, work->error_size, "MASK required face/tongue object missing", RECVX_ROOM_BAD_MODEL);
        return RECVX_ROOM_OK; /* Original optional object search returns NULL. */
    }
    const uint32_t index = selected->index;
    *node = work->parts[slot] = index;
    if (slot == 0u || (slot == 2u && parsed->mask.tongue_count)) {
        uint32_t vertex_count;
        if (!face_vertex_count(work->block, parsed->source_nodes[index], &vertex_count) ||
            (!slot && vertex_count != parsed->mask.vertex_count))
            return fail(work->error, work->error_size, "MASK face/tongue vertex format/count invalid", RECVX_ROOM_BAD_MODEL);
        if (slot == 2u) for (uint32_t j = 0; j < parsed->mask.tongue_count; ++j)
            if (u32(parsed->mask.data + parsed->mask.tongue_offset + j * 8u) >= vertex_count)
                return fail(work->error, work->error_size, "MASK tongue vertex out of range", RECVX_ROOM_BAD_OFFSET);
    }
    return RECVX_ROOM_OK;
}

static int mask_context_prepare_face(RecvxMaskInitPartsContext *work, uint32_t node)
{
    work->face->face_node = node;
    if (work->prepare_part)
        return work->prepare_part(work->context, work->face, node, RECVX_ROOM_FACE_RESOURCE, work->error, work->error_size);
    return RECVX_ROOM_OK; /* Existing detached structural API has no resource service. */
}

static int mask_context_insert(RecvxMaskInitPartsContext *work, uint32_t index, unsigned slot)
{
    RecvxRoomFaceHierarchy *parsed = work->face;
    if (slot < 1u || slot >= 12u || index >= parsed->count) return RECVX_ROOM_BAD_ARGUMENT;
    if (work->inserted[index] || index == work->parts[0] || parsed->count == 256u)
        return fail(work->error, work->error_size, "MASK duplicate part or node capacity", RECVX_ROOM_BAD_MODEL);
    if (slot == 2u && work->prepare_part) {
        const int result = work->prepare_part(work->context, parsed, index, RECVX_ROOM_TONGUE_RESOURCE, work->error, work->error_size);
        if (result) return result;
    }
    work->inserted[index] = 1;
    RecvxMaskPartContext part = {parsed, UINT32_MAX, work->error, work->error_size};
    const int part_result = slot == 1u ? source__fmCnkSetToothObject(&part, index) :
        slot == 2u ? source__fmCnkSetTangObjectInsert(&part, index) :
        source__fmCnkSetEyeballObject(&part, slot - 3u, index, 0u);
    if (part_result)
        return fail(work->error, work->error_size, "MASK part construction invalid; source prefix retained", part_result);
    return RECVX_ROOM_OK;
}

static int room_face_hierarchy_context(const RecvxMldBlockView *model, const RecvxRoomMaskView *mask,
    RecvxRoomFaceHierarchy *hierarchy, RecvxRoomMaskAllocator allocate,
    RecvxRoomFaceResourceStep prepare_part, RecvxRoomFaceContextStep before_copy, void *context,
    char *error, size_t error_size)
{
    RecvxRoomFaceHierarchy *parsed = hierarchy;
    RecvxMaskSearchObject search_nodes[256];
    uint32_t remap[256];
    RecvxMaskInitPartsContext parts_work = {0};
    uint32_t *parts = parts_work.parts;
    RecvxMldBlockView block;
    if (error && error_size) *error = 0;
    if (!hierarchy) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomObjectPose *nodes = parsed->pose; /* Construction input, before publication. */
    uint32_t *source = parsed->source_nodes, *models = parsed->model_offsets, *flags = parsed->eval_flags;
    RecvxRoomMaskControl *control = hierarchy->control;
    memset(hierarchy, 0, sizeof(*hierarchy));
    hierarchy->control = control;
    parsed->face_node = parsed->tooth_node = parsed->tongue_node = UINT32_MAX;
    for (unsigned i = 0; i < 9u; ++i) parsed->eye_nodes[i] = UINT32_MAX;
    if (!model || !mask || recvx_effect_parse_mld(model->data, model->size, &block) ||
        recvx_room_mask_parse(mask->data, mask->size, &parsed->mask, error, error_size) ||
        recvx_room_model_pose(&block, nodes, 256, error, error_size))
        return fail(error, error_size, "MASK hierarchy input invalid", RECVX_ROOM_BAD_MODEL);
    parsed->count = block.object_count;
    for (uint32_t i = 0; i < parsed->count; ++i) {
        RecvxMldObjectView object;
        if (recvx_effect_mld_object(&block, i, &object)) return RECVX_ROOM_BAD_MODEL;
        source[i] = i; models[i] = object.model_offset; flags[i] = object.eval_flags;
        const unsigned char *raw = block.data + 16u + block.object_offset + i * 52u;
        for (unsigned axis = 0; axis < 3u; ++axis) parsed->scales[i][axis] = f32(raw + 32u + axis * 4u);
    }
    parts_work.face = parsed; parts_work.block = &block;
    parts_work.prepare_part = prepare_part; parts_work.context = context;
    parts_work.error = error; parts_work.error_size = error_size;
    const int parts_result = source_fmCnkInitContextParts(&parts_work);
    if (parts_result) return parts_result;
    if (!mask_context_search_view(nodes, models, parsed->count, &block, search_nodes))
        return fail(error, error_size, "MASK clone source view invalid", RECVX_ROOM_BAD_MODEL);
    /* Original table setup follows all parts and precedes jaw/copy. The
     * parser checked every extent; keep reference IDs immutable on x64. */
    source_fmCnkInitContextTables(parsed);
    if (!mask_tables_match(parsed, &parsed->mask))
        return fail(error, error_size, "MASK source table binding invalid; prefix retained", RECVX_ROOM_BAD_OFFSET);
    /* fmCnkInitContext invokes _fmCnkSetJaw before _fmSetObjP. The
     * accepted jaw writes belong to this same construction tree and must be
     * included in the copy input, even when a later copy check refuses. */
    if (before_copy) {
        const int result = before_copy(context, parsed, error, error_size);
        if (result) return result;
        if (!parsed->jaw_initialized)
            return fail(error, error_size, "MASK jaw service incomplete before copy", RECVX_ROOM_REQUIRED);
    }
    /* Immutable copy input is derived from the one live construction owner;
     * preorder output may overwrite earlier slots without changing source visits. */
    RecvxRoomObjectPose copy_nodes[256];
    uint32_t copy_source[256], copy_models[256], copy_flags[256];
    float copy_scales[256][3];
    RecvxRoomFaceModel *copy_node_models[256];
    memcpy(copy_node_models, parsed->node_models, parsed->count * sizeof(copy_node_models[0]));
    memcpy(copy_nodes, nodes, parsed->count * sizeof(*nodes));
    memcpy(copy_source, source, parsed->count * sizeof(*source));
    memcpy(copy_models, models, parsed->count * sizeof(*models));
    memcpy(copy_flags, flags, parsed->count * sizeof(*flags));
    memcpy(copy_scales, parsed->scales, parsed->count * sizeof(parsed->scales[0]));
    RecvxMaskCopyContext copy = {0};
    copy.output = parsed; copy.nodes = copy_nodes; copy.source = copy_source;
    copy.scales = copy_scales;
    copy.node_models = copy_node_models;
    copy.models = copy_models; copy.flags = copy_flags; copy.remap = remap;
    copy.allocate = allocate;
    const int copy_result = source__fmSetObjP(&copy, &search_nodes[0], error, error_size);
    if (copy_result) return copy_result;
    if (copy.copied != parsed->count || parsed->count < 15u)
        return fail(error, error_size, "MASK hierarchy incomplete or too short for bhInitMask", RECVX_ROOM_BAD_MODEL);
    for (uint32_t i = 0; i < parsed->count; ++i) {
        if (RECVX_ROOM_FACE_POSE(parsed)[i].child != UINT32_MAX) RECVX_ROOM_FACE_POSE(parsed)[i].child = remap[RECVX_ROOM_FACE_POSE(parsed)[i].child];
        if (RECVX_ROOM_FACE_POSE(parsed)[i].sibling != UINT32_MAX) RECVX_ROOM_FACE_POSE(parsed)[i].sibling = remap[RECVX_ROOM_FACE_POSE(parsed)[i].sibling];
    }
    if (!pose_preorder(RECVX_ROOM_FACE_POSE(parsed), parsed->count)) return RECVX_ROOM_BAD_MODEL;
    parsed->face_node = remap[parts[0]];
    parsed->tooth_node = parts[1] == UINT32_MAX ? UINT32_MAX : remap[parts[1]];
    parsed->tongue_node = parts[2] == UINT32_MAX ? UINT32_MAX : remap[parts[2]];
    for (unsigned i = 0; i < 9u; ++i)
        parsed->eye_nodes[i] = parts[i + 3u] == UINT32_MAX ? UINT32_MAX : remap[parts[i + 3u]];
    return RECVX_ROOM_OK;
}

int recvx_room_face_hierarchy_ordered(const RecvxMldBlockView *model, const RecvxRoomMaskView *mask,
    RecvxRoomFaceHierarchy *hierarchy, RecvxRoomMaskAllocator allocate,
    RecvxRoomFaceResourceStep prepare_part, RecvxRoomFaceContextStep before_copy, void *context,
    char *error, size_t error_size)
{
    if (hierarchy && (hierarchy->owned_pose || hierarchy->owned_work))
        return fail(error, error_size, "MASK object/work prefix already published; replay refused", RECVX_ROOM_REQUIRED);
    if (!allocate || !prepare_part || !before_copy)
        return fail(error, error_size, "MASK production resource/jaw services required", RECVX_ROOM_REQUIRED);
    return room_face_hierarchy_context(model, mask, hierarchy, allocate, prepare_part, before_copy, context, error, error_size);
}

/* Independent structural entry keeps its existing explicit later-jaw contract. */
int recvx_room_face_hierarchy_in_place(const RecvxMldBlockView *model, const RecvxRoomMaskView *mask,
    RecvxRoomFaceHierarchy *hierarchy, char *error, size_t error_size)
{
    return room_face_hierarchy_context(model, mask, hierarchy, NULL, NULL, NULL, NULL, error, error_size);
}


/* Independent API retains its previous cleared-on-refusal output contract.
 * Production uses the actual room work so accepted prefixes remain visible. */
int recvx_room_face_hierarchy(const RecvxMldBlockView *model, const RecvxRoomMaskView *mask,
    RecvxRoomFaceHierarchy *hierarchy, char *error, size_t error_size)
{
    RecvxRoomFaceHierarchy staged = {0};
    if (!hierarchy) return RECVX_ROOM_BAD_ARGUMENT;
    memset(hierarchy, 0, sizeof(*hierarchy));
    const int result = recvx_room_face_hierarchy_in_place(model, mask, &staged, error, error_size);
    if (result) return result;
    /* Historical detached API supplies animation-mask defaults. Production
     * receives the original bhInitMask writes only after context/mode. */
    for (unsigned i = 6; i <= 14u; ++i) staged.work[i].flags = 4u;
    *hierarchy = staged;
    return RECVX_ROOM_OK;
}


#include "room_mask_absent.inc"
/* Resolve a bounded borrowed RDT section before forming any host pointer.
 * Called at source datp assignment, after the MASK frame write. */
static int room_mask_request_data(const RecvxRoomRuntimeView *room, uint32_t offset,
    const unsigned char **data, size_t *remaining)
{
    *data = NULL;
    *remaining = 0;
    if (room->motion.streams_pending) return 1;
    if (!offset) return 0;
    if (!room->resource || !room->resource->data) return 1;
    size_t end = room->resource->size;
    const uint32_t sections[] = {room->event_offset, room->texture_offset,
        room->motion.msp_offset, room->motion.lsp_offset, room->motion.room_offset};
    for (unsigned i = 0; i < sizeof(sections)/sizeof(sections[0]); ++i)
        if (sections[i] > offset && sections[i] < end) end = sections[i];
    if (offset > end) return 2;
    *data = room->resource->data + offset;
    *remaining = end - offset;
    return 0;
}

#include "room_mask_request.inc"
/* Native x64 layouts are work objects, not PS2 serialization layouts.
 * These expectations become compiler-checked on the next authorized build. */
_Static_assert(sizeof(void *) != 8 || sizeof(RecvxRoomMaskControl) == 2336, "native x64 exp0 work");
_Static_assert(sizeof(void *) != 8 || sizeof(RecvxRoomFaceHierarchy) == 39168, "native x64 exp1 work");
_Static_assert(sizeof(void *) != 8 || sizeof(RecvxRoomLipWork) == 40, "native x64 exp2 work");
_Static_assert(sizeof(RecvxRoomMaskControl) <= INT_MAX, "exp0 allocator size");
_Static_assert(sizeof(RecvxRoomFaceHierarchy) <= INT_MAX, "exp1 allocator size");
_Static_assert(sizeof(void *) != 8 || sizeof(RecvxRoomFaceModel) == 64, "native CNK model work");
_Static_assert(sizeof(RecvxRoomFaceModel) <= INT_MAX, "native CNK model allocator size");
_Static_assert(sizeof(RecvxRoomLipWork) <= INT_MAX, "exp2 allocator size");
#include "room_mask_init_state.inc"

/* Publish each accepted allocation immediately, before testing MASK presence.
 * Prepared geometry is a derived view and is not exposed by this prefix. */
int recvx_room_allocate_mask_work(RecvxRoomRuntimeView *room, uint32_t record,
    RecvxRoomMaskAllocator allocate, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || !allocate || record >= room->enemy_count ||
        room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_slot[record] >= room->enemy_pool_count)
        return fail(error, error_size, "MASK allocation record/pool invalid", RECVX_ROOM_BAD_ARGUMENT);
    const uint32_t slot = room->enemy_pool_slot[record];
    RecvxRoomEnemyContainer *enemy = &room->enemy_models[record];
    if (room->enemies[record].id <= 90u || !enemy->model_count ||
        enemy->model_count > RECVX_ROOM_ENEMY_MAX_MODELS || room->actor_state[slot].pool_slot != slot)
        return fail(error, error_size, "MASK allocation actor identity invalid", RECVX_ROOM_BAD_ARGUMENT);
    RecvxRoomEnemyModel *model = &enemy->models[0];
    if (model->mask_absent_initialized || model->mask_control || model->mask_workspace || model->face_hierarchy ||
        room->actor_state[slot].mask_context)
        return fail(error, error_size, "MASK allocation prefix already published; replay refused", RECVX_ROOM_REQUIRED);
    if (source_bhInitMaskAllocate(model, allocate)) {
        fprintf(stderr, "Native boundary failure: boundary=room.mask-init.allocation caller=bhInitMask generation=%llu record=%u pool=%u id=%u exp0=%u exp1=%u exp2=%u partial_writes=retained\n",
            (unsigned long long)room->actor_graph_generation, record, slot,
            (unsigned)room->enemies[record].id, model->mask_control ? 1u : 0u,
            model->mask_workspace ? 1u : 0u,
            model->mask_control && model->mask_control->lip ? 1u : 0u);
        return fail(error, error_size, "MASK allocation failed; accepted prefix retained", RECVX_ROOM_REQUIRED);
    }
    model->mask_workspace->control = model->mask_control;
    return RECVX_ROOM_OK;
}

/* Source list/request writes precede every context operation. A later parse,
 * jaw or buffer refusal retains exp0 and cannot repeat this prefix. */
int recvx_room_begin_mask_context(RecvxRoomRuntimeView *room, uint32_t record,
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        record >= room->enemy_count || room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_slot[record] >= room->enemy_pool_count)
        return fail(error, error_size, "MASK context prefix record/pool invalid", RECVX_ROOM_BAD_ARGUMENT);
    const uint32_t slot = room->enemy_pool_slot[record];
    RecvxRoomEnemyContainer *enemy = &room->enemy_models[record];
    if (room->enemies[record].id <= 90u || !enemy->mask_count || !enemy->model_count ||
        enemy->model_count > RECVX_ROOM_ENEMY_MAX_MODELS || room->actor_state[slot].pool_slot != slot)
        return fail(error, error_size, "MASK context prefix identity invalid", RECVX_ROOM_BAD_ARGUMENT);
    RecvxRoomEnemyModel *model = &enemy->models[0];
    if (!model->mask_control || !model->mask_workspace || !model->mask_control->lip ||
        model->mask_workspace->control != model->mask_control || model->face_hierarchy ||
        model->mask_absent_initialized || room->actor_state[slot].mask_context ||
        model->mask_control->initialized || model->mask_control->init_prefix_accepted)
        return fail(error, error_size, "MASK context prefix owner missing or replay refused", RECVX_ROOM_REQUIRED);
    source_bhInitMaskListPrefix(model->mask_control);
    model->mask_control->init_prefix_accepted = 1;
    return RECVX_ROOM_OK;
}

/* Source absent-data writes use original model nodes; allocated exp1 is not
 * an initialized face context and must not become the active geometry view. */
int recvx_room_initialize_mask_absent(RecvxRoomRuntimeView *room, uint32_t record,
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        record >= room->enemy_count || room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_slot[record] >= room->enemy_pool_count)
        return fail(error, error_size, "MASK absent record/pool invalid", RECVX_ROOM_BAD_ARGUMENT);
    RecvxRoomEnemyContainer *enemy = &room->enemy_models[record];
    const uint32_t slot = room->enemy_pool_slot[record];
    if (room->enemies[record].id <= 90u || enemy->mask_count || !enemy->model_count ||
        enemy->model_count > RECVX_ROOM_ENEMY_MAX_MODELS || room->actor_state[slot].pool_slot != slot)
        return fail(error, error_size, "MASK absent model identity invalid", RECVX_ROOM_BAD_ARGUMENT);
    RecvxRoomEnemyModel *model = &enemy->models[0];
    if (!model->object_work || model->object_count < 11u ||
        model->face_hierarchy || !model->mask_workspace || !model->mask_control ||
        !model->mask_control->lip || model->mask_workspace->control != model->mask_control ||
        model->mask_absent_initialized || model->mask_control->initialized || room->actor_state[slot].mask_context)
        return fail(error, error_size, "MASK absent original nodes6..10 required", RECVX_ROOM_REQUIRED);
    source_bhInitMaskAbsent(&room->enemy_state[slot], model);
    model->mask_absent_initialized = 1;
    return RECVX_ROOM_OK;
}

int recvx_room_initialize_mask(RecvxRoomRuntimeView *room, uint32_t enemy_index,
                                char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || !room->resource || !room->resource->data ||
        room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES || enemy_index >= room->enemy_count ||
        room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_slot[enemy_index] >= room->enemy_pool_count)
        return fail(error, error_size, "MASK enemy binding invalid", RECVX_ROOM_BAD_ARGUMENT);
    RecvxRoomEnemyContainer *enemy = &room->enemy_models[enemy_index];
    if (room->enemies[enemy_index].id <= 90u || !enemy->model_count ||
        enemy->model_count > RECVX_ROOM_ENEMY_MAX_MODELS || !enemy->mask_count)
        return fail(error, error_size, "present MASK initialization required", RECVX_ROOM_BAD_ARGUMENT);
    RecvxRoomEnemyModel *model = &enemy->models[0];
    RecvxRoomFaceHierarchy *face = model->face_hierarchy;
    if (!face || model->mask_absent_initialized || !model->mask_control || face->control != model->mask_control ||
        !model->mask_control->lip || !model->mask_control->init_prefix_accepted || !face->jaw_initialized ||
        face->count < 15u || face->count > 256u || !face->face_model || face->face_node >= face->count ||
        face->node_models[face->face_node] != face->face_model ||
        face->face_model->source_record != face->face_model_source ||
        face->buffers != &face->face_model->vertices ||
        (face->tongue_node != UINT32_MAX && (face->tongue_node >= face->count ||
            !face->tongue_model || face->node_models[face->tongue_node] != face->tongue_model ||
            face->tongue_buffers != &face->tongue_model->vertices ||
            face->tongue_model->source_record != face->tongue_model_source)) ||
        !face->buffers || face->buffers->mode != 1 || !face->buffers->source ||
        !face->buffers->destination || face->buffers->count != face->mask.vertex_count ||
        face->count < 15 || face->count > 256 || !pose_preorder(RECVX_ROOM_FACE_POSE(face), face->count))
        return fail(error, error_size, "MASK context incomplete/already initialized", RECVX_ROOM_BAD_ARGUMENT);
    RecvxRoomMaskView checked;
    if (recvx_room_mask_parse(face->mask.data, face->mask.size, &checked, error, error_size))
        return RECVX_ROOM_BAD_MODEL;
    if (!mask_tables_match(face, &checked) || face->mask.face_count != checked.face_count ||
        face->mask.parameters_offset != checked.parameters_offset ||
        face->mask.connections_offset != checked.connections_offset)
        return fail(error, error_size, "MASK prepared context view invalid", RECVX_ROOM_BAD_MODEL);
    /* Publish one persistent work owner before source writes and LIP lookup.
     * initialized remains false on refusal; the retained prefix cannot replay. */
    const uint32_t slot = room->enemy_pool_slot[enemy_index];
    if (room->actor_state[slot].pool_slot != slot || room->actor_state[slot].mask_context ||
        face->control->initialized)
        return fail(error, error_size, "MASK owner already published or stale", RECVX_ROOM_BAD_ARGUMENT);
    room->actor_state[slot].mask_context = face;
    face->control->actor_id = room->enemies[enemy_index].id;
    /* fm->face/fnum belong to the already prepared host context. */
    face->control->active_expression = face->mask_face;
    face->control->active_expression_size = (size_t)checked.face_count * 164u;
    face->control->active_expression_count = checked.face_count;
    const int state_result = source_bhInitMaskState(face, room);
    if (state_result < 0) {
        fprintf(stderr, "Native boundary failure: boundary=room.mask-init.state caller=bhInitMask generation=%llu record=%u pool=%u id=%u source_size=%zu result=%d mode=%u flags=0x%x lip_bytes=%zu initialized=%u partial_writes=retained\n",
            (unsigned long long)room->actor_graph_generation, enemy_index, slot,
            (unsigned)face->control->actor_id, room->resource->size, state_result,
            face->control->mode, face->control->flags, face->control->lip_size,
            (unsigned)face->control->initialized);
        return fail(error, error_size, "MASK initial state/LIP section invalid; prefix retained", RECVX_ROOM_BAD_OFFSET);
    }
    face->control->initialized = 1;
    enemy->displayed_face.valid = 0;
    model->mask_nodes = (RecvxRoomNodeFlags){face->count, face->eval_flags};
    room->enemy_state[room->enemy_pool_slot[enemy_index]].active_nodes = &model->mask_nodes;
    return RECVX_ROOM_OK;
}

int recvx_room_set_mask(RecvxRoomRuntimeView *room, uint32_t slot,
                         uint8_t number, uint32_t frame, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || slot >= room->enemy_pool_count || slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES)
        return fail(error, error_size, "MASK actor slot invalid", 2);
    RecvxRoomFaceHierarchy *face = room->actor_state[slot].mask_context;
    if (!face || !face->control || !face->control->lip || !face->control->initialized)
        return fail(error, error_size, "MASK actor context required", 1);
    const int result = source_bhSetMask(face->control, room, number, frame);
    if (result == -1)
        return fail(error, error_size, "MASK room resource required", 1);
    if (result == -2)
        return fail(error, error_size, "MSP header/payload crosses section", 2);
    return 0;
}

int recvx_room_set_lip(RecvxRoomRuntimeView *room, uint32_t enemy_index,
                       uint8_t number, uint8_t base, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES || enemy_index >= room->enemy_count ||
        enemy_index >= RECVX_ROOM_RUNTIME_MAX_ENEMIES)
        return fail(error, error_size, "LSP enemy index invalid", RECVX_ROOM_BAD_ARGUMENT);
    const uint32_t slot = room->enemy_pool_slot[enemy_index];
    if (slot >= room->enemy_pool_count || slot >= RECVX_ROOM_RUNTIME_MAX_ENEMIES)
        return fail(error, error_size, "LSP enemy slot invalid", RECVX_ROOM_BAD_ARGUMENT);
    RecvxRoomFaceHierarchy *face = room->actor_state[slot].mask_context;
    if (room->actor_state[slot].pool_slot != slot || !face || !face->control ||
        !face->control->lip || !face->control->initialized)
        return fail(error, error_size, "LSP MASK context required", RECVX_ROOM_REQUIRED);
    /* bhLipSet writes exp0[4] before entering bhSetLip. */
    face->control->lip_base = base;
    const int result = source_bhSetLip(face->control, room, number);
    if (result == -1)
        return fail(error, error_size, "LSP room resource required", RECVX_ROOM_REQUIRED);
    if (result == -2)
        return fail(error, error_size, "LSP header/payload crosses section", RECVX_ROOM_BAD_MODEL);
    return RECVX_ROOM_OK;
}

/* fmSetLipSyncParam uses byte pairs and advances by two source counts per
 * MASK call. Selected streams and an already running stream are independent. */
static int face_lip_tick(RecvxRoomMaskControl *control,
                         char *error, size_t error_size)
{
    if (!control->lip->lip_active || control->lip->lip_cursor >= control->lip->lip_active_size)
        return fail(error, error_size, "LIP stream missing/truncated", 2);
    if (control->lip->lip_count >= control->lip->lip_time) {
        control->lip->lip_count -= control->lip->lip_time;
        const unsigned char *p = control->lip->lip_active+control->lip->lip_cursor;
        if (*p == 255) { control->lip->lip_current = 0; control->lip->lip_flags = 0; }
        else {
            if (!range_ok(control->lip->lip_cursor, 3, control->lip->lip_active_size) || !p[1])
                return fail(error, error_size, "LIP pair/lookahead/duration invalid", 2);
            control->lip->lip_current = p[0]; control->lip->lip_time = p[1];
            control->lip->lip_next = p[2] == 255 ? 0 : p[2];
            control->lip->lip_cursor += 2;
        }
    }
    const uint64_t first_index = (uint64_t)control->lip_base*6+control->lip->lip_current;
    const uint64_t next_index = (uint64_t)control->lip_base*6+control->lip->lip_next;
    const int64_t remaining = (int64_t)control->lip->lip_time-control->lip->lip_count;
    const int interpolate = control->lip->lip_flags && remaining < 10;
    if (control->lip_face != control->original_face || first_index >= control->original_face_count ||
        (interpolate && next_index >= control->original_face_count))
        return fail(error, error_size, "LIP parameter binding/index invalid", 2);
    const unsigned char *first = control->lip_face+(size_t)first_index*164;
    const unsigned char *second = interpolate ? control->lip_face+(size_t)next_index*164 : first;
    float rate = 0, level = 1;
    if (interpolate) {
        if (!control->lip->lip_time) return fail(error, error_size, "LIP zero duration", 2);
        rate = control->lip->lip_time < 10 ? (float)control->lip->lip_count/control->lip->lip_time : (10-remaining)/10.0f;
        level = control->lip->lip_time < 10 ? control->lip->lip_time/10.0f : 1;
        switch ((int16_t)u16(first+162)) {
        case 1: rate *= rate; break;
        case 2: rate = sqrtf(rate); break;
        case 3: rate = 0.5f-0.5f*cosf((int)(32768.0f*rate)*0.00009587379924f); break;
        case 4: rate = 0; break;
        default: break;
        }
    }
    for (unsigned j = 0; j < 40; ++j) {
        if (j < 32 && !(0x3fff000u & (1u << j))) continue;
        if (j >= 34 && j <= 36) continue; /* Eyes retain ordinary MSP sampling. */
        const float a = mask_parameter_value(first, j, 1);
        const float b = mask_parameter_value(second, j, 1);
        const float value = level*(a+rate*(b-a));
        if (!isfinite(a) || !isfinite(b) || !isfinite(value))
            return fail(error, error_size, "LIP parameter nonfinite", 2);
        control->parameters[j] = value;
    }
    if (control->lip->lip_flags) {
        if (control->lip->lip_count > UINT32_MAX-2) return fail(error, error_size, "LIP count overflow", 2);
        control->lip->lip_count += 2;
    } /* bhControlMask clears its enable bit after this service returns. */
    return 0;
}

/* Source MASK control borrows the live face work. Each checked service keeps
 * accepted caller writes; geometry deformation retains its existing atomic API. */
typedef struct RecvxMaskFaceBorrow {
    const unsigned char *data;
    size_t size;
    uint32_t count;
} RecvxMaskFaceBorrow;

static int mask_control_invalid(char *error, size_t error_size, const char *reason)
{
    return fail(error, error_size, reason, 2);
}

static uint32_t mask_control_flags(const RecvxRoomMaskControl *control)
{
    return control->flags;
}

static RecvxMaskFaceBorrow mask_control_face_borrow(const RecvxRoomMaskControl *control)
{
    return (RecvxMaskFaceBorrow){control->active_expression,
        control->active_expression_size, control->active_expression_count};
}

static void mask_control_face_restore(RecvxRoomMaskControl *control, RecvxMaskFaceBorrow saved)
{
    control->active_expression = saved.data;
    control->active_expression_size = saved.size;
    control->active_expression_count = saved.count;
}

static RecvxMaskFaceBorrow mask_control_current_face(const RecvxRoomMaskControl *control)
{
    if (control->active_expression) return mask_control_face_borrow(control);
    return (RecvxMaskFaceBorrow){control->original_face,
        (size_t)control->original_face_count * 164u, control->original_face_count};
}

static int mask_control_last_frame(const RecvxRoomMaskControl *control, int32_t *frame,
    char *error, size_t error_size)
{
    const RecvxMaskFaceBorrow current = mask_control_current_face(control);
    if (!current.data || !current.count || current.count > current.size / 164u)
        return mask_control_invalid(error, error_size, "MASK last-frame extent invalid");
    *frame = (int16_t)u16(current.data + (size_t)(current.count - 1u) * 164u + 160u);
    return RECVX_ROOM_OK;
}

static int mask_control_sample(const RecvxRoomFaceHierarchy *face, RecvxRoomMaskControl *control,
    char *error, size_t error_size)
{
    RecvxRoomMaskView checked;
    if (recvx_room_mask_parse(face->mask.data, face->mask.size, &checked, error, error_size)) return 2;
    if (!mask_tables_match(face, &checked) || control->original_face != face->mask_face ||
        control->original_face_count != checked.face_count)
        return fail(error, error_size, "bhControlMask external expression binding", 1);
    const RecvxMaskFaceBorrow current = mask_control_current_face(control);
    RecvxMaskSampleContext work = {current.data, current.count,
        control->parameters, &control->parameter_frame, &control->parameter_flag,
        current.data == control->original_face};
    const int result = face_sample_parameters(&work, current.size,
        (float)control->frame, error, error_size);
    if (result) return 2;
    return RECVX_ROOM_OK;
}

static int mask_control_deform(RecvxRoomFaceHierarchy *face, const RecvxRoomMaskControl *control,
    char *error, size_t error_size)
{
    if (face->count < 15u || face->count > 256u || face->tooth_node >= face->count ||
        face->tongue_node >= face->count || face->eye_nodes[0] >= face->count ||
        face->eye_nodes[1] >= face->count)
        return mask_control_invalid(error, error_size, "MASK active face nodes missing");
    RecvxRoomFaceParameters parameters;
    memcpy(parameters.values, control->parameters, sizeof(parameters.values));
    parameters.frame = control->parameter_frame;
    parameters.flag = control->parameter_flag;
    const int result = recvx_room_face_deform(face, &parameters, error, error_size);
    if (result) return result;
    for (unsigned eye = 0; eye < 2u; ++eye)
        for (unsigned axis = 0; axis < 2u; ++axis)
            if (RECVX_ROOM_FACE_POSE(face)[face->eye_nodes[eye]].angles[axis] == INT32_MIN)
                return mask_control_invalid(error, error_size, "MASK eye angle negation overflow");
    return RECVX_ROOM_OK;
}

#include "room_mask_continuous.inc"

int recvx_room_control_mask(RecvxRoomEnemyModel *model, uint32_t *entity_flags2,
                             uint32_t game_flags, int last_loop,
                             char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!model || !entity_flags2 || (last_loop != 0 && last_loop != 1))
        return fail(error, error_size, "MASK control arguments invalid", 2);
    RecvxRoomFaceHierarchy *face = model->face_hierarchy;
    if (!face) {
        /* Only a source-accepted absent initialization may execute the original
         * no-MASK branch. Never infer completion from zeroed allocation bytes. */
        if (!model->mask_absent_initialized || !model->mask_workspace ||
            !model->mask_control || !model->mask_control->lip)
            return fail(error, error_size, "MASK absent initialization required", 1);
        face = model->mask_workspace;
        if (face->control != model->mask_control || face->mask.data ||
            model->mask_control->initialized)
            return fail(error, error_size, "MASK absent owner binding invalid", 2);
    } else if (model->mask_absent_initialized || !model->mask_control ||
        model->mask_control != face->control || !model->mask_control->lip ||
        !model->mask_control->initialized) {
        return fail(error, error_size, "MASK control binding invalid", 2);
    }
    return source_bhControlMask(face, model->mask_control,
        entity_flags2, game_flags, last_loop, error, error_size);
}

int recvx_room_control_mask_display(RecvxRoomEnemyModel *model, uint32_t *entity_flags2,
    uint32_t game_flags, int last_loop, RecvxRoomDisplayedFace *displayed,
    char *error, size_t error_size)
{
    /* bhControlMask case 0 only changes mode. Case 1 tests the final
     * entity flags after MSP/LIP processing, not the flags at entry. */
    const RecvxRoomMaskControl *control = model ? model->mask_control : NULL;
    const int active = control && model->face_hierarchy && control->mode == 1u;
    const int result = recvx_room_control_mask(model, entity_flags2, game_flags,
        last_loop, error, error_size);
    if (!result && active && last_loop && !(*entity_flags2 & 0x80u) && displayed) {
        memcpy(displayed->parameters.values, control->parameters, sizeof(control->parameters));
        displayed->parameters.frame = control->parameter_frame;
        displayed->parameters.flag = control->parameter_flag;
        displayed->valid = 1;
    }
    return result;
}

/* Host projection of the first source-complete bhControlEnemy path.  The
 * source routine mutates BH_PWORK, O_WORK and (for MASK actors) the face
 * buffers in one call.  Keep a complete per-actor transaction here so a
 * malformed motion/model/deformation input cannot publish a half-updated
 * actor.  This deliberately covers the observed subpl actors (91..99);
 * other jump-table handlers remain an explicit required boundary. */
typedef struct RecvxRoomEnemyControlCommit {
    uint32_t record, slot, pose_count;
    uint8_t face, valid;
    RecvxRoomActorState actor;
    RecvxRoomEntityState entity;
    RecvxRoomObjectPose pose[256];
    RecvxRoomObjectWork work[256];
    RecvxRoomMaskControl mask_control;
    RecvxRoomDisplayedFace displayed_face;
    RecvxRoomLipWork lip_work;
    RecvxRoomSkinVertex *skin_bind;
    RecvxRoomSkinVertex *face_vertices;
    RecvxRoomSkinVertex *tongue_vertices;
    RecvxRoomSkinVertex *skinned_vertices;
    size_t face_vertex_bytes, tongue_vertex_bytes, skinned_vertex_bytes;
} RecvxRoomEnemyControlCommit;

static void recvx_room_enemy_commit_discard(RecvxRoomEnemyControlCommit *commit)
{
    if (!commit) return;
    free(commit->face_vertices);
    free(commit->tongue_vertices);
    free(commit->skinned_vertices);
    free(commit->skin_bind);
    memset(commit, 0, sizeof(*commit));
}

static RecvxRoomEnemyModel *recvx_room_parent_model(RecvxRoomRuntimeView *room, uint32_t slot)
{
    if (!room || slot >= room->enemy_pool_count) return NULL;
    for (uint32_t record = 0; record < room->enemy_count; ++record) {
        if (room->enemy_pool_slot[record] != slot || !room->enemy_models[record].model_count)
            continue;
        const uint32_t number = room->actor_state[slot].model_number;
        if (number >= room->enemy_models[record].model_count) return NULL;
        return &room->enemy_models[record].models[number];
    }
    return NULL;
}

static RecvxRoomObjectWork *recvx_room_parent_work(RecvxRoomRuntimeView *room,
                                                    uint32_t slot, uint32_t *count)
{
    if (!count) return NULL;
    RecvxRoomEnemyModel *model = recvx_room_parent_model(room, slot);
    if (!model) return NULL;
    if (model->face_hierarchy) {
        *count = model->face_hierarchy->count;
        return RECVX_ROOM_FACE_WORK(model->face_hierarchy);
    }
    if (!model->object_work || !model->object_count) return NULL;
    *count = model->object_count;
    return model->object_work;
}

static RecvxRoomEnemyControlCommit *recvx_room_find_enemy_commit(
    RecvxRoomEnemyControlCommit *commits, uint32_t count, uint32_t slot)
{
    for (uint32_t i = 0; i < count; ++i)
        if (commits[i].valid && commits[i].slot == slot) return &commits[i];
    return NULL;
}

static int recvx_room_stage_enemy(RecvxRoomRuntimeView *room,
                                  RecvxRoomEnemyControlCommit *commits,
                                  uint32_t commit_count, uint32_t record,
                                  uint32_t special_flags, uint32_t game_flags,
                                  int last_loop, char *error, size_t error_size)
{
    RecvxRoomEnemyControlCommit *commit = &commits[record];
    RecvxRoomEnemyContainer *container;
    RecvxRoomEnemyModel *model;
    RecvxRoomFaceHierarchy face_stage = {0};
    RecvxRoomFaceModel face_model_stage = {0}, tongue_model_stage = {0};
    RecvxRoomMaskControl control_stage = {0};
    RecvxRoomLipWork lip_stage = {0};
    RecvxRoomFaceBuffers face_buffers = {0}, tongue_buffers = {0};
    RecvxRoomEnemyModel model_stage;
    RecvxRoomObjectWork *linked_work = NULL;
    uint32_t linked_count = 0;
    int call_motion = 0;
    uint32_t flags2;
    int result;
    (void)special_flags;
    if (error && error_size) *error = 0;
    if (!room || !commits || record >= room->enemy_count ||
        room->enemy_pool_slot[record] >= room->enemy_pool_count)
        return fail(error, error_size, "bhControlEnemy record/pool mapping invalid", RECVX_ROOM_BAD_ARGUMENT);
    commit->record = record;
    commit->slot = room->enemy_pool_slot[record];
    commit->actor = room->actor_state[commit->slot];
    commit->entity = room->enemy_state[commit->slot];
    container = &room->enemy_models[record];
    if (!container->model_count || commit->actor.model_number >= container->model_count)
        return fail(error, error_size, "bhControlEnemy active model missing", RECVX_ROOM_BAD_MODEL);
    model = &container->models[commit->actor.model_number];
    model_stage = *model;
    if (commit->actor.mask_context &&
        (commit->actor.mask_context != model->face_hierarchy ||
         model->mask_control != commit->actor.mask_context->control))
        return fail(error, error_size, "bhControlEnemy switched MASK context required", RECVX_ROOM_REQUIRED);

    /* bhControlEnemy's parent sleep gate occurs before any previous-state or
     * motion writes.  A linked parent matrix may be staged earlier in this
     * same source-order transaction. */
    if (commit->entity.flags & 0x80u) {
        if (!commit->entity.link_valid ||
            commit->entity.linked_enemy_slot >= room->enemy_pool_count)
            return fail(error, error_size, "bhControlEnemy linked parent missing", RECVX_ROOM_BAD_MODEL);
        RecvxRoomEntityState *parent = &room->enemy_state[commit->entity.linked_enemy_slot];
        RecvxRoomEnemyControlCommit *parent_commit = recvx_room_find_enemy_commit(
            commits, commit_count, commit->entity.linked_enemy_slot);
        if (parent_commit) parent = &parent_commit->entity;
        if (parent->status_flags & 0x01000000u) return RECVX_ROOM_OK;
        linked_work = recvx_room_parent_work(room, commit->entity.linked_enemy_slot, &linked_count);
        if (parent_commit) {
            for (uint32_t r = 0; r < room->enemy_count; ++r)
                if (room->enemy_pool_slot[r] == commit->entity.linked_enemy_slot &&
                    room->enemy_models[r].model_count) {
                    linked_work = parent_commit->work;
                    linked_count = parent_commit->pose_count;
                    break;
                }
        }
        if (!linked_work || !linked_count)
            return fail(error, error_size, "bhControlEnemy linked parent work missing", RECVX_ROOM_BAD_MODEL);
    }

    memcpy(commit->actor.previous_position, commit->entity.position,
           sizeof(commit->actor.previous_position));
    memcpy(commit->actor.previous_angles, commit->entity.angles,
           sizeof(commit->actor.previous_angles));
    flags2 = commit->actor.flags2;

    /* eneset.c::bhJumpEnemy routes these IDs to bhSubpl. MASK is a
       separate bhControlEnemy gate (id > 90), not the dispatch predicate.
       IDs31..39 remain REQUIRED: init_subpl indexes id-40. */
    if (commit->actor.id == 1u) {
        /* RM_0020 contains the ordinary zombie caller (bhEne01). Its full
         * combat brain is still outside the native boundary, but the source
         * initializer publishes the same first motion/pose transaction as
         * the supported subpl actors. Keep the enemy visible and movable by
         * the room owner without pretending that bhEne01 gameplay is done. */
        commit->entity.flags = (commit->entity.flags | 0x8100u) & ~0x2u;
        if (commit->actor.mode[0] == 0) {
            commit->actor.mode[0] = 1;
            commit->actor.interpolation_rate = 0;
            commit->actor.interpolation_count = 0;
            commit->actor.motion_add = 32768;
            commit->actor.frame = 0;
            commit->actor.motion_number = 0;
            commit->actor.motion_mode = 0x20;
            commit->actor.motion_type = NULL;
            commit->actor.frame_mode = 0;
            commit->actor.mode[3] = 3;
            call_motion = 1;
        } else if (commit->actor.mode[3] == 0) {
            commit->actor.mode[3] = 1;
            commit->actor.motion_number = commit->actor.mode[1];
            commit->actor.interpolation_count = 0;
            commit->actor.interpolation_rate = 0;
            commit->actor.motion_mode &= ~0x100u;
            commit->actor.frame_mode = 0;
            call_motion = 1;
        }
    } else if ((commit->actor.id >= 40u && commit->actor.id <= 52u) ||
        (commit->actor.id >= 57u && commit->actor.id <= 70u) ||
        (commit->actor.id >= 72u && commit->actor.id <= 99u)) {
        if (commit->actor.id > 99u ||
            (commit->actor.mode[0] != 0 &&
             !(commit->actor.mode[0] == 1 && commit->actor.mode[2] == 0)))
            return fail(error, error_size, "bhControlEnemy subpl motion/state boundary", RECVX_ROOM_REQUIRED);
        if (commit->actor.mode[0] == 1) {
            const int32_t dispatch = commit->actor.counters[2];
            if (dispatch < 0 || dispatch >= 15)
                return fail(error, error_size, "bhControlEnemy subpl ct2 out of bounds", RECVX_ROOM_BAD_MODEL);
            if (!(dispatch == 0 || dispatch == 6 || dispatch == 7 || dispatch == 8 || dispatch == 10 || dispatch >= 11))
                return fail(error, error_size, "bhControlEnemy subpl ct2 handler required", RECVX_ROOM_REQUIRED);
        }
        commit->face = (uint8_t)(commit->actor.id > 90u &&
            model->face_hierarchy && model->mask_control && model->mask_control->initialized ? 1 : 0);
        if (commit->face) {
            RecvxRoomFaceHierarchy *face = model->face_hierarchy;
            if (!model->mask_control->lip || !face->buffers || !face->count || face->count > 256)
                return fail(error, error_size, "bhControlEnemy MASK hierarchy missing", RECVX_ROOM_BAD_MODEL);
            face_stage = *face;
            memcpy(face_stage.pose, RECVX_ROOM_FACE_POSE(face), face->count * sizeof(face_stage.pose[0]));
            memcpy(face_stage.work, RECVX_ROOM_FACE_WORK(face), face->count * sizeof(face_stage.work[0]));
            face_stage.owned_pose = NULL;
            face_stage.owned_work = NULL;
            control_stage = *model->mask_control;
            lip_stage = *model->mask_control->lip;
            control_stage.lip = &lip_stage;
            face_stage.control = &control_stage;
            control_stage.actor_id = commit->actor.id;
            face_stage.buffers = &face_buffers;
            face_buffers = *face->buffers;
            commit->face_vertex_bytes = (size_t)face_buffers.count * sizeof(*face_buffers.destination);
            if (!face_buffers.destination || !face_buffers.source || !commit->face_vertex_bytes)
                return fail(error, error_size, "bhControlEnemy MASK buffers missing", RECVX_ROOM_BAD_MODEL);
            commit->face_vertices = (RecvxRoomSkinVertex *)malloc(commit->face_vertex_bytes);
            if (!commit->face_vertices) return fail(error, error_size, "bhControlEnemy MASK staging allocation", RECVX_ROOM_BAD_ARGUMENT);
            memcpy(commit->face_vertices, face_buffers.destination, commit->face_vertex_bytes);
            face_buffers.destination = commit->face_vertices;
            if (face->face_model) {
                face_model_stage = *face->face_model;
                face_model_stage.vertices = face_buffers;
                face_stage.face_model = &face_model_stage;
                face_stage.buffers = &face_model_stage.vertices;
                for (uint32_t node = 0; node < face_stage.count; ++node)
                    if (face_stage.node_models[node] == face->face_model)
                        face_stage.node_models[node] = &face_model_stage;
            }
            if (face->tongue_buffers) {
                tongue_buffers = *face->tongue_buffers;
                face_stage.tongue_buffers = &tongue_buffers;
                commit->tongue_vertex_bytes = (size_t)tongue_buffers.count * sizeof(*tongue_buffers.destination);
                if (!tongue_buffers.destination || !tongue_buffers.source || !commit->tongue_vertex_bytes) {
                    recvx_room_enemy_commit_discard(commit);
                    return fail(error, error_size, "bhControlEnemy tongue buffers missing", RECVX_ROOM_BAD_MODEL);
                }
                commit->tongue_vertices = (RecvxRoomSkinVertex *)malloc(commit->tongue_vertex_bytes);
                if (!commit->tongue_vertices) {
                    recvx_room_enemy_commit_discard(commit);
                    return fail(error, error_size, "bhControlEnemy tongue staging allocation", RECVX_ROOM_BAD_ARGUMENT);
                }
                memcpy(commit->tongue_vertices, tongue_buffers.destination, commit->tongue_vertex_bytes);
                tongue_buffers.destination = commit->tongue_vertices;
                if (face->tongue_model) {
                    tongue_model_stage = *face->tongue_model;
                    tongue_model_stage.vertices = tongue_buffers;
                    face_stage.tongue_model = &tongue_model_stage;
                    face_stage.tongue_buffers = &tongue_model_stage.vertices;
                    for (uint32_t node = 0; node < face_stage.count; ++node)
                        if (face_stage.node_models[node] == face->tongue_model)
                            face_stage.node_models[node] = &tongue_model_stage;
                }
            }
            model_stage.face_hierarchy = &face_stage;
            model_stage.mask_control = face_stage.control;
            commit->displayed_face = container->displayed_face;
            result = recvx_room_control_mask_display(&model_stage, &flags2, game_flags,
                last_loop, &commit->displayed_face, error, error_size);
            if (result) {
                recvx_room_enemy_commit_discard(commit);
                return result == 1 ? RECVX_ROOM_REQUIRED : RECVX_ROOM_BAD_MODEL;
            }
        }
        /* bhSubpl applies these flags on every call, before dispatch. */
        commit->entity.flags = (commit->entity.flags | 0x8100u) & ~0x2u;
        if (commit->actor.mode[0] == 0) {
            commit->actor.mode[0] = 1;
            /* em60_init resets both hokan fields before bhSetMotion. */
            commit->actor.interpolation_rate = 0;
            commit->actor.interpolation_count = 0;
            commit->actor.motion_add = 32768;
            commit->actor.frame = 0;
            commit->actor.motion_number = 0;
            commit->actor.motion_mode = 0x20;
            commit->actor.motion_type = NULL;
            commit->actor.frame_mode = 0;
            commit->actor.mode[3] = 3;
            call_motion = 1;
        } else {
            const int zero_hokan = commit->actor.counters[2] == 6;
            /* mv00_subpl0: only cases 0 and 1 call bhSetMotion. Paused
             * and idle states still update MASK/model, without touching a
             * motion bank or advancing its frame. Case 0 falls through. */
            if (commit->actor.mode[3] == 0) {
                commit->actor.mode[3] = 1;
                commit->actor.motion_number = commit->actor.mode[1];
                if (zero_hokan) {
                    /* subpl_mv00_tbl[6] is mv00_subpl0_1, not
                     * mv00_subpl6 (table index5). Preserve event rate,
                     * interpolation rate, motion flags and type owner. */
                    commit->actor.interpolation_count = 0;
                } else {
                    /* subpl_mv00_tbl[10] is mv00_subpl0Ex: unlike the
                     * ordinary branch it retains the script hokan_count. */
                    if (commit->actor.counters[2] != 10)
                        commit->actor.interpolation_count = 8;
                    commit->actor.interpolation_rate = 0;
                    commit->actor.motion_mode &= ~0x100u;
                }
                commit->actor.frame_mode = 0;
            }
            call_motion = commit->actor.mode[3] == 1;
        }
    } else {
        fprintf(stderr,
                "bhControlEnemy jump dispatch unsupported: record=%u pool=%u id=%u mode=%u/%u/%u/%u counters=%d/%d/%d/%d flags=0x%08x status=0x%08x model=%u\n",
                commit->record, commit->slot, commit->actor.id,
                commit->actor.mode[0], commit->actor.mode[1],
                commit->actor.mode[2], commit->actor.mode[3],
                commit->actor.counters[0], commit->actor.counters[1],
                commit->actor.counters[2], commit->actor.counters[3],
                commit->entity.flags, commit->entity.status_flags,
                commit->actor.model_number);
        recvx_room_enemy_commit_discard(commit);
        return fail(error, error_size, "bhControlEnemy enemy jump handler required", RECVX_ROOM_REQUIRED);
    }

    if (commit->face) {
        commit->pose_count = face_stage.count;
        memcpy(commit->pose, face_stage.pose, commit->pose_count * sizeof(commit->pose[0]));
        memcpy(commit->work, face_stage.work, commit->pose_count * sizeof(commit->work[0]));
    } else {
        if (!model->pose || !model->object_work || !model->object_count || model->object_count > 256u) {
            recvx_room_enemy_commit_discard(commit);
            return fail(error, error_size, "bhControlEnemy model pose/work missing", RECVX_ROOM_BAD_MODEL);
        }
        commit->pose_count = model->object_count;
        memcpy(commit->pose, model->pose, commit->pose_count * sizeof(commit->pose[0]));
        memcpy(commit->work, model->object_work, commit->pose_count * sizeof(commit->work[0]));
    }
    if (call_motion) {
        int loop_result;
        result = recvx_room_set_motion(&commit->actor, commit->actor.motion_add,
            commit->actor.motion_mode, commit->pose, commit->pose_count, commit->work,
            &loop_result, error, error_size);
        if (result) { recvx_room_enemy_commit_discard(commit); return result; }
    }
    if (recvx_room_entity_matrix(&commit->entity, linked_work, linked_count,
                                 error, error_size) ||
        recvx_room_calc_tree(commit->pose, commit->pose_count, commit->work,
                             commit->entity.matrix, error, error_size)) {
        recvx_room_enemy_commit_discard(commit);
        return fail(error, error_size, "bhControlEnemy model tree update failed", RECVX_ROOM_BAD_MODEL);
    }
    if (model->skin) {
        const RecvxRoomSkinVertex *bind = commit->face ? model->face_vertices : model->skin_vertices;
        if (!bind || !model->skinned_vertices || !model->skin->vertex_count ||
            model->skin->vertex_count > 128u * 8190u) {
            recvx_room_enemy_commit_discard(commit);
            return fail(error, error_size, "bhControlEnemy skin buffers missing", RECVX_ROOM_BAD_MODEL);
        }
        commit->skinned_vertex_bytes = (size_t)model->skin->vertex_count * sizeof(*model->skinned_vertices);
        if (commit->face) {
            /* MASK destinations are a checked subrange of the full converted
             * bind vertices. Skin this tick's staged deformation, keeping the
             * live buffers untouched until the entire enemy pass succeeds. */
            const uintptr_t base = (uintptr_t)bind;
            const uintptr_t destination = (uintptr_t)model->face_hierarchy->buffers->destination;
            if (destination < base || destination - base > commit->skinned_vertex_bytes ||
                (destination - base) % sizeof(*bind) ||
                commit->face_vertex_bytes > commit->skinned_vertex_bytes - (destination - base)) {
                recvx_room_enemy_commit_discard(commit);
                return fail(error, error_size, "bhControlEnemy MASK skin subrange invalid", RECVX_ROOM_BAD_MODEL);
            }
            commit->skin_bind = malloc(commit->skinned_vertex_bytes);
            if (!commit->skin_bind) {
                recvx_room_enemy_commit_discard(commit);
                return fail(error, error_size, "bhControlEnemy skin bind allocation", RECVX_ROOM_BAD_ARGUMENT);
            }
            memcpy(commit->skin_bind, bind, commit->skinned_vertex_bytes);
            memcpy((unsigned char *)commit->skin_bind + (destination - base),
                   commit->face_vertices, commit->face_vertex_bytes);
            bind = commit->skin_bind;
        }
        commit->skinned_vertices = (RecvxRoomSkinVertex *)malloc(commit->skinned_vertex_bytes);
        if (!commit->skinned_vertices || recvx_room_skin_evaluate(
                model->skin, bind, commit->pose, commit->work, commit->pose_count,
                commit->face ? 1 : 0, commit->entity.position, commit->skinned_vertices,
                model->skin->vertex_count, error, error_size)) {
            recvx_room_enemy_commit_discard(commit);
            return fail(error, error_size, "bhControlEnemy skin evaluation failed", RECVX_ROOM_BAD_MODEL);
        }
    }
    commit->actor.flags2 = flags2;
    if (commit->face) {
        commit->mask_control = control_stage;
        commit->lip_work = lip_stage;
        /* No stack borrow escapes the isolated transaction. */
        commit->mask_control.lip = model->mask_control->lip;
    }
    memset(commit->actor.damage, 0, sizeof(commit->actor.damage));
    if (commit->actor.combo_timeout) --commit->actor.combo_timeout;
    commit->actor.combo_flags &= ~0x70u;
    commit->actor.flags2 &= ~0x4u;
    commit->valid = 1;
    return RECVX_ROOM_OK;
}

int recvx_room_control_enemies(RecvxRoomRuntimeView *room, uint32_t special_flags,
                               uint32_t game_flags, int last_loop,
                               char *error, size_t error_size)
{
    RecvxRoomEnemyControlCommit *commits;
    int result = RECVX_ROOM_BAD_MODEL;
    if (error && error_size) *error = 0;
    if (!room || room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        (last_loop != 0 && last_loop != 1))
        return fail(error, error_size, "bhControlEnemy runtime arguments invalid", RECVX_ROOM_BAD_ARGUMENT);
    if (!(special_flags & 0x2u)) return RECVX_ROOM_OK;
    commits = (RecvxRoomEnemyControlCommit *)calloc(room->enemy_count ? room->enemy_count : 1u,
                                                    sizeof(*commits));
    if (!commits) return fail(error, error_size, "bhControlEnemy transaction allocation failed", RECVX_ROOM_BAD_ARGUMENT);
    /* Original bhControlEnemy walks mutable pool slots, not RDT records. */
    for (uint32_t slot = 0; slot < room->enemy_pool_count; ++slot) {
        RecvxRoomEntityState *state;
        uint32_t record = UINT32_MAX;
        state = &room->enemy_state[slot];
        if (!(state->flags & 1u)) continue;
        if (state->status_flags & 0x41000000u) continue;
        if ((state->flags & 0x80u) && state->link_valid &&
            state->linked_enemy_slot < room->enemy_pool_count &&
            (room->enemy_state[state->linked_enemy_slot].status_flags & 0x01000000u)) continue;
        for (uint32_t i = 0; i < room->enemy_count; ++i) {
            if (room->enemy_pool_slot[i] != slot) continue;
            if (record != UINT32_MAX) {
                result = fail(error, error_size, "bhControlEnemy duplicate pool mapping", RECVX_ROOM_BAD_MODEL);
                goto fail_all;
            }
            record = i;
        }
        if (record == UINT32_MAX) {
            result = fail(error, error_size, "bhControlEnemy active pool mapping missing", RECVX_ROOM_BAD_MODEL);
            goto fail_all;
        }
        result = recvx_room_stage_enemy(room, commits, room->enemy_count, record, special_flags,
                                        game_flags, last_loop, error, error_size);
        if (result)
            goto fail_all;
    }
    for (uint32_t i = 0; i < room->enemy_count; ++i) {
        RecvxRoomEnemyControlCommit *commit = &commits[i];
        if (!commit->valid) continue;
        RecvxRoomEnemyModel *model = &room->enemy_models[commit->record].models[commit->actor.model_number];
        *(&room->actor_state[commit->slot]) = commit->actor;
        *(&room->enemy_state[commit->slot]) = commit->entity;
        if (commit->face) {
            RecvxRoomFaceHierarchy *face = model->face_hierarchy;
            const int consumed = (model->mask_control->flags & 8u) && !(commit->mask_control.flags & 8u);
            memcpy(RECVX_ROOM_FACE_POSE(face), commit->pose, commit->pose_count * sizeof(commit->pose[0]));
            memcpy(RECVX_ROOM_FACE_WORK(face), commit->work, commit->pose_count * sizeof(commit->work[0]));
            memcpy(face->buffers->destination, commit->face_vertices, commit->face_vertex_bytes);
            if (face->tongue_buffers && commit->tongue_vertices)
                memcpy(face->tongue_buffers->destination, commit->tongue_vertices, commit->tongue_vertex_bytes);
            *model->mask_control->lip = commit->lip_work;
            *model->mask_control = commit->mask_control;
            room->enemy_models[commit->record].displayed_face = commit->displayed_face;
            face->mask.face_count = mask_control_current_face(model->mask_control).count;
            if (consumed)
                fprintf(stderr, "Enemy MASK request committed: pool=%u id=%u flags=0x%08x frame=%d active_count=%u motion_frame=%d mode3=%u skin_vertices=%u\n",
                        commit->slot, commit->actor.id, commit->mask_control.flags,
                        commit->mask_control.frame, commit->mask_control.active_expression_count,
                        commit->actor.frame, commit->actor.mode[3], model->skin ? model->skin->vertex_count : 0);
        } else {
            memcpy(model->pose, commit->pose, commit->pose_count * sizeof(commit->pose[0]));
            memcpy(model->object_work, commit->work, commit->pose_count * sizeof(commit->work[0]));
        }
        if (commit->skinned_vertices) {
            memcpy(model->skinned_vertices, commit->skinned_vertices, commit->skinned_vertex_bytes);
            memcpy(model->skinned_origin, commit->entity.position, sizeof(model->skinned_origin));
        }
        recvx_room_enemy_commit_discard(commit);
    }
    free(commits);
    return RECVX_ROOM_OK;
fail_all:
    for (uint32_t i = 0; i < room->enemy_count; ++i) recvx_room_enemy_commit_discard(&commits[i]);
    free(commits);
    return result;
}

/* Original source control over immutable, checked disk-offset views. */
#include "room_mnb_realize.inc"

/* Sampling/independent callers retain all-or-nothing work publication. */
static int motion_block(const unsigned char *data, size_t size, RecvxRoomMotionWork *work)
{
    RecvxRoomMotionWork parsed = {0};
    if (!source_bhMnbBinRealize(data, size, &parsed)) return 0;
    *work = parsed;
    return 1;
}

/* Checked byte access only. Original C owns the size/sentinel/zero-slot
 * traversal and actual owner publication; this transport owns no work state. */
typedef struct RecvxRoomMotionStream {
    const RecvxRoomResourceView *view;
    uint32_t end_offset;
    int failure;
    char *error;
    size_t error_size;
} RecvxRoomMotionStream;

static int room_motion_stream_fail(RecvxRoomMotionStream *stream,
    const char *message, int result)
{
    if (!stream->failure)
        stream->failure = fail(stream->error, stream->error_size, message, result);
    return stream->failure;
}

static uint32_t room_motion_read_size(RecvxRoomMotionStream *stream,
    RecvxRoomMotionBank *bank, size_t datp)
{
    if (!stream->view || !stream->view->data ||
        stream->end_offset > stream->view->size || !datp) {
        room_motion_stream_fail(stream, "invalid motion bank extent", RECVX_ROOM_BAD_ARGUMENT);
        return UINT32_MAX;
    }
    if (!range_ok(datp, 4u, stream->end_offset)) {
        room_motion_stream_fail(stream, "motion bank terminator missing", RECVX_ROOM_TRUNCATED);
        return UINT32_MAX;
    }
    const uint32_t size = u32(stream->view->data + datp);
    /* A bank with exactly512 accepted slots still owns its next terminator. */
    if (size == UINT32_MAX) {
        bank->end_offset = (uint32_t)(datp + 4u);
        return size;
    }
    if (bank->slot_count >= RECVX_ROOM_MOTION_SLOTS) {
        room_motion_stream_fail(stream, "motion bank exceeds 512 slots", RECVX_ROOM_BAD_CHUNK);
        return UINT32_MAX;
    }
    return size;
}

static int room_motion_realize_slot(RecvxRoomMotionStream *stream,
    RecvxRoomMotionBank *bank, size_t datp, uint32_t size, RecvxRoomMotionWork *work)
{
    if (!range_ok(datp, size, stream->end_offset))
        return room_motion_stream_fail(stream, "motion block truncated", RECVX_ROOM_TRUNCATED);
    if (!source_bhMnbBinRealize(stream->view->data + datp, size, work))
        return room_motion_stream_fail(stream, "motion block invalid or unsupported format", RECVX_ROOM_BAD_CHUNK);
    ++bank->loaded_count;
    return RECVX_ROOM_OK;
}

#include "room_motion_bank.inc"

int recvx_room_motion_bank_publish(const RecvxRoomResourceView *view, uint32_t offset,
    uint32_t end_offset, RecvxRoomRuntimeView *runtime, RecvxRoomActorState *actor,
    unsigned id, RecvxRoomMotionBankAllocator allocate, void *context,
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!runtime || !allocate ||
        (actor ? (id >= 128u || actor->motion_bank || actor->previous_motion_bank) :
                 runtime->motion.room_bank != NULL))
        return fail(error, error_size, "motion publication requires fresh owner/allocator", RECVX_ROOM_BAD_ARGUMENT);
    RecvxRoomMotionStream stream = {view, end_offset, 0, error, error_size};
    /* Disk extent rejection stays at the first source read, after allocation,
     * pointer publication/clear/cache writes. Do not preflight those away. */
    return actor ? source_bhSetEneMtn(&stream, runtime, actor, id, offset, allocate, context) :
                   source_bhSetRoomMtn(&stream, runtime, offset, allocate, context);
}

static int room_motion_bank_decode(const RecvxRoomResourceView *view, uint32_t offset,
    uint32_t end_offset, RecvxRoomMotionBank *bank, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!view || !view->data || end_offset > view->size)
        return fail(error, error_size, "invalid motion bank extent", RECVX_ROOM_BAD_ARGUMENT);
    if (!offset) return RECVX_ROOM_OK;
    RecvxRoomMotionStream stream = {view, end_offset, 0, error, error_size};
    return source_bhSetRoomMtnSlots(&stream, bank, offset);
}

int recvx_room_motion_bank(const RecvxRoomResourceView *view, uint32_t offset,
                            uint32_t end_offset, RecvxRoomMotionBank *bank,
                            char *error, size_t error_size)
{
    RecvxRoomMotionBank parsed = {0};
    if (!bank) return RECVX_ROOM_BAD_ARGUMENT;
    memset(bank, 0, sizeof(*bank));
    const int result = room_motion_bank_decode(view, offset, end_offset, &parsed, error, error_size);
    if (!result) *bank = parsed;
    return result;
}

/* Production source allocation has already cleared/published this bank.
 * Decode directly: a later malformed chunk must retain earlier realized slots. */
int recvx_room_motion_bank_realize(const RecvxRoomResourceView *view, uint32_t offset,
    uint32_t end_offset, RecvxRoomMotionBank *bank, char *error, size_t error_size)
{
    if (!bank || bank->slot_count || bank->loaded_count)
        return fail(error, error_size, "motion realization requires fresh published bank", RECVX_ROOM_BAD_ARGUMENT);
    return room_motion_bank_decode(view, offset, end_offset, bank, error, error_size);
}

static int motion_signed_angle(uint16_t angle)
{
    return angle < 32768u ? (int)angle : (int)angle - 65536;
}

static int motion_sample_checked(const RecvxRoomMotionWork *motion, uint32_t object,
    uint32_t frame, RecvxRoomMotionSample *sample, char *error, size_t error_size)
{
    RecvxRoomMotionSample result = {0};
    if (object >= motion->object_count || (frame >> 16) >= motion->frame_count)
        return fail(error, error_size, "motion sample object/frame invalid", RECVX_ROOM_BAD_ARGUMENT);
    const unsigned char *payload = motion->data + 16u;
    const unsigned char *track = payload + motion->tracks_offset + object * 8u;
    const uint32_t position = u32(track), angles = u32(track + 4u);
    const uint32_t current = frame >> 16;
    const uint32_t next = current + 1u < motion->frame_count ? current + 1u : 0u;
    const float fraction = (motion->flags & 0x20u) ? (frame & 65535u) / 65536.0f : 0.0f;
    /* SetMtnFast updates position only for the first object. Normal/Slow use
     * all present position channels. Object masking is the caller's job. */
    if (position != UINT32_MAX && ((motion->flags & 0x30u) || object == 0u)) {
        result.has_position = 1u;
        for (unsigned axis = 0; axis < 3u; ++axis) {
            const float a = f32(payload + position + (size_t)current * 12u + axis * 4u);
            const float b = f32(payload + position + (size_t)next * 12u + axis * 4u);
            if (!isfinite(a) || !isfinite(b))
                return fail(error, error_size, "motion position is not finite", RECVX_ROOM_BAD_CHUNK);
            result.position[axis] = a + fraction * (b - a);
            if (!isfinite(result.position[axis]))
                return fail(error, error_size, "motion interpolation overflow", RECVX_ROOM_BAD_CHUNK);
        }
    }
    if (angles != UINT32_MAX) {
        result.has_angles = 1u;
        for (unsigned axis = 0; axis < 3u; ++axis) {
            const int a = motion_signed_angle(u16(payload + angles + (size_t)current * 6u + axis * 2u));
            const int b = motion_signed_angle(u16(payload + angles + (size_t)next * 6u + axis * 2u));
            const int delta = motion_signed_angle((uint16_t)(b - a));
            result.angles[axis] = (int)(a + fraction * delta);
        }
    }
    if (motion->attributes_offset != UINT32_MAX) {
        result.has_attribute = 1u;
        result.attribute = u16(payload + motion->attributes_offset + (size_t)current * 2u);
    }
    *sample = result;
    return RECVX_ROOM_OK;
}

int recvx_room_motion_sample(const RecvxRoomMotionWork *motion, uint32_t object,
    uint32_t frame, RecvxRoomMotionSample *sample, char *error, size_t error_size)
{
    RecvxRoomMotionWork checked = {0};
    if (error && error_size) *error = 0;
    if (!sample) return RECVX_ROOM_BAD_ARGUMENT;
    memset(sample, 0, sizeof(*sample));
    if (!motion || !motion->data || !motion_block(motion->data, motion->size, &checked))
        return fail(error,error_size,"motion sample data invalid",RECVX_ROOM_BAD_ARGUMENT);
    return motion_sample_checked(&checked,object,frame,sample,error,error_size);
}

/* Source table cursor and motion channel differ when a target has mask4.
 * This bounded map is a derived view; the original immutable table is shared. */
static int motion_node_map(const RecvxRoomMotionWork *motion, uint32_t count,
    const RecvxRoomObjectWork *work, uint32_t mode, const void *type, int normal_hokan,
    uint32_t nodes[256], uint32_t *root, char *error, size_t error_size)
{
    const char *remap = NULL;
    size_t remap_size = 64;
    uint32_t channel = 0;
    if (!work || !count || count > 256u || !motion->object_count || motion->object_count > count)
        return fail(error, error_size, "motion node/channel extent invalid", RECVX_ROOM_BAD_MODEL);
    if ((mode & 2u) && recvx_player_motion_remap(type, &remap, &remap_size))
        return fail(error, error_size, "bhSetMotion remap owner required", RECVX_ROOM_REQUIRED);
    for (size_t cursor = 0; channel < motion->object_count; ++cursor) {
        if (cursor >= remap_size)
            return fail(error, error_size, "bhSetMotion source node map exhausted", RECVX_ROOM_REQUIRED);
        const uint32_t node = remap ? (unsigned char)remap[cursor] : (uint32_t)cursor;
        if (node >= count || node >= 64u)
            return fail(error, error_size, "bhSetMotion remap sentinel/node extent required", RECVX_ROOM_REQUIRED);
        if (!cursor) *root = node;
        if (work[node].flags & 4u) {
            /* NormalHokan consumes this channel, unlike the other five paths.
             * Its masked scratch behavior is still outside this host API. */
            if (normal_hokan)
                return fail(error, error_size, "NormalHokan masked mapping required", RECVX_ROOM_REQUIRED);
            continue;
        }
        nodes[channel++] = node;
    }
    return RECVX_ROOM_OK;
}

static int apply_motion_mode(const RecvxRoomMotionWork *motion, uint32_t frame,
                             RecvxRoomObjectPose *pose, uint32_t count,
                             const RecvxRoomObjectWork *work, uint32_t mode,
                             const uint32_t nodes[256], uint32_t root,
                             char *error, size_t error_size)
{
    RecvxRoomObjectPose updated[256];
    RecvxRoomMotionWork checked = {0};
    if (error && error_size) *error = 0;
    if (!pose || !work || !count || count > 256u || !motion || !motion->data ||
        !motion_block(motion->data, motion->size, &checked))
        return fail(error, error_size, "invalid motion pose input", RECVX_ROOM_BAD_ARGUMENT);
    if (mode & 8u) checked.flags |= 0x20u;
    const int fast = !(checked.flags & 0x30u);
    memcpy(updated, pose, count * sizeof(*pose));
    /* Fast/FastHokan write root position before mask traversal, even mask4. */
    if (fast) {
        RecvxRoomMotionSample sample;
        int result = motion_sample_checked(&checked, 0, frame, &sample, error, error_size);
        if (result) return result;
        if (!sample.has_position)
            return fail(error, error_size, "bhSetMotion fast root position missing", RECVX_ROOM_BAD_MODEL);
        if (mode & 2u) sample.position[0] = -sample.position[0];
        memcpy(updated[root].position, sample.position, sizeof(sample.position));
    }
    for (uint32_t channel = 0; channel < checked.object_count; ++channel) {
        const uint32_t node = nodes[channel];
        RecvxRoomMotionSample sample;
        int result = motion_sample_checked(&checked, channel, frame, &sample, error, error_size);
        if (result) return result;
        if (mode & 2u) {
            sample.position[0] = -sample.position[0];
            sample.angles[1] = -sample.angles[1];
            sample.angles[2] = -sample.angles[2];
        }
        if (!fast && sample.has_position)
            memcpy(updated[node].position, sample.position, sizeof(sample.position));
        if (!(work[node].flags & 2u)) {
            if (sample.has_angles) memcpy(updated[node].angles, sample.angles, sizeof(sample.angles));
            else if (fast) memset(updated[node].angles, 0, sizeof(updated[node].angles));
            else {
                /* Preserve pinned SetMtnNormal/Slow's repeated dstP[0] store. */
                updated[node].angles[0] = 0;
            }
        }
    }
    memcpy(pose, updated, count * sizeof(*pose));
    return RECVX_ROOM_OK;
}

int recvx_room_apply_motion(const RecvxRoomMotionWork *motion, uint32_t frame,
    RecvxRoomObjectPose *pose, uint32_t count, const RecvxRoomObjectWork *work,
    char *error, size_t error_size)
{
    RecvxRoomMotionWork checked = {0};
    uint32_t nodes[256], root = 0;
    if (!motion || !motion->data || !motion_block(motion->data, motion->size, &checked))
        return fail(error, error_size, "invalid motion pose input", RECVX_ROOM_BAD_ARGUMENT);
    int result = motion_node_map(&checked, count, work, 0, NULL, 0, nodes, &root, error, error_size);
    if (result) return result;
    return apply_motion_mode(&checked, frame, pose, count, work, 0, nodes, root, error, error_size);
}

int recvx_room_set_motion(RecvxRoomActorState *actor, int32_t add, uint32_t mode,
                          RecvxRoomObjectPose *pose, uint32_t count,
                          const RecvxRoomObjectWork *work, int *loop_result,
                          char *error, size_t error_size)
{
    RecvxRoomMotionWork motion;
    RecvxRoomObjectPose staged[256];
    if (error && error_size) *error = 0;
    if (!actor || !loop_result) return RECVX_ROOM_BAD_ARGUMENT;
    if (!actor->motion_bank)
        return fail(error, error_size, "bhSetMotion bank required", RECVX_ROOM_REQUIRED);
    if (actor->motion_bank->slot_count > RECVX_ROOM_MOTION_SLOTS ||
        actor->motion_number >= RECVX_ROOM_MOTION_SLOTS)
        return fail(error, error_size, "bhSetMotion slot out of bounds", RECVX_ROOM_BAD_ARGUMENT);
    const RecvxRoomMotionWork *slot = &actor->motion_bank->slots[actor->motion_number];
    /* The original allocation always has 512 slots, including empty entries. */
    if (!slot->data) { *loop_result = 0; return RECVX_ROOM_OK; }
    /* bhSetMotion selects Slow when the caller requests mode bit 0x8,
     * independently of the motion resource flags. Resource flag 0x20 is
     * an alternate Slow selector used when the mode bit is clear. */
    if (mode & ~0x12au) {
        if (error && error_size)
            snprintf(error, error_size,
                     "bhSetMotion mode/blend required: id=%u clip=%u mode=0x%x flags=0x%x count=%u rate=%d frame=%d",
                     actor->id, actor->motion_number, mode, slot->flags,
                     actor->interpolation_count, actor->interpolation_rate, actor->frame);
        return RECVX_ROOM_REQUIRED;
    }
    if (!pose || !work || !count || count > 256 || actor->frame < 0 ||
        !motion_block(slot->data, slot->size, &motion) ||
        motion.frame_count > INT32_MAX / 65536u ||
        (uint32_t)(actor->frame >> 16) >= motion.frame_count)
        return fail(error, error_size, "bhSetMotion data/frame invalid", RECVX_ROOM_BAD_ARGUMENT);
    if(mode&8u)motion.flags|=0x20u;
    uint32_t nodes[256], root = 0;
    const int normal_hokan = actor->interpolation_count && (motion.flags & 0x10u) && !(motion.flags & 0x20u);
    int result = motion_node_map(&motion, count, work, mode, actor->motion_type,
                                 normal_hokan, nodes, &root, error, error_size);
    if (result) return result;
    if (!(motion.flags & 0x30u) && u32(motion.data + 16u + motion.tracks_offset) == UINT32_MAX)
        return fail(error, error_size, "bhSetMotion fast root position missing", RECVX_ROOM_BAD_MODEL);
    const int64_t next = (int64_t)actor->frame + add;
    if (next < INT32_MIN || next > INT32_MAX)
        return fail(error, error_size, "bhSetMotion frame overflow", RECVX_ROOM_BAD_ARGUMENT);
    memcpy(staged, pose, count * sizeof(*pose));
    if (actor->interpolation_count && (motion.flags & 0x30u)) {
        for (uint32_t channel = 0; channel < motion.object_count; ++channel) {
            const uint32_t node = nodes[channel];
            const unsigned char *track = motion.data + 16u + motion.tracks_offset + channel * 8u;
            if (!(work[node].flags & 2u) && u32(track + 4u) == UINT32_MAX)
                return fail(error, error_size, "Hokan missing-angle scratch owner required", RECVX_ROOM_REQUIRED);
        }
    }
    result = apply_motion_mode(&motion, (uint32_t)actor->frame, staged, count,
                               work, mode, nodes, root, error, error_size);
    if (result) return result;
    if (actor->interpolation_count) {
        const float rate = (mode & 0x20u) ?
            (1.0f / actor->interpolation_count) - (0.000015258789f * actor->interpolation_rate) :
            0.000015258789f * (65536.0f - actor->interpolation_rate);
        if (!isfinite(rate)) return RECVX_ROOM_BAD_ARGUMENT;
        /* Fast root blending is independent of the masked angle traversal. */
        for (uint32_t channel = 0; channel < motion.object_count; ++channel) {
            const uint32_t node = (motion.flags & 0x30u) ? nodes[channel] : root;
            const unsigned char *track = motion.data + 16u + motion.tracks_offset + channel * 8u;
            if (!(motion.flags & 0x30u) && channel != 0u) break;
            if (u32(track) == UINT32_MAX) continue;
            for (unsigned axis = 0; axis < 3; ++axis) {
            if (!(mode & 0x100u))
                staged[node].position[axis] = pose[node].position[axis] +
                    rate * (staged[node].position[axis] - pose[node].position[axis]);
            if (!isfinite(staged[node].position[axis])) return RECVX_ROOM_BAD_ARGUMENT;
            }
        }
        for (uint32_t channel = 0; channel < motion.object_count; ++channel) {
            const uint32_t node = nodes[channel];
            if (work[node].flags & 2u) continue;
            int64_t source[3];
            for (unsigned axis = 0; axis < 3; ++axis) source[axis] = pose[node].angles[axis];
            const int32_t *target = staged[node].angles;
            const int d0 = (int16_t)(target[0] - source[0]);
            int sum = d0 < 0 ? -(d0 + (int16_t)(d0 + 32768)) :
                               d0 + (int16_t)(d0 + 32768);
            const int d1 = (int16_t)(target[1] - source[1]);
            sum += d1 < 0 ? -d1 : d1;
            const int alternate = (int16_t)(target[1] - (32768 - source[1]));
            sum += alternate < 0 ? alternate : -alternate;
            const int d2 = (int16_t)(target[2] - source[2]);
            sum += d2 < 0 ? -(d2 + (int16_t)(d2 + 32768)) :
                             d2 + (int16_t)(d2 + 32768);
            if (sum > 0) {
                source[0] += 32768; source[1] = 32768 - source[1]; source[2] += 32768;
            }
            if(!(motion.flags & 0x30u) && (work[node].flags&8u)) {
                int32_t from[3],to[3],converted[3];
                for(unsigned axis=0;axis<3;++axis) {
                    if(source[axis]<INT32_MIN || source[axis]>INT32_MAX)return RECVX_ROOM_BAD_ARGUMENT;
                    converted[axis]=(int32_t)source[axis];
                }
                if(recvx_player_angle_order(converted,1,from) ||
                    recvx_player_angle_order(target,1,to))return RECVX_ROOM_BAD_ARGUMENT;
                for(unsigned axis=0;axis<3;++axis) {
                    const float delta=rate*(int16_t)(to[axis]-from[axis]);
                    if(!isfinite(delta) || (double)delta<INT32_MIN || (double)delta>INT32_MAX)
                        return RECVX_ROOM_BAD_ARGUMENT;
                    const int64_t angle=(int64_t)from[axis]+(int32_t)delta;
                    if(angle<INT32_MIN || angle>INT32_MAX)return RECVX_ROOM_BAD_ARGUMENT;
                    from[axis]=(int32_t)angle;
                }
                if(recvx_player_angle_order(from,0,staged[node].angles))return RECVX_ROOM_BAD_ARGUMENT;
                continue;
            }
            for (unsigned axis = 0; axis < 3; ++axis) {
                const float delta = rate * (int16_t)(target[axis] - source[axis]);
                if (!isfinite(delta) || (double)delta < INT32_MIN || (double)delta > INT32_MAX)
                    return fail(error, error_size, "FastHokan angle delta overflow", RECVX_ROOM_BAD_ARGUMENT);
                const int64_t angle = source[axis] + (int32_t)delta;
                if (angle < INT32_MIN || angle > INT32_MAX)
                    return fail(error, error_size, "FastHokan angle overflow", RECVX_ROOM_BAD_ARGUMENT);
                staged[node].angles[axis] = (int32_t)angle;
            }
        }
    }
    RecvxRoomActorState updated = *actor;
    if (updated.interpolation_count) --updated.interpolation_count;
    if (motion.attributes_offset != UINT32_MAX)
        updated.motion_attributes = u16(motion.data + 16u + motion.attributes_offset +
                                        (size_t)(actor->frame >> 16) * 2u);
    const int32_t limit = (int32_t)(motion.frame_count * 65536u);
    updated.frame = (int32_t)next;
    int loop = 0;
    /* Source adjusts by one clip length, not modulo for arbitrary increments. */
    if (updated.frame < 0) { updated.frame += limit; loop = -1; }
    else if (updated.frame >= limit) { updated.frame -= limit; loop = 1; }
    memcpy(pose, staged, count * sizeof(*pose));
    *actor = updated;
    *loop_result = loop;
    return RECVX_ROOM_OK;
}

int recvx_room_enemy_container(const RecvxRoomResourceView *view, uint32_t offset,
                                uint32_t end_offset, RecvxRoomEnemyContainer *container,
                                char *error, size_t error_size)
{
    RecvxRoomEnemyContainer parsed = {0};
    size_t cursor = offset;
    uint32_t skin_offset = 0, skin_size = 0;
    if (error && error_size) *error = 0;
    if (!container) return RECVX_ROOM_BAD_ARGUMENT;
    memset(container, 0, sizeof(*container));
    if (!view || !view->data || !offset || offset >= end_offset || end_offset > view->size)
        return fail(error, error_size, "enemy container extent invalid", RECVX_ROOM_BAD_OFFSET);
    parsed.offset = offset;
    for (;;) {
        uint32_t size;
        if (!range_ok(cursor, 4u, end_offset))
            return fail(error, error_size, "enemy container terminator missing", RECVX_ROOM_TRUNCATED);
        size = u32(view->data + cursor);
        cursor += 4u;
        if (size == UINT32_MAX) {
            if (skin_offset || !parsed.model_count)
                return fail(error, error_size, "enemy container dangling skin or no model", RECVX_ROOM_BAD_MODEL);
            parsed.end_offset = (uint32_t)cursor;
            *container = parsed;
            return RECVX_ROOM_OK;
        }
        if (!size) { ++parsed.zero_count; continue; }
        if (size < 4u || !range_ok(cursor, size, end_offset))
            return fail(error, error_size, "enemy container block truncated", RECVX_ROOM_TRUNCATED);
        const unsigned char *raw = view->data + cursor;
        if (memcmp(raw, "SKIN", 4u) == 0) {
            if (size < 8u || skin_offset || parsed.model_count >= RECVX_ROOM_ENEMY_MAX_MODELS)
                return fail(error, error_size, "enemy skin link invalid", RECVX_ROOM_BAD_MODEL);
            skin_offset = (uint32_t)cursor + 4u;
            skin_size = size - 4u;
            ++parsed.skin_count;
        } else if (memcmp(raw, "MASK", 4u) == 0) {
            if (size < 8u || parsed.mask_count)
                return fail(error, error_size, "enemy mask link invalid", RECVX_ROOM_BAD_MODEL);
            parsed.mask_offset = (uint32_t)cursor;
            parsed.mask_size = size;
            ++parsed.mask_count;
        } else {
            RecvxMldBlockView block;
            if (parsed.model_count >= RECVX_ROOM_ENEMY_MAX_MODELS ||
                recvx_effect_parse_mld(raw, size, &block) != RECVX_EFFECT_OK ||
                (block.object_count ? block.object_offset == UINT32_MAX :
                    block.object_offset != UINT32_MAX || skin_size))
                return fail(error, error_size, "enemy MDL header invalid", RECVX_ROOM_BAD_MODEL);
            for (uint32_t i = 0; i < block.object_count; ++i) {
                RecvxMldObjectView object;
                RecvxCnkModelView model;
                if (recvx_effect_mld_object(&block, i, &object) != RECVX_EFFECT_OK ||
                    (object.model_offset != UINT32_MAX &&
                     recvx_effect_mld_model(&block, &object, &model) != RECVX_EFFECT_OK))
                    return fail(error, error_size, "enemy MDL object/model invalid", RECVX_ROOM_BAD_MODEL);
                const uint32_t links[2] = {object.child_offset, object.sibling_offset};
                for (unsigned j = 0; j < 2u; ++j)
                    if (links[j] != UINT32_MAX && (links[j] < block.object_offset ||
                        (links[j]-block.object_offset) % 52u ||
                        (links[j]-block.object_offset)/52u >= block.object_count))
                        return fail(error, error_size, "enemy MDL object link invalid", RECVX_ROOM_BAD_MODEL);
            }
            RecvxRoomEnemyModel *model = &parsed.models[parsed.model_count++];
            model->offset = (uint32_t)cursor;
            model->size = size;
            model->skin_offset = skin_offset; model->skin_size = skin_size;
            model->object_count = block.object_count; model->status = block.status;
            parsed.object_count += block.object_count;
            skin_offset = skin_size = 0;
        }
        cursor += size;
    }
}

/* Source O_WORK has no pointers; native stride must preserve its16-byte packing. */
_Static_assert(sizeof(RecvxRoomObjectWork) == 80u, "O_WORK source stride");

#include "room_model_work.inc"

/* The source keep reads the live allocator cursor after each model/MASK call.
 * Independent imports keep their caller-owned contiguous span. */
typedef struct RoomModelWorkAllocation {
    unsigned char **cursor;
    uintptr_t first, limit;
} RoomModelWorkAllocation;

static int room_keep_model_work(RoomModelWorkAllocation *allocation,
    RecvxRoomObjectWork **workP, uint32_t object_count, char *error, size_t error_size)
{
    if (!allocation || !allocation->cursor || !workP || *workP)
        return fail(error, error_size, "room model work already owned", RECVX_ROOM_REQUIRED);
    /* Preserve the established native empty-model NULL representation. */
    if (!object_count) return RECVX_ROOM_OK;
    const uintptr_t current = (uintptr_t)*allocation->cursor;
    if (current < allocation->first || current > allocation->limit ||
        current > UINTPTR_MAX - 15u || object_count > SIZE_MAX / sizeof(**workP))
        return fail(error, error_size, "room model arena cursor invalid", RECVX_ROOM_BAD_ARGUMENT);
    const size_t bytes = (size_t)object_count * sizeof(**workP);
    const uintptr_t aligned = (current + 15u) & ~(uintptr_t)15u;
    if (aligned > allocation->limit || bytes > allocation->limit - aligned)
        return fail(error, error_size, "room model arena exhausted", RECVX_ROOM_REQUIRED);
    /* Original pointer publication -> zero -> advance, on the actual room
     * cursor. A later calculation/MASK refusal retains all three writes. */
    *allocation->cursor = room_bhKeepObjWork(workP, object_count, *allocation->cursor);
    allocation->first = (uintptr_t)*allocation->cursor;
    return RECVX_ROOM_OK;
}

#include "room_finish_models.inc"

static int room_object_work_admit(RecvxRoomRuntimeView *runtime,
    RecvxRoomModelWorkStep model_step, RecvxRoomMaskWorkStep mask_step,
    size_t *count, char *error, size_t error_size)
{
    *count = 0;
    if (error && error_size) *error = 0;
    if (!runtime || runtime->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        runtime->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        runtime->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS || runtime->object_work ||
        runtime->object_work_attempted || runtime->object_work_bound ||
        ((model_step == NULL) != (mask_step == NULL)))
        return fail(error, error_size, "invalid or already-bound room work", RECVX_ROOM_BAD_ARGUMENT);
    for (uint32_t i = 0; i < runtime->enemy_count; ++i) {
        const RecvxRoomEnemyContainer *enemy = &runtime->enemy_models[i];
        if (enemy->model_count > RECVX_ROOM_ENEMY_MAX_MODELS)
            return fail(error, error_size, "enemy model capacity invalid", RECVX_ROOM_BAD_MODEL);
        for (uint32_t j = 0; j < enemy->model_count; ++j) {
            if (enemy->models[j].object_work)
                return fail(error, error_size, "enemy model work already owned", RECVX_ROOM_REQUIRED);
            *count += enemy->models[j].object_count;
        }
    }
    for (uint32_t i = 4; i < runtime->object_count; ++i) {
        if (runtime->objects[i].object_work)
            return fail(error, error_size, "object work already owned", RECVX_ROOM_REQUIRED);
        *count += runtime->objects[i].model_object_count;
    }
    for (uint32_t i = 0; i < runtime->item_count; ++i) {
        if (runtime->items[i].object_work)
            return fail(error, error_size, "item work already owned", RECVX_ROOM_REQUIRED);
        *count += runtime->items[i].model_object_count;
    }
    if (*count != runtime->object_work_count || *count > SIZE_MAX / sizeof(RecvxRoomObjectWork))
        return fail(error, error_size, "room object work size invalid", RECVX_ROOM_BAD_ARGUMENT);
    return RECVX_ROOM_OK;
}

int recvx_room_bind_object_work_ordered(RecvxRoomRuntimeView *runtime,
                                RecvxRoomObjectWork *work, size_t capacity,
                                RecvxRoomModelWorkStep model_step, RecvxRoomMaskWorkStep mask_step, void *context,
                                char *error, size_t error_size)
{
    size_t count;
    const int admission = room_object_work_admit(runtime, model_step, mask_step, &count, error, error_size);
    if (admission) return admission;
    if (capacity < count || (count && (!work || ((uintptr_t)work & 15u))) ||
        (count && (uintptr_t)work > UINTPTR_MAX - count * sizeof(*work)))
        return fail(error, error_size, "room object work size/alignment invalid", RECVX_ROOM_BAD_ARGUMENT);
    unsigned char *cursor = (unsigned char *)work;
    RoomModelWorkAllocation allocation = {&cursor, (uintptr_t)work,
        (uintptr_t)work + count * sizeof(*work)};
    runtime->object_work_attempted = 1u;
    const int result = source_bhFinishRoomModels(runtime, &allocation,
        model_step, mask_step, context, error, error_size);
    if (result) return result;
    runtime->object_work = work;
    runtime->object_work_bound = 1u;
    return RECVX_ROOM_OK;
}

int recvx_room_bind_object_work_published(RecvxRoomRuntimeView *runtime,
    unsigned char **arena_cursor, size_t available, RecvxRoomModelWorkStep model_step,
    RecvxRoomMaskWorkStep mask_step, void *context, char *error, size_t error_size)
{
    size_t count;
    const int admission = room_object_work_admit(runtime, model_step, mask_step, &count, error, error_size);
    if (admission) return admission;
    if (!arena_cursor || !*arena_cursor || !model_step || !mask_step ||
        available > UINTPTR_MAX - (uintptr_t)*arena_cursor)
        return fail(error, error_size, "room model live arena owner required", RECVX_ROOM_BAD_ARGUMENT);
    (void)count; /* Admission validates inventory, not an aggregate allocation. */
    RoomModelWorkAllocation allocation = {arena_cursor, (uintptr_t)*arena_cursor,
        (uintptr_t)*arena_cursor + available};
    runtime->object_work_attempted = 1u;
    const int result = source_bhFinishRoomModels(runtime, &allocation,
        model_step, mask_step, context, error, error_size);
    if (result) return result;
    runtime->object_work_bound = 1u;
    return RECVX_ROOM_OK;
}

int recvx_room_bind_object_work(RecvxRoomRuntimeView *runtime,
                                RecvxRoomObjectWork *work, size_t capacity,
                                char *error, size_t error_size)
{
    return recvx_room_bind_object_work_ordered(runtime, work, capacity,
        NULL, NULL, NULL, error, error_size);
}

static uint32_t align16_u32(uint32_t value)
{
    return (value + 15u) & ~15u;
}

static int room_model_work(const RecvxRoomResourceView *view, uint32_t offset,
                           const uint32_t *pointers, uint32_t pointer_count,
                           uint16_t *object_count, uint8_t *status,
                           uint32_t *work_bytes, uint32_t *model_size,
                           uint32_t *object_offset)
{
    uint32_t next = (uint32_t)view->size;
    RecvxMldBlockView block;
    int parsed;
    if (!view || !object_count || !status || !work_bytes || offset == 0u ||
        offset == UINT32_MAX || !range_ok(offset, 16u, view->size))
        return 0;
    for (uint32_t i = 0; i < pointer_count; ++i) {
        const uint32_t candidate = pointers[i];
        if (candidate > offset && candidate < next && candidate < view->size)
            next = candidate;
    }
    if (next <= offset || !range_ok(offset, next - offset, view->size))
        return 0;
    parsed = recvx_effect_parse_mld(view->data + offset, next - offset, &block);
    if (parsed != RECVX_EFFECT_OK)
        return 0;
    if ((uint32_t)block.object_count > (UINT32_MAX / 80u))
        return 0;
    /* Main-room metadata remains raw. Object/item ML_WORK realization only
     * publishes count/status when the accepted MDL actually has a root. */
    uint16_t count = block.object_count;
    uint8_t realized_status = block.status;
    if (object_offset && block.object_offset == UINT32_MAX) {
        count = 0; realized_status = 0;
    }
    *object_count = count;
    *status = realized_status;
    *work_bytes = (uint32_t)count * 80u;
    if (object_offset) *object_offset = block.object_offset;
    if (model_size) *model_size = next-offset;
    return 1;
}

static int room_object_model_work(const RecvxRoomResourceView *view, RecvxRoomEntityView *entity,
    const uint32_t *pointers, uint32_t pointer_count)
{
    const uint32_t offset = entity->model_data_offset;
    uint32_t end = (uint32_t)view->size;
    if (!offset || offset == UINT32_MAX || !range_ok(offset,16u,view->size)) return 0;
    for (uint32_t i=0;i<pointer_count;++i)
        if (pointers[i]>offset && pointers[i]<end) end=pointers[i];
    RecvxMldBlockView block = {0};
    RecvxRoomSkinView checked = {0};
    const unsigned char *skin = NULL;
    uint32_t skin_size = 0;
    if (!source_room_object_model(view->data+offset,view->data+end,&block,&skin,&skin_size,&checked)) return 0;
    entity->model_container_offset = offset;
    entity->model_data_offset = (uint32_t)(block.data-view->data);
    entity->model_size = (uint32_t)block.size;
    entity->skin_data_offset = skin ? (uint32_t)(skin-view->data) : 0u;
    entity->skin_size = skin_size;
    entity->model_object_offset = block.object_offset;
    entity->model_object_count = block.object_offset == UINT32_MAX ? 0u : block.object_count;
    entity->model_status = block.object_offset == UINT32_MAX ? 0u : block.status;
    entity->model_work_bytes = (uint32_t)entity->model_object_count * 80u;
    return 1;
}

static int room_entity_decode(const unsigned char *raw, size_t size,
                              RecvxRoomEntityView *entity,
                              char *error, size_t error_size)
{
    if (!raw || !entity || size < 0x24u)
        return fail(error, error_size, "invalid room entity arguments", RECVX_ROOM_BAD_ARGUMENT);
    entity->flags = u32(raw);
    entity->id = u16(raw + 4u);
    entity->type = u16(raw + 6u);
    entity->floor = (int8_t)raw[8];
    entity->model_version = raw[9];
    entity->work_number = raw[10];
    entity->parameter1 = raw[11];
    entity->x = f32(raw + 12u);
    entity->y = f32(raw + 16u);
    entity->z = f32(raw + 20u);
    entity->ax = (int16_t)u16(raw + 24u);
    entity->az = (int16_t)u16(raw + 26u);
    entity->ay = (int16_t)u16(raw + 28u);
    entity->speed = (int16_t)u16(raw + 30u);
    memcpy(entity->hide, raw + 32u, sizeof(entity->hide));
    entity->model_data_offset = UINT32_MAX;
    entity->model_object_offset = UINT32_MAX;
    return RECVX_ROOM_OK;
}

int recvx_room_entity_model_view(const RecvxRoomRuntimeView *room, int item,
    uint32_t index, RecvxMldBlockView *model, int *root_present,
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || !model || !root_present || (item != 0 && item != 1) ||
        room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS ||
        index >= (item ? room->item_count : room->object_count))
        return fail(error, error_size, "entity model witness arguments invalid", RECVX_ROOM_BAD_ARGUMENT);
    if (!item && index < 4u)
        return fail(error, error_size, "entity equipment model owner required", RECVX_ROOM_REQUIRED);
    const RecvxRoomEntityView *entity = item ? &room->items[index] : &room->objects[index];
    if (!entity->model_header_valid || entity->model_data_offset == 0u ||
        entity->model_data_offset == UINT32_MAX)
        return fail(error, error_size, "entity accepted MDL owner required", RECVX_ROOM_REQUIRED);
    const RecvxRoomResourceView *resource = room->resource;
    RecvxMldBlockView parsed;
    if (!resource || !resource->data || !entity->model_size ||
        !range_ok(entity->model_data_offset, entity->model_size, resource->size) ||
        recvx_effect_parse_mld(resource->data + entity->model_data_offset,
            entity->model_size, &parsed) != RECVX_EFFECT_OK)
        return fail(error, error_size, "entity accepted MDL extent invalid", RECVX_ROOM_BAD_MODEL);
    const int present = parsed.object_offset != UINT32_MAX;
    uint16_t count = parsed.object_count;
    uint8_t status = parsed.status;
    if (!present) { count = 0; status = 0; }
    if (entity->model_object_offset != parsed.object_offset ||
        entity->model_object_count != count || entity->model_status != status ||
        entity->model_work_bytes != (uint32_t)count * 80u)
        return fail(error, error_size, "entity accepted MDL witness mismatch", RECVX_ROOM_BAD_MODEL);
    *model = parsed;
    *root_present = present;
    return RECVX_ROOM_OK;
}

typedef struct RoomEntityModelBinding {
    const RecvxRoomRuntimeView *room;
    uint32_t index;
    int item;
} RoomEntityModelBinding;

/* Immediate services for the original bhCalcModel root branch. The room
 * entity and O_WORK stay authoritative; no source actor entry or staging. */
static int room_model_set_link(RecvxRoomEntityState *state,
    const RecvxRoomObjectWork *parent_work, uint32_t parent_count,
    const RoomEntityModelBinding *binding, char *error, size_t error_size)
{
    if (binding && state->link_parent_kind == RECVX_ROOM_LINK_ENEMY) {
        const uint32_t slot = state->link_parent_index == 0u &&
            state->linked_enemy_slot != UINT32_MAX ? state->linked_enemy_slot : state->link_parent_index;
        if (!state->link_valid || state->link_enemy_identity.slot != slot)
            return fail(error,error_size,"entity enemy parent identity missing",RECVX_ROOM_REQUIRED);
        const int result = recvx_room_actor_graph_parent_joint(binding->room,
            state->link_enemy_identity,state->link_node,state->matrix);
        return result ? fail(error,error_size,"entity source parent joint required",result) : RECVX_ROOM_OK;
    }
    if (!state->link_valid || !parent_work || !parent_count || parent_count > 256u ||
        state->link_node >= parent_count)
        return fail(error, error_size, "entity active parent/node missing", RECVX_ROOM_BAD_MODEL);
    /* njSetMatrix loads all four vectors before stores; aliases are valid. */
    memmove(state->matrix, parent_work[state->link_node].matrix, sizeof(state->matrix));
    return RECVX_ROOM_OK;
}

static void room_model_translate(float matrix[16], float x, float y, float z)
{
    /* Existing native affine xyz seam; source VU fourth-lane parity is open. */
    for (unsigned axis = 0; axis < 3u; ++axis)
        matrix[12u + axis] += x * matrix[axis] + y * matrix[4u + axis] +
            z * matrix[8u + axis];
}

static void room_model_unit_rotation(float matrix[16])
{
    memset(matrix, 0, 12u * sizeof(float));
    matrix[0] = matrix[5] = matrix[10] = 1;
}

static void room_model_rotate_xyz(float matrix[16], int ax, int ay, int az)
{
    camera_rotate(matrix, 0, 1, az);
    camera_rotate(matrix, 2, 0, ay);
    camera_rotate(matrix, 1, 2, ax);
}

static void room_model_identity(float matrix[16])
{
    memset(matrix, 0, 16u * sizeof(float));
    matrix[0] = matrix[5] = matrix[10] = matrix[15] = 1;
}

static int room_model_tree(RecvxRoomEntityState *state,
    const RecvxRoomObjectPose *pose, uint32_t count, RecvxRoomObjectWork *work,
    const RoomEntityModelBinding *binding, char *error, size_t error_size)
{
    /* Check only once root operations have written authoritative storage,
     * even when every node is locked; retain root and accepted node prefixes. */
    for (unsigned i = 0; i < 16u; ++i)
        if (!isfinite(state->matrix[i]))
            return fail(error, error_size, "entity matrix nonfinite", RECVX_ROOM_BAD_MODEL);
    if (binding) {
        RecvxMldBlockView model;
        int root_present;
        const int result = recvx_room_entity_model_view(binding->room, binding->item,
            binding->index, &model, &root_present, error, error_size);
        if (result) return result;
        const RecvxRoomEntityView *entity = binding->item ?
            &binding->room->items[binding->index] : &binding->room->objects[binding->index];
        const RecvxRoomEntityState *owner = binding->item ?
            &binding->room->item_state[binding->index] : &binding->room->object_state[binding->index];
        if (!binding->room->object_work_bound)
            return fail(error, error_size, "bhCalcModel live room work owner required", RECVX_ROOM_REQUIRED);
        if (state != owner || pose != entity->pose || work != entity->object_work ||
            count != entity->model_object_count)
            return fail(error, error_size, "bhCalcModel entity work witness mismatch", RECVX_ROOM_BAD_MODEL);
        /* Realized ML_WORK exists even with zero nodes. The actual source tree
         * balances its matrix stack without reading either node/work array.
         * Root presence remains independent for the later source draw caller. */
        if (!count) return source_bhCalcTree(state->matrix, NULL, 0u, NULL, error, error_size);
    }
    if (!pose || !work || !count || count > 256u)
        return fail(error, error_size, "bhCalcModel model binding required", RECVX_ROOM_REQUIRED);
    return recvx_room_calc_tree_ordered(pose, count, work, state->matrix, error, error_size);
}

#include "room_calc_model.inc"

int recvx_room_calc_model_ordered(RecvxRoomEntityState *state,
    const RecvxRoomObjectPose *pose, uint32_t count, RecvxRoomObjectWork *work,
    const RecvxRoomObjectWork *parent_work, uint32_t parent_count,
    char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!state) return RECVX_ROOM_BAD_ARGUMENT;
    return source_bhCalcModel(state, pose, count, work, parent_work, parent_count,
        NULL, error, error_size);
}

int recvx_room_calc_entity_model_ordered(RecvxRoomRuntimeView *room,
    uint32_t index, int item, const RecvxRoomObjectWork *parent_work,
    uint32_t parent_count, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!room || (item != 0 && item != 1) ||
        room->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        room->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS ||
        index >= (item ? room->item_count : room->object_count))
        return RECVX_ROOM_BAD_ARGUMENT;
    if (!item && index < 4u)
        return fail(error, error_size, "bhCalcModel equipment owner required", RECVX_ROOM_REQUIRED);
    const RoomEntityModelBinding binding = {room, index, item};
    const RecvxRoomEntityView *entity = item ? &room->items[index] : &room->objects[index];
    RecvxRoomEntityState *state = item ? &room->item_state[index] : &room->object_state[index];
    /* Own accepted model/work is consumed only after the original root writes. */
    return source_bhCalcModel(state, entity->pose, entity->model_object_count,
        entity->object_work, parent_work, parent_count, &binding, error, error_size);
}

int recvx_room_entity_matrix(RecvxRoomEntityState *state,
                              const RecvxRoomObjectWork *linked_work, uint32_t linked_count,
                              char *error, size_t error_size)
{
    float matrix[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
    if (error && error_size) *error = 0;
    if (!state) return RECVX_ROOM_BAD_ARGUMENT;
    if (state->flags & 0x80u) {
        if (!state->link_valid || !linked_work || state->link_node >= linked_count)
            return fail(error, error_size, "entity active parent/node missing", RECVX_ROOM_BAD_MODEL);
        memcpy(matrix, linked_work[state->link_node].matrix, sizeof(matrix));
        for (unsigned axis = 0; axis < 3; ++axis)
            matrix[12u+axis] += state->link_offset[0]*matrix[axis] +
                state->link_offset[1]*matrix[4u+axis] + state->link_offset[2]*matrix[8u+axis];
        if (state->flags & 0x1000u) {
            /* njUnitRotPortion resets all three basis rows, not translation. */
            memset(matrix, 0, 12*sizeof(float));
            matrix[0] = matrix[5] = matrix[10] = 1;
        }
    } else if (state->flags & 0x1000u) {
        memcpy(matrix, state->matrix, sizeof(matrix));
    } else {
        memcpy(matrix+12, state->position, 3*sizeof(float));
    }
    if ((state->flags & 0x80u) || !(state->flags & 0x1000u)) {
        camera_rotate(matrix, 0, 1, state->angles[2]);
        camera_rotate(matrix, 2, 0, state->angles[1]);
        camera_rotate(matrix, 1, 2, state->angles[0]);
    }
    for (unsigned i = 0; i < 16; ++i)
        if (!isfinite(matrix[i]))
            return fail(error, error_size, "entity matrix nonfinite", RECVX_ROOM_BAD_MODEL);
    memcpy(state->matrix, matrix, sizeof(matrix));
    return RECVX_ROOM_OK;
}

int recvx_room_bind_node_flags(RecvxRoomRuntimeView *runtime, uint32_t *flags,
                                size_t capacity, char *error, size_t error_size)
{
    struct NodeBinding { RecvxRoomNodeFlags *view; uint32_t offset, size, count; };
    struct NodeBinding bindings[RECVX_ROOM_RUNTIME_MAX_ENEMIES*RECVX_ROOM_ENEMY_MAX_MODELS +
        RECVX_ROOM_RUNTIME_MAX_OBJECTS + RECVX_ROOM_RUNTIME_MAX_ITEMS];
    unsigned n = 0;
    size_t total = 0;
    if (error && error_size) *error = 0;
    if (!runtime || !runtime->resource || !runtime->resource->data ||
        runtime->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        runtime->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        runtime->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS)
        return RECVX_ROOM_BAD_ARGUMENT;
    for (unsigned i = 0; i < runtime->enemy_count; ++i) {
        RecvxRoomEnemyContainer *enemy = &runtime->enemy_models[i];
        if (enemy->model_count > RECVX_ROOM_ENEMY_MAX_MODELS) return RECVX_ROOM_BAD_MODEL;
        for (unsigned j = 0; j < enemy->model_count; ++j) {
            RecvxRoomEnemyModel *m = &enemy->models[j];
            bindings[n++] = (struct NodeBinding){&m->node_flags, m->offset, m->size, m->object_count};
        }
        if (enemy->model_count && runtime->enemy_pool_slot[i] >= runtime->enemy_pool_count)
            return RECVX_ROOM_BAD_MODEL;
    }
    for (unsigned group = 0; group < 2; ++group) {
        const unsigned count = group ? runtime->item_count : runtime->object_count;
        RecvxRoomEntityView *entities = group ? runtime->items : runtime->objects;
        for (unsigned i = group ? 0 : 4; i < count; ++i) {
            RecvxRoomEntityView *e = &entities[i];
            if (e->model_object_count)
                bindings[n++] = (struct NodeBinding){&e->node_flags, e->model_data_offset, e->model_size, e->model_object_count};
        }
    }
    for (unsigned i = 0; i < n; ++i) {
        if (bindings[i].view->values || bindings[i].view->count) return RECVX_ROOM_BAD_ARGUMENT;
        total += bindings[i].count;
    }
    if (total != runtime->object_work_count || capacity < total || (total && !flags))
        return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxRoomResourceView *resource = runtime->resource;
    /* Validate all models before publishing links or writing caller storage. */
    for (unsigned pass = 0; pass < 2; ++pass) {
        size_t cursor = 0;
        for (unsigned i = 0; i < n; ++i) {
            const struct NodeBinding *b = &bindings[i];
            RecvxMldBlockView block;
            if (!range_ok(b->offset, b->size, resource->size) ||
                recvx_effect_parse_mld(resource->data+b->offset, b->size, &block) ||
                block.object_count != b->count) return RECVX_ROOM_BAD_MODEL;
            for (unsigned node = 0; node < b->count; ++node) {
                RecvxMldObjectView object;
                if (recvx_effect_mld_object(&block, node, &object)) return RECVX_ROOM_BAD_MODEL;
                if (pass) flags[cursor+node] = object.eval_flags;
            }
            if (pass) { b->view->count = b->count; b->view->values = b->count ? flags+cursor : NULL; }
            cursor += b->count;
        }
    }
    for (unsigned i = 0; i < runtime->enemy_count; ++i)
        if (runtime->enemy_models[i].model_count)
            runtime->enemy_state[runtime->enemy_pool_slot[i]].active_nodes = &runtime->enemy_models[i].models[0].node_flags;
    for (unsigned i = 4; i < runtime->object_count; ++i)
        runtime->object_state[i].active_nodes = &runtime->objects[i].node_flags;
    for (unsigned i = 0; i < runtime->item_count; ++i)
        runtime->item_state[i].active_nodes = &runtime->items[i].node_flags;
    return RECVX_ROOM_OK;
}

int recvx_room_actor_enabled(const RecvxRoomEntityState *state)
{
    /* Shared active/sleep gate in bhDrawEnemy and bhDrawEneObject. Other
     * draw routing, links, model clipping and mdflg gates remain separate. */
    return state && (state->flags & 1u) && !(state->status_flags & 0x41000000u) &&
        !(state->model_flags & 1u);
}

int recvx_room_actor_render_enabled(const RecvxRoomEntityState *state, uint32_t system_flags)
{
    return recvx_room_actor_enabled(state) && !(state->flags & 0x80000000u) &&
        ((system_flags & 0x20u) || !(state->model_flags & 0x200u));
}

static void entity_pose(RecvxRoomEntityState *state, const RecvxRoomEntityView *entity, int enemy)
{
    state->position[0] = entity->x; state->position[1] = entity->y; state->position[2] = entity->z;
    state->angles[0] = enemy ? 0 : entity->ax;
    state->angles[1] = entity->ay;
    state->angles[2] = enemy ? 0 : entity->az;
}

int recvx_room_initialize_entity_flags(RecvxRoomRuntimeView *runtime)
{
    if (!runtime || runtime->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        runtime->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        runtime->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS) return RECVX_ROOM_BAD_ARGUMENT;
    for (unsigned i = 0; i < 31; ++i)
        if (!isfinite(runtime->state.grand[i])) return RECVX_ROOM_BAD_MODEL;
    for (unsigned i = 0; i < runtime->enemy_count; ++i) {
        const RecvxRoomEntityView *entity = &runtime->enemies[i];
        if ((entity->flags & 1u) &&
            (!isfinite(entity->x) || !isfinite(entity->y) || !isfinite(entity->z)))
            return RECVX_ROOM_BAD_MODEL;
    }
    memset(runtime->enemy_state, 0, sizeof(runtime->enemy_state));
    memset(runtime->actor_state, 0, sizeof(runtime->actor_state));
    memset(runtime->exp1_state, 0, sizeof(runtime->exp1_state));
    memset(runtime->exp1_valid, 0, sizeof(runtime->exp1_valid));
    memset(runtime->object_state, 0, sizeof(runtime->object_state));
    memset(runtime->item_state, 0, sizeof(runtime->item_state));
    memset(runtime->item_motion_state, 0, sizeof(runtime->item_motion_state));
    for (unsigned i = 0; i < 256; ++i) runtime->etc_item_index[i] = UINT16_MAX;
    memset(runtime->enemy_pool_slot, 0xff, sizeof(runtime->enemy_pool_slot));
    runtime->enemy_pool_count = 0;
    /* bhSetEnemy takes the first inactive pool slot; event opcodes separately
     * resolve rom->enep[index].wrk_no. Do not conflate these two indices. */
    for (uint32_t i = 0; i < runtime->enemy_count; ++i) {
        const RecvxRoomEntityView *entity = &runtime->enemies[i];
        if (!(entity->flags & 1u)) continue;
        const uint32_t slot = runtime->enemy_pool_count++;
        runtime->enemy_pool_slot[i] = slot;
        runtime->enemy_state[slot].flags = entity->flags | (entity->id > 40u ? 0x8000u : 0u);
        runtime->enemy_state[slot].model_flags = (entity->id > 40u ? 0x20u : 0u) |
            (entity->id > 90u ? 0x100u : 0u);
        entity_pose(&runtime->enemy_state[slot], entity, 1);
        RecvxRoomActorState *actor = &runtime->actor_state[slot];
        actor->id = entity->id;
        actor->type = entity->type;
        actor->model_version = entity->model_version;
        actor->pool_slot = slot;
        actor->floor = entity->floor;
        actor->motion_add = 65536;
        for (unsigned axis = 0; axis < 3; ++axis)
            actor->scale[axis] = actor->previous_scale[axis] = 1;
        if (entity->id >= 41 && entity->id <= 48) {
            const int8_t nodes[8] = {0,3,5,8,12,15,19,-1};
            memcpy(actor->clip_nodes, nodes, sizeof(nodes));
        } else if (entity->id >= 91 && entity->id <= 98) {
            const int8_t nodes[8] = {0,3,5,17,21,24,28,-1};
            memcpy(actor->clip_nodes, nodes, sizeof(nodes));
        }
        /* bhSetEnemy overwrites these two entries after its ID switch. */
        actor->clip_nodes[0] = 1;
        actor->clip_nodes[1] = -1;
        int floor_index = 2;
        for (unsigned f = 0; f < 31; ++f)
            if ((runtime->state.grand[f] != 0 || f == 2) &&
                entity->y >= runtime->state.grand[f]) floor_index = (int)f;
        actor->floor = (int8_t)(floor_index-2);
        if (actor->floor != entity->floor) actor->previous_floor = entity->floor;
        if (actor->id == 1u) {
            /* bhEne01 links exp1 to the same room-owned motion/model bank.
             * Keep the body as an explicit sidecar so Event can reproduce the
             * source's paired motion writes without inventing another pool. */
            runtime->exp1_state[slot] = *actor;
            runtime->exp1_state[slot].mode[0] = 0;
            runtime->exp1_state[slot].mode[1] = 0;
            runtime->exp1_state[slot].mode[2] = 0;
            runtime->exp1_state[slot].mode[3] = 0;
            runtime->exp1_state[slot].motion_number = 0;
            runtime->exp1_state[slot].frame = 0;
            runtime->exp1_state[slot].interpolation_count = 0;
            runtime->exp1_state[slot].interpolation_rate = 0;
            runtime->exp1_valid[slot] = 1u;
        }
    }
    /* bhSetRoom reserves object slots 0..3 for player equipment. */
    for (uint32_t i = 4; i < runtime->object_count; ++i) {
        runtime->object_state[i].flags = runtime->objects[i].flags;
        runtime->object_state[i].aspect_speed = (uint32_t)(int32_t)runtime->objects[i].speed;
        runtime->object_state[i].model_flags =
            (runtime->objects[i].flags & 0x80000000u ? 0x10u : 0u) |
            (runtime->objects[i].flags & 0x20000000u ? 0x40u : 0u);
        entity_pose(&runtime->object_state[i], &runtime->objects[i], 0);
    }
    for (uint32_t i = 0; i < runtime->item_count; ++i) {
        runtime->item_state[i].flags = runtime->items[i].flags;
        runtime->item_state[i].aspect_speed = (uint32_t)(int32_t)runtime->items[i].speed;
        runtime->item_state[i].item_highlight_flags = 0;
        runtime->item_state[i].item_light_counters[0] = 0;
        runtime->item_state[i].item_light_counters[1] = 0;
        runtime->item_state[i].item_light_counters[2] = 0;
        runtime->item_state[i].item_light_angle = 0;
        runtime->item_state[i].model_flags =
            (runtime->items[i].flags & 0x80000000u ? 0x10u : 0u) |
            (runtime->items[i].flags & 0x20000000u ? 0x40u : 0u);
        entity_pose(&runtime->item_state[i], &runtime->items[i], 0);
        RecvxRoomActorState *motion = &runtime->item_motion_state[i];
        motion->id = runtime->items[i].id;
        motion->type = runtime->items[i].type & 0xffu;
        motion->floor = runtime->items[i].floor;
        motion->model_version = runtime->items[i].model_version;
        motion->pool_slot = i; /* Item index, never an enemy pool slot. */
        motion->clip_nodes[0] = 0;
        motion->clip_nodes[1] = -1;
        for (unsigned axis = 0; axis < 3; ++axis)
            motion->scale[axis] = motion->previous_scale[axis] = 1;
    }
    return RECVX_ROOM_OK;
}

int recvx_room_bind_actor_motion(RecvxRoomRuntimeView *room, uint32_t record,
                                  RecvxRoomMotionBank *bank)
{
    if (!room || !bank || room->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        record >= room->enemy_count || room->enemy_pool_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        room->enemy_pool_slot[record] >= room->enemy_pool_count ||
        bank->slot_count > RECVX_ROOM_MOTION_SLOTS || bank->loaded_count > bank->slot_count)
        return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRoomActorState *actor = &room->actor_state[room->enemy_pool_slot[record]];
    if (actor->id != room->enemies[record].id ||
        actor->pool_slot != room->enemy_pool_slot[record] ||
        actor->motion_bank || actor->previous_motion_bank || room->motion.enemy_banks[record])
        return RECVX_ROOM_BAD_ARGUMENT;
    actor->motion_bank = actor->previous_motion_bank = bank;
    room->motion.enemy_banks[record] = bank;
    return RECVX_ROOM_OK;
}

#include "room_light_init.inc"

int recvx_room_initialize_lights(RecvxRoomRuntimeView *room)
{
    if (!room || !room->resource || !room->resource->data ||
        room->light_count > RECVX_ROOM_RUNTIME_MAX_LIGHTS)
        return RECVX_ROOM_BAD_ARGUMENT;
    source_bhInitLightRuntime(room);
    for (unsigned i=0;i<room->light_count;++i) room->lights[i].weapon_flash=0;
    return RECVX_ROOM_OK;
}

int recvx_room_build_runtime(const RecvxRoomResourceView *view,
                             RecvxRoomRuntimeView *runtime,
                             char *error, size_t error_size)
{
    const unsigned char *root;
    uint32_t cursor;
    uint32_t model_count;
    uint32_t model_pointers[1u + RECVX_ROOM_RUNTIME_MAX_ENEMIES +
                             RECVX_ROOM_RUNTIME_MAX_OBJECTS + RECVX_ROOM_RUNTIME_MAX_ITEMS];
    uint32_t model_pointer_count = 0;
    if (error && error_size) *error = 0;
    if (!view || !runtime || !view->data)
        return fail(error, error_size, "invalid room runtime arguments", RECVX_ROOM_BAD_ARGUMENT);
    memset(runtime, 0, sizeof(*runtime));
    runtime->resource = view;
    runtime->root_offset = view->root_offset;
    runtime->data_offset = view->data_offset;
    runtime->event_offset = view->event_offset;
    runtime->texture_offset = view->texture_offset;
    runtime->enemy_count = view->counts[2];
    runtime->object_count = view->counts[3];
    runtime->item_count = view->counts[4];
    runtime->light_count = view->counts[1];
    runtime->event_light_count = view->counts[13];
    runtime->state.position_count = view->counts[9];
    if (runtime->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        runtime->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        runtime->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS ||
        runtime->light_count > RECVX_ROOM_RUNTIME_MAX_LIGHTS ||
        runtime->event_light_count > RECVX_ROOM_RUNTIME_MAX_LIGHTS)
        return fail(error, error_size, "room runtime entity count exceeds host capacity", RECVX_ROOM_BAD_OFFSET);
    if (runtime->state.position_count > RECVX_ROOM_RUNTIME_MAX_POSITIONS)
        return fail(error, error_size, "room position count exceeds host capacity", RECVX_ROOM_BAD_OFFSET);
    root = view->data + view->root_offset;
    /* ROM_WORK scalar state starts at +0x100.  The embedded ML_WORK pointer
     * fields are skipped; visual/environment values are copied explicitly. */
    runtime->state.flags = u32(root + 0x100u);
    runtime->state.background_color = u32(root + 0x104u);
    runtime->state.fog_color = u32(root + 0x108u);
    runtime->state.fog_near = f32(root + 0x10Cu);
    runtime->state.fog_far = f32(root + 0x110u);
    runtime->state.width = f32(root + 0x114u);
    runtime->state.height = f32(root + 0x118u);
    runtime->state.depth = f32(root + 0x11Cu);
    for (unsigned i = 0; i < 32u; ++i)
        runtime->state.grand[i] = f32(root + 0x120u + i * 4u);
    runtime->state.grand[31] = 0; /* bhSetRoom's sentinel, host copy only. */
    for (unsigned i = 0; i < 128u; ++i)
        runtime->state.fog[i] = f32(root + 0x1B8u + i * 4u);
    for (unsigned i = 0; i < 4u; ++i) {
        runtime->state.ambient[i][0] = f32(root + 0x3BCu + i * 4u);
        runtime->state.ambient[i][1] = f32(root + 0x3CCu + i * 4u);
        runtime->state.ambient[i][2] = f32(root + 0x3DCu + i * 4u);
    }
    runtime->state.ambient_room = root[0x3B8u];
    runtime->state.ambient_character = root[0x3B9u];
    runtime->state.ambient_object = root[0x3BAu];
    runtime->state.ambient_item = root[0x3BBu];
    if (!range_ok(u32(root + 0x24u), (size_t)runtime->state.position_count * 0x10u, view->size))
        return fail(error, error_size, "room position records out of bounds", RECVX_ROOM_BAD_OFFSET);
    for (uint32_t i = 0; i < runtime->state.position_count; ++i) {
        const unsigned char *raw = view->data + u32(root + 0x24u) + (size_t)i * 0x10u;
        runtime->state.positions[i].x = f32(raw);
        runtime->state.positions[i].y = f32(raw + 4u);
        runtime->state.positions[i].z = f32(raw + 8u);
        runtime->state.positions[i].angle_y = (int32_t)u32(raw + 12u);
    }
    if (!range_ok(u32(root + 8u), (size_t)runtime->enemy_count * 0x24u, view->size) ||
        !range_ok(u32(root + 12u), (size_t)runtime->object_count * 0x24u, view->size) ||
        !range_ok(u32(root + 16u), (size_t)runtime->item_count * 0x24u, view->size))
        return fail(error, error_size, "room entity records out of bounds", RECVX_ROOM_BAD_OFFSET);
    for (uint32_t i = 0; i < runtime->enemy_count; ++i)
        if (room_entity_decode(view->data + u32(root + 8u) + (size_t)i * 0x24u,
                               0x24u, &runtime->enemies[i], error, error_size) != RECVX_ROOM_OK)
            return RECVX_ROOM_BAD_OFFSET;
    for (uint32_t i = 0; i < runtime->object_count; ++i)
        if (room_entity_decode(view->data + u32(root + 12u) + (size_t)i * 0x24u,
                               0x24u, &runtime->objects[i], error, error_size) != RECVX_ROOM_OK)
            return RECVX_ROOM_BAD_OFFSET;
    for (uint32_t i = 0; i < runtime->item_count; ++i)
        if (room_entity_decode(view->data + u32(root + 16u) + (size_t)i * 0x24u,
                               0x24u, &runtime->items[i], error, error_size) != RECVX_ROOM_OK)
            return RECVX_ROOM_BAD_OFFSET;

    if (recvx_room_initialize_entity_flags(runtime))
        return fail(error, error_size, "room entity flags initialization failed", RECVX_ROOM_BAD_ARGUMENT);

    /* ROM_WORK::lgtp points at fixed 0xe0-byte LGT_WORK records. The final
     * three fields are host pointers in the PS2 layout and are intentionally
     * excluded. Decode authored values here; FinishRoom owns bhInitLight. */
    if (!range_ok(u32(root + 4u), (size_t)runtime->light_count * 0xe0u, view->size))
        return fail(error, error_size, "room light records out of bounds", RECVX_ROOM_BAD_OFFSET);
    if (!range_ok(u32(root + 0x3cu), (size_t)runtime->event_light_count * 0xe0u, view->size))
        return fail(error, error_size, "room event light records out of bounds", RECVX_ROOM_BAD_OFFSET);
    for (uint32_t entry = 0; entry < runtime->light_count + runtime->event_light_count; ++entry) {
        const int event = entry >= runtime->light_count;
        const uint32_t i = event ? entry - runtime->light_count : entry;
        const unsigned char *raw = view->data + u32(root + (event ? 0x3cu : 4u)) + (size_t)i * 0xe0u;
        RecvxRoomLightView *light = event ? &runtime->event_lights[i] : &runtime->lights[i];
        light->flags = u32(raw + 0x00u);
        light->type = u32(raw + 0x04u);
        light->aspect_speed = (int32_t)u32(raw + 0x08u);
        light->link_flags = (int32_t)u32(raw + 0x0Cu);
        light->link_number = (int32_t)u32(raw + 0x10u);
        light->link_object = (int32_t)u32(raw + 0x14u);
        light->source = (int32_t)u32(raw + 0x18u);
        light->px = f32(raw + 0x1Cu); light->py = f32(raw + 0x20u); light->pz = f32(raw + 0x24u);
        light->lx = f32(raw + 0x28u); light->ly = f32(raw + 0x2Cu); light->lz = f32(raw + 0x30u);
        light->vx = f32(raw + 0x34u); light->vy = f32(raw + 0x38u); light->vz = f32(raw + 0x3Cu);
        light->spot = f32(raw + 0x40u); light->diffuse = f32(raw + 0x44u); light->ambient = f32(raw + 0x48u);
        light->r = f32(raw + 0x4Cu); light->g = f32(raw + 0x50u); light->b = f32(raw + 0x54u);
        light->near_range = f32(raw + 0x58u); light->far_range = f32(raw + 0x5Cu);
        light->inner_angle = (int32_t)u32(raw + 0x60u); light->outer_angle = (int32_t)u32(raw + 0x64u);
        light->ax = (int32_t)u32(raw + 0x68u); light->ay = (int32_t)u32(raw + 0x6Cu); light->az = (int32_t)u32(raw + 0x70u);
        /* Authored ordinary/event control values; initialization is separate. */
        light->mode = u32(raw + 0x74u);
        light->ct0 = (int32_t)u32(raw + 0x78u);
        light->ct1 = (int32_t)u32(raw + 0x7cu);
        light->ct2 = (int32_t)u32(raw + 0x80u);
        light->ct3 = (int32_t)u32(raw + 0x84u);
        light->initialized = 1u;
        for (unsigned axis = 0; axis < 3; ++axis) {
            light->work_position[axis] = f32(raw + 0x88u + axis * 4u);
            light->work_direction[axis] = f32(raw + 0x94u + axis * 4u);
            light->work_color[axis] = f32(raw + 0xACu + axis * 4u);
        }
        light->work_near_range = f32(raw + 0xB8u); light->work_far_range = f32(raw + 0xBCu);
        for (unsigned axis=0;axis<3;++axis)
            light->work_angles[axis]=(int32_t)u32(raw+0xC8u+axis*4u);
        light->work_spot=f32(raw+0xA0u);
        light->work_diffuse=f32(raw+0xA4u);
        light->work_ambient=f32(raw+0xA8u);
        light->work_inner_angle=(int32_t)u32(raw+0xC0u);
        light->work_outer_angle=(int32_t)u32(raw+0xC4u);
    }

    model_count = view->model.object_count;
    if (model_count > RECVX_ROOM_RUNTIME_MAX_MODELS)
        return fail(error, error_size, "room model count exceeds host capacity", RECVX_ROOM_BAD_MODEL);
    for (uint32_t i = 0; i < model_count; ++i) {
        RecvxMldObjectView object;
        RecvxCnkModelView model = {0};
        RecvxRoomModelLinkView *dst = &runtime->models[i];
        /* A transform-only NJS object still owns its child/sibling links.
         * Decode CNK storage only when the authored model pointer exists. */
        model.vlist_offset = UINT32_MAX;
        model.plist_offset = UINT32_MAX;
        if (recvx_effect_mld_object(&view->model, i, &object) != RECVX_EFFECT_OK ||
            (object.model_offset != UINT32_MAX &&
             recvx_effect_mld_model(&view->model, &object, &model) != RECVX_EFFECT_OK))
            return fail(error, error_size, "room model link invalid", RECVX_ROOM_BAD_MODEL);
        dst->eval_flags = object.eval_flags;
        dst->model_data_offset = object.model_offset;
        dst->child_offset = object.child_offset;
        dst->sibling_offset = object.sibling_offset;
        dst->vertex_stream_offset = model.vlist_offset;
        dst->primitive_stream_offset = model.plist_offset;
        dst->center_x = model.center_x;
        dst->center_y = model.center_y;
        dst->center_z = model.center_z;
        dst->radius = model.radius;
        dst->relative_data = model.relative_data;
    }
    {
        model_pointers[model_pointer_count++] = view->model_offset;
        if (room_model_work(view, view->model_offset, model_pointers, model_pointer_count,
                            &runtime->models[0].object_count, &runtime->models[0].header_status,
                            &runtime->models[0].object_work_bytes, NULL, NULL)) {
            runtime->models[0].header_valid = 1u;
            runtime->model_work_bytes = runtime->models[0].object_work_bytes;
            runtime->total_model_work_bytes += runtime->models[0].object_work_bytes;
            ++runtime->mld_valid_count;
        } else {
            ++runtime->mld_invalid_count;
        }
    }
    runtime->model_count = model_count;

    /* bhFinishRoom reads the motion table from RDT_WORK::hed02. Keep only
     * validated offsets; animation/MNB realization remains a later service. */
    /* RDT_WORK is the file header at byte zero; ROM_WORK begins at
     * root_offset.  hed02 therefore comes from the former, not the latter. */
    runtime->motion.table_offset = view->motion_offset;
    runtime->motion.entry_count = runtime->enemy_count + 3u;
    if (runtime->motion.entry_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES + 3u ||
        !range_ok(runtime->motion.table_offset,
                  (size_t)runtime->motion.entry_count * 4u, view->size))
        return fail(error, error_size, "room motion table out of bounds", RECVX_ROOM_BAD_OFFSET);
    for (uint32_t i = 0; i < runtime->enemy_count; ++i) {
        const uint32_t offset = u32(view->data + runtime->motion.table_offset + i * 4u);
        runtime->motion.enemy_offsets[i] = offset;
        if (offset == 0u) {
            ++runtime->motion.zero_entries;
        } else if (offset == UINT32_MAX) {
            return fail(error, error_size, "room enemy motion null sentinel malformed", RECVX_ROOM_BAD_OFFSET);
        } else if (range_ok(offset, 4u, view->size)) {
            ++runtime->motion.valid_entries;
        } else {
            return fail(error, error_size, "room enemy motion offset out of bounds", RECVX_ROOM_BAD_OFFSET);
        }
    }
    runtime->motion.room_offset = u32(view->data + runtime->motion.table_offset + runtime->enemy_count * 4u);
    runtime->motion.msp_offset = u32(view->data + runtime->motion.table_offset + (runtime->enemy_count + 1u) * 4u);
    runtime->motion.lsp_offset = u32(view->data + runtime->motion.table_offset + (runtime->enemy_count + 2u) * 4u);
    {
        const uint32_t offsets[] = {runtime->motion.room_offset,
                                    runtime->motion.msp_offset,
                                    runtime->motion.lsp_offset};
        for (unsigned i = 0; i < 3; ++i)
            if (offsets[i] != 0u && offsets[i] != UINT32_MAX &&
                !range_ok(offsets[i], 4u, view->size)) {
                if (error && error_size)
                    snprintf(error, error_size, "room motion auxiliary offset out of bounds: 0x%08x", offsets[i]);
                return RECVX_ROOM_BAD_OFFSET;
            }
    }

    if (!range_ok(view->data_offset, 4u, view->size))
        return fail(error, error_size, "room model pointer table truncated", RECVX_ROOM_TRUNCATED);
    cursor = view->data_offset + 4u;
    for (uint32_t i = 0; i < runtime->enemy_count; ++i) {
        if (runtime->enemies[i].flags & 1u) {
            if (!range_ok(cursor, 4u, view->size))
                return fail(error, error_size, "room enemy model table truncated", RECVX_ROOM_TRUNCATED);
            runtime->enemies[i].model_data_offset = u32(view->data + cursor);
            model_pointers[model_pointer_count++] = runtime->enemies[i].model_data_offset;
            cursor += 4u;
        }
    }
    for (uint32_t i = 4u; i < runtime->object_count; ++i) {
        if (!range_ok(cursor, 4u, view->size))
            return fail(error, error_size, "room object model table truncated", RECVX_ROOM_TRUNCATED);
        runtime->objects[i].model_data_offset = u32(view->data + cursor);
        model_pointers[model_pointer_count++] = runtime->objects[i].model_data_offset;
        if (runtime->objects[i].model_data_offset != 0u &&
            runtime->objects[i].model_data_offset != UINT32_MAX)
            ++runtime->object_link_count;
        cursor += 4u;
    }
    for (uint32_t i = 0; i < runtime->item_count; ++i) {
        if (!range_ok(cursor, 4u, view->size))
            return fail(error, error_size, "room item model table truncated", RECVX_ROOM_TRUNCATED);
        runtime->items[i].model_data_offset = u32(view->data + cursor);
        model_pointers[model_pointer_count++] = runtime->items[i].model_data_offset;
        if (runtime->items[i].model_data_offset != 0u &&
            runtime->items[i].model_data_offset != UINT32_MAX)
            ++runtime->item_link_count;
        cursor += 4u;
    }

    /* bhSetEneMdl consumes a container, not an MDL header. Bound every block
     * by the next room data pointer before building bhKeepObjWork requirements. */
    for (uint32_t i = 0; i < runtime->enemy_count; ++i) {
        RecvxRoomEnemyContainer *container = &runtime->enemy_models[i];
        const uint32_t offset = runtime->enemies[i].model_data_offset;
        uint32_t end = (uint32_t)view->size;
        if (!(runtime->enemies[i].flags & 1u)) continue;
        for (uint32_t j = 0; j < model_pointer_count; ++j)
            if (model_pointers[j] > offset && model_pointers[j] < end) end = model_pointers[j];
        if (recvx_room_enemy_container(view, offset, end, container, error, error_size) != 0)
            return RECVX_ROOM_BAD_MODEL;
        runtime->enemies[i].model_work_bytes = container->object_count * sizeof(RecvxRoomObjectWork);
        runtime->enemy_model_work_bytes += runtime->enemies[i].model_work_bytes;
        runtime->total_model_work_bytes += runtime->enemies[i].model_work_bytes;
        runtime->object_work_count += container->object_count;
        runtime->mld_valid_count += container->model_count;
    }
    for (uint32_t i = 4u; i < runtime->object_count; ++i) {
        if (runtime->objects[i].model_data_offset == 0u ||
            runtime->objects[i].model_data_offset == UINT32_MAX)
            continue;
        if (room_object_model_work(view, &runtime->objects[i], model_pointers, model_pointer_count)) {
            const uint32_t count = runtime->objects[i].model_object_count;
            runtime->objects[i].model_header_valid = 1u;
            runtime->object_model_work_bytes += runtime->objects[i].model_work_bytes;
            runtime->total_model_work_bytes += runtime->objects[i].model_work_bytes;
            runtime->object_work_count += count;
            ++runtime->mld_valid_count;
        } else {
            ++runtime->mld_invalid_count;
            if (error && error_size) snprintf(error,error_size,
                "room object MDL/SKIN invalid: record=%u id=%u offset=0x%08x",
                i,(unsigned)runtime->objects[i].id,runtime->objects[i].model_data_offset);
            return RECVX_ROOM_BAD_MODEL;
        }
    }
    for (uint32_t i = 0; i < runtime->item_count; ++i) {
        uint16_t count; uint8_t status; uint32_t bytes;
        if (runtime->items[i].model_data_offset == 0u ||
            runtime->items[i].model_data_offset == UINT32_MAX)
            continue;
        if (room_model_work(view, runtime->items[i].model_data_offset,
                            model_pointers, model_pointer_count, &count, &status, &bytes,
                            &runtime->items[i].model_size,
                            &runtime->items[i].model_object_offset)) {
            runtime->items[i].model_object_count = count;
            runtime->items[i].model_status = status;
            runtime->items[i].model_header_valid = 1u;
            runtime->items[i].model_work_bytes = align16_u32(bytes);
            runtime->item_model_work_bytes += runtime->items[i].model_work_bytes;
            runtime->total_model_work_bytes += runtime->items[i].model_work_bytes;
            runtime->object_work_count += count;
            ++runtime->mld_valid_count;
        } else {
            ++runtime->mld_invalid_count;
            return fail(error, error_size, "room item MDL realization pending/invalid", RECVX_ROOM_BAD_MODEL);
        }
    }

    if (recvx_room_event_view(view, &runtime->event, error, error_size))
        return RECVX_ROOM_BAD_OFFSET;
    runtime->event_pointer_valid = 1u;

    if (!range_ok(view->texture_offset, 4u, view->size))
        return fail(error, error_size, "room texture table out of bounds", RECVX_ROOM_BAD_OFFSET);
    runtime->texture_count = u32(view->data + view->texture_offset);
    if (runtime->texture_count > RECVX_ROOM_RUNTIME_MAX_TEXTURES)
        return fail(error, error_size, "room texture count exceeds host capacity", RECVX_ROOM_BAD_OFFSET);
    for (uint32_t i = 0; i < runtime->texture_count; ++i) {
        if (recvx_room_texture_info(view, i, &runtime->textures[i].info,
                                    error, error_size) == RECVX_ROOM_OK) {
            ++runtime->registered_texture_count;
        } else {
            /* The PS2 table may retain unused slots or platform-specific
             * entries. Keep the table count source-derived while registering
             * only validated TIM2 records for the host texture service. */
            memset(&runtime->textures[i], 0, sizeof(runtime->textures[i]));
        }
    }
    {
        const int owner_result = room_build_texture_owner_map(runtime, error, error_size);
        if (owner_result != RECVX_ROOM_OK) return owner_result;
    }
    return RECVX_ROOM_OK;
}

int recvx_room_build_runtime_pending(const RecvxRoomResourceView *view,
    RecvxRoomRuntimeView *runtime, char *error, size_t error_size)
{
    const int result = recvx_room_build_runtime(view, runtime, error, error_size);
    if (result) return result;
    /* Only immutable source operands are available before FinishRoom. A zero
     * published offset here must never be mistaken for source NULL. */
    runtime->motion.source_msp_offset = runtime->motion.msp_offset;
    runtime->motion.source_lsp_offset = runtime->motion.lsp_offset;
    runtime->motion.msp_offset = runtime->motion.lsp_offset = 0;
    runtime->motion.streams_pending = 1;
    return RECVX_ROOM_OK;
}

static int room_texture_info_at(const RecvxRoomResourceView *view, uint32_t offset,
                                RecvxRoomTextureInfo *info, char *error, size_t error_size)
{
    const unsigned char *data;
    if (error && error_size) *error = 0;
    if (!view || !view->data || !info)
        return fail(error, error_size, "invalid room texture arguments", RECVX_ROOM_BAD_ARGUMENT);
    data = view->data;
    if (offset > view->size || !range_ok(offset, 32u + 0x98u, view->size) ||
        memcmp(data + offset, "TIM2", 4) != 0)
        return fail(error, error_size, "room texture TIM2 header invalid", RECVX_ROOM_BAD_CHUNK);
    memset(info, 0, sizeof(*info));
    info->offset = offset;
    const size_t payload = offset + 32u;
    info->global_index = u32(data + payload + 8u);
    info->total_size = u32(data + payload + 0x80u);
    info->clut_size = u32(data + payload + 0x84u);
    info->image_size = u32(data + payload + 0x88u);
    info->header_size = u16(data + payload + 0x8Cu);
    info->clut_colors = u16(data + payload + 0x8Eu);
    info->pict_format = data[payload + 0x90u];
    info->org_color_type = data[payload + 0x0Cu];
    info->clut_type = data[payload + 0x92u];
    info->image_type = data[payload + 0x93u];
    info->width = u16(data + payload + 0x94u);
    info->height = u16(data + payload + 0x96u);
    if (info->header_size < 0x80u || info->total_size < info->header_size ||
        info->image_size > info->total_size || info->clut_size > info->total_size ||
        (uint64_t)info->header_size + info->image_size + info->clut_size > info->total_size ||
        !range_ok(payload, 0x80u + info->total_size, view->size) ||
        u32(data + offset + 4u) < 0x80ull + info->total_size)
        return fail(error, error_size, "room texture TIM2 payload invalid", RECVX_ROOM_BAD_CHUNK);
    return RECVX_ROOM_OK;
}

int recvx_room_texture_info(const RecvxRoomResourceView *view, uint32_t texture_index,
                            RecvxRoomTextureInfo *info, char *error, size_t error_size)
{
    uint32_t count;
    if (!view || !view->data || !info || !range_ok(view->texture_offset, 4u, view->size))
        return fail(error, error_size, "room texture table header invalid", RECVX_ROOM_BAD_ARGUMENT);
    count = u32(view->data + view->texture_offset);
    if (texture_index >= count || count > 1024u ||
        !range_ok((size_t)view->texture_offset + 4u, (size_t)count * 4u, view->size))
        return fail(error, error_size, "room texture index/table out of bounds", RECVX_ROOM_BAD_OFFSET);
    return room_texture_info_at(view, u32(view->data + view->texture_offset + 4u + texture_index*4u),
                                info, error, error_size);
}

int recvx_room_model_texture_stream(const RecvxRoomResourceView *view,
    const RecvxMldBlockView *model, uint32_t stream_index, uint32_t *offset,
    size_t *end_offset, uint32_t *name_count, char *error, size_t error_size)
{
    RecvxMldBlockView block;
    uint32_t count, table_count, names;
    size_t cursor, end;
    if (error && error_size) *error = 0;
    if (!offset || !end_offset || !name_count || !view || !view->data || !model ||
        recvx_effect_parse_mld(model->data, model->size, &block) != RECVX_EFFECT_OK ||
        block.texture_offset == UINT32_MAX ||
        !range_ok(16ull+block.texture_offset, 8u, block.size) ||
        !range_ok(view->texture_offset, 8u, view->size))
        return fail(error, error_size, "room main texture list invalid", RECVX_ROOM_BAD_OFFSET);
    count = u32(block.data + 16u + block.texture_offset + 4u);
    names = u32(block.data + 16u + block.texture_offset);
    if (!count || count > 256u || !range_ok(16ull+names, count*12u, block.size))
        return fail(error, error_size, "room texture names/count invalid", RECVX_ROOM_BAD_OFFSET);
    table_count = u32(view->data+view->texture_offset);
    if (!table_count || table_count > 1024u || stream_index >= table_count ||
        !range_ok((size_t)view->texture_offset+4u, table_count*4u, view->size))
        return fail(error, error_size, "room texture stream table invalid", RECVX_ROOM_BAD_OFFSET);
    cursor = u32(view->data+view->texture_offset+4u+stream_index*4u);
    end = view->size;
    for (uint32_t i = 0; i < table_count; ++i) {
        const size_t candidate = u32(view->data+view->texture_offset+4u+i*4u);
        if (candidate > cursor && candidate < end) end = candidate;
    }
    if (!range_ok(cursor, 4u, end))
        return fail(error, error_size, "room texture stream offset invalid", RECVX_ROOM_BAD_OFFSET);
    /* Operand admission only. Live registration consumes each descriptor in
     * source order; a malformed later chunk must not erase earlier writes. */
    *offset = (uint32_t)cursor; *end_offset = end; *name_count = count;
    return RECVX_ROOM_OK;
}

int recvx_room_model_textures(const RecvxRoomResourceView *view, const RecvxMldBlockView *model,
                               uint32_t stream_index, RecvxRoomTextureSet *set,
                               char *error, size_t error_size)
{
    uint32_t offset, count;
    size_t cursor, end;
    if (!set) return RECVX_ROOM_BAD_ARGUMENT;
    memset(set, 0, sizeof(*set));
    const int result = recvx_room_model_texture_stream(view, model, stream_index,
        &offset, &end, &count, error, error_size);
    if (result) return result;
    cursor = offset;
    for (uint32_t i = 0; i < count; ++i) {
        if (!range_ok(cursor, 32u, end) ||
            room_texture_info_at(view, (uint32_t)cursor, &set->textures[i], error, error_size) != 0 ||
            !range_ok(cursor+32u, u32(view->data+cursor+4u), end))
            return fail(error, error_size, "room main TIM2 stream invalid/unsupported", RECVX_ROOM_BAD_CHUNK);
        /* RM_0000 uses one TIM2 per texture name. PLI streams
         * require palette-bank registration, and are deliberately rejected. */
        if (set->textures[i].pict_format != 1u && set->textures[i].pict_format != 2u &&
            set->textures[i].pict_format != 3u && set->textures[i].pict_format != 9u &&
            set->textures[i].pict_format != 16u)
            return fail(error, error_size, "room main texture palette lane pending", RECVX_ROOM_BAD_CHUNK);
        cursor += 32u + u32(view->data+cursor+4u);
    }
    /* The last RDX texture stream may end with only the terminal code.
     * No size/payload is consumed for that terminal; never read beyond EOF. */
    const int compact_end = cursor <= end && end - cursor == 4u;
    if (!range_ok(cursor, 4u, end) || u32(view->data+cursor) != UINT32_MAX ||
        (!compact_end && (!range_ok(cursor, 32u, end) || u32(view->data+cursor+4u) != 0u)))
        return fail(error, error_size, "room main texture count/terminator mismatch", RECVX_ROOM_BAD_CHUNK);
    set->count = count;
    return RECVX_ROOM_OK;
}

/* Source stream zero is consumed even for a NULL TEXLIST. Require the
 * matching empty archive entry before accepting an untextured main MDL.
 * The room renderer still rejects any textured primitive without a slot. */
static int room_main_empty_stream(const RecvxRoomResourceView *view)
{
    if (!view || !view->data || !view->model.data || view->model.texture_offset != UINT32_MAX ||
        !range_ok(view->texture_offset, 8u, view->size)) return 0;
    const unsigned char *table=view->data+view->texture_offset;
    const uint32_t count=u32(table), first=u32(table+4u);
    if (!count || count>RECVX_ROOM_RUNTIME_MAX_TEXTURES ||
        !range_ok(view->texture_offset,4u+4u*count,view->size) ||
        first<view->texture_offset+4ull+4ull*count || !range_ok(first,8u,view->size) ||
        (count>1u && (u32(table+8u)<first+8ull || u32(table+8u)>view->size))) return 0;
    return u32(view->data+first)==UINT32_MAX && !u32(view->data+first+4u);
}

int recvx_room_main_textures(const RecvxRoomResourceView *view, RecvxRoomTextureSet *set,
                             char *error, size_t error_size)
{
    if (set && room_main_empty_stream(view)) {
        memset(set,0,sizeof(*set));
        if (error && error_size) *error=0;
        return RECVX_ROOM_OK;
    }
    return recvx_room_model_textures(view, view ? &view->model : NULL, 0, set, error, error_size);
}

static int room_entity_texture_stream(const RecvxRoomRuntimeView *runtime,
    int item, unsigned index, uint32_t *stream, char *error, size_t error_size)
{
    uint32_t next = 1;
    if (!runtime || !runtime->resource || !runtime->resource->data || !stream || item < 0 || item > 2 ||
        (item < 2 && index >= (item ? runtime->item_count : runtime->object_count)) ||
        runtime->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        runtime->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        runtime->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS)
        return fail(error,error_size,"invalid entity texture owner",RECVX_ROOM_BAD_ARGUMENT);
    if (runtime->model_texture_owner_map_valid && item == 2) {
        *stream = runtime->texture_owner_stream_count;
        return RECVX_ROOM_OK;
    }
    if (runtime->model_texture_owner_map_valid && item < 2) {
        const uint32_t cached = item ? runtime->item_texture_stream[index] :
            runtime->object_texture_stream[index];
        if (cached == UINT32_MAX)
            return fail(error, error_size, "entity texture owner not found", RECVX_ROOM_REQUIRED);
        *stream = cached;
        return RECVX_ROOM_OK;
    }
    /* Count registrations once; a legal texture-less component need not have
     * a drawable owner merely to locate the later object/item streams. */
    const int owner_result = room_enemy_texture_stream(runtime, UINT32_MAX, 0,
        &next, NULL, NULL, error, error_size);
    if (owner_result != RECVX_ROOM_OK) return owner_result;
    return room_entity_texture_walk(runtime, item, index, stream, NULL, next, error, error_size);
}

static int room_entity_texture_walk(const RecvxRoomRuntimeView *runtime,
    int item, unsigned index, uint32_t *stream, RecvxRoomRuntimeView *building,
    uint32_t next, char *error, size_t error_size)
{
    const RecvxRoomResourceView *room = runtime->resource;
    for (unsigned group=0;group<2u && group<=(unsigned)item;++group) {
        uint16_t ids[RECVX_ROOM_RUNTIME_MAX_OBJECTS];
        uint32_t streams[RECVX_ROOM_RUNTIME_MAX_OBJECTS];
        unsigned used=0;
        const RecvxRoomEntityView *entities=group?runtime->items:runtime->objects;
        unsigned count=group?runtime->item_count:runtime->object_count;
        for (unsigned i=group?0:4;i<count;++i) {
            const RecvxRoomEntityView *entity=&entities[i];
            RecvxMldBlockView block={0};
            if (entity->model_data_offset==UINT32_MAX || !entity->model_size) continue;
            if (!range_ok(entity->model_data_offset,entity->model_size,room->size) ||
                recvx_effect_parse_mld(room->data+entity->model_data_offset,entity->model_size,&block))
                return fail(error,error_size,"entity texture model invalid",RECVX_ROOM_BAD_MODEL);
            if (block.texture_offset==UINT32_MAX) continue;
            unsigned owner=0;
            for (;owner<used;++owner) if(ids[owner]==entity->id) break;
            if(owner==used) {
                if (building && (next >= runtime->texture_count ||
                    next >= RECVX_ROOM_RUNTIME_MAX_TEXTURES))
                    return fail(error,error_size,"entity texture stream unavailable",RECVX_ROOM_BAD_OFFSET);
                ids[used]=entity->id; streams[used++]=next;
                if (building) building->model_texture_owner[next] = block;
                ++next;
            }
            if (building) {
                if (group) building->item_texture_stream[i] = streams[owner];
                else building->object_texture_stream[i] = streams[owner];
            }
            if(group==(unsigned)item && i==index) {
                if(streams[owner]>=runtime->texture_count)
                    return fail(error,error_size,"entity texture stream unavailable",RECVX_ROOM_BAD_OFFSET);
                *stream=streams[owner];return RECVX_ROOM_OK;
            }
        }
    }
    if (item == 2) { *stream = next; return RECVX_ROOM_OK; }
    return fail(error,error_size,"entity has no texture owner",RECVX_ROOM_REQUIRED);
}

int recvx_room_entity_texture_stream(const RecvxRoomRuntimeView *runtime,
    int item, unsigned index, uint32_t *stream, char *error, size_t error_size)
{
    if (item != 0 && item != 1) return RECVX_ROOM_BAD_ARGUMENT;
    return room_entity_texture_stream(runtime, item, index, stream, error, error_size);
}

int recvx_room_model_texture_plan(const RecvxRoomRuntimeView *runtime,
    RecvxMldBlockView *models, unsigned capacity, uint32_t *count,
    char *error, size_t error_size)
{
    if (!runtime || !runtime->resource || !models || !count || !capacity ||
        runtime->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        runtime->object_count > RECVX_ROOM_RUNTIME_MAX_OBJECTS ||
        runtime->item_count > RECVX_ROOM_RUNTIME_MAX_ITEMS)
        return fail(error,error_size,"model texture plan arguments invalid",RECVX_ROOM_BAD_ARGUMENT);
    const RecvxRoomResourceView *room = runtime->resource;
    if (!room->data || !room->model.data)
        return fail(error,error_size,"model texture plan resource invalid",RECVX_ROOM_BAD_ARGUMENT);
    *count = 0;
    if (room->model.texture_offset == UINT32_MAX && !room_main_empty_stream(room))
        return fail(error,error_size,"main model texture-less plan unsupported",RECVX_ROOM_REQUIRED);
    if (runtime->model_texture_owner_map_valid) {
        const uint32_t total = runtime->texture_owner_stream_count;
        if (!total || total > runtime->texture_count || total > RECVX_ROOM_RUNTIME_MAX_TEXTURES)
            return fail(error,error_size,"model texture owner map count invalid",RECVX_ROOM_BAD_OFFSET);
        for (uint32_t i = 0; i < total; ++i) {
            if (*count >= capacity)
                return fail(error,error_size,"model texture plan capacity invalid",RECVX_ROOM_BAD_OFFSET);
            if (!runtime->model_texture_owner[i].data)
                return fail(error,error_size,"model texture owner map model invalid",RECVX_ROOM_BAD_MODEL);
            models[(*count)++] = runtime->model_texture_owner[i];
        }
        return RECVX_ROOM_OK;
    }
    models[(*count)++] = room->model;
    for (unsigned e = 0; e < runtime->enemy_count; ++e) {
        const RecvxRoomEnemyContainer *enemy = &runtime->enemy_models[e];
        if (enemy->model_count > RECVX_ROOM_ENEMY_MAX_MODELS)
            return fail(error,error_size,"model texture plan enemy count invalid",RECVX_ROOM_BAD_MODEL);
        for (unsigned m = 0; m < enemy->model_count; ++m) {
            RecvxMldBlockView block = {0}, owner = {0};
            uint32_t stream = UINT32_MAX;
            if (!range_ok(enemy->models[m].offset,enemy->models[m].size,room->size) ||
                recvx_effect_parse_mld(room->data+enemy->models[m].offset,enemy->models[m].size,&block))
                return fail(error,error_size,"model texture plan enemy invalid",RECVX_ROOM_BAD_MODEL);
            if (block.texture_offset == UINT32_MAX) continue;
            const int status = room_enemy_texture_stream(runtime,e,m,&stream,&owner,NULL,error,error_size);
            if (status) return status;
            if (stream < *count) continue; /* Source aliases the first TEXLIST. */
            if (stream != *count || *count >= capacity)
                return fail(error,error_size,"model texture plan enemy sequence/capacity invalid",RECVX_ROOM_BAD_OFFSET);
            models[(*count)++] = owner;
        }
    }
    for (unsigned group = 0; group < 2u; ++group) {
        const RecvxRoomEntityView *entities = group ? runtime->items : runtime->objects;
        const unsigned total = group ? runtime->item_count : runtime->object_count;
        for (unsigned i = group ? 0u : 4u; i < total; ++i) {
            const RecvxRoomEntityView *entity = &entities[i];
            RecvxMldBlockView block = {0};
            uint32_t stream = UINT32_MAX;
            if (entity->model_data_offset == UINT32_MAX || !entity->model_size) continue;
            if (!range_ok(entity->model_data_offset,entity->model_size,room->size) ||
                recvx_effect_parse_mld(room->data+entity->model_data_offset,entity->model_size,&block))
                return fail(error,error_size,"model texture plan entity invalid",RECVX_ROOM_BAD_MODEL);
            if (block.texture_offset == UINT32_MAX) continue;
            const int status = room_entity_texture_stream(runtime,(int)group,i,&stream,error,error_size);
            if (status) return status;
            if (stream < *count) continue;
            if (stream != *count || *count >= capacity)
                return fail(error,error_size,"model texture plan entity sequence/capacity invalid",RECVX_ROOM_BAD_OFFSET);
            models[(*count)++] = block;
        }
    }
    return RECVX_ROOM_OK;
}

static int room_decode_texture(const RecvxRoomResourceView *view, uint32_t offset,
                                   uint32_t palette_index, unsigned char *rgba,
                                   size_t rgba_size, char *error, size_t error_size)
{
    RecvxRoomTextureInfo info;
    const unsigned char *data;
    size_t payload, image, clut;
    uint32_t colors;
    if (room_texture_info_at(view, offset, &info, error, error_size) != RECVX_ROOM_OK)
        return RECVX_ROOM_BAD_CHUNK;
    if (!rgba || info.image_type != 5u || (info.pict_format != 1u && info.pict_format != 2u &&
        info.pict_format != 3u && info.pict_format != 4u && info.pict_format != 9u && info.pict_format != 16u) || info.clut_type != 3u ||
        (info.org_color_type != 0u && info.org_color_type != 1u &&
         info.org_color_type != 2u && info.org_color_type != 6u) ||
        !info.width || !info.height)
        return fail(error, error_size, "room texture is not the supported indexed-8 lane", RECVX_ROOM_BAD_CHUNK);
    colors = 256u;
    if (palette_index >= info.clut_size / (colors * 4u) ||
        (uint64_t)info.width * info.height * 4u != rgba_size ||
        (uint64_t)info.width * info.height != info.image_size)
        return fail(error, error_size, "room texture palette/output size invalid", RECVX_ROOM_BAD_CHUNK);
    data = view->data;
    payload = (size_t)info.offset + 32u;
    image = payload + 0x80u + info.header_size;
    clut = image + info.image_size + (size_t)palette_index * colors * 4u;
    if (!range_ok(image, info.image_size, view->size) || !range_ok(clut, colors * 4u, view->size))
        return fail(error, error_size, "room texture image/CLUT range invalid", RECVX_ROOM_BAD_CHUNK);
    for (size_t i = 0; i < (size_t)info.width * info.height; ++i)
    {
        const unsigned index = data[image + i];
        unsigned source = (index & ~24u) | ((index & 8u) << 1) | ((index & 16u) >> 1);
        unsigned char *dst = rgba + i * 4u;
        memcpy(dst, data + clut + source * 4u, 4u);
        if (info.org_color_type == 0u || info.org_color_type == 1u ||
            info.org_color_type == 2u || info.org_color_type == 6u)
        {
            /* Source isVQ returns zero only for PictFormat 5..8. Formats
             * 1/2/3/4/9/16 accepted here retain opaque black in their CLUT. */
            if (info.pict_format >= 5u && info.pict_format < 9u &&
                !dst[0] && !dst[1] && !dst[2]) dst[3] = 0;
            if (info.org_color_type == 2u)
                dst[3] = (unsigned char)((((unsigned)dst[3] | (dst[3] >> 4)) + 1u) >> 1);
            else if (info.org_color_type == 6u)
                dst[3] = (unsigned char)((dst[3] + 1u) >> 1);
        }
    }
    return RECVX_ROOM_OK;
}

int recvx_room_decode_texture_rgba(const RecvxRoomResourceView *view, uint32_t texture_index,
                                   uint32_t palette_index, unsigned char *rgba,
                                   size_t rgba_size, char *error, size_t error_size)
{
    RecvxRoomTextureInfo info;
    if (recvx_room_texture_info(view, texture_index, &info, error, error_size) != 0)
        return RECVX_ROOM_BAD_CHUNK;
    return room_decode_texture(view, info.offset, palette_index, rgba, rgba_size, error, error_size);
}

int recvx_room_decode_texture_at(const RecvxRoomResourceView *view, uint32_t offset,
                                 unsigned char *rgba, size_t rgba_size,
                                 char *error, size_t error_size)
{
    return room_decode_texture(view, offset, 0, rgba, rgba_size, error, error_size);
}

const char *recvx_room_error_name(int error)
{
    switch (error) { case RECVX_ROOM_OK: return "ok"; case RECVX_ROOM_BAD_ARGUMENT: return "bad_argument"; case RECVX_ROOM_TRUNCATED: return "truncated"; case RECVX_ROOM_BAD_VERSION: return "bad_version"; case RECVX_ROOM_BAD_OFFSET: return "bad_offset"; case RECVX_ROOM_BAD_MODEL: return "bad_model"; case RECVX_ROOM_BAD_CHUNK: return "bad_chunk"; default: return "unknown"; }
}
