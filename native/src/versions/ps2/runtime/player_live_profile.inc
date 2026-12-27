/* Included by monitor.c. Stage an entire playable profile between Game ticks.
 * No SYS queue dispatch, event reset, simulated input or room reload here. */
typedef struct MonitorLiveProfile {
    RecvxPlayerResource *body;
    RecvxWeaponResource *equipment;
    RecvxPlayerWeaponState weapons;
    RecvxPlayerHairObject hair;
    RecvxRoomActorState actor;
    RecvxPlayerActionWork action;
    RecvxPlayerVoiceStage *voice;
    RecvxPlayerGraphSwap *graph;
    uint32_t flags;
    unsigned body_count, weapon_count;
    int used_stand;
    unsigned char stand_workspace[124];
    const RecvxModelTexture *textures[RECVX_MONITOR_PLAYER_TEXTURE_COUNT + RECVX_MONITOR_WEAPON_TEXTURE_COUNT];
} MonitorLiveProfile;

static int monitor_live_weapon_textures(void *context, const RecvxModelTexture *const *textures, unsigned count)
{
    MonitorLiveProfile *stage = context;
    if (count > RECVX_MONITOR_WEAPON_TEXTURE_COUNT || (count && !textures)) return -1;
    if (count) memcpy(stage->textures + RECVX_MONITOR_PLAYER_TEXTURE_COUNT,
        textures, count * sizeof(*textures));
    stage->weapon_count = count;
    return 0;
}

static int monitor_live_player_pack(const RecvxAfs *archive, unsigned index, size_t expected,
    RecvxPlayerResource **body, RecvxWeaponResource **equipment, char *error, size_t error_size)
{
    if (expected ? !body : !equipment) return RECVX_ROOM_BAD_ARGUMENT;
    RecvxRange entry;
    if (!recvx_afs_entry(source, archive, index, &entry) || !entry.size ||
        entry.size > 16u * 1024u * 1024u || (expected && entry.size != expected))
        return RECVX_ROOM_REQUIRED;
    const size_t size = (size_t)entry.size;
    unsigned char *bytes = malloc(size);
    if (!bytes) return RECVX_ROOM_REQUIRED;
    int result = RECVX_ROOM_REQUIRED;
    if (recvx_disc_read(source, entry, 0, bytes, size)) {
        result = expected ? monitor_create_body(index, bytes, size, body, error, error_size) :
            recvx_weapon_resource_create(bytes, size, equipment, error, error_size);
    }
    free(bytes);
    return result;
}

/* SYSTEM.AFS 10..14 have these asymmetric base slots in both regions.
 * Never reread the entire profile every tick of a non-transferable action.
 * Slot 51 is a 17-node auxiliary track, not a 22-joint body pose. */
static int monitor_live_action_pending(unsigned profile)
{
    const unsigned slot = player_actor.motion_number;
    if (slot == 51u) return 1;
    const int absent = (slot == 30u && profile != 2u) ||
        ((slot == 57u || slot == 58u) && profile == 0u);
    return absent && (player_actor.mode[2] || (player_stflg & 0x18000u));
}

/* Keep the running clip and its fractional progress for compatible motions.
 * A character-specific idle without a counterpart uses the original stand
 * selector on private EXP_WORK, never a fabricated animation number. */
static int monitor_live_player_pose(MonitorLiveProfile *stage, unsigned profile,
    char *error, size_t error_size)
{
    RecvxRoomActorState *actor = &stage->actor;
    *actor = player_actor;
    actor->motion_bank = actor->previous_motion_bank = &stage->weapons.motion;
    actor->interpolation_count = 0;
    actor->interpolation_rate = 0;
    stage->action = player_action_work;
    stage->action.player_id = (uint8_t)profile;
    stage->action.weapon_number = stage->weapons.installed_weapon;
    stage->action.weapon_type = (uint8_t)stage->weapons.exp0_weapon_class;
    stage->action.flags = stage->flags;
    stage->action.status = player_stflg;

    const unsigned slot = actor->motion_number;
    if (slot >= RECVX_ROOM_MOTION_SLOTS || actor->frame < 0) return RECVX_ROOM_BAD_ARGUMENT;
    const RecvxRoomMotionWork *before = &player_actor.motion_bank->slots[slot];
    const RecvxRoomMotionWork *after = &actor->motion_bank->slots[slot];
    if (before->data && after->data && before->object_count == RECVX_PLAYER_BODY_JOINTS &&
        after->object_count == RECVX_PLAYER_BODY_JOINTS && before->frame_count && after->frame_count &&
        (unsigned)(actor->frame >> 16) < before->frame_count && after->frame_count <= INT32_MAX / 65536u) {
        actor->frame = (int32_t)((int64_t)actor->frame * after->frame_count / before->frame_count);
        return recvx_player_body_step(stage->body, actor, 0, room_runtime.player_state.matrix, error, error_size);
    }
    if (after->data || !before->data) return RECVX_ROOM_BAD_MODEL;
    if (actor->mode[2] || (player_stflg & 0x18000u)) return RECVX_PLAYER_APPEARANCE_WAITING;
    RecvxRoomEntityState entity = room_runtime.player_state;
    uint32_t status = player_stflg;
    stage->used_stand = 1;
    memcpy(stage->stand_workspace, sys->plexwp, sizeof(stage->stand_workspace));
    memcpy(stage->stand_workspace, &stage->weapons.exp0_weapon_class, sizeof(uint32_t));
    return recvx_player_stand_live(stage->body, actor, &entity, &stage->action, actor->motion_bank,
        player_hp, &stage->flags, &status, stage->stand_workspace, sizeof(stage->stand_workspace),
        error, error_size);
}

/* The installed body, texture-list identities and public body pose/work buffers
 * have live borrowers. Keep their addresses while exchanging owned payloads. */
static void monitor_live_player_commit(MonitorLiveProfile *stage, RecvxPlayerAppearance appearance)
{
    RecvxPlayerModel *current = &player_host->models[0];
    RecvxPlayerModel *next = &stage->body->models[0];
    RecvxRoomObjectPose *old_pose = current->pose;
    RecvxRoomObjectWork *old_work = current->work;
    memcpy(old_pose, next->pose, RECVX_PLAYER_BODY_JOINTS * sizeof(*old_pose));
    memcpy(old_work, next->work, RECVX_PLAYER_BODY_JOINTS * sizeof(*old_work));
    current->pose = next->pose;
    current->work = next->work;
    next->pose = old_pose;
    next->work = old_work;
    /* The graph has already compared the two egg models byte for byte.
     * Keep the live pose and matrices through the first draw, even if the
     * attached actor does not run its model service this tick. */
    if (player_host->model_count > 7u && stage->body->model_count > 7u) {
        for (unsigned i = 6u; i <= 7u; ++i) {
            RecvxPlayerModel *live = &player_host->models[i];
            RecvxPlayerModel *replacement = &stage->body->models[i];
            RecvxRoomObjectPose *pose = live->pose;
            RecvxRoomObjectWork *work = live->work;
            live->pose = replacement->pose;
            live->work = replacement->work;
            replacement->pose = pose;
            replacement->work = work;
        }
    }
    RecvxPlayerResource previous = *player_host;
    *player_host = *stage->body;
    *stage->body = previous;
    player_host->texture_owner = player_host;
    stage->body->texture_owner = stage->body;
    player_model_block_size = player_host->model_bytes;
    player_motion_block_size = player_host->motion_bytes;
    player_object_block_size = player_host->auxiliary_bytes;
    player_gpu_count = stage->body_count;
    weapon_gpu_count = stage->weapon_count;
    monitor_weapon_read_cancel();
    recvx_player_weapon_destroy(&player_weapons);
    player_weapons = stage->weapons;
    memset(&stage->weapons, 0, sizeof(stage->weapons));
    for (unsigned i = 0; i < 2u; ++i) player_weapons.hands[i].player = player_host;
    player_hair = stage->hair;
    player_actor = stage->actor;
    player_actor.motion_bank = player_actor.previous_motion_bank = &player_weapons.motion;
    event_runtime.player_motion_bank = player_actor.motion_bank;
    player_action_work = stage->action;
    room_runtime.player_state.flags = sys->player_flags = stage->flags;
    memcpy(sys->plexwp, &player_weapons.exp0_weapon_class, sizeof(uint32_t));
    if (stage->used_stand) {
        /* Only bhStandPlayerMotion's damage level and stop X/Z belong here.
         * The other EXP_WORK fields still belong to the running controller. */
        memcpy(sys->plexwp + 20, stage->stand_workspace + 20, 4);
        memcpy(sys->plexwp + 72, stage->stand_workspace + 72, 4);
        memcpy(sys->plexwp + 80, stage->stand_workspace + 80, 4);
    }
    recvx_room_actor_graph_player_swap_commit(stage->graph, &player_actor, &player_action_work);
    stage->graph = NULL;
    recvx_game_sound_commit_player_voice(stage->voice);
    stage->voice = NULL;
    player_appearance = appearance;
    ++player_appearance_revision;
}

static int monitor_apply_live_profile(RecvxPlayerAppearance appearance, unsigned profile,
    unsigned costume, char *error, size_t error_size)
{
    const unsigned weapon = (unsigned char)player_weapon;
    const unsigned body_entry = 10u + profile + 4u * costume;
    const unsigned weapon_entry = 20u + profile * 30u + weapon;
    const size_t size = monitor_player_pack_size(profile, costume);
    const char *reason = "invalid live player owner";
    int result = RECVX_ROOM_REQUIRED;
    MonitorLiveProfile *stage = NULL;
    RecvxPlayerModel *body = NULL;
    int voice = 0;
    RecvxRange range;
    RecvxAfs archive;
    if (!source || !model_textures_publish || !size || weapon > 20u || !sys->plexwp || sys->plexwp != player_workspace[8] ||
        !player_host->models[0].pose || !player_host->models[0].work ||
        player_host->models[0].model.object_count != RECVX_PLAYER_BODY_JOINTS ||
        !player_weapons.resource || player_weapons.installed_weapon != weapon ||
        !recvx_disc_find(source, "SYSTEM.AFS", &range) || !recvx_afs_open(source, range, &archive))
        goto done;
    stage = calloc(1, sizeof(*stage));
    if (!stage) goto done;
    reason = "player voice bank";
    voice = recvx_game_sound_stage_player_voice(&game_sound_context, sys->ss_flg, profile, &stage->voice);
    if (voice) {
        if (voice == RECVX_GAME_SOUND_WAITING) result = RECVX_PLAYER_APPEARANCE_WAITING;
        goto done;
    }
    reason = "player body pack";
    result = monitor_live_player_pack(&archive, body_entry, size, &stage->body, NULL, error, error_size);
    if (result) goto done;
    body = &stage->body->models[0];
    if (body->model.object_count != RECVX_PLAYER_BODY_JOINTS || !body->work || !body->pose) {
        result = RECVX_ROOM_BAD_MODEL;
        goto done;
    }
    if (costume || (profile && (!sys->ply_id || player_host->model_count > 7u))) {
        reason = "campaign egg models and motions";
        result = monitor_install_claire_eggs(stage->body, profile, error, error_size);
        if (result) goto done;
    }
    reason = "player appearance model";
    result = monitor_install_player_appearance(stage->body, appearance,
        (unsigned char)sys->ply_id, error, error_size);
    if (result) goto done;
    for (unsigned i = 0; i < RECVX_PLAYER_BODY_JOINTS; ++i)
        body->work[i].flags = player_host->models[0].work[i].flags;
    body->work[7].flags |= 8u;
    body->work[11].flags |= 8u;

    reason = "player equipment pack";
    result = monitor_live_player_pack(&archive, weapon_entry, 0, NULL, &stage->equipment, error, error_size);
    if (result) goto done;
    result = monitor_fill_steve_weapon(stage->equipment, profile, weapon, error, error_size);
    if (result) goto done;
    stage->flags = sys->player_flags;
    result = recvx_player_weapon_install(&stage->weapons, stage->body, &stage->flags,
        player_actor.floor, weapon, &stage->equipment, monitor_live_weapon_textures, stage, error, error_size);
    if (result) goto done;
    reason = "player action pose";
    result = monitor_live_player_pose(stage, profile, error, error_size);
    if (result) goto done;
    if (stage->body->appearance_data) {
        RecvxRoomObjectPose pose[RECVX_PLAYER_APPEARANCE_JOINTS];
        RecvxRoomObjectWork work[RECVX_PLAYER_APPEARANCE_JOINTS];
        result = recvx_player_appearance_pose(stage->body, pose, work);
        if (result) goto done;
    }
    reason = "player equipment pose";
    result = recvx_player_weapon_pose(&stage->weapons, error, error_size);
    if (result) goto done;
    if (profile == 0u || profile == 3u) {
        reason = "player head attachment";
        result = recvx_player_hair_install(stage->body, profile, &stage->hair);
        if (!result) result = recvx_player_hair_model(stage->body, &stage->hair, error, error_size);
        if (result) goto done;
    }

    reason = "player texture list";
    result = monitor_collect_player_textures(stage->body, stage->textures, &stage->body_count);
    if (result) goto done;
    reason = "room player bindings";
    result = recvx_room_actor_graph_player_swap_stage(&room_runtime, player_host, stage->body,
        &stage->actor, profile, &stage->graph);
    if (result) goto done;
    reason = "player and equipment texture upload";
    if (model_textures_publish(model_textures_context, RECVX_MONITOR_TEXTURE_PLAYER_SWAP,
            stage->textures, RECVX_MONITOR_PLAYER_TEXTURE_COUNT + stage->weapon_count)) {
        result = RECVX_ROOM_REQUIRED;
        goto done;
    }
    /* Final fallible call above. Consume both prevalidated stages, then retire
     * the old body. No ADXF receipt or story inventory change is implied. */
    monitor_live_player_commit(stage, appearance);
    fprintf(stderr, "Monitor player profile applied: selection=%s story=%u profile=%u body=%u "
        "weapon=%u equipment=%u voice=0x%x room=%d/%d generation=%llu revision=%llu\n",
        recvx_player_appearance_name(appearance), (unsigned char)sys->ply_id, profile, body_entry,
        weapon, weapon_entry, 0xfff0u | profile, sys->stg_no, sys->rom_no,
        (unsigned long long)room_resource_generation, (unsigned long long)player_appearance_revision);
done:
    if (stage) {
        recvx_room_actor_graph_player_swap_discard(stage->graph);
        recvx_game_sound_discard_player_voice(stage->voice);
        recvx_player_weapon_destroy(&stage->weapons);
        recvx_weapon_resource_destroy(stage->equipment);
        recvx_player_resource_destroy(stage->body);
        free(stage);
    }
    if (result && result != RECVX_PLAYER_APPEARANCE_WAITING) {
        if (error && error_size && !error[0]) snprintf(error, error_size, "%s", reason);
        fprintf(stderr, "Monitor boundary=player.profile.swap caller=Home selection=%s story=%u "
            "profile=%u body=%u equipment=%u room=%d/%d generation=%llu tick=%u step=%s status=%d\n",
            recvx_player_appearance_name(appearance), (unsigned char)sys->ply_id, profile,
            body_entry, weapon_entry, sys->stg_no, sys->rom_no,
            (unsigned long long)room_resource_generation, (unsigned)sys->eor_ct, reason, result);
    }
    return result;
}
