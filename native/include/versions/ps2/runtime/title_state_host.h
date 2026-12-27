#pragma once
#include "versions/ps2/runtime/title_state.h"
#include "versions/ps2/runtime/system_sound.h"
#include "card_types.h"
#include "versions/ps2/runtime/card_query.h"
#include "versions/ps2/runtime/title_media.h"
#include <stddef.h>
#include <string.h>
#ifndef TRUE
#define TRUE 1
#endif
#include "versions/ps2/cri/file_wrappers.h"
#include "versions/ps2/input/pad_original.h"
#include "versions/ps2/runtime/monitor.h"
#include "versions/ps2/runtime/effect_runtime.h"
typedef struct O_WRK O_WRK;
enum { RECVX_PDM_SAVE_BYTES = 0x834 };

/* Host runtime field view ONLY; not SYS_WORK or a PS2 binary layout. The full
 * Title dispatcher reads these flags and allocator cursor. Other system fields
 * cannot be reached through this declaration. */
typedef struct
{
    unsigned int ss_flg;
    /* Host-owned CONFIGFILE projection. These fields are serialized only by
     * the explicit PS2 save-format adapter; they are not a PS2 struct overlay. */
    unsigned int ssd_ver, ssd_flg, ssd_reserve;
    char adjust_x, adjust_y, vibration;
    int best_tm[8];
    unsigned char *memp;
    char keytype;
    int gm_mode;
    int save_ct;
    /* Explicit SAVEFILE/PDM scalar projection; never a packed PS2 overlay. */
    uint32_t version;
    unsigned char cut_no, reserve0;
    signed char flr_no;
    float ply_pos[3];
    int32_t ply_ang;
    short reserve1;
    unsigned char evt_posno[4];
    int save_time, standby_time; /* Source time / stv_tm; VBlank / Vsync owners. */
    short spray_ct, retry_ct, clear_ct;
    unsigned int tk_flg, ts_flg;
    int pdm_keytpb;
    unsigned short typ_md0, typ_md1;
    unsigned char opt_md0; /* Native scalar, never a SYS_WORK disk overlay. */
    uint8_t gov_md0, gov_md1, gov_md2, gov_md3;
    int32_t gov_ct;
    int32_t evt_tmd, evt_tim, evt_tdg, evt_fcd, evt_fcdct; /* Source event display timer, independent of Event_T_timer. */
    void *gov_exp; /* Game Over source work; never saved or PS2 ABI. */
    uint32_t typ_flg;
    void *typ_exp;
    unsigned char *mempb;
    O_WRK *obwp, *itwp;
    unsigned char mn_mode0, mn_mode1, mn_mode2, mn_mode3;
    /* Original Monitor owner. mn_md packs mn_md0..3 explicitly, without
     * aliasing a byte field or claiming SYS_WORK/disk layout equivalence. */
    uint32_t mn_md, mn_stack[8];
    /* Borrowed heap RDT owner, native extent; never PS2 arena/disk layout. */
    const unsigned char *rdtp;
    size_t rdtsz;
    uint32_t txr_n, txr_ct; /* Queued model lists, not effect streams or GPU slots. */
    uint32_t error; /* Source error bit0: RDT version below 1.72. */
    uint32_t sdm_flg; /* Original sound request flags, shared by Monitor/task21. */
    uint32_t sdm_mode; /* Native scalar; source packed-byte reset becomes an explicit store. */
    /* Host byte views of original Monitor startup publications, never disk pointers. */
    const unsigned char *mes_ip, *mes_sp;
    unsigned char *doordp;
    unsigned char now_load_display; /* Source NowLoadDisp startup publication, not serialized. */
    int mn_setct;
    char ond_cx, ond_n[3];
    char stg_no, rom_no, rcase, ply_id;
    int32_t cng_pid; /* Deferred source player-change request, live SYS only; never saved. */
    int32_t costume; /* Source SYS scalar, persists across room event-runtime rebuilds. */
    short ply_hp[4];
    unsigned int ply_stflg[4];
    char ply_wno[4];
    unsigned int sp_flg, cb_flg, gm_flg;
    unsigned int mp_prm[4]; /* Original event map request, live SYS only. */
    uint32_t pt_flg;
    unsigned char com_num, com_md0, com_md1;
    unsigned int com_flg;
    RecvxMirrorPlane mirror_plane; /* Live SYS mr_pl; not serialized or room-retired. */
    RecvxWindState wind; /* Original SYS windr/windrb/winds/windsb, never saved. */
    void *com_exp; /* Room-owned native COM_EVT_WORK; never serialized or PS2 layout. */
    int bcl_ct; /* SYS_WORK scalar view; never a serialized overlay. */
    int fog_ct, fog_cngct;
    uint32_t fog_color;
    int32_t ef_slow; /* Source SYS signed scalar; outside save/effect images. */
    uint32_t effect_flags; /* Independent source SYS_WORK ef_flg; zero before producers. */
    RecvxEffectTextureOwner effect_textures; /* Single live SYS slot/count/bank owner. */
    int32_t ef_pbnk; /* Source dynamic CLUT cursor; RoomChangeSystem resets32. */
    int32_t eft_n; /* Original write-only startup scalar at frozen PS2 pin; not saved. */
    short filter_number, filter_rate; /* Source fil_no/fil_rt metadata; host filter draw open. */
    short evc_no, evc_kn, evc_ono, evc_okn;
    unsigned short fixcno, fixkno;
    uint32_t exm_attr; /* Original SYS examine identity, never serialized. */
    unsigned char room_ice; /* Source Ps2_ice_flag; clip selectors may update it. */
    unsigned char back_color_enabled; /* Original BackColorFlag host owner. */
    unsigned short mvi_tp; /* host-owned; source SYS_WORK zero initialization */
    unsigned short ssv_md0;
    uint32_t gfrm_ct; /* Original completed Game invocation clock, not renderer serial. */
    uint32_t thunder; /* Original unsigned SYS scalar; bhEff105 is its producer. */
    uint32_t random_state; /* US CRT rand state; not a SYS_WORK disk field. */
    unsigned short ssv_pad;
    int ssv_tim;
    const PDS_PERIPHERAL *p1per;
    unsigned int pad_on, pad_oncpy, pad_ps, pad_rs, pad_old;
    short pad_ax, pad_ay, pad_dx, pad_dy;
    unsigned short pad_ar, pad_al;
    int pdm_no, eor_ct, pad_port;
    const unsigned char *pdm_end; /* Logical PDM end, excluding sector padding. */
    unsigned pdm_alpha; /* Last bhSetPad label submission, cleared at Pad entry. */
    unsigned char *pdm_dp; /* Source PDM read destination; host arena pointer. */
    unsigned char *pdm_pd; /* Source PDM payload cursor after copied system span. */
    const void *mes_tp;
    /* Native runtime extension for the source-derived bhInitPlayer prefix.
     * These fields are not a PS2 serialization layout; they retain the eleven
     * host allocations before model/animation-dependent player setup. */
    unsigned char *plmdlp, *lmmdlp, *wrmdlp, *wlmdlp;
    unsigned char *plmthp, *plbmtp, *plwmtp, *plzmtp;
    unsigned char *plexwp, *plhdwp, *pletcp;
    /* Native runtime extensions for the next source-derived Monitor steps.
     * These are host-owned views and are never serialized as SYS_WORK bytes. */
    /* Derived borrow of the original actor owner, native x64 extent (not PS2 bytes). */
    unsigned char *enemy_work;
    unsigned int enemy_work_bytes;
    unsigned int enemy_slot_count;
    unsigned int itm[384];
    /* Source ic_flg has one owner shared by FileExit, Event family9 and the
     * SAVEFILE span at0xd4. Never keep a separate inventory flag mirror. */
    unsigned int ic_flg[16];
    unsigned int item_initialized_words;
    /* Host-owned room attachment produced by the Monitor resource seam. These
     * fields deliberately describe the decoded view; they are not a PS2
     * ROM_WORK serialization or pointer overlay. */
    const void *room_view;
    const void *room_geometry;
    const void *room_runtime;
    /* Host bhFinishRoom POS projection, not a BH_PWORK disk overlay. */
    const RecvxRoomPlayerPlacement *room_player_placement;
    unsigned char pos_no;
    unsigned int room_model_objects;
    unsigned int room_geometry_vertices;
    unsigned int room_geometry_indices;
    unsigned char player_mode[4];
    char stg_nob, rom_nob, pos_nob, rcase_b;
    unsigned int room_finish_committed;
    /* Host-owned source-path marker captured before bhFinishRoom consumes
     * ss_flg bit 0x100. It distinguishes the fresh New Game room from the
     * title-return Monitor path without reusing a cleared source flag. */
    unsigned int room_finish_new_game;
    /* Host-owned event flag banks. These are the live equivalents of the
     * source SYS_WORK flag families; they are never serialized PS2 bytes. */
    unsigned int event_flags[32], key_flags[32], edit_flags[32];
    unsigned int loop_now, loop_ct;
    unsigned int room_flags, state_flags;
    /* Source PauseBtn, initialized to zero by bhInitSystem. Pause/resume
     * ownership must update this byte when that service is implemented. */
    unsigned char pause_button;
    unsigned int item_flags[32], map_flags[32];
    unsigned int player_flags, player_status_flags, player_flags2;
    /* Host projection of SYS_WORK::door and the door-demo scheduler state. */
    unsigned short door_attributes;
    unsigned char door_stage, door_room, door_position, door_type;
    unsigned char door_mode, door_demo_mode;
    /* screen.c host scalar state, never serialized as SYS_WORK. */
    float cine_ap, cine_an; /* Original cinema target/current, never serialized. */
    unsigned int fade_pbk;
    float fade_ct, fade_hkn;
    float fade_an, fade_rn, fade_gn, fade_bn;
    float fade_ao, fade_ro, fade_go, fade_bo;
    float fade_ap, fade_rp, fade_gp, fade_bp;
    unsigned int countdown_reloading; /* Hold the loaded timer through the initial room handoff. */
    unsigned int hard_story; /* Never a PS2 table index. */
} RecvxTitleSystem;
#ifdef __cplusplus
extern "C" {
#endif
extern RecvxTitleSystem *sys;
#ifdef __cplusplus
}
#endif
extern int ReadFileRequestFlag, GenAdxfSlot, FileReadStatus, OpenDriveTrayFlag;
#ifdef __cplusplus
extern "C" {
#endif
extern int EventVibrationMode;
#ifdef __cplusplus
}
#endif
extern unsigned char *DestReadPtr;
int Adv_BioCvTitle(void);
void ResetAdvSystem(void);
int AdvGetCurrentPort(void);
void AdvCheckSoftReset(int flag);
void AdvSetSoundMode(void);
void RequestAdvInsideFileEx(int file, int block);
void FreeAdvMemoryEx(int block);
void AllFreeAdvMemory(void);
int CheckReadEndAdvInsideFile(void);
void CheckReadEndAdvInsideFile2Ex(int next, int flag);
void CheckReadEndAdvInsideFile2(int next);
int CheckStartButton(void);
void ResetFlushPlate(void);
void FadeOutPlate(void);
void FadeInPlate(int next);
void AdvTransShadowPalette(void);
int RequestReadInsideFile(unsigned int partition, unsigned int file, void *buffer);
int GetInsideFileSize(unsigned int partition, unsigned int file);
int GetReadFileStatus(void);
void ExecFileManager(void);
void SetEventVibrationMode(int mode);
void bhReleaseFreeMemory(void *pointer);
#ifdef __cplusplus
extern "C" {
#endif
unsigned char *bhGetFreeMemory(int size, int alignment);
#ifdef __cplusplus
}
#endif
unsigned char *AdvGetResourcePtr(unsigned char *base, unsigned int resource);
unsigned int CheckOpenTray(void);
void AdvEasySetupTextureBasic(unsigned char *resource, int list, int slot);
void AdvEasyTransTextureBasic(int list, int count, int flag);
void AdvEasyReleaseTexture(void);
void njSetPaletteData(int start, int count, void *data);
void njSetBackColor(unsigned int a, unsigned int b, unsigned int c);
void njFogDisable(void);
void RequestAllStopSoundEx(int adx, int internal, int fade);
void StopVibrationEx(void);
void ExitApplication(void);
void syCfgSetSoundMode(int mode);
void CallSystemSeBasic(int number, int volume, int fx);
void StopAdx(int channel);
int FindFirstVmDrive(void);
int CheckButton(int level, int load, int next);
void DisplayGameModePlate(int cursor, int count, float fade, int flag);
void DisplayNewGamePlate(int cursor, float fade, int flag);
void DisplayExtraGamePlate(int cursor, float fade, int flag);
unsigned int recvx_menu_fptoui(float value);
void FlushPlate(void);
MEMORYCARDSTATE *CreateMemoryCard(MEMORYCARDSTATE *card);
int SetMemoryCardCurrentDirectoryAbsolute(MEMORYCARDSTATE *card, char *path);
int GetMcSelectPortType(MEMORYCARDSTATE *card, unsigned port);
void SetMemoryCardSelectPortState(MEMORYCARDSTATE *card, unsigned port, unsigned result);
int CheckConnectVmDrive(int parameter, int slot);
void CheckAdvScreenSaverStopKey(int port);
#ifdef __cplusplus
extern "C" {
#endif
unsigned int AdvGetOkButton(void);
unsigned int AdvGetCancelButton(void);
#ifdef __cplusplus
}
#endif
void CallSystemSe(int parameter, int number);
void CallSystemSeEx(int number, int volume);
void TitleCall(int port, int code);
void StartVibrationEx(int attribute, int pattern);
