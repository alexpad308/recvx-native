#pragma once
#include "versions/ps2/runtime/game_sound.h"
#include "game_sound_types.h"
#include "versions/ps2/runtime/se_sound_host.h"
#include "versions/ps2/runtime/system_sound.h"
#include "versions/ps2/runtime/title_state.h"
#include "versions/ps2/audio/midi_port.h"
#include <string.h>

/* Complete source SE request/control bodies; existing SeInfo is authoritative. */
extern char SdcSeDefaultVolume;
int recvx_source_ex_play_se(SND_REQ *request);
int recvx_source_se_pan(unsigned slot,float pan,short delay);
int recvx_source_se_volume(unsigned slot,float volume,short delay,int flag);
int recvx_system_sound_source_pan(unsigned slot,char pan,short delay);
int recvx_system_sound_source_volume(unsigned slot,char volume,short delay);
int recvx_system_sound_source_pitch(unsigned slot,short pitch,short delay);
int recvx_system_sound_source_fx(unsigned slot,char level);
int recvx_system_sound_source_play(unsigned slot,char bank,char list,char priority);
int recvx_system_sound_source_pan_driver(unsigned slot,float pan,short delay);
int recvx_system_sound_source_volume_driver(unsigned slot,float volume,short delay);
int recvx_system_sound_source_fade_request(unsigned slot,int start,float last,int frames);
int recvx_system_sound_source_float_int(float value,int *output);
int recvx_source_se_fade_request(int slot,int start,int last,int frames);
/* Whole managers: lane0=MIDI/lane1=SE, service0=arithmetic/1=Stop/2=Volume/3=Pan. */
int recvx_source_sound_fade_tick(unsigned *lane,unsigned *cursor,unsigned *service);
int recvx_source_sound_pan_tick(unsigned *lane,unsigned *cursor,unsigned *service);
const char *recvx_source_sound_control_hash(unsigned phase,unsigned adapted);
int recvx_game_sound_source_control_stop(unsigned slot);
int recvx_game_sound_source_control_volume(unsigned slot,float volume);
int recvx_game_sound_source_control_pan(unsigned slot,float pan);
int recvx_system_sound_source_pan_tick(unsigned slot,float pan);
/* Isolated SE inspection compatibility only; no production sweep or P count. */
int recvx_source_se_fade_tick(unsigned *cursor);
int recvx_system_sound_source_fade_stop(unsigned slot);
int recvx_system_sound_source_fade_volume(unsigned slot,float volume);
int recvx_source_player_voice(RecvxGameSoundContext *sound,int number);
int recvx_game_sound_source_setup(RecvxGameSoundContext *sound,int slot,int number,
    const float position[3],unsigned flags);
int recvx_game_sound_voice_submit(RecvxGameSoundContext *sound,SND_REQ *request);
int recvx_source_player_weapon(RecvxGameSoundContext *sound,const float position[3],
    int number,int alternate,unsigned request_flag);
int recvx_game_sound_weapon_setup(RecvxGameSoundContext *sound,int slot,int number,
    const float position[3],unsigned flags);
int recvx_game_sound_weapon_submit(RecvxGameSoundContext *sound,SND_REQ *request);
int recvx_source_player_footstep(RecvxGameSoundContext *sound,int floor,int type,
    int enabled,int actor,const float position[3]);
int recvx_game_sound_footstep_spatial(RecvxGameSoundContext *sound,const float position[3],
    char *pan,char *volume,float *distance);
int recvx_game_sound_footstep_rand(RecvxGameSoundContext *sound);
int recvx_game_sound_footstep_submit(RecvxGameSoundContext *sound,SND_REQ *request);
void recvx_source_footstep_request(int floor,int type,int enabled,int actor,
    int switches[3],unsigned random_sample,unsigned slot_flags,int room_volume,SND_REQ *request);
int recvx_source_player_action_sound(void *context,int number,int enabled,const float position[3]);
int recvx_game_sound_action_delivery(void *context,int number,int type,int enabled,int actor,
    const float position[3]);

/* Complete enemy request/manager family; source arrays own both request lanes. */
extern Enemy EnemyInfo[128];
extern unsigned char RequestList[128];
extern int MaxRequestList;
int recvx_source_enemy_request_basic(int enemy,NJS_POINT3 *position,int sound,int flag,int fade);
int recvx_source_enemy_request(int enemy,NJS_POINT3 *position,int sound);
int recvx_source_enemy_check(int enemy,int sound);
int recvx_source_enemy_search_playing(int enemy,int attribute);
int recvx_source_enemy_search_free(void);
int recvx_source_enemy_check_same(int enemy,int sound,int flag);
void recvx_source_enemy_register(int slot,int enemy,int sound);
int recvx_source_enemy_call(unsigned slot,int sound,char pan,char volume,int flag,int fade);
int recvx_source_enemy_manager(void);
int recvx_source_enemy_stop_fade(int slot);
int recvx_source_enemy_check_fade(int slot,int *active);
int recvx_game_sound_enemy_required(const char *phase,int result);
int recvx_game_sound_enemy_spatial(const NJS_POINT3 *position,char *pan,char *volume,float *distance);
int recvx_game_sound_enemy_status(int slot,int *playing);
int recvx_game_sound_enemy_collision(int enemy,const NJS_POINT3 *position,int *attenuation);
int recvx_game_sound_enemy_stop(unsigned slot);
int recvx_game_sound_enemy_port(int slot,const char *phase);
int recvx_game_sound_enemy_submit(SND_REQ *request);
int recvx_game_sound_enemy_fade(unsigned slot,int start,int last,int frames);
/* Modal entry uses the original per-slot source loop and session prefix owner.
 * The atomic device facade preflights independently before this same loop. */
int recvx_game_sound_stop_enemies(void *context);
int recvx_game_sound_stop_enemies_atomic(void);
int recvx_game_sound_enemy_modal_fade(int index,int port,int function,short timer);
int recvx_game_sound_enemy_modal_stop(int index,int port);

typedef struct RecvxMidiPort *SDMIDI;
extern SDS_INFO MidiInfo[8];
/* Whole PlayMidi/sdMidiPlay retain CPU writes after a checked old Stop refusal. */
int recvx_source_midi_play(unsigned slot,char bank,char list,char priority,
    SDS_INFO *owner,RecvxMidiPort *port,int initialized,unsigned activity);
int recvx_source_sd_midi_play(SDMIDI handle,char bank,char list,char priority,
    int initialized,unsigned activity);
const char *recvx_source_midi_play_hash(int lower,int adapted);
/* Whole StopMidi/sdMidiStop retain the source gate and existing Stop FIFO. */
int recvx_source_midi_stop(unsigned slot);
int recvx_source_sd_midi_stop(SDMIDI handle,int initialized);
int recvx_game_sound_midi_stop_initialized(void);
RecvxMidiPort *recvx_game_sound_midi_stop_work(SDMIDI handle);
int recvx_game_sound_midi_stop_submit(RecvxMidiPort *port);
/* Whole ExPlayMidi binds its control order to the admitted source owner. */
int recvx_source_ex_play_midi(SND_REQ *request,SDS_INFO *owner,RecvxMidiPort *port,int object);
int recvx_game_sound_source_midi_pan(unsigned slot,char value,short delay,
    SDS_INFO *owner,RecvxMidiPort *port);
int recvx_game_sound_source_midi_volume(unsigned slot,char value,short delay,
    SDS_INFO *owner,RecvxMidiPort *port);
int recvx_game_sound_source_midi_pitch(unsigned slot,short value,short delay,
    SDS_INFO *owner,RecvxMidiPort *port);
int recvx_game_sound_source_midi_speed(unsigned slot,short value,short delay,
    SDS_INFO *owner,RecvxMidiPort *port);
int recvx_game_sound_source_midi_fx(unsigned slot,char level,SDS_INFO *owner,RecvxMidiPort *port);
int recvx_game_sound_source_midi_play(int object,const SND_REQ *request,
    SDS_INFO *owner,RecvxMidiPort *port);
/* Whole SetPanMidi2 shares the admitted live or existing isolated owner. */
int recvx_source_midi_pan_set(SDS_INFO *owner,RecvxMidiPort *port,float pan,short delay);
int recvx_game_sound_midi_pan_driver(RecvxMidiPort *port,float pan,short delay);
/* Whole MIDI requests share caller-selected live or existing atomic work. */
void recvx_source_midi_fade_request(SDS_INFO *owner,int start,int last,int frames);
void recvx_source_midi_pan_request(SDS_INFO *owner,int start,int last,int frames);
extern SDMIDI MidiHandle[8];
extern unsigned int SddFirstFlag;
extern int CurrentBgmVolume, NextBgmVolume, ReqFadeBgmNo, CurrentBgmNo;
extern int RoomSoundCaseNo;
void SetRoomSoundCaseNo(int number);
int GetRoomSoundCaseNo(void);
extern int ReqFadeBgSe[2], CurrentBgSeNo[2];
extern NO_NAME_30 BgSePrmBuf[2];
extern ObjectSlot ObjectSlotInfo[3];
extern Object ObjectInfo[16];
extern unsigned char ObjectReqList[16];
int SearchPlayingObjectSeEx(int object_number, int mode);
int recvx_source_free_object_se(int object_number);
int recvx_game_sound_object_stop(unsigned slot);
/* Whole object request/continuous family: original arrays remain authoritative. */
int recvx_source_object_request(int object,NJS_POINT3 *position,int sound,int priority,int type);
int recvx_source_object_search_playing(int object);
int recvx_source_object_search_free(void);
int recvx_source_object_call(unsigned slot,int object,Object *work,int flag);
int recvx_source_object_register(int slot,int object,int sound);
int recvx_source_object_manager(void);
int recvx_game_sound_object_required(const char *phase,int result);
int recvx_game_sound_object_request_index(int index,int *object);
int recvx_game_sound_object_slot_index(int slot);
int recvx_game_sound_object_spatial(int object,const NJS_POINT3 *position,int type,
    char *pan,char *volume,float *distance);
int recvx_game_sound_object_collision(int object,const NJS_POINT3 *position,int *attenuation);
int recvx_game_sound_object_midi(int object,const SND_REQ *request);
int recvx_game_sound_object_pan(int slot,int start,int last,int frames);
int recvx_game_sound_object_adx_pan(int slot,int mode,int pan);
int recvx_game_sound_object_adx_volume(int slot,int volume);
int recvx_game_sound_object_adx_play(int slot,int sound);
extern int MaxObjectReqList, MaxSlotObjectSe, MaxSlotEventSe, EventVibrationMode;
extern RM_SNDENV Room_SoundEnv;
extern char CurrentRoomFxProgNo, CurrentRoomFxLevel;
void SetRoomSoundFxLevel(char program, char level);
void SetRoomSoundFxLevelEx(void);
void SetFxLevelSe(unsigned int slot, char level);
void SetFxLevelMidi(unsigned int slot, char level);
extern SND_CMD SoundCommand;
extern int StartInitScriptFlag;
/* Whole command3 executes real source-ordered Stop3..7 on the existing FIFO. */
int recvx_source_sound_start_init(void);
int recvx_game_sound_init_object_reset(void);
int recvx_game_sound_init_stop(int slot);
extern unsigned char GsSlotInfoSe[20], GsSlotInfoMi[8], GsSlotInfoAx[2];
extern unsigned char RecvxMidiStopped[8];
extern unsigned RecvxSoundCommandCount;
extern unsigned RecvxLastSoundCommand;
void InitGameSoundSystem(void);
void ResetEnemySeInfo(void);
void ResetObjectSeInfo(void);
void RegistObjectSe(int object_number, NJS_POINT3 *position, int sound_number, int priority);
int CustomMidiSlotDef(int object_slots, int event_slots);
void ResetRoomSoundEnvParam(void);
void ResetSoundComInfo(void);
void PlayBgm2(int number,int volume);
void StopBgm2(void);
extern short DefObj[5], DefEvt[5];
int recvx_source_room_fade_out(void);
int recvx_game_sound_fade_count(int count);
int recvx_game_sound_fade_index(int index);
int recvx_game_sound_fade_se(int slot,int function,short timer);
int recvx_game_sound_fade_midi(int slot,int function,short timer);
int recvx_game_sound_fade_midi_ex(int slot,int start,int last,int frames);
int recvx_game_sound_fade_adx(int slot,int function,short timer);
int recvx_source_room_fade_in(void *context);
int recvx_game_sound_arrival_bgm(void *context);
int recvx_game_sound_arrival_bgm_volume(int volume,int frames);
int recvx_game_sound_arrival_background(void *context,int slot,int number,int rate);
int recvx_source_background(void *context,unsigned int slot,int number,short timer);
int recvx_game_sound_background_midi(void *context,const SND_REQ *request);
int recvx_game_sound_arrival_fade(int function,int attributes,short timer);
int recvx_source_sound_fade(int function,int attributes,short timer);
int recvx_game_sound_arrival_adx(int slot,int function,short timer);
void InitMidiInfo(void);
unsigned int RegistMidiSlot(unsigned int slot);
void FreeMidiSlot(unsigned int slot);
void SetVolumeMidi2(unsigned int slot, float volume, short delay);
void SetVolumeMidiEx(unsigned int slot, float volume, short delay, int flag);
int sdMidiOpenPort(SDMIDI *handle);
int sdMidiClosePort(SDMIDI handle);
int sdMidiSetVol(SDMIDI handle, signed char volume, int delay);
void RequestMidiFadeFunctionEx(int slot, int start, int last, int frames);
void RequestMidiFadeFunction(int slot, int function, short timer);
void StopVibrationEx(void);
