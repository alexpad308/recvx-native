#include "versions/ps2/runtime/opening_host.h"
#include "versions/ps2/runtime/game_sound.h"
#include "versions/ps2/runtime/room_directory.h"
#include "versions/ps2/runtime/mercenaries_route.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

_Static_assert(sizeof(O_WRK) == 1776 && sizeof(ML_WORK) == 40, "Audited x64 object layout");
_Static_assert(sizeof(NJS_TEXTURE_VTX) == 24 && sizeof(NJS_SPHERE) == 16 &&
                   sizeof(NJS_SCREEN) == 20,
               "Pointer-free geometry layout");
unsigned char *keepmem;
float BHD_ASPECT_X, BHD_ASPECT_Y;
NJS_SCREEN _nj_screen_;
NJS_MATRIX NaViewScreenMatrix;
float fNaViwAspectW, fNaViwAspectH, fNaViwOffsetX, fNaViwOffsetY;
float fNaViwHalfW, fNaViwHalfH, ClipDispW, ClipDispH;
float fNaViwClipNear, fNaViwClipFar, _fNaViwClipNear, _fNaViwClipFar;
float Ps2_zbuff_a, Ps2_zbuff_b;
float fVu1NearClip, fVu1FarClip, fVu1InvNearClip;
static float cone[4][3];
static float projection, offset_x, offset_y, aspect_x, aspect_y;
static unsigned char *workspace_base;
static size_t keep_offset;
static int title_return_path;

void recvx_opening_reset(void)
{
    keepmem = workspace_base = NULL;
    keep_offset = 0;
    title_return_path = 0;
    BHD_ASPECT_X = fNaViwAspectW = 1.174f;
    BHD_ASPECT_Y = fNaViwAspectH = 1.0f;
    fNaViwOffsetX = fNaViwOffsetY = 2048.0f;
    fNaViwHalfW = fNaViwHalfH = 0;
    ClipDispW = ClipDispH = 2047.0f;
    _nj_screen_ = (NJS_SCREEN){0};
    memset(NaViewScreenMatrix, 0, sizeof(NaViewScreenMatrix));
    /* Native session reset to the original NaView declaration defaults. */
    njClipZ(-1.0f, -65535.0f);
    memset(cone, 0, sizeof(cone));
    projection = offset_x = offset_y = aspect_x = aspect_y = 0;
}
void recvx_opening_workspace_init(void)
{
    if (keepmem || recvx_title_state_heap_used() != RECVX_SAVE_WORKSPACE_BYTES)
        recvx_title_required("Opening workspace initialized twice or wrong save span");
    workspace_base = sys->memp - RECVX_SAVE_WORKSPACE_BYTES;
    memset(workspace_base, 0, RECVX_SAVE_WORKSPACE_BYTES);
    TypewriterKeepMemory(); // Original800-byte request, allocator aligns to64.
    keepmem = sys->mempb = sys->memp;
    keep_offset = recvx_title_state_heap_used(); // 2112 +800 =2912.
}
void recvx_opening_close(void)
{
    sys->obwp = sys->itwp = NULL;
    sys->typ_exp = NULL;
    sys->mempb = NULL;
    keepmem = workspace_base = NULL;
    keep_offset = 0;
}
size_t recvx_opening_keep_offset(void)
{
    return keep_offset;
}
static int zero_bytes(const void *pointer, size_t bytes)
{
    const unsigned char *p = pointer;
    for (size_t i = 0; i < bytes; ++i)
        if (p[i])
            return 0;
    return 1;
}
int recvx_opening_workspace_check(void)
{
    return workspace_base && keep_offset == 2912 && keepmem == workspace_base + 2912 &&
           sys->typ_exp == workspace_base + 2112 &&
           zero_bytes(workspace_base, RECVX_SAVE_WORKSPACE_BYTES) && zero_bytes(sys->typ_exp, 800);
}
int recvx_opening_pool_check(void)
{
    if (!recvx_opening_workspace_check() || sys->memp != keepmem || sys->obwp || sys->itwp)
        return 0;
    // Exercise native element31 (beyond the old39936-byte range), then call the
    // actual adapted original clear function. Never run with active objects.
    sys->obwp = (O_WRK *)bhGetFreeMemory(32 * sizeof(O_WRK), 32);
    sys->itwp = (O_WRK *)bhGetFreeMemory(32 * sizeof(O_WRK), 32);
    unsigned char *guard = bhGetFreeMemory(64, 32);
    memset(guard, 0xA7, 64);
    memset(sys->obwp, 0x5A, 32 * sizeof(O_WRK));
    memset(sys->itwp, 0xA5, 32 * sizeof(O_WRK));
    bhInitObjItm();
    int ok = zero_bytes(sys->obwp, 32 * sizeof(O_WRK)) &&
             zero_bytes(sys->itwp, 32 * sizeof(O_WRK)) && recvx_opening_workspace_check() &&
             (unsigned char *)sys->obwp == workspace_base + 2944 &&
             (unsigned char *)sys->itwp == workspace_base + 59776;
    for (unsigned i = 0; i < 64; ++i)
        ok = ok && guard[i] == 0xA7;
    // Restore the bump mark explicitly, as original room initialization does.
    sys->memp = keepmem;
    sys->obwp = sys->itwp = NULL;
    return ok;
}
void njUnitMatrix(NJS_MATRIX *matrix)
{
    if (!matrix)
        recvx_title_required("njUnitMatrix implicit matrix stack");
    memset(*matrix, 0, sizeof(*matrix));
    (*matrix)[0] = (*matrix)[5] = (*matrix)[10] = (*matrix)[15] = 1;
}
void Ps2CalcScreenCone(void)
{
    // CPU geometric equivalent of the four Ps2SetPlane calls. Only xyz normals
    // are used here; PS2's VU reciprocal-sqrt rounding is not claimed.
    const float corners[4][3] = {{-320, -240, 0}, {320, -240, 0}, {320, 240, 0}, {-320, 240, 0}};
    for (unsigned i = 0; i < 4; ++i)
    {
        const float *a = corners[(i + 1) % 4], *b = corners[i];
        float normal[3] = {a[1] * _nj_screen_.dist - _nj_screen_.dist * b[1],
                           _nj_screen_.dist * b[0] - a[0] * _nj_screen_.dist,
                           a[0] * b[1] - a[1] * b[0]};
        const float length =
            sqrtf(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]);
        if (!(length > 0) || !isfinite(length))
            recvx_title_required("Invalid screen cone");
        for (unsigned j = 0; j < 3; ++j)
            cone[i][j] = normal[j] / length;
    }
}
void vu1SetScreenProjection(float distance)
{
    if (!isfinite(distance) || distance <= 0)
        recvx_title_required("Invalid screen projection");
    projection = distance;
    /* Native draw publication consumes screen and depth coefficients directly.
     * Retire the unconsumed VU clip matrices; no PS2 VU submission is made. */
}
void vu1SetNearFarClip(float near_z, float far_z)
{
    /* CPU register writes from the original vu1SetNearFarClip. These are
     * derived from NaView, captured for the actual native projection consumer. */
    fVu1NearClip = near_z;
    fVu1FarClip = far_z;
    fVu1InvNearClip = 1.0f / fVu1NearClip;
    if (!isfinite(near_z) || !isfinite(far_z) || near_z < 1.0f || far_z <= near_z)
        recvx_title_required("Ninja clip projection malformed/unsupported");
    /* Hardware register upload/_Make_ClipMatrix replaced by the D3D draw
     * snapshot below the source CalcPs2ZbuffAB call. Prefix writes remain. */
}

void vu1SetScreenOffset(float x, float y)
{
    if (!isfinite(x) || !isfinite(y))
        recvx_title_required("Invalid screen offset");
    offset_x = x;
    offset_y = y;
}
void vu1SetScreenAspect(float x, float y)
{
    if (!isfinite(x) || !isfinite(y) || x <= 0 || y <= 0)
        recvx_title_required("Invalid screen aspect");
    aspect_x = x;
    aspect_y = y;
}
void recvx_opening_sound_initialize(void)
{
    // Validate the reached Opening state before forwarding to original sound reset.
    if (!recvx_opening_workspace_check() || (unsigned char *)sys->obwp != workspace_base + 2944 ||
        (unsigned char *)sys->itwp != workspace_base + 59776 ||
        sys->mempb != workspace_base + 116608 || !zero_bytes(sys->obwp, 32 * sizeof(O_WRK)) ||
        !zero_bytes(sys->itwp, 32 * sizeof(O_WRK)) || sys->mn_mode0 != 1 || sys->mn_mode1 ||
        sys->mn_mode2 || sys->mn_mode3 || _nj_screen_.dist != 500 || fNaViwHalfW != 320 ||
        fNaViwHalfH != 240 || projection != 500 || offset_x != 2048 || offset_y != 2048 ||
        aspect_x != 1.174f || aspect_y != 1 || NaViewScreenMatrix[0] != 1.174f ||
        NaViewScreenMatrix[15] != 500)
        recvx_title_required("Opening workspace/view invariant failed");
    fprintf(stderr,
            "Opening initialized: keep=2912 obwp=2944 itwp=59776 end=116608 "
            "object_bytes=1776 tasks=0x%08x suppressed=0x%08x\n",
            sys->tk_flg, sys->ts_flg);
    recvx_game_sound_initialize();
}

void recvx_opening_next_task(void)
{
    /* bhFirstGameStart deliberately leaves bit 0x40 in ts_flg when the
     * Title timeout/return-title path is active (ss_flg had 0x400000).
     * That is a legitimate continuation state, and the source routine also
     * skips the fresh-game player/stage initialization in that case. */
    const int title_timeout = (sys->ss_flg & 0x400000u) != 0;
    const int loading = (sys->ss_flg & 0x200u) != 0;
    const unsigned expected_ts = title_timeout ? 0x3DFC0u : 0x3DF80u;
    if (!recvx_game_sound_check() || sys->tk_flg != 0x73DFC0 || sys->ts_flg != expected_ts ||
        sys->ond_cx || sys->ond_n[0] != 1 || sys->ond_n[1] || sys->ond_n[2])
        recvx_title_required("Opening post-initialization state invariant failed");
    if (!title_timeout && !loading)
    {
        const int battle = sys->gm_mode == 3;
        if (sys->stg_no != (battle ? 5 : 0) || sys->rom_no != (battle ? 50 : 0) ||
            sys->rcase || sys->ply_id != (battle ? 3 : 0))
            recvx_title_required("Opening initial stage state invariant failed");
        for (unsigned i = 0; i < 4; ++i)
            if (sys->ply_hp[i] != (sys->gm_mode == 2 ? 320 : 160) || sys->ply_stflg[i] != 0x40000000 || sys->ply_wno[i])
                recvx_title_required("Opening initial player state invariant failed");
        /* The title uses the normal fresh player and workspace. Redirect
         * only after validating both, before Monitor requests any room. */
        if (recvx_monitor_merc_session()) {
            const RecvxMercArena *arena = recvx_merc_arena(recvx_monitor_merc_map());
            const int index = arena ? recvx_room_directory_find(arena->stage, arena->room, 0u) : -1;
            const RecvxRoomRoute *route = index < 0 ? NULL : recvx_room_route((unsigned)index);
            if (sys->gm_mode != 0 || !arena || !route || route->positions <= arena->position ||
                (unsigned)index + 1u != arena->text_entry)
                recvx_title_required("merc.entry.room-position");
            const RecvxMercKit *kit = recvx_merc_kit(recvx_monitor_merc_fighter());
            if (!kit) recvx_title_required("merc.entry.fighter");
            const unsigned player = recvx_player_appearance_profile(kit->appearance, 0u);
            if (player >= 4u) recvx_title_required("merc.entry.player");
            sys->ply_id = (char)player;
            sys->cng_pid = (int32_t)player;
            sys->costume = recvx_player_appearance_costume(kit->appearance, 0);
            sys->stg_no = (char)arena->stage;
            sys->rom_no = (char)arena->room;
            sys->pos_no = (unsigned char)arena->position;
            recvx_game_sound_set_room_case(route->sound_case);
        }
        fprintf(stderr,"Opening returned: hp=%d mode=%d hard=%u stage=%d room=%d player=%d ond=1,0,0\n", sys->ply_hp[0],sys->gm_mode,sys->hard_story,sys->stg_no,sys->rom_no,sys->ply_id);
    }
    else if (title_timeout)
        fputs("Opening returned: Title timeout/return-title state ts_flg=0x3DFC0\n", stderr);
    else
        fputs("Opening returned: native load state retained ts_flg=0x3DF80\n", stderr);
    title_return_path = title_timeout;
    // The original pad task now executes after this boundary.
}

int recvx_opening_title_return(void)
{
    return title_return_path;
}

void recvx_opening_clear_title_return(void)
{
    title_return_path = 0;
}

int recvx_opening_contracts(void)
{
    const unsigned flags[] = {0, 0x200, 0x400000};
    for (unsigned f = 0; f < 3; ++f)
        for (int mode = 0; mode < 4; ++mode)
        {
            sys->ss_flg = flags[f];
            sys->tk_flg = 0x300020;
            sys->gm_mode = mode;
            sys->stg_no = sys->rom_no = sys->rcase = sys->ply_id = 77;
            sys->ond_cx = sys->ond_n[0] = sys->ond_n[1] = sys->ond_n[2] = 77;
            memset(&sys->mn_mode0, 0xA5, 4);
            for (unsigned i = 0; i < 4; ++i)
            {
                sys->ply_hp[i] = 77;
                sys->ply_stflg[i] = 77;
                sys->ply_wno[i] = 77;
            }
            bhFirstGameStart();
            if (sys->ss_flg != (flags[f] | 0x100) || sys->tk_flg != 0x73DFC0 ||
                sys->ts_flg != (f == 2 ? 0x3DFC0u : 0x3DF80u) || sys->ond_cx ||
                sys->ond_n[0] != 1 || sys->ond_n[1] || sys->ond_n[2] || !recvx_game_sound_check())
                return 0;
            for (unsigned i = 0; i < 4; ++i)
                if (sys->ply_hp[i] != (f           ? 77
                                       : mode == 2 ? 320
                                                   : 160) ||
                    sys->ply_stflg[i] != (f ? 77u : 0x40000000u) || sys->ply_wno[i] != (f ? 77 : 0))
                    return 0;
            if (sys->stg_no != (f           ? 77
                                : mode == 3 ? 5
                                            : 0) ||
                sys->rom_no != (f           ? 77
                                : mode == 3 ? 50
                                            : 0) ||
                sys->ply_id != (f           ? 77
                                : mode == 3 ? 3
                                            : 0) ||
                sys->rcase != (f ? 77 : 0))
                return 0;
        }
    return 1;
}
