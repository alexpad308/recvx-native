/* Native room checkpoints use the same explicit save-span projection as the
 * source typewriter. The status mask comes from room.c::bhPushGameData at PS2
 * pin 23bc6cb06c1b0e1093eeba0abca566dadec69a64. Original bhPopGameData owns an
 * freemem/ExitGame checkpoint is distinct from this optional disk facility.
 * Schema2 records the accepted room sound case. Legacy omissions/corruption
 * are repaired only by an exact resource and authored-entry witness below. */
static const uint8_t checkpoint_magic[8] = {'R','X','R','O','O','M','0','1'};

/* Schemas 2 and 3, offset 0x850. Repairing a sound branch must retain the
 * independent story, travel and crossbow flags when the loaded image is re-saved. */
#define RECVX_CHECKPOINT_TRAVEL_UNRANKED 0x20000u
#define RECVX_CHECKPOINT_CROSSBOW_TRIPLE 0x40000u
#define RECVX_CHECKPOINT_SOUND_FIELDS 0x10f00u
/* Schema 3 only: key[15:3] in 31:19, key[2:0] in 3:1, archive-1 in 4. */
#define RECVX_CHECKPOINT_SHOT_FIELDS 0xfff8001eu

static void monitor_checkpoint_put32(uint8_t *out, uint32_t value)
{
    for (unsigned byte = 0; byte < 4u; ++byte)
        out[byte] = (uint8_t)(value >> (byte * 8u));
}

static void checkpoint_digest_text(const uint8_t *bytes, char text[65])
{
    static const char digits[] = "0123456789abcdef";
    for (unsigned i = 0; i < 32u; ++i) {
        text[i * 2u] = digits[bytes[i] >> 4];
        text[i * 2u + 1u] = digits[bytes[i] & 15u];
    }
    text[64] = 0;
}

static void monitor_checkpoint_room_digest(const uint8_t *data, char digest[65])
{
    if (monitor_u32(data + 0x840) == 3u) checkpoint_digest_text(data + 0x854, digest);
    else {
        memcpy(digest, data + 0x854, 64u);
        digest[64] = 0;
    }
}

/* Both inputs come from the lowercase SHA256 encoder or a fixed witness. */
static void checkpoint_digest_bytes(uint8_t *bytes, const char *text)
{
    for (unsigned i = 0; i < 32u; ++i) {
        const unsigned hi = (unsigned char)text[2u * i];
        const unsigned lo = (unsigned char)text[2u * i + 1u];
        bytes[i] = (uint8_t)(((hi >= 'a' ? hi - 'a' + 10u : hi - '0') << 4) |
                              (lo >= 'a' ? lo - 'a' + 10u : lo - '0'));
    }
}

static unsigned checkpoint_shot_key(uint32_t flags)
{
    return ((flags >> 19) << 3) | ((flags >> 1) & 7u);
}

static void checkpoint_store_shot(uint8_t *data, const char *room_digest,
                                  const RecvxEnemyShotSource *shot)
{
    const uint32_t flags = monitor_u32(data + 0x850) & ~RECVX_CHECKPOINT_SHOT_FIELDS;
    monitor_checkpoint_put32(data + 0x840, 3u);
    monitor_checkpoint_put32(data + 0x850, flags | ((shot->key >> 3) << 19) |
        ((shot->key & 7u) << 1) | ((shot->archive - 1u) << 4));
    checkpoint_digest_bytes(data + 0x854, room_digest);
    checkpoint_digest_bytes(data + 0x874, shot->digest);
}

static int checkpoint_sound_valid(const uint8_t *data)
{
    const uint32_t schema = monitor_u32(data + 0x840), flags = monitor_u32(data + 0x850);
    if (schema == 1u) return flags <= 1u;
    uint32_t mask = 1u | RECVX_CHECKPOINT_SOUND_FIELDS |
        RECVX_CHECKPOINT_TRAVEL_UNRANKED | RECVX_CHECKPOINT_CROSSBOW_TRIPLE;
    if (schema == 3u) {
        if (!(flags & 0x10000u) || checkpoint_shot_key(flags) == 65535u) return 0;
        mask |= RECVX_CHECKPOINT_SHOT_FIELDS;
    } else if (schema != 2u) return 0;
    return !(flags & ~mask) && ((flags >> 8) & 15u) <= 9u &&
        ((flags & 0x10000u) || !(flags & 0xf00u));
}

static void monitor_checkpoint_reset(void)
{
    memset(&room_checkpoint, 0, sizeof(room_checkpoint));
}

int recvx_monitor_checkpoint_validate(const uint8_t *data, size_t size)
{
    unsigned archive_entry;
    const char *room_name;
    if (!data || size != RECVX_ROOM_CHECKPOINT_BYTES ||
        memcmp(data + 0x838, checkpoint_magic, sizeof(checkpoint_magic)) ||
        !checkpoint_sound_valid(data) ||
        monitor_u32(data + 0x844) != RECVX_ROOM_CHECKPOINT_BYTES ||
        !recvx_ps2_save_payload_valid(data, RECVX_PS2_SAVE_PAYLOAD_SIZE) ||
        !recvx_story_save_fields_valid(data, RECVX_PS2_SAVE_PAYLOAD_SIZE) ||
        !monitor_player_pack_size(data[0x08], monitor_u32(data + 0x84c)) ||
        !recvx_room_catalog_find(data[0x09], data[0x0a], data[0x0b], &archive_entry, &room_name))
        return 0;
    /* Binary digests have no text constraints. Verify the RDX at attach
     * and any required inherited SHOT before publishing its resource. */
    if (monitor_u32(data + 0x840) == 3u) return 1;
    for (unsigned byte = 0; byte < 64u; ++byte) {
        const uint8_t value = data[0x854 + byte];
        if (!((value >= '0' && value <= '9') || (value >= 'a' && value <= 'f')))
            return 0;
    }
    return 1;
}

/* Retry/saved-game rebuilding intentionally reinitializes transient room work.
 * Preserve the post-InitEvent baseline, then execute the source initializer
 * against its saved durable flags when loading, as original retry does. This
 * is not a promise that every room script is idempotent or frame-equivalent. */
static void monitor_checkpoint_prepare(void)
{
    char digest[65];
    unsigned archive_entry;
    const char *room_name;
    uint8_t candidate[RECVX_ROOM_CHECKPOINT_BYTES] = {0};
    if (room_checkpoint.loading) {
        /* Do not progressively recapture post-init flags/RNG every time the
         * same entry is loaded. The exact disk baseline remains immutable. */
        if (room_checkpoint.load_room_checked &&
            room_checkpoint.candidate_generation == room_resource_generation) {
            room_checkpoint.restored_generation = room_resource_generation;
            room_checkpoint.loading = 0;
            return;
        }
        room_checkpoint.rejected = 1u;
        return;
    }
    room_checkpoint.candidate_generation = room_resource_generation;
    room_checkpoint.certified_generation = 0;
    room_checkpoint.rejected = room_checkpoint.rejection_reported = 0;
    if (!sys || !room_resource_generation || !event_initialized ||
        !room_view.data || !room_view.size ||
        !monitor_capture_save_span(candidate, sys->itm, sys->save_ct, 1) ||
        !recvx_room_catalog_find(candidate[0x09], candidate[0x0a], candidate[0x0b],
            &archive_entry, &room_name) || archive_entry + 1u != room_view.text_archive_entry ||
        !recvx_dc_checkpoint_digest(room_view.data, room_view.size, digest)) {
        room_checkpoint.rejected = 1u;
        return;
    }
    memcpy(candidate + 0x838, checkpoint_magic, sizeof(checkpoint_magic));
    monitor_checkpoint_put32(candidate + 0x840, 2u);
    monitor_checkpoint_put32(candidate + 0x844, RECVX_ROOM_CHECKPOINT_BYTES);
    monitor_checkpoint_put32(candidate + 0x848, sys->random_state);
    /* Keep the story costume (including --claire-costume) independent of live overrides. */
    if (!player_read_owner.installed || player_read_owner.story_player != candidate[0x08]) {
        room_checkpoint.rejected = 1u;
        return;
    }
    monitor_checkpoint_put32(candidate + 0x84c, (uint32_t)player_read_owner.story_costume);
    const unsigned sound_valid=room_sound_resume.bank_accepted &&
        room_sound_resume.bank_generation==room_resource_generation;
    /* Preserve travel record eligibility across manual and automatic reloads. */
    monitor_checkpoint_put32(candidate + 0x850, (sys->ss_flg & 1u) |
        (monitor_travel_practice ? RECVX_CHECKPOINT_TRAVEL_UNRANKED : 0u) |
        (crossbow_triple ? RECVX_CHECKPOINT_CROSSBOW_TRIPLE : 0u) |
        (sound_valid ? 0x10000u | ((room_sound_resume.bank_key%10u)<<8) : 0u));
    if (sound_valid && room_sound_resume.enemy_shot.archive)
        checkpoint_store_shot(candidate, digest, &room_sound_resume.enemy_shot);
    else memcpy(candidate + 0x854, digest, 64u);
    if (!recvx_monitor_checkpoint_validate(candidate, sizeof(candidate))) {
        room_checkpoint.rejected = 1u;
        return;
    }
    memcpy(room_checkpoint.candidate, candidate, sizeof(candidate));
}

static int monitor_checkpoint_accept_room(void)
{
    char digest[65];
    if (!room_checkpoint.loading || room_checkpoint.load_room_checked) return 1;
    const uint8_t *data = room_checkpoint.candidate;
    char expected[65];
    monitor_checkpoint_room_digest(data, expected);
    if (!sys || !native_load_requested || !room_view.data || !room_view.size ||
        (uint8_t)sys->stg_no != data[0x09] || (uint8_t)sys->rom_no != data[0x0a] ||
        (uint8_t)sys->rcase != data[0x0b] || sys->pos_no != data[0x0c] ||
        !recvx_dc_checkpoint_digest(room_view.data, room_view.size, digest) ||
        memcmp(digest, expected, 64u)) {
        monitor_failure = "native room checkpoint RDX/entry mismatch; session retirement required";
        fprintf(stderr, "Monitor boundary=room.checkpoint.resource caller=FinishRoom "
            "generation=%llu room=%d/%d accepted_prefix=retained replay=refused\n",
            (unsigned long long)room_resource_generation,
            sys ? sys->stg_no : -1, sys ? sys->rom_no : -1);
        return 0;
    }
    /* Older checkpoints omitted the accepted sound branch; schema2 could
     * also recapture that bad initial load. This exact RDX is witnessed by
     * RM1120 EVT+d6/d8/dc: SoundCase(1), RoomCase(1), Door(stage3,room9).
     * Do not infer sound case from rcase in other rooms or alter source
     * RoomSoundCaseNo (a pending request for the NEXT room). */
    if(data[0x09]==3u && data[0x0a]==9u && data[0x0b]==1u &&
        !memcmp(digest,"1c1b9606454ec8962bf30e3f115ac8743a2e480e3302b6d84c5fdc9aad33b894",64u) &&
        (!native_load_sound_valid || native_load_sound_key==3090u)) {
        native_load_sound_key=3091u;native_load_sound_valid=1u;
        if (monitor_u32(data + 0x840) == 1u)
            monitor_checkpoint_put32(room_checkpoint.candidate + 0x840, 2u);
        const uint32_t flags = monitor_u32(data + 0x850);
        monitor_checkpoint_put32(room_checkpoint.candidate + 0x850,
            (flags & ~RECVX_CHECKPOINT_SOUND_FIELDS) | 0x10100u);
        fprintf(stderr,"Monitor boundary=room.checkpoint.sound-recovery caller=FinishRoom "
            "room=3/9/1 key=3091 witness=RM1120:EVT+d6/d8/dc resource=sha256-exact "
            "durable_flags_rng=unchanged\n");
    }
    /* US RM7110 events 9/26 enter this exact RM7160 initializer. With
     * EV349/350/356 clear, scd1 starts event 8 (EVT+3fc, SHOT 0305).
     * RM7110 and RM7130 carry byte-identical type 2/bank 3 sections.
     * Recover only that section; the donor SHA is checked before commit. */
    if (monitor_u32(data + 0x840) < 3u && data[8] == 1u && data[9] == 7u &&
        data[10] == 16u && data[11] == 0u && data[12] == 1u &&
        (monitor_u32(data + 0x850) & 1u) && (!native_load_sound_valid || native_load_sound_key == 7160u) &&
        !(monitor_u32(data + 0x3c) & 0x6u) && !(monitor_u32(data + 0x40) & 0x08000000u) &&
        !strcmp(digest, "021f4646c1930afa4bc6d500a2ad2b83d8801765b2675aed9c54eeaf4f31fb70")) {
        static const RecvxEnemyShotSource witness = {
            2u, 7110u, "a0475f27e3165202ea9cd6559f3d2345c6ed6d3538d92e64935b4da5fa23a856"
        };
        native_load_sound_key = 7160u;
        native_load_sound_valid = 1u;
        native_load_enemy_shot = witness;
        monitor_checkpoint_put32(room_checkpoint.candidate + 0x850, monitor_u32(data + 0x850) | 0x10000u);
        checkpoint_store_shot(room_checkpoint.candidate, digest, &witness);
        fprintf(stderr, "Monitor boundary=room.checkpoint.sound-recovery caller=FinishRoom "
            "room=7/16/0 entry=1 source=2/7110 witness=RM7160:EVT+3fc shot=pending\n");
    }
    room_checkpoint.candidate_generation = room_resource_generation;
    room_checkpoint.load_room_checked = 1u;
    return 1;
}

int recvx_monitor_checkpoint_confirm(void)
{
    /* The caller provides the complete task-scan success boundary. The local
     * generation gates reject old departing rooms and incomplete attachments. */
    if (!sys || monitor_failure || monitor_phase < 9u || door_room_load_pending ||
        !room_resource_generation || room_checkpoint.candidate_generation != room_resource_generation ||
        !monitor_room_publication_matches() || !recvx_monitor_room_frame_ready() ||
        !event_initialized || room_sound_resume.generation != room_resource_generation ||
        !room_sound_resume.complete || room_sound_resume.failure || recvx_monitor_sound_bank_pending() ||
        (!room_checkpoint.rejected && ((uint8_t)sys->stg_no != room_checkpoint.candidate[0x09] ||
            (uint8_t)sys->rom_no != room_checkpoint.candidate[0x0a])) ||
        (sys->cb_flg & 1u) || (sys->ts_flg & 0x180u))
        return 0;
    if (room_checkpoint.certified_generation == room_resource_generation) return 0;
    if (room_checkpoint.rejected ||
        !recvx_monitor_checkpoint_validate(room_checkpoint.candidate, sizeof(room_checkpoint.candidate))) {
        if (!room_checkpoint.rejection_reported) {
            room_checkpoint.rejection_reported = 1u;
            return -1;
        }
        return 0;
    }
    if (room_checkpoint_serial == UINT64_MAX) return -1;
    memcpy(room_checkpoint.certified, room_checkpoint.candidate, sizeof(room_checkpoint.certified));
    room_checkpoint.certified_generation = room_resource_generation;
    room_checkpoint.serial = ++room_checkpoint_serial;
    const int restored = room_checkpoint.restored_generation == room_resource_generation;
    room_checkpoint.restored_generation = 0;
    room_checkpoint.loading = 0;
    fprintf(stderr, "Monitor room checkpoint certified: serial=%llu generation=%llu "
        "room=%u/%u/%u entry=%u owner=post-InitEvent-baseline rebuild=saved-game\n",
        (unsigned long long)room_checkpoint.serial, (unsigned long long)room_resource_generation,
        (unsigned)room_checkpoint.certified[0x09], (unsigned)room_checkpoint.certified[0x0a],
        (unsigned)room_checkpoint.certified[0x0b], (unsigned)room_checkpoint.certified[0x0c]);
    return restored ? 2 : 1;
}

int recvx_monitor_checkpoint_capture(uint8_t *out, size_t size, uint64_t *serial)
{
    if (!out || !serial || !sys || size != RECVX_ROOM_CHECKPOINT_BYTES ||
        !room_checkpoint.serial || !room_checkpoint.certified_generation ||
        room_checkpoint.certified_generation != room_resource_generation ||
        !monitor_room_publication_matches() || !recvx_monitor_room_frame_ready() ||
        (uint8_t)sys->stg_no != room_checkpoint.certified[0x09] ||
        (uint8_t)sys->rom_no != room_checkpoint.certified[0x0a])
        return 0;
    memcpy(out, room_checkpoint.certified, sizeof(room_checkpoint.certified));
    *serial = room_checkpoint.serial;
    return 1;
}

int recvx_monitor_checkpoint_load(const uint8_t *data, size_t size)
{
    if (!recvx_monitor_checkpoint_validate(data, size) || !sys || !source ||
        monitor_phase || room_publication_generation || room_runtime.resource || native_load_requested ||
        player_initialized || sys->obwp || sys->itwp ||
        !recvx_opening_workspace_check())
        return 0;
    if (!monitor_apply_save_span(data, MONITOR_TITLE_RETURN_COPY_BYTES)) return 0;
    monitor_countdown_restore_after_load(data);
    memcpy(room_checkpoint.candidate, data, size);
    room_checkpoint.loading = 1u;
    room_checkpoint.load_room_checked = 0;
    room_checkpoint.rejected = room_checkpoint.rejection_reported = 0;
    sys->random_state = monitor_u32(data + 0x848);
    sys->costume = (int32_t)monitor_u32(data + 0x84c);
    native_load_requested = 1;
    native_load_applied = 0;
    sys->ss_flg = (sys->ss_flg & ~1u) | (monitor_u32(data + 0x850)&1u) | 0x200u;
    monitor_travel_practice = !!(monitor_u32(data + 0x850) & RECVX_CHECKPOINT_TRAVEL_UNRANKED);
    /* Older snapshots have this bit clear. Restore before the retry point is captured. */
    crossbow_triple = (monitor_u32(data + 0x850) & RECVX_CHECKPOINT_CROSSBOW_TRIPLE) != 0u;
    const uint32_t schema = monitor_u32(data + 0x840), flags = monitor_u32(data + 0x850);
    memset(&native_load_enemy_shot, 0, sizeof(native_load_enemy_shot));
    if (schema == 3u) {
        native_load_enemy_shot.archive = 1u + ((flags >> 4) & 1u);
        native_load_enemy_shot.key = checkpoint_shot_key(flags);
        checkpoint_digest_text(data + 0x874, native_load_enemy_shot.digest);
    }
    native_load_sound_valid = schema >= 2u && (flags & 0x10000u) != 0u;
    native_load_sound_key=(unsigned)data[0x09]*1000u+(unsigned)data[0x0a]*10u+
        ((monitor_u32(data + 0x850)>>8)&15u);
    /* bhPopGameData hands these exact scheduler masks to Opening. The
     * isolated freshly opened Title instead retains Firstmovie bit0x8. */
    sys->tk_flg = 0x300020u;
    sys->ts_flg = 0;
    /* Source bhFirstGameStart owns task/object/view/sound initialization. It
     * retains the decoded progress because the source saved-game bit is set. */
    bhFirstGameStart();
    recvx_opening_next_task();
    fprintf(stderr, "Monitor room checkpoint load scheduled: room=%u/%u/%u entry=%u "
        "save_count=%d retry_count=%d system_settings=fresh-session-not-in-state\n",
        (unsigned)data[0x09], (unsigned)data[0x0a], (unsigned)data[0x0b],
        (unsigned)data[0x0c], sys->save_ct, (int)sys->retry_ct);
    return 1;
}
