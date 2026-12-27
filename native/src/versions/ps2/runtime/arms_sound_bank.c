#include "versions/ps2/runtime/arms_sound_bank.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

static uint32_t word(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
        (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void arms_read_retire(RecvxArmsSoundBank *state);

#include "arms_sound_request.inc"

static int arms_source_special(const RecvxArmsSoundBank *state)
{
    /* Background-bank special handling has no ARMS owner.  Keep such records
     * required rather than silently treating them as completed. */
    (void)state;
    return 0;
}

static int arms_source_submit(RecvxArmsSoundBank *state)
{
    if (!state || !state->data || state->offset > state->size ||
        state->bytes > state->size - state->offset || state->type != 2u ||
        state->bank != 1u || !state->install)
        return -1;
    return state->install(state->bank, state->data + state->offset, state->bytes);
}

static int arms_source_environment(RecvxArmsSoundBank *state)
{
    if (!state || !state->data || state->offset > state->size ||
        state->bytes > state->size - state->offset || state->type != 5u ||
        state->bytes < 16u || !state->environment)
        return -1;
    return state->environment(state->data + state->offset, state->bytes);
}

static int arms_source_transfer_pending(const RecvxArmsSoundBank *state)
{
    /* Native install acceptance is synchronous host admission only. */
    (void)state;
    return 0;
}

static int arms_source_advance(RecvxArmsSoundBank *state)
{
    if (!state || !state->data || state->header_cursor > state->size ||
        state->size - state->header_cursor < 32u)
        return -2;
    const size_t next = state->header_cursor + 16u;
    state->offset = word(state->data + next);
    state->bytes = word(state->data + next + 4u);
    state->type = word(state->data + next + 8u);
    state->bank = word(state->data + next + 12u);
    state->header_cursor = next;
    return 0;
}

static int arms_source_finish(RecvxArmsSoundBank *state)
{
    if (!state || !state->finish_fx) return -1;
    const int result = state->finish_fx();
    if (result) return result;
    free(state->data);
    state->data = NULL;
    state->size = 0;
    state->read_mode = state->request = 0;
    state->completed = 1;
    return 0;
}

#include "arms_sound_transfer.inc"

void recvx_arms_sound_bank_reset(RecvxArmsSoundBank *state)
{
    if (!state) return;
    arms_read_retire(state);
    free(state->data);
    memset(state, 0, sizeof(*state));
}

int recvx_arms_sound_bank_request(RecvxArmsSoundBank *state, unsigned weapon, unsigned disc_number)
{
    /* Pinned player.c WpnTab[23].snd_wpno; US ELF 0x355b30, stride0x68,
     * field+0x5c. The ABI checker compares every value against the US ELF. */
    static const int arms[] = {-1,19,12,0,1,3,4,2,16,0,11,6,7,13,8,10,9,18,15,17,14,7,13};
    if (!state || weapon >= sizeof(arms) / sizeof(arms[0]) || disc_number < 1 || disc_number > 2)
        return -2;
    if (state->request || state->data || state->read_mode || state->read_result ||
        state->read_phase || state->index_handle || state->pack_handle || state->index_data) return -1;
    state->request = 2;
    state->completed = 0;
    state->source_load_failed = 0;
    state->header_cursor = 0;
    state->arms_number = (unsigned)arms[weapon];
    state->standalone = arms[weapon] < 0;
    state->disc_number = disc_number;
    return source_RequestArmsSoundBank(state, state->arms_number);
}

int recvx_arms_sound_bank_validate(RecvxArmsSoundBank *state)
{
    if (!state || !state->data || state->size < 32 || state->size > 16u * 1024u * 1024u) return -2;
    size_t cursor = 0, minimum = state->size, previous_end = 0;
    unsigned records = 0;
    for (;;)
    {
        if (cursor > minimum || minimum - cursor < 16) return -2;
        const unsigned char *header = state->data + cursor;
        const uint32_t offset = word(header), bytes = word(header + 4);
        if (!offset) break;
        if (++records > 256 || word(header + 8) > 5 || word(header + 12) > 255 ||
            !bytes || offset > state->size || bytes > state->size - offset ||
            offset < previous_end) return -2;
        if (offset < minimum) minimum = offset;
        previous_end = (size_t)offset + bytes;
        cursor += 16;
    }
    if (!records) return -2;
    state->offset = word(state->data);
    state->bytes = word(state->data + 4);
    state->type = word(state->data + 8);
    state->bank = word(state->data + 12);
    return 0;
}

int recvx_arms_sound_bank_tick(RecvxArmsSoundBank *state, RecvxDisc *disc)
{
    if (!state) return -2;
    if (!state->request) return 0;
    if (state->request != 2 || !disc) return -2;
    if (state->read_mode == 2 || state->read_mode == 3)
    {
        const int result = source_arms_sound_transfer(state);
        if (result < 0) return result;
        if (state->read_mode == 3)
            fprintf(stderr, "Arms sound transfer accepted: key=0x%04x type=%u bank=%u read_mode=3 request=2 completion=pending-next-tick\n",
                state->key, state->type, state->bank);
        /* The source body returns its per-scan WAITING value; this owner API
         * reports accepted progress as zero so the live ADXF scheduler does
         * not convert a normal next-tick wait into sticky failure. */
        return 0;
    }
    if (state->read_mode != 0 || state->data) return -2;
    char name[32];
    RecvxRange range;
    unsigned entry = 0;
    if (state->standalone)
    {
        snprintf(name, sizeof(name), "ARMS_%u.SPQ", state->arms_number);
        if (!recvx_disc_find(disc, name, &range) || !range.size)
        {
            /* LoadSoundPackFile clears SpqFileReadRequestFlag on a missing
             * standalone file; it does not install a synthetic sound bank. */
            state->request = 0;
            state->completed = 1;
            state->source_load_failed = 1;
            fprintf(stderr, "Arms standalone sound missing: file=%s key=0xffff "
                "request=0 source-load-failed=true\n", name);
            return 0;
        }
    }
    else
    {
    snprintf(name, sizeof(name), "MULTSPQ%u.IDX", state->disc_number);
    RecvxRange index;
    unsigned char keys[2048];
    if (!recvx_disc_find(disc, name, &index) || index.size != sizeof(keys) ||
        !recvx_disc_read(disc, index, 0, keys, sizeof(keys))) return -2;
    for (; entry < 1024; ++entry)
    {
        const unsigned key = keys[entry * 2] | (unsigned)keys[entry * 2 + 1] << 8;
        if (key == 65535) return -2;
        if (key == state->key) break;
    }
    if (entry == 1024) return -2;
    snprintf(name, sizeof(name), "MULTSPQ%u.AFS", state->disc_number);
    RecvxRange archive;
    RecvxAfs afs;
    if (!recvx_disc_find(disc, name, &archive) || !recvx_afs_open(disc, archive, &afs) ||
        !recvx_afs_entry(disc, &afs, entry, &range) || !range.size || range.size > 16u * 1024u * 1024u)
        return -2;
    }
    if (!range.size || range.size > 16u * 1024u * 1024u) return -2;
    RecvxArmsSoundBank staged = *state;
    staged.data = malloc((size_t)range.size);
    if (!staged.data) return -1;
    staged.size = (size_t)range.size;
    if (!recvx_disc_read(disc, range, 0, staged.data, staged.size) || recvx_arms_sound_bank_validate(&staged))
    { free(staged.data); return -2; }
    staged.entry = entry;
    /* Synchronous host read fulfills source case0 fallthrough case1. Only
     * the next Vsync call may dispatch case2 SetSoundData. */
    staged.read_mode = 2;
    *state = staged;
    fprintf(stderr, "Arms sound pack read: archive=%s entry=%u key=0x%04x bytes=%zu "
        "read_mode=2 request=2 transfer=pending\n", name, entry, state->key, state->size);
    return 0;
}

/* One production request owns IDX and payload through source case0/1.
 * The historical isolated API above retains synchronous/atomic inspection;
 * production never enters its synchronous read tail. */
static void arms_read_retire(RecvxArmsSoundBank *state)
{
    if (state->index_handle) { ADXF_Stop(state->index_handle); ADXF_Close(state->index_handle); }
    if (state->pack_handle) { ADXF_Stop(state->pack_handle); ADXF_Close(state->pack_handle); }
    state->index_handle = state->pack_handle = NULL;
    free(state->index_data); state->index_data = NULL;
    state->index_size = state->index_capacity = state->pack_capacity = 0;
    state->read_phase = state->read_disc_number = state->read_arms_number = state->read_standalone = 0;
    state->read_key = 0; state->read_disc = NULL;
    state->archive = (RecvxAfs){0};
}

static int arms_read_reject(RecvxArmsSoundBank *state, int result, const char *phase)
{
    if (!state->read_result) {
        state->read_result = result == -2 ? -2 : -1;
        fprintf(stderr,"Arms sound REQUIRED: boundary=arms.spq-read.source phase=%s "
            "key=0x%04x disc=%u entry=%u read_mode=%u read_phase=%u logical=%zu capacity=%zu "
            "disc_owner=%p result=%d partial_writes=retained replay=refused retirement=cold-session\n",
            phase,state->key,state->disc_number,state->entry,state->read_mode,state->read_phase,
            state->size,state->pack_capacity,(void *)state->read_disc,state->read_result);
    }
    return state->read_result;
}

static int arms_read_payload(RecvxArmsSoundBank *state, RecvxRange range)
{
    if (!range.size || range.size > 16u * 1024u * 1024u || state->data || state->pack_handle)
        return arms_read_reject(state,-2,"payload-range");
    state->size = (size_t)range.size;
    state->pack_capacity = (state->size + 2047u) & ~(size_t)2047u;
    state->data = malloc(state->pack_capacity);
    state->pack_handle = ADXF_OpenRange(range);
    const int sectors = state->pack_handle ? ADXF_GetFsizeSct(state->pack_handle) : 0;
    if (!state->data || sectors <= 0 || (size_t)sectors != state->pack_capacity / 2048u ||
        ADXF_ReadNw32Host(state->pack_handle,sectors,state->data,state->pack_capacity) != sectors)
        return arms_read_reject(state,-1,"payload-submit");
    state->read_phase = 2u;
    state->read_mode = 1u;
    fprintf(stderr,"Arms sound payload submitted: key=0x%04x entry=%u logical=%zu capacity=%zu owner=ADXF\n",
        state->key,state->entry,state->size,state->pack_capacity);
    return 0;
}

int recvx_arms_sound_bank_tick_live(RecvxArmsSoundBank *state, RecvxDisc *disc)
{
    if (!state) return -2;
    if (state->read_result) return state->read_result;
    if (!state->request) return 0;
    if (state->request != 2u || !disc) return arms_read_reject(state,-2,"request-identity");
    if (state->read_disc && (state->read_disc != disc || state->read_key != state->key ||
        state->read_disc_number != state->disc_number || state->read_arms_number != state->arms_number ||
        state->read_standalone != state->standalone)) return arms_read_reject(state,-2,"read-identity");
    if (state->read_phase == 3u) {
        if (state->read_mode != 2u && state->read_mode != 3u)
            return arms_read_reject(state,-2,"header-mode");
        /* Reuse the existing source case2/3 services and partial-write order. */
        const int result = recvx_arms_sound_bank_tick(state,disc);
        if (result) return arms_read_reject(state,result,"header-transfer");
        if (!state->request) arms_read_retire(state);
        return 0;
    }
    if (state->read_phase == 2u) {
        const int status = ADXF_GetStat(state->pack_handle);
        if (status == ADXF_STAT_READING) return 0;
        if (status != ADXF_STAT_READEND) return arms_read_reject(state,status == ADXF_STAT_ERROR ? -1 : -2,"payload-status");
        if (recvx_arms_sound_bank_validate(state)) return arms_read_reject(state,-2,"payload-table");
        ADXF_Close(state->pack_handle); state->pack_handle = NULL;
        state->read_phase = 3u; state->read_mode = 2u;
        /* Source case1 publishes the header; case2 runs on the next Vsync. */
        return 0;
    }
    if (state->read_phase == 1u) {
        const int status = ADXF_GetStat(state->index_handle);
        if (status == ADXF_STAT_READING) return 0;
        if (status != ADXF_STAT_READEND) return arms_read_reject(state,status == ADXF_STAT_ERROR ? -1 : -2,"index-status");
        unsigned entry = UINT32_MAX;
        for (unsigned i = 0; i < state->index_size / 2u; ++i) {
            const unsigned key = (unsigned)state->index_data[i * 2u] | (unsigned)state->index_data[i * 2u + 1u] << 8;
            if (key == 65535u) break;
            if (key == state->key) { entry = i; break; }
        }
        RecvxRange range;
        if (entry == UINT32_MAX || !recvx_afs_entry(disc,&state->archive,entry,&range))
            return arms_read_reject(state,-2,"index-key");
        state->entry = entry;
        ADXF_Close(state->index_handle); state->index_handle = NULL;
        return arms_read_payload(state,range);
    }
    if (state->read_phase || state->read_mode || state->data || state->index_handle || state->pack_handle)
        return arms_read_reject(state,-2,"read-owner");
    state->read_disc = disc; state->read_key = state->key;
    state->read_disc_number = state->disc_number; state->read_arms_number = state->arms_number;
    state->read_standalone = state->standalone;
    char name[32]; RecvxRange range;
    if (state->standalone) {
        snprintf(name,sizeof(name),"ARMS_%u.SPQ",state->arms_number);
        if (!recvx_disc_find(disc,name,&range) || !range.size) {
            /* Original missing standalone request failure clears the request;
             * it does not publish a synthetic bank. */
            state->request = 0; state->completed = 1; state->source_load_failed = 1;
            arms_read_retire(state);
            return 0;
        }
        state->entry = 0;
        return arms_read_payload(state,range);
    }
    snprintf(name,sizeof(name),"MULTSPQ%u.IDX",state->disc_number);
    if (!recvx_disc_find(disc,name,&range) || range.size != 2048u)
        return arms_read_reject(state,-2,"index-range");
    snprintf(name,sizeof(name),"MULTSPQ%u.AFS",state->disc_number);
    RecvxRange archive;
    if (!recvx_disc_find(disc,name,&archive) || !recvx_afs_open(disc,archive,&state->archive))
        return arms_read_reject(state,-2,"archive-range");
    state->index_size = state->index_capacity = (size_t)range.size;
    state->index_data = malloc(state->index_capacity);
    state->index_handle = ADXF_OpenRange(range);
    if (!state->index_data || !state->index_handle || ADXF_GetFsizeSct(state->index_handle) != 1 ||
        ADXF_ReadNw32Host(state->index_handle,1,state->index_data,state->index_capacity) != 1)
        return arms_read_reject(state,-1,"index-submit");
    state->read_phase = 1u;
    return 0;
}
