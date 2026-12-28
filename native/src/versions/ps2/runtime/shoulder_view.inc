/* Design reference: recvx-enhanced-port pc/glue/tps_glue.c (51a6f593).
 * Reference license follows.
MIT License

Copyright (c) 2026 aikatore and contributors

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
*/

/* Optional local-player controller. Only accepted basic or stair passes
 * advance it. Draw, paused Present and item-box resumes consume a snapshot. */
#include "shoulder_mesh.inc"

typedef struct ShoulderView {
    uint64_t generation,appearance;
    unsigned profile;
    int valid,aim,free_look,left_shoulder;
    float side;
    unsigned target_slot,target_weapon;
    uint64_t target_generation;
    uint32_t previous_move;
    float yaw,pitch,blend,arm,follow[3],pulse;
    float stair_offset[3];
    int following_stair;
    float walk_weight,leg_yaw;
    uint32_t walk_frame,walk_clip;
    RecvxRoomCameraView pose;
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    RecvxShoulderTrace trace;
#endif
} ShoulderView;
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
static int shoulder_debug;
void recvx_monitor_set_aim_debug(int enabled) { shoulder_debug=enabled!=0; }
#endif
static ShoulderView shoulder_view;
typedef struct ClassicDirection {
    uint64_t generation;
    float camera, anchor;
    unsigned forward;
} ClassicDirection;
static ClassicDirection classic_direction;
typedef struct PlayerRunMode {
    int toggle, default_run, latched;
} PlayerRunMode;
typedef struct PlayerRunModes {
    PlayerRunMode primary, classic_3d;
} PlayerRunModes;
static PlayerRunModes run_modes;
static struct {int swap,reload,scope,zoom,turn;} weapon_input;
static int local_controls_blocked;

static void configure_run_mode(PlayerRunMode *mode,int toggle,int default_run)
{
    if(local_controls_blocked || mode->toggle!=(toggle!=0) || mode->default_run!=(default_run!=0))
        mode->latched=0;
    mode->default_run=default_run!=0;
    if(toggle>=0)mode->toggle=toggle!=0;
}

void recvx_monitor_run_mode(int toggle,int default_run,int toggle_3d,int default_run_3d)
{
    local_controls_blocked=toggle<0;
    if(local_controls_blocked) {
        classic_direction.generation=0;
        pending_reload_weapon=fire_mode_request=0;
        rifle_toggle_pending=0;
    }
    configure_run_mode(&run_modes.primary,toggle,default_run);
    configure_run_mode(&run_modes.classic_3d,toggle_3d,default_run_3d);
}

/* Only change the movement level in the local player snapshot. Never
 * synthesize a cancel or quick-turn edge in SYS, Pad or a modal. */
static void player_run_input(RecvxPlayerBasicFrameInput *input,PlayerRunMode *mode)
{
    if(local_controls_blocked || !sys->p1per || inventory_active || message_pad.valid || options_active ||
       (sys->ss_flg&0x400000u) || !(sys->sp_flg&0x20u)) {
        run_modes.primary.latched=run_modes.classic_3d.latched=0;
        return;
    }
    if(player_actor.mode[0]!=1u || player_actor.mode[1] ||
       player_actor.mode[2]>13u || (input->pad_on&0x10u))return;
    if(!shoulder_enabled && (input->pad_on&2u)) {
        /* basic_input_step reads the run edge while walking backwards.
         * Only the dedicated quick-turn press may create it here. */
        input->pad_on&=~0x400u;
        if(weapon_input.turn && !local_controls_blocked) {
            input->pad_on|=0x400u;
            input->pad_old&=~0x400u;
        }
        return;
    }
    if(!mode->toggle && !mode->default_run)return;
    if(mode->toggle && (input->pad_press&0x400u) && player_actor.mode[2]!=12u &&
       !(sys->player_flags&0x4000000u))mode->latched=!mode->latched;
    const int invert=mode->toggle ? mode->latched : (input->pad_on&0x400u)!=0;
    const int running=mode->default_run!=invert;
    input->pad_on=(input->pad_on&~0x400u)|(running?0x400u:0u);
    /* Leaving reverse can still execute a backward action this tick. */
    if(running && player_actor.mode[2]>=9u && player_actor.mode[2]<=12u)
        input->pad_old|=0x400u;
}

static struct {float dx,dy;} shoulder_mouse;

void recvx_monitor_shoulder_mouse(float dx,float dy)
{
    shoulder_mouse.dx=fmaxf(-512.0f,fminf(dx,512.0f));
    shoulder_mouse.dy=fmaxf(-512.0f,fminf(dy,512.0f));
}

void recvx_monitor_weapon_input(unsigned fire_weapon,int swap,int reload,int scope,int zoom,int turn)
{
    fire_mode_request=fire_weapon;
    weapon_input.swap=shoulder_enabled && swap;
    weapon_input.reload=reload;
    weapon_input.scope=shoulder_enabled && scope;
    weapon_input.zoom=zoom;
    weapon_input.turn=!shoulder_enabled && turn;
}

void recvx_monitor_release_shoulder_input(void)
{
    shoulder_view.target_slot=0;
    memset(&shoulder_mouse,0,sizeof(shoulder_mouse));
}

static void shoulder_retire(void)
{
    run_modes.primary.latched=run_modes.classic_3d.latched=0;
    classic_direction.generation=0;
    memset(&shoulder_view,0,sizeof(shoulder_view));
    recvx_monitor_release_shoulder_input();
}

void recvx_monitor_set_shoulder_view(int enabled)
{
    if (shoulder_enabled!=(enabled!=0)) {
        pending_reload_weapon=fire_mode_request=0;
        if(rifle_shoulder && sys && player_actor.mode[2]==71u && player_action_work.weapon_number==13u) {
            cam.pe_ax=-player_knife_work.angle_x;
            cam.pe_pers=11832;
            sys->gm_flg|=0x2000u;
        }
        rifle_shoulder=rifle_toggle_pending=0;
        shoulder_retire();
    }
    if (!enabled) shoulder_mesh_release();
    shoulder_enabled=enabled!=0;
}

static int rifle_without_scope(void)
{
    return shoulder_enabled && rifle_shoulder && player_action_work.weapon_number==13u &&
        !(sys->gm_flg&0x1000000u);
}

int recvx_monitor_scope_active(void)
{
    return sys && player_actor.mode[0]==1u && player_actor.mode[1]==1u &&
        player_actor.mode[2]==71u && !rifle_without_scope();
}

int recvx_monitor_cinematic_input(void)
{
    return sys && (sys->cb_flg&4u)!=0;
}

int recvx_monitor_player_control_available(void)
{
    return sys && recvx_player_control_gate(sys->sp_flg,player_stflg);
}

/* Losing Pad or bhControlPlayer for an interaction does not by itself
 * transfer the camera to a CUT. Only hold a pose already owned by this
 * player and room. DoorProc and the destination never borrow that pose. */
typedef enum { SHOULDER_OFF, SHOULDER_HOLD, SHOULDER_FOLLOW } ShoulderCameraMode;

static int shoulder_item_transition(void)
{
    /* bhCheckSubTask sets state bit 8 and drops the player gate five
     * fade ticks before ItemTaskCheck owns the inventory backup.
     * cb_flg 0x1000 is a message result. It can outlive the fixed
     * examine camera and Pad restore, including after a cinematic. */
    return inventory_active || (sys->state_flags&8u) ||
        ((sys->tk_flg&0x200u) && !(sys->ts_flg&0x200u)) ||
        (player_actor.mode[0]==1u && !player_actor.mode[1] && player_actor.mode[2]==19u);
}

static int shoulder_damage_motion(void)
{
    const unsigned state=player_actor.mode[0];
    return player_hp>=0 && (state==2u || state==4u || state==5u);
}

static ShoulderCameraMode shoulder_camera_mode(void)
{
    if (!shoulder_enabled || !room_runtime.player_placement.valid || !player_host ||
        room_runtime.event_camera_active || retry_loading || (sys->ss_flg&0xc00000u))
        return SHOULDER_OFF;
    if(shoulder_item_transition() && !(sys->cb_flg&1u) && !door_room_load_pending)
        return SHOULDER_HOLD;
    if ((sys->state_flags&0x800001u) ||
        (sys->gm_flg&0x2049u) || (sys->cb_flg&4u) ||
        (player_actor.mode[0]!=1u && !shoulder_damage_motion()) ||
        (player_actor.mode[0]==1u && player_actor.mode[2]==71u && !rifle_without_scope()) ||
        (event_runtime.player_sleep_count && *event_runtime.player_sleep_count))
        return SHOULDER_OFF;
    /* bhCheckExmAtari can be rejected by Event. On acceptance, keep
     * the source scene through bhStartDoorDemo's ten-tick fade. */
    if ((sys->cb_flg&1u) || door_room_load_pending || player_action_work.door_pending) {
        const int departure=!sys->door_demo_mode ||
            (sys->door_demo_mode==1u && door_room_load_pending && monitor_phase==7);
        return departure && (sys->sp_flg&0x40u) && recvx_monitor_room_ready() ?
            SHOULDER_HOLD : SHOULDER_OFF;
    }
    /* Ordinary examine messages save Pad and replace sp_flg with 0x30.
     * Fixed examine (0x80) has its own authored camera. */
    if (message_pad.valid && (sys->state_flags&0x2080u)==0x2000u)
        return SHOULDER_HOLD;
    if(shoulder_damage_motion())return SHOULDER_FOLLOW;
    return (sys->sp_flg&0x40u) ? SHOULDER_FOLLOW : SHOULDER_OFF;
}

static int shoulder_live(const ShoulderView *v)
{
    return v->valid && v->generation==room_resource_generation &&
        v->appearance==player_appearance_revision && v->profile==monitor_player_profile();
}

static int shoulder_max_hp(void)
{
    /* system.c initializes all four slots identically. sub1.c caps healing
     * by difficulty, independent of current HP or an injured save. */
    return recvx_player_max_hp(sys->gm_mode);
}

static int player_gameplay_input_active(void)
{
    return !shoulder_item_transition() && !message_pad.valid && !(sys->cb_flg&1u) && (sys->sp_flg&0x20u) &&
        !((sys->tk_flg&0x1000u) && !(sys->ts_flg&0x1000u));
}

static float shoulder_blend(const ShoulderView *v)
{
    return v->blend*v->blend*(3.0f-2.0f*v->blend);
}

static float shoulder_wrap(float angle)
{
    return angle-65536.0f*floorf((angle+32768.0f)/65536.0f);
}

static float shoulder_axis(float value)
{
    return fabsf(value)<0.055f ? 0.0f : copysignf((fabsf(value)-0.055f)/0.945f,value);
}

/* The native Pad axes are signed bytes. act_scp subtracts 4 * delta
 * and integrates pitch/yaw only outside recoil. Use the same sign and
 * gain as shoulder_look, reduced with the current field of view. */
static void scope_look(RecvxPlayerBasicFrameInput *input)
{
    const PAD_WORK *raw=sys->p1per ? recvx_pad_raw() : NULL;
    const float rx=raw ? shoulder_axis((127.5f-raw->rh)/127.5f) : 0.0f;
    const float ry=raw ? shoulder_axis((raw->rv-127.5f)/127.5f) : 0.0f;
    const float scale=fmaxf(0.3f,fminf(1.0f,(float)cam.pers/11832.0f));
    const float dx=(rx*112.0f+shoulder_mouse.dx*2.25f)*scale;
    const float dy=(-ry*96.0f+shoulder_mouse.dy*2.25f)*scale;
    input->scope_look=1;
    input->pad_on&=~0x6fu;
    input->pad_ax=input->pad_ay=0;
    input->pad_dx=(int32_t)roundf(fmaxf(-128.0f,fminf(dx,127.0f)));
    input->pad_dy=(int32_t)roundf(fmaxf(-128.0f,fminf(dy,127.0f)));
    if(input->pad_dx)input->pad_on|=input->pad_dx>0?8u:4u;
    if(input->pad_dy)input->pad_on|=input->pad_dy>0?0x40u:0x20u;
}

/* Run only after the player step commits. Keep the original mode 71
 * weapon even when the modern camera owns the view. No second fire path.
 * The original eye controller still interpolates pers towards ppers. */
static void scope_commit(unsigned weapon,int toggle,int was_scope,int previous,int zoom,uint32_t *state)
{
    const int raised=player_actor.mode[0]==1u && player_actor.mode[1]==1u;
    const int in_scope_action=raised && player_actor.mode[2]==71u;
    /* Finish the pending shot and recoil using the view that fired it. */
    if(!raised || weapon!=13u || !shoulder_enabled || (sys->gm_flg&0x1000000u))
        rifle_toggle_pending=toggle=0;
    if(in_scope_action && player_actor.mode[3]>=2u) {
        if(toggle)rifle_toggle_pending=!rifle_toggle_pending;
        toggle=0;
    } else {
        if(in_scope_action && rifle_toggle_pending)toggle=!toggle;
        rifle_toggle_pending=0;
        if(toggle)rifle_shoulder=!rifle_shoulder;
    }
    if(weapon==13u && rifle_without_scope() && raised &&
       (in_scope_action || player_actor.mode[2]==68u || player_actor.mode[2]==70u)) {
        const int leaving_eye=(sys->gm_flg&0x40u)!=0;
        sys->gm_flg&=~0x820c0u;
        *state&=~0x800000u;
        sys->pt_flg|=1u;
        if(leaving_eye)sys->gm_flg|=0x800u;
        cam.ppers=11832;
        return;
    }
    if(!in_scope_action)return;
    if(toggle && !was_scope) {
        cam.pe_ax=-player_knife_work.angle_x;
        cam.pe_pers=11832;
        sys->gm_flg|=0x2000u;
    }
    if(was_scope) {
        int target=previous>=3640 && previous<=11832 ? previous : 11832;
        target-=zoom;
        cam.ppers=target<3640 ? 3640 : target>11832 ? 11832 : target;
    }
}

/* A press selects the best facing candidate, then cycles by source slot.
 * No enemy work is marked or retained. A new allocation, obstruction, or
 * manual camera adjustment releases the selection. */
static int shoulder_target(ShoulderView *v,float height,int cycle_target)
{
    RecvxActorSourceState *owner=&room_runtime.actor_graph_owner->source;
    const unsigned count=owner->system.ewk_n;
    if(count>128u)return -1;
    const float *p=room_runtime.player_state.position;
    const float eye[3]={p[0],p[1]+height*0.86f,p[2]};
    const int held=v->target_slot && v->target_slot<=count &&
        v->target_generation==owner->slot_generation[v->target_slot-1u];
    unsigned best=0;
    float best_score=1.0e9f,next_yaw=0.0f,next_pitch=0.0f;
    if(!cycle_target && !held) {v->target_slot=0;return 0;}
    for(unsigned n=0;n<count;++n) {
        if(!cycle_target && n+1u!=v->target_slot)continue;
        const BH_PWORK *enemy=&owner->actors[n];
        if((enemy->flg&0x21u)!=0x21u || (enemy->flg&6u) || (enemy->flg2&0x10u) ||
           (enemy->stflg&0x41000000u) || enemy->hp<=0)continue;
        if(enemy->flg&0x80u) {
            const O_WRK *parent=recvx_actor_source_link_parent(owner,enemy);
            if(!parent)return -1;
            if(parent->stflg&0x1000000u)continue;
        }
        const NJS_CAPSULE *body=&enemy->watr;
        const float d[3]={0.5f*(body->c1.x+body->c2.x)-eye[0],
            0.5f*(body->c1.y+body->c2.y)-eye[1],0.5f*(body->c1.z+body->c2.z)-eye[2]};
        const float span=sqrtf(d[0]*d[0]+d[2]*d[2]);
        if(!isfinite(span) || !isfinite(d[1]) || !isfinite(body->r))return -1;
        if(body->r<=0 || span<0.01f)continue;
        const float lateral=v->side*fminf(3.6f+2.15f*shoulder_blend(v),span*0.8f);
        const float yaw=atan2f(-d[0],-d[2])*10430.378f+asinf(lateral/span)*10430.378f;
        const float turn=shoulder_wrap(yaw-v->yaw);
        const float pitch=atan2f(d[1],sqrtf(span*span-lateral*lateral))*10430.378f;
        if(fabsf(turn)>16384.0f || pitch< -10923.0f || pitch>10012.0f)continue;
        float fraction=1;
        if(recvx_actor_shoulder_wall(owner,eye,d,&fraction))return -1;
        if(fraction<0.999f)continue;
        const float score=held && cycle_target ? (float)((n+count-v->target_slot)%count) :
            fabsf(turn)+0.45f*fabsf(pitch-v->pitch)+0.75f*span;
        if(score<best_score) {best_score=score;best=n+1u;next_yaw=yaw;next_pitch=pitch;}
    }
    v->target_slot=best;
    if(best) {
        v->target_generation=owner->slot_generation[best-1u];
        v->target_weapon=player_action_work.weapon_number;
        const float dy=shoulder_wrap(next_yaw-v->yaw);
        v->yaw=shoulder_wrap(v->yaw+(fabsf(dy)<130.0f ? dy : fmaxf(-4550.0f,fminf(4550.0f,dy*0.56f))));
        v->pitch+=fabsf(next_pitch-v->pitch)<90.0f ? next_pitch-v->pitch : (next_pitch-v->pitch)*0.6f;
    }
    return 0;
}

/* Camera-only input also works while the original stair action owns the body. */
static int shoulder_look(ShoulderView *v,const PAD_WORK *raw,int aiming,int recenter,float facing)
{
    const float rx=raw ? shoulder_axis((127.5f-raw->rh)/127.5f) : 0.0f;
    const float ry=raw ? shoulder_axis((raw->rv-127.5f)/127.5f) : 0.0f;
    const float look=fminf(1.0f,sqrtf(rx*rx+ry*ry));
    const float sensitivity=(aiming ? 720.0f : 1370.0f)*(0.19f+0.81f*look);
    const int manual=look>0.0f || shoulder_mouse.dx!=0.0f || shoulder_mouse.dy!=0.0f;
    if (manual) {
        const float scale=aiming ? 9.0f : 16.0f;
        v->yaw-=rx*sensitivity+shoulder_mouse.dx*scale;
        v->pitch+=ry*sensitivity*0.78f-shoulder_mouse.dy*scale;
        v->free_look=38;
    } else if (aiming) v->free_look=22;
    else if (v->free_look) --v->free_look;
    else if (recenter) {
        /* Never rotate the movement basis under sustained lateral input. */
        v->yaw+=shoulder_wrap(facing-v->yaw)*0.105f;
        v->pitch+=(-1456.0f-v->pitch)*0.065f;
    }
    return manual;
}

static void shoulder_lens(ShoulderView *v,int aiming)
{
    v->yaw=shoulder_wrap(v->yaw);
    v->pitch=fmaxf(-10923.0f,fminf(10012.0f,v->pitch));
    v->blend+=((aiming ? 1.0f : 0.0f)-v->blend)*(aiming ? 0.27f : 0.21f);
}

static int player_can_ready(void)
{
    return player_actor.mode[0]==1u && !player_actor.mode[1] &&
        player_actor.mode[2]!=18u && player_actor.mode[2]!=22u &&
        (sys->player_flags&0x20000u) && !(sys->player_flags&0x4000000u) && !(player_stflg&0x10400u);
}

/* Stage only the weapon identity across raise frames. The firearm action
 * searches the live bag once, after it accepts a steady aim cursor. */
static unsigned player_reload_input(RecvxPlayerBasicFrameInput *input,unsigned pending,int shortcut)
{
    const unsigned weapon=player_action_work.weapon_number;
    const unsigned mode=player_actor.mode[2];
    const int scope=(input->weapon_flags&0x20u)!=0;
    const int raised=player_actor.mode[0]==1u && player_actor.mode[1]==1u &&
        (sys->player_flags&0x10000u) && !(sys->player_flags&0x4000000u) &&
        (mode==64u || mode==164u || (scope ? mode==71u : (mode>=65u && mode<=67u))) &&
        (mode!=71u || player_actor.mode[3]<=1u);
    if(local_controls_blocked || !player_gameplay_input_active() || !sys->p1per ||
       (sys->cb_flg&4u) || (sys->state_flags&1u) ||
       (sys->ss_flg&0x400000u) || weapon<3u || weapon>=23u ||
       (!raised && !player_can_ready()) || !input->weapon_inventory ||
       recvx_actor_infinite_ammo())return 0;
    if(!raised || pending!=weapon)pending=0;
    if(!pending && !shortcut)return 0;
    const unsigned slot=input->weapon_inventory[0];
    if(input->game_mode>=4u || !recvx_inventory_weapon_matches(input->weapon_inventory,weapon))return 0;
    const unsigned word=input->weapon_inventory[slot],item=(word>>16)&255u;
    /* These weapons have neither a bhSearchBullet recipe nor clip 116.
     * Leave the original Pad alone, including the scope on weapon 18. */
    if((weapon==7u && item==33u) || (weapon==9u && item==142u) ||
       (weapon==18u && item==11u) || (weapon==20u && item==1u))return 0;
    if(!item || item>=156u || (word&0x08000000u) ||
       (word&65535u)>=recvx_source_getbulletmax[item][input->game_mode])return 0;
    input->pad_on=(input->pad_on|0x10u)&~0x100u;
    input->pad_press&=~0x100u;
    if(raised && player_actor.mode[3]==1u && !(player_knife_work.attack_flags&0x40u) &&
       (scope ? (mode==71u && player_actor.counters[0]>5) : (mode>=65u && mode<=67u))) {
        input->manual_reload=1;
        return 0;
    }
    return weapon;
}

/* Read the current weapon before routing a physical Triangle away
 * from its configured menu slot. Recheck after the next Game scan's
 * event, damage and trigger translation, before publishing a change. */
static unsigned live_trigger_weapon(void)
{
    const unsigned weapon=player_action_work.weapon_number;
    if(!sys || !player_host || !room_runtime.player_placement.valid || !player_weapons.initialized ||
       weapon!=(uint8_t)player_weapon || weapon!=player_weapons.installed_weapon ||
       weapon<2u || weapon>=23u || player_hp<=0 || player_actor.mode[0]!=1u ||
       !player_gameplay_input_active() || title_return_owner.active || options_active ||
       room_runtime.event_camera_active || retry_loading || (sys->cb_flg&4u) ||
       (sys->state_flags&1u) || (sys->ss_flg&0x400000u) || (sys->player_flags&0x4000000u) ||
       (shoulder_enabled && shoulder_camera_mode()!=SHOULDER_FOLLOW && !recvx_monitor_scope_active()))return 0;
    return weapon;
}

unsigned recvx_monitor_aim_weapon(void)
{
    const unsigned weapon=live_trigger_weapon();
    if(!weapon)return 0u;
    if(player_actor.mode[1]==1u)return weapon;
    return player_can_ready() && player_actor.mode[2]<=13u ? weapon : 0u;
}

/* A fresh physical press during ground-to-raise may precede the ready
 * flag. It may sustain a hold, never arm a shot across damage or swaps. */
unsigned recvx_monitor_raise_weapon(void)
{
    const unsigned weapon=live_trigger_weapon();
    if(!weapon || quick_generation || local_controls_blocked || player_actor.mode[1] ||
       player_actor.mode[2]>13u || (player_stflg&0x10480u))return 0u;
    return weapon;
}

static unsigned player_fire_mode_item(unsigned weapon)
{
    return weapon==5u ? 10u : (weapon==10u || weapon==19u) ? 7u : 0u;
}

static unsigned player_fire_mode_input(const RecvxPlayerBasicFrameInput *input)
{
    if(!fire_mode_request || local_controls_blocked || !sys->p1per ||
       fire_mode_request!=recvx_monitor_aim_weapon() || !input->weapon_inventory ||
       !(input->pad_on&0x10u) || ((input->pad_on|input->pad_press)&0x100u) ||
       input->manual_reload || pending_reload_weapon)return 0;
    const unsigned mode=player_actor.mode[2];
    if(player_actor.mode[1] && (mode<64u || mode>67u))return 0;
    const unsigned slot=input->weapon_inventory[0];
    const unsigned item=player_fire_mode_item(fire_mode_request);
    if(!item || !slot || slot>=12u || ((input->weapon_inventory[slot]>>16)&255u)!=item)return 0;
    return item;
}

static int free_move_ground(void)
{
    return player_actor.mode[0]==1u && !player_actor.mode[1] &&
        player_actor.mode[2]<=13u && player_actor.mode[2]!=12u &&
        !(sys->player_flags&0x4000000u) && !(player_stflg&0x10480u) &&
        (!(sys->player_flags&0x10000u) || player_actor.mode[2]==6u || player_actor.mode[2]==13u);
}

static float free_move_turn(float diff)
{
    return fabsf(diff)<96.0f ? diff : fmaxf(-4650.0f,fminf(4650.0f,0.38f*diff));
}

/* Hold the view basis across fixed camera cuts until a release or a
 * deliberate change in direction. Only steer the local ground action. */
static ClassicDirection classic_move(RecvxPlayerBasicFrameInput *input)
{
    ClassicDirection next={0};
    const int pushing=player_actor.mode[0]==1u && !player_actor.mode[1] &&
        (player_actor.mode[2]==18u || player_actor.mode[2]==22u) && (player_stflg&0x80u);
    if(local_controls_blocked || !sys->p1per || !player_gameplay_input_active() ||
       options_active || inventory_active || room_runtime.event_camera_active ||
       !room_runtime.camera.valid || retry_loading || title_return_owner.active ||
       (sys->ss_flg&0x400000u) || (input->pad_on&0x10u) || (!pushing && !free_move_ground()))return next;
    const PAD_WORK *raw=recvx_pad_raw();
    if(!raw || recvx_pad_directions())return next;
    const float x=shoulder_axis((127.5f-raw->rh)/127.5f);
    const float z=shoulder_axis((raw->rv-127.5f)/127.5f);
    if(x*x+z*z<0.055f*0.055f)return next;
    const float angle=atan2f(x,z)*10430.378f;
    const int held=classic_direction.generation && classic_direction.generation==room_resource_generation;
    const int aligned=held && fabsf(shoulder_wrap(angle-classic_direction.anchor))<6000.0f;
    /* The source push clip owns yaw, including both directions of a rotating
     * push. Only carry the same held forward sample across the handoff. */
    if(pushing && (!aligned || !classic_direction.forward))return next;
    next.generation=room_resource_generation;
    if(aligned) {
        next.camera=classic_direction.camera;
        next.anchor=classic_direction.anchor;
    } else {
        next.camera=-(float)room_runtime.camera.ay;
        next.anchor=angle;
    }
    const float facing=(float)((uint32_t)room_runtime.player_state.angles[1]&65535u);
    const float diff=shoulder_wrap(next.camera-angle-facing);
    const float turn=pushing ? 0.0f : free_move_turn(diff);
    input->shoulder.steer=1;
    input->shoulder.yaw=pushing ? room_runtime.player_state.angles[1] : ((int32_t)roundf(facing+turn)&65535);
    const unsigned previous=held ? classic_direction.forward : 0u;
    input->pad_old=(input->pad_old&~0x6fu)|previous;
    input->pad_on&=~0x6fu;
    input->pad_press&=~0x6fu;
    input->pad_dx=input->pad_dy=input->pad_ax=input->pad_ay=0;
    if(pushing || fabsf(diff-turn)<10100.0f) {
        next.forward=0x21u;
        input->pad_on|=next.forward;
        input->pad_press|=next.forward&~previous;
    }
    return next;
}

/* The game axes include last tick's digital stick emulation. Use the two
 * current analog pairs from the same already-sampled PS2 packet. */
static int shoulder_input(ShoulderView *v,RecvxPlayerBasicFrameInput *input,unsigned *reload)
{
    const PAD_WORK *raw=sys->p1per ? recvx_pad_raw() : NULL;
    float x=raw ? shoulder_axis((127.5f-raw->lh)/127.5f) : 0.0f;
    float z=raw ? shoulder_axis((raw->lv-127.5f)/127.5f) : 0.0f;
    /* Test the current stick before digital fallback, including aim/push
     * frames where ordinary movement is temporarily unavailable. */
    const float stick_length=sqrtf(x*x+z*z);
    if (x==0.0f && z==0.0f) {
        /* A released analog stick must not inherit last scan's D-pad. */
        const unsigned dpad=raw ? recvx_pad_directions() : input->pad_on;
        x=raw ? (float)((dpad&2u)!=0)-(float)((dpad&8u)!=0) :
                (float)((dpad&8u)!=0)-(float)((dpad&4u)!=0);
        z=raw ? (float)((dpad&1u)!=0)-(float)((dpad&4u)!=0) :
                (float)((dpad&1u)!=0)-(float)((dpad&2u)!=0);
    }
    const float magnitude=stick_length>0.0f ? stick_length : sqrtf(x*x+z*z);
    if (magnitude>1.0f) { x/=magnitude;z/=magnitude; }
    const float facing=(float)((uint32_t)room_runtime.player_state.angles[1]&65535u);
    const int ordinary=free_move_ground();
    const int can_ready=player_can_ready();
    /* Aim/fire are already translated through the active Pad table. The
     * scope action retains ownership of fire, recoil, ammo and reload. */
    const unsigned weapon=player_action_work.weapon_number;
    if(!(input->weapon_flags&0x20u))
        *reload=player_reload_input(input,pending_reload_weapon,weapon_input.reload);
    const int aim_weapon=player_actor.mode[0]==1u && weapon>=2u &&
        weapon<23u && (!(input->weapon_flags&0x20u) || rifle_without_scope()) &&
        !(sys->player_flags&0x4000000u) &&
        ((player_actor.mode[1]==1u && (sys->player_flags&0x10000u)) ||
         (can_ready && (input->pad_on&0x10u)));
    const int aiming=aim_weapon && (input->pad_on&0x10u);
    if(aiming && weapon_input.swap && !local_controls_blocked)
        v->left_shoulder=!v->left_shoulder;
    const float side_goal=v->left_shoulder ? -1.0f : 1.0f;
    v->side+=fmaxf(-0.25f,fminf(0.25f,side_goal-v->side));
    const int manual=shoulder_look(v,raw,aiming,ordinary && magnitude<0.08f,facing);
    shoulder_lens(v,aiming);
    const int cycle_target=aiming && weapon!=2u && (input->pad_press&0x80u);
    if(!aiming || weapon==2u || v->target_weapon!=weapon || (manual && !cycle_target))v->target_slot=0;
    if((cycle_target || v->target_slot) && shoulder_target(v,input->height,cycle_target))return -1;
    /* act_wpn commits the muzzle flash before the next attack tick.
     * Keep the ray through act_atk and act_atk_pch's delayed left shot.
     * Releasing ready still starts zoom-out and never synthesizes fire. */
    const int shot_tail=aim_weapon && v->aim && player_actor.mode[1]==1u &&
        (player_actor.mode[2]==69u || player_actor.mode[2]==169u ||
         (weapon==13u && player_actor.mode[2]==71u && player_actor.mode[3]==2u));
    v->aim=aiming || shot_tail;
    const uint32_t previous=v->previous_move;
    v->previous_move=0;
    if (!ordinary && !aim_weapon) return 0;
    if (!aim_weapon && (input->pad_on&0x10u)) return 0; /* scope or lighter */
    RecvxShoulderCommand *cmd=&input->shoulder;
    cmd->steer=1;
    cmd->aim=v->aim;
    if(!aim_weapon)player_run_input(input,&run_modes.primary);
    cmd->pitch=(int32_t)roundf(v->pitch);
    cmd->bend=(int32_t)roundf(v->pitch*v->blend);
    cmd->yaw=(int32_t)facing;
    input->pad_old=(input->pad_old&~0x6fu)|previous;
    input->pad_on&=~0x6fu;
    input->pad_press&=~0x6fu;
    input->pad_dx=input->pad_dy=input->pad_ax=input->pad_ay=0;
    if (aiming || (!aim_weapon && magnitude>0.055f)) {
        const float desired=aiming ? v->yaw : v->yaw-atan2f(x,z)*10430.378f;
        const float diff=shoulder_wrap(desired-facing);
        const float turn=free_move_turn(diff);
        cmd->yaw=(int32_t)roundf(facing+turn)&65535;
        if (aiming) {
            cmd->yaw=(int32_t)roundf(v->yaw)&65535;
            float sy,cy;
            recvx_player_sincos(cmd->yaw,&sy,&cy);
            cmd->step_x=cy*x-sy*z;
            cmd->step_z=-sy*x-cy*z;
        } else if (!aim_weapon && fabsf(diff-turn)<10100.0f) {
            v->previous_move=0x21u;
            input->pad_on|=v->previous_move;
            input->pad_press|=v->previous_move&~previous;
        }
    }
    return 0;
}

/* Shorten on the first obstructed tick. The center plus four parallel
 * feelers protect the near plane, with a damped return to the desired arm. */
static int shoulder_pose(ShoulderView *v,RecvxShoulderCommand *cmd,const float player[3],
    float height,int initial)
{
    RecvxRoomCameraView *pose=&v->pose;
    const int32_t yaw=(int32_t)roundf(v->yaw),pitch=(int32_t)roundf(v->pitch);
    float sy,cy,sp,cp;
    recvx_player_sincos(yaw,&sy,&cy);
    recvx_player_sincos(pitch,&sp,&cp);
    const float blend=shoulder_blend(v);
    const float distance=29.0f-18.5f*blend;
    const float lateral=v->side*(3.6f+2.15f*blend);
    const float right[3]={cy,0.0f,-sy};
    const float up[3]={sy*sp,cp,cy*sp};
    const float chest[3]={player[0],player[1]+height*0.48f,player[2]};
    const float rise[3]={0.0f,height*0.38f+1.25f,0.0f};
    const float ceiling=shoulder_mesh_hit(chest,rise,1.0f);
    const float pivot[3]={player[0],chest[1]+fmaxf(0.0f,ceiling*rise[1]-1.25f),player[2]};
    float side[3],delta[3];
    const float shake[3]={cam.ofx,cam.ofy,cam.ofz};
    cmd->direction[0]=-sy*cp;cmd->direction[1]=sp;cmd->direction[2]=-cy*cp;
    const float len=sqrtf(cp*cp*(sy*sy+cy*cy)+sp*sp);
    for (unsigned k=0;k<3;++k) {
        const float lag=(k==1u ? 0.32f : 0.58f)+blend*(k==1u ? 0.58f : 0.42f);
        if (initial || (k==1u && ceiling<1.0f) || fabsf(v->follow[k]-pivot[k])>14.0f) v->follow[k]=pivot[k];
        else v->follow[k]+=(pivot[k]-v->follow[k])*lag;
        side[k]=v->follow[k]-pivot[k]+right[k]*lateral+shake[k];
        cmd->direction[k]/=len;
        delta[k]=-cmd->direction[k]*distance;
    }
    RecvxActorSourceState *actor_source=&room_runtime.actor_graph_owner->source;
    float fraction=1.0f;
    const float span=sqrtf(side[0]*side[0]+side[1]*side[1]+side[2]*side[2]);
    if (span>0.001f) {
        if (recvx_actor_shoulder_wall(actor_source,pivot,side,&fraction)) return -1;
        fraction=shoulder_mesh_hit(pivot,side,fraction);
        if (fraction<1.0f) fraction=fmaxf(0.0f,fraction-1.1f/span);
    }
    for (unsigned k=0;k<3;++k) cmd->origin[k]=pivot[k]+side[k]*fraction;
    float allowed=distance;
    for (unsigned ray=0;ray<5u;++ray) {
        float start[3];
        for (unsigned k=0;k<3;++k) {
            const float dx=ray==1u || ray==3u ? -1.0f : 1.0f;
            const float dy=ray<=2u ? -1.0f : 1.0f;
            const float shift=dx*right[k]*(1.12f-0.26f*blend)+dy*up[k]*(0.71f-0.16f*blend);
            start[k]=cmd->origin[k]+(ray ? shift : 0.0f);
        }
        if (recvx_actor_shoulder_wall(actor_source,start,delta,&fraction)) return -1;
        fraction=shoulder_mesh_hit(start,delta,fraction);
        if (fraction<1.0f) allowed=fminf(allowed,fmaxf(0.0f,distance*fraction-1.25f));
    }
    /* Do not place the eye beneath the standing surface at a mesh seam. */
    if (cmd->direction[1]>0.001f)
        allowed=fminf(allowed,fmaxf(0.0f,(cmd->origin[1]-player[1]-1.25f)/cmd->direction[1]));
    if (initial || v->arm>=allowed) v->arm=allowed;
    else v->arm+=(allowed-v->arm)*0.19f;
    pose->px=cmd->origin[0]-cmd->direction[0]*v->arm-shake[0];
    pose->py=cmd->origin[1]-cmd->direction[1]*v->arm-shake[1];
    pose->pz=cmd->origin[2]-cmd->direction[2]*v->arm-shake[2];
    pose->valid=1;pose->ax=-pitch;pose->ay=-yaw;
    pose->perspective=(int32_t)roundf(12743.0f-3277.0f*blend);
    pose->clip_near=1.0f;pose->clip_far=20000.0f;
    /* Publish the eye after boom collision. Camera control adds shake
     * back to the zero-lens draw pose. The pivot is not the near plane. */
    cmd->origin[0]=pose->px+shake[0];
    cmd->origin[1]=pose->py+shake[1];
    cmd->origin[2]=pose->pz+shake[2];
    return 0;
}

/* Use the body bank's PlMtnAct walk/back rows, PlyTrsZ and the two
 * PlFootSnd contacts. The gun motion and its firing cursor stay untouched. */
static int shoulder_walk(ShoulderView *v,RecvxPlayerBasicFrameInput *input,
    char *error,size_t error_size)
{
    RecvxShoulderCommand *cmd=&input->shoulder;
    const float speed=sqrtf(cmd->step_x*cmd->step_x+cmd->step_z*cmd->step_z);
    /* Knife 69 owns the actual swing and contact. Keep the lower body
     * walking through that window, but plant it for wall recoil (72). */
    const int knife=player_action_work.weapon_number==2u;
    const int steady=cmd->aim && !input->manual_reload && player_actor.mode[1]==1u &&
        (player_actor.mode[2]==65u || (knife && player_actor.mode[2]==69u)) &&
        (player_actor.mode[3]==1u || (knife && !player_actor.mode[3])) &&
        (sys->player_flags&0x10u) &&
        !(sys->player_flags&0x2c000006u) && !(player_stflg&0x01020080u) &&
        (knife || !(input->pad_on&0x100u));
    if (!steady || speed<0.055f) {
        cmd->step_x=cmd->step_z=0.0f;
        v->walk_weight=steady ? fmaxf(0.0f,v->walk_weight-0.22f) : 0.0f;
        if (v->walk_weight==0.0f) return 0;
    } else {
        const float relative=shoulder_wrap(atan2f(-cmd->step_x,-cmd->step_z)*10430.378f-(float)cmd->yaw);
        /* Keep a near-lateral stick on one gait despite quantization. */
        const int reversing=v->walk_weight>0.0f && v->walk_clip>=16u;
        const int back=fabsf(relative)>(reversing ? 17294.0f : 20025.0f);
        const unsigned damage=player_action_work.damage_level;
        const unsigned weapon=player_action_work.weapon_type;
        const RecvxRoomMotionBank *bank=player_actor.motion_bank;
        if (damage>2u || weapon>1u || !bank || bank->slot_count>RECVX_ROOM_MOTION_SLOTS)
            return -1;
        const unsigned clip=(back ? 16u : 0u)+(damage ? 1u+damage : weapon);
        if (clip>=bank->slot_count || !bank->slots[clip].data ||
            !bank->slots[clip].frame_count || bank->slots[clip].frame_count>32767u)
            return -1;
        const unsigned period=bank->slots[clip].frame_count<<16;
        if (v->walk_weight==0.0f || clip!=v->walk_clip || v->walk_frame>=period)
            v->walk_frame=((back ? 25u : 5u)<<16)%period;
        v->walk_clip=clip;
        const unsigned previous=v->walk_frame>>16;
        const float rate=0.58f*fminf(speed,1.0f);
        v->walk_frame=(v->walk_frame+(unsigned)(65536.0f*rate))%period;
        const unsigned frame=v->walk_frame>>16;
        float travel=0.0f;
        if (recvx_player_trans_z(player_host,(back ? 6u : 0u)+damage,frame+1u,
                &travel,error,error_size)) return -1;
        const float scale=fabsf(travel)*rate*((player_stflg&0x100000u) ? 0.8f : 1.0f)/speed;
        cmd->step_x*=scale;
        cmd->step_z*=scale;
        if (frame!=previous) cmd->foot=frame==10u ? 17u : frame==28u ? 21u : 0u;
        const float turn=back ? shoulder_wrap(relative+32768.0f) : relative;
        v->leg_yaw+=(fmaxf(-10012.0f,fminf(10012.0f,turn))-v->leg_yaw)*0.36f;
        v->walk_weight=fminf(1.0f,v->walk_weight+0.22f);
    }
    cmd->walk_clip=v->walk_clip;
    cmd->walk_frame=v->walk_frame;
    cmd->walk_weight=v->walk_weight;
    cmd->leg_yaw=(int32_t)roundf(v->leg_yaw*v->walk_weight);
    return 0;
}

static int shoulder_begin(ShoulderView *v)
{
    const int initial=!shoulder_live(v);
    if (initial) {
        memset(v,0,sizeof(*v));
        v->generation=room_resource_generation;
        v->appearance=player_appearance_revision;
        v->profile=monitor_player_profile();
        v->yaw=(float)((uint32_t)room_runtime.player_state.angles[1]&65535u);
        v->pitch=rifle_without_scope() && player_actor.mode[2]==71u ? (float)player_knife_work.angle_x : -1456.0f;
        v->side=1.0f;
        v->valid=1;
    }
    return initial;
}

static void shoulder_commit(ShoulderView *next)
{
    if(shoulder_live(next) && player_gameplay_input_active() && player_hp>0) {
        const float loss=1.0f-fminf(1.0f,(float)player_hp/(float)shoulder_max_hp());
        next->pulse+=6.2831853f*(0.25f+1.65f*loss*loss)/30.0f;
        if(next->pulse>=6.2831853f)next->pulse-=6.2831853f;
    }
    shoulder_view=*next;
    shoulder_mouse.dx=shoulder_mouse.dy=0.0f;
}

static int shoulder_follow(ShoulderView *v,RecvxShoulderCommand *cmd,const float player[3],
    float height,int initial,char *error,size_t error_size)
{
    if (shoulder_mesh_prepare(error,error_size)) {
        fprintf(stderr,"Native boundary failure: boundary=player.shoulder.room-mesh caller=bhControlPlayer "
            "room=%d/%d case=%d generation=%llu frame=%d task=%u pc=%u reason=%s\n",
            sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)room_resource_generation,sys->eor_ct,
            (unsigned)event_runtime.task,(unsigned)event_runtime.pc,error[0]?error:"static main MLD owner");
        return -1;
    }
    if (shoulder_pose(v,cmd,player,height,initial)) {
        fprintf(stderr,"Native boundary failure: boundary=player.shoulder.wall-query caller=bhControlPlayer "
            "room=%d/%d generation=%llu frame=%d task=%u pc=%u reason=%s\n",
            sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,sys->eor_ct,
            (unsigned)event_runtime.task,(unsigned)event_runtime.pc,error[0]?error:"wall projection");
        return -1;
    }
    return 0;
}

static int shoulder_prepare(ShoulderView *v,RecvxPlayerBasicFrameInput *input,unsigned *reload,
    char *error,size_t error_size)
{
    const ShoulderCameraMode mode=shoulder_camera_mode();
    if (mode==SHOULDER_OFF) { v->valid=0;return 0; }
    if (mode==SHOULDER_HOLD) return 0;
    if (message_pad.valid || !(sys->sp_flg&0x20u) ||
        ((sys->tk_flg&0x1000u) && !(sys->ts_flg&0x1000u))) {
        v->target_slot=0;
        return 0;
    }
    if ((input->weapon_flags&0x20u) && !rifle_without_scope() &&
        ((input->pad_on&0x10u) || player_actor.mode[1]==1u)) { v->valid=0;return 0; }
    const int initial=shoulder_begin(v);
    if(recvx_room_actor_graph_shoulder_prepare(&room_runtime,error,error_size) ||
       shoulder_input(v,input,reload)) {
        fprintf(stderr,"Native boundary failure: boundary=player.shoulder.target caller=bhControlPlayer "
            "room=%d/%d generation=%llu frame=%d task=%u pc=%u reason=%s\n",
            sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,sys->eor_ct,
            (unsigned)event_runtime.task,(unsigned)event_runtime.pc,error[0]?error:"live target or wall owner");
        return -1;
    }
    if (shoulder_walk(v,input,error,error_size)) {
        fprintf(stderr,"Native boundary failure: boundary=player.shoulder.walk caller=bhControlPlayer "
            "room=%d/%d generation=%llu frame=%d weapon=%u reason=%s\n",
            sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,sys->eor_ct,
            (unsigned)player_action_work.weapon_number,error[0]?error:"walk motion owner");
        return -1;
    }
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    if(!input->shoulder.aim || v->trace.weapon!=player_action_work.weapon_number)
        v->trace.weapon=0;
    if(shoulder_debug && input->shoulder.aim) {
        input->shoulder.trace=&v->trace;
        input->shoulder.frame=sys->gfrm_ct;
    }
#endif
    v->following_stair=0;
    return shoulder_follow(v,&input->shoulder,room_runtime.player_state.position,
        input->height,initial,error,error_size);
}

/* Run once after the source stair collision/floor/pose commit, including
 * the landing tick where mode2 has already changed back to ordinary.
 * The stair controller has refreshed the live walls on this same owner.
 * No basic movement, targeting, reload or weapon command is submitted. */
static int shoulder_stair_tick(char *error,size_t error_size)
{
    if (shoulder_camera_mode()!=SHOULDER_FOLLOW)return 0;
    ShoulderView next=shoulder_view;
    const int initial=shoulder_begin(&next);
    float radius,height;
    if (recvx_player_dimensions(next.profile,&radius,&height)) {
        snprintf(error,error_size,"player dimensions");
        return -1;
    }
    /* kdu/kdd apply travel in batches, dnu/dnd only at the end. Follow
     * the committed model between those writes (as in tps_glue follow),
     * subtracting its entry offset so the pivot stays at shoulder height.
     * On landing the same damped boom follows the accepted floor again. */
    const float *anchor=room_runtime.player_state.position;
    float animated[3];
    const RecvxActorGraphRoomOwner *owner=room_runtime.actor_graph_owner;
    if (!owner || owner->room_generation!=next.generation || !player_host->model_count ||
        !player_host->models[0].work || !player_host->models[0].model.object_count) {
        snprintf(error,error_size,"stair model owner");
        return -1;
    }
    if (owner->player_stair_active) {
        const float *root=player_host->models[0].work[0].matrix+12;
        for (unsigned k=0;k<3;++k) {
            if (!next.following_stair) next.stair_offset[k]=root[k]-anchor[k];
            animated[k]=root[k]-next.stair_offset[k];
            if (!isfinite(animated[k])) {
                snprintf(error,error_size,"stair model root axis %u",k);
                return -1;
            }
        }
        anchor=animated;
        next.following_stair=1;
    } else next.following_stair=0;
    /* With Pad disabled only the spring arm tracks the moving body. */
    if (player_gameplay_input_active()) {
        const float facing=(float)((uint32_t)room_runtime.player_state.angles[1]&65535u);
        (void)shoulder_look(&next,sys->p1per ? recvx_pad_raw() : NULL,0,1,facing);
    }
    shoulder_lens(&next,0);
    next.aim=0;
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    next.trace.weapon=0;
#endif
    next.previous_move=next.target_slot=0;
    next.walk_weight=0.0f;
    RecvxShoulderCommand ray={0};
    if (shoulder_follow(&next,&ray,anchor,height,initial,error,error_size))return -1;
    shoulder_commit(&next);
    return 0;
}

#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
/* Signed offsets from the reticle in the original 640x480 view. Use the
 * published camera, not the earlier aim command or a later Present. */
static void shoulder_trace_point(const RecvxMonitorDrawViewContext *view,
    const char *kind,const float point[3])
{
    const float *m=view->camera.view_projection;
    float clip[4];
    for(unsigned i=0;i<4u;++i)
        clip[i]=point[0]*m[i]+point[1]*m[4u+i]+point[2]*m[8u+i]+m[12u+i];
    if(clip[3]<=0.0f || !isfinite(clip[3]))return;
    fprintf(stderr,"Native aim screen: room=%u/%u/%u generation=%llu frame=%u task=%d pc=0x%x "
        "point=%s delta640=(%.2f,%.2f) depth=%.3f\n",view->stage,view->room,view->room_case,
        (unsigned long long)view->generation,view->game_frame,view->task,view->script_pc,
        kind,320.0f*clip[0]/clip[3],-240.0f*clip[1]/clip[3],clip[3]);
}
#endif

static void shoulder_hud(RecvxMonitorDrawViewContext *view)
{
    view->shoulder_view=1;
    if (!player_gameplay_input_active()) return;
    view->shoulder_hud=1;
    view->shoulder_aim=(uint8_t)(shoulder_view.aim && player_actor.mode[1]==1u);
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    const RecvxShoulderTrace *trace=&shoulder_view.trace;
    if(shoulder_debug && view->shoulder_aim && !view->event_camera_active &&
       view->generation==shoulder_view.generation && trace->weapon &&
       trace->weapon==player_action_work.weapon_number && view->game_frame-trace->frame<12u) {
        view->shoulder_trace=*trace;
        if(view->game_frame==trace->frame) {
            shoulder_trace_point(view,"focus",trace->focus);
            if(trace->hits)shoulder_trace_point(view,"contact",trace->impact);
        }
    }
#endif
    view->shoulder_hp=player_hp;
    view->shoulder_max_hp=shoulder_max_hp();
    unsigned level=0;
    recvx_ps2_us_inventory_health(player_hp,0,&level);
    view->shoulder_health=(uint8_t)level;
    view->shoulder_poisoned=(uint8_t)((player_stflg&RECVX_POISON_MASK)!=0);
    view->shoulder_pulse=shoulder_view.pulse;
    view->shoulder_ammo=-1;
    view->shoulder_equipment=0;
    view->shoulder_unlimited=0;
    if (player_action_work.weapon_number>=3u &&
        recvx_inventory_weapon_matches(inventory_work.pip,player_action_work.weapon_number)) {
        const unsigned item=inventory_work.pip[inventory_work.pip[0]];
        view->shoulder_equipment=item>>16;
        view->shoulder_ammo=(int32_t)(item&0xffffu);
        view->shoulder_unlimited=(uint8_t)((item&0x08000000u) ||
            (player_knife_work.attack_flags&0x40000000u) || recvx_actor_infinite_ammo());
    }
}
