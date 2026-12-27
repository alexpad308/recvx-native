/* Owned by the title run. Reuse the room interpreter and its original work
 * owners. Only the two scenario offsets and the local task offsets
 * belong to this mode. No story task, inventory switch or exit is installed. */
typedef struct MercScript {
    const RecvxEventRuntime *disc;
    unsigned char *bytes;
    unsigned used, capacity;
} MercScript;

static int merc_append(MercScript *script, const unsigned char *bytes, unsigned count)
{
    if (count > script->capacity - script->used) return 0;
    memcpy(script->bytes + script->used, bytes, count);
    script->used += count;
    return 1;
}

static int merc_command(MercScript *script, unsigned op, unsigned a, unsigned b, unsigned c)
{
    const unsigned char instruction[4] = {(uint8_t)op, (uint8_t)a, (uint8_t)b, (uint8_t)c};
    return merc_append(script, instruction, 4u);
}

static void merc_offset(MercScript *script, unsigned word)
{
    const unsigned offset = script->used;
    unsigned char *entry = script->bytes + 4u * word;
    for (unsigned i = 0; i < 4u; ++i) entry[i] = (uint8_t)(offset >> (8u * i));
}

/* Offsets are relative to HED03. Match the whole instruction group,
 * including the terminator for tasks. No repair of mismatched input. */
static int merc_source_block(MercScript *script, unsigned offset, unsigned length, uint32_t signature)
{
    const RecvxEventRuntime *disc = script->disc;
    if (offset < disc->script_floor || offset >= disc->size || length > disc->size - offset) return 0;
    const unsigned char *bytes = disc->data + offset;
    uint32_t hash = 2166136261u;
    for (unsigned i = 0; i < length; ++i) hash = (hash ^ bytes[i]) * 16777619u;
    if (hash != signature) {
        fprintf(stderr,"boundary=merc.scenario.source entry=%u hed03=0x%x offset=0x%x bytes=%u "
            "expected=%08x actual=%08x\n", disc->text_archive_entry, disc->room_offset,
            offset, length, signature, hash);
        return 0;
    }
    return merc_append(script, bytes, length);
}

/* Keep the original, self-contained LoadWork / SubCtr sequences. The
 * equipment depot opens the gates associated with the released enemies.
 * The entire lighting or placement task is scheduled at its disc level. */
static int merc_scene_setup(MercScript *script, unsigned room)
{
    switch (room) {
    case 6010:
        return merc_source_block(script, 0x51e, 20, 0xaf250703u) &&
            merc_source_block(script, 0x5d4, 8, 0xd14b9fa1u) &&
            merc_command(script, 0x14, 0, 10, 0) && merc_command(script, 0x14, 0, 6, 1);
    case 6050:
        return merc_source_block(script, 0x8e, 76, 0xa93292bau) && merc_command(script, 0x14, 0, 9, 0);
    case 6060:
        return merc_source_block(script, 0x138, 140, 0x8896e4c0u) &&
            merc_source_block(script, 0x500, 8, 0x0c946494u);
    case 6080:
        return merc_source_block(script, 0xc0c, 48, 0x3edf8918u) &&
            merc_source_block(script, 0xcce, 12, 0x9a0d9b4du) &&
            merc_source_block(script, 0xce2, 32, 0xfc1d94d2u) &&
            merc_source_block(script, 0xd04, 4, 0xc96f33cbu) &&
            merc_source_block(script, 0xd10, 32, 0xefdbe38du) &&
            merc_source_block(script, 0xd32, 4, 0x3153f332u) &&
            merc_source_block(script, 0xd3e, 32, 0xe3890695u) &&
            merc_source_block(script, 0xd60, 4, 0x50070009u) &&
            merc_source_block(script, 0xd6c, 32, 0x260454f1u) && merc_command(script, 0x14, 0, 8, 0);
    case 9060:
        return merc_source_block(script, 0x23e, 72, 0x0d6e6f6du);
    case 9120:
        return merc_command(script, 0x14, 0, 4, 0);
    case 9200:
        return merc_command(script, 0x14, 0, 10, 0);
    case 1000: case 1070: case 1120: case 3200:
    case 7150: case 7180: case 7190: case 9020:
        return 1; /* No extra setup beyond the RDX actors and mode objectives. */
    default:
        return 0;
    }
}

static int merc_scene_tasks(MercScript *script, unsigned room)
{
    merc_offset(script, 2);
    switch (room) {
    case 6010:
        if (!merc_source_block(script, 0x5e0, 42, 0x809a255eu)) return 0;
        merc_offset(script, 3);
        return merc_source_block(script, 0x60c, 154, 0xf5de854eu);
    case 6050: return merc_source_block(script, 0x8e4, 124, 0x2b35eb59u);
    case 6080: return merc_source_block(script, 0x110c, 188, 0xcba0ce7eu);
    case 9120: return merc_source_block(script, 0x328, 192, 0x0e48d319u);
    case 9200: return merc_source_block(script, 0x28c, 482, 0x7cc7d5ecu);
    default: return 0;
    }
}

/* Validate the event-time allocation again even after the Game scan.
 * A held group owns its original slots throughout, with no pool reuse. */
static const BH_PWORK *merc_target_work(const RecvxMercArena *arena, unsigned index)
{
    const RecvxMercGame *game = &merc_route.game;
    const unsigned record = arena->record + index;
    if (record >= room_runtime.enemy_count || !room_runtime.actor_source_valid[record] ||
        game->room_generation != room_resource_generation || !room_actor_graph_active) return NULL;
    const RecvxRoomActorSourceIdentity identity = room_runtime.actor_source_identity[record];
    if (identity.room_generation != game->room_generation || identity.slot != merc_route.slots[index] ||
        identity.slot != room_runtime.enemy_pool_slot[record] ||
        identity.slot_generation != game->objects[arena->first + index].generation) return NULL;
    const BH_PWORK *actor = recvx_room_actor_graph_resolve(&room_runtime, room_actor_graph_active, identity);
    return actor && actor->id == arena->actor_id ? actor : NULL;
}

/* Require a full second of clearance after the three-second opening.
 * The radar shows the entire reserve group before it becomes active. */
static int merc_wave_clear(const RecvxMercArena *arena)
{
    const float *pos = room_runtime.player_state.position;
    for (unsigned i = 0; i < arena->enemies; ++i) {
        if (!(merc_route.wave.mask & (1u << i))) continue;
        const BH_PWORK *actor = merc_target_work(arena, i);
        if (!actor || !(actor->stflg & 0x01000000u) || actor->hp < 0 ||
            actor->flr_no != (int)arena->floor || !isfinite(actor->px) || !isfinite(actor->pz))
            return -1;
        const float dx = actor->px - pos[0], dz = actor->pz - pos[2];
        if (dx*dx + dz*dz < 60.0f*60.0f) return 0;
    }
    return 1;
}

static int merc_wave_begin(RecvxEventRuntime *runtime)
{
    const RecvxMercGame *game = &merc_route.game;
    if (!merc_title_session || !merc_route.wave.mask || merc_route.failure ||
        game->phase != RECVX_MERC_ACTIVE || merc_route.wave.warning < RECVX_MERC_TICKS_PER_SECOND ||
        merc_door_index != UINT32_MAX || title_return_owner.active || (sys->cb_flg & 1u) ||
        inventory_active || item_box_resume.active || typewriter_active || !player_initialized ||
        room_runtime.event_camera_active || !recvx_player_control_gate(sys->sp_flg, player_stflg)) return 0;
    const RecvxMercArena *arena = recvx_merc_room(game->run.map, game->room);
    if (!arena || runtime->data != merc_route.scenario_data ||
        merc_route.wave.pc < runtime->script_floor || merc_route.wave.pc >= runtime->scenario[1] ||
        runtime->scenario[1] >= runtime->size || (merc_route.wave.mask & ~arena->reserves)) return -1;
    const int clear = merc_wave_clear(arena);
    if (clear <= 0) { merc_route.wave.warning = 0; return clear; }
    runtime->pc = merc_route.wave.pc;
    return 1;
}

static void merc_wave_published(void)
{
    const RecvxMercGame *game = &merc_route.game;
    const RecvxMercArena *arena = recvx_merc_room(game->run.map, game->room);
    for (unsigned i = 0; i < arena->enemies; ++i)
        if (merc_route.wave.mask & (1u << i)) merc_route.survivor[arena->first + i - 1].released = 1;
    fprintf(stderr,"merc.wave run=%llu generation=%llu room=%u mask=0x%x serial=%llu\n",
        (unsigned long long)game->run.run_id, (unsigned long long)game->room_generation,
        game->room, merc_route.wave.mask, (unsigned long long)game->serial);
    memset(&merc_route.wave, 0, sizeof(merc_route.wave));
}

static int merc_scenario_install(RecvxEventRuntime *runtime, RecvxRoomEventView *event)
{
    const RecvxMercGame *game = &merc_route.game;
    const unsigned key = merc_route.destination;
    const RecvxMercArena *arena = recvx_merc_room(game->run.map, key);
    const RecvxRoomRuntimeView *view = runtime->room;
    if (!arena || !view || !view->resource || merc_route.scenario != RECVX_MERC_ARENA ||
        game->phase != RECVX_MERC_LOADING || view->actor_graph_generation != room_resource_generation ||
        runtime->data != view->resource->data + view->resource->event_offset ||
        runtime->size != view->resource->size - view->resource->event_offset ||
        runtime->text_archive_entry != arena->text_entry || runtime->room_case ||
        runtime->stage != arena->stage || runtime->room_number != arena->room ||
        runtime->position_number != arena->position || view->enemy_count > RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
        arena->record + arena->enemies > view->enemy_count || view->item_count > 128u)
        return 0;
    memset(&merc_route.wave, 0, sizeof(merc_route.wave));
    /* Keep the four played opening scenes on their original first visit.
     * Later visits must not let story event tasks reactivate defeated actors. */
    if (!game->room_generation && arena == recvx_merc_arena(game->run.map)) return 1;
    const unsigned tasks = key == 6010 ? 2u :
        (key == 6050 || key == 6080 || key == 9120 || key == 9200) ? 1u : 0u;
    unsigned hidden = 0, restore = 0, pending = 0;
    if (arena->enemies > RECVX_MERC_ARENA_CAPACITY || (arena->reserves >> arena->enemies)) return 0;
    for (unsigned i = 0; i < arena->enemies; ++i) {
        const unsigned record = arena->record + i;
        const RecvxRoomEntityView *enemy = &view->enemies[record];
        if (enemy->id != arena->actor_id || enemy->work_number != record ||
            enemy->model_version != arena->models[i] || !(enemy->flags & 1u) ||
            !view->actor_source_valid[record]) return 0;
        const unsigned id = arena->first + i;
        if (game->objects[id].consumed) ++hidden;
        else if ((arena->reserves & (1u << i)) && !merc_route.survivor[id - 1].released) {
            pending |= 1u << i;
            ++hidden;
        } else if (merc_route.survivor[id - 1].saved) ++restore;
    }
    const unsigned table = 4u * (2u + tasks + (hidden || restore ? 1u : 0u));
    MercScript script = {runtime, merc_route.scenario_data, table, sizeof(merc_route.scenario_data)};
    const unsigned char end[2] = {0, 0}, task_end[2] = {0xff, 0};
    merc_offset(&script, 0);
    if (!merc_command(&script, 0x24, 0, 0, 1)) return 0;
    for (unsigned record = 0; record < view->enemy_count; ++record) {
        const unsigned show = record >= arena->record && record < arena->record + arena->enemies;
        if (!merc_command(&script, 0x24, 1, record, show)) return 0;
    }
    for (unsigned i = 0; i < view->item_count; ++i)
        if (!merc_command(&script, 0x24, 3, i, 0)) return 0;
    if (!merc_scene_setup(&script, key)) return 0;
    /* D0 and hide run after bhControlEnemy initialization and placement.
     * No controller sees a half-restored actor between these tasks. */
    if ((hidden || restore) && !merc_command(&script, 0x14, 0, 15, tasks)) return 0;
    if (!merc_append(&script, end, sizeof(end))) return 0;
    /* The reinforcement entry falls through to the same DieCk tail.
     * Only the Event task can select it and execute bhInitModelSet. */
    const unsigned wave_pc = script.used;
    for (unsigned i = 0; i < arena->enemies; ++i)
        if ((pending & (1u << i)) && !merc_command(&script, 0x24, 1, arena->record + i, 1)) return 0;
    const unsigned scd1 = script.used;
    merc_offset(&script, 1);
    for (unsigned i = 0; i < arena->enemies; ++i) {
        const unsigned bit = arena->death_bits[i];
        if (game->objects[arena->first + i].consumed) continue;
        if (!merc_command(&script, 0x0d, arena->record + i, bit & 255u, bit >> 8)) return 0;
    }
    if (!merc_append(&script, end, sizeof(end))) return 0;
    const unsigned first_task = script.used;
    if (tasks && !merc_scene_tasks(&script, key)) return 0;
    if (hidden || restore) {
        merc_offset(&script, 2u + tasks);
        for (unsigned i = 0; i < arena->enemies; ++i) {
            const unsigned id = arena->first + i;
            if (game->objects[id].consumed || (pending & (1u << i))) {
                if (!merc_command(&script, 0x24, 1, arena->record + i, 0)) return 0;
            } else if (merc_route.survivor[id - 1].saved) {
                const unsigned hp = merc_route.survivor[id - 1].hp;
                if (!merc_command(&script, 0xd0, arena->record + i, hp & 255u, hp >> 8)) return 0;
            }
        }
        if (!merc_append(&script, task_end, sizeof(task_end))) return 0;
    }
    /* Publish only the complete table. The route owns these immutable bytes
     * until the ordinary event owner is detached and the next room binds. */
    *event = (RecvxRoomEventView){table, scd1, table > 8u ? first_task : 0u};
    merc_route.wave.mask = pending;
    merc_route.wave.pc = wave_pc;
    runtime->data = script.bytes;
    runtime->size = script.used;
    runtime->table_words = table / 4u;
    runtime->script_floor = table;
    fprintf(stderr,"merc.scenario room=%u generation=%llu bytes=%u tasks=%u hidden=%u restore=%u reserves=0x%x\n",
        key, (unsigned long long)room_resource_generation, script.used, runtime->table_words - 2u,
        hidden, restore, pending);
    return 1;
}
