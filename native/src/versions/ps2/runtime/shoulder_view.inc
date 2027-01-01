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
#include "shoulder_sweep.inc"

typedef struct ShoulderView {
    uint64_t generation,appearance;
    unsigned profile;
    int valid,aim,free_look,left_shoulder;
    int active_left,adaptive,swap,tail,manual;
    int manual_lock,preview_swap;
    unsigned votes,cooldown,clear_ticks,manual_hold;
    float compact,forward,fade,lift;
    int focused;
    unsigned weapon;
    float focus[3],pan,tilt;
    float side,clearance,eye[3],anchor[3],eye_radius;
    unsigned side_hold,arm_hold;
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
    unsigned obstruction;
#endif
} ShoulderView;
static ShoulderView shoulder_view;
static int auto_shoulder_swap=1;

void recvx_monitor_set_auto_shoulder_swap(int enabled)
{
    auto_shoulder_swap=enabled!=0;
}

#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
static int shoulder_debug;
int recvx_monitor_aim_debug(void) { return shoulder_debug; }
void recvx_monitor_set_aim_debug(int enabled)
{
    shoulder_debug=enabled!=0;
    if(!shoulder_debug)shoulder_view.trace.weapon=0;
}
#endif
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
    int sampled, held, pressed;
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

void recvx_monitor_run_mode(int toggle,int default_run,int toggle_3d,int default_run_3d,
    int held,int pressed)
{
    local_controls_blocked=toggle<0;
    run_modes.sampled=!local_controls_blocked;
    run_modes.held=run_modes.sampled && held;
    run_modes.pressed=run_modes.held && pressed;
    if(local_controls_blocked) {
        player_action_work.pickup_generation=0;
        classic_direction.generation=0;
        pending_reload_weapon=fire_mode_request=0;
        rifle_toggle_pending=0;
    }
    configure_run_mode(&run_modes.primary,toggle,default_run);
    configure_run_mode(&run_modes.classic_3d,toggle_3d,default_run_3d);
}

static int player_gameplay_input_active(void);

/* Use the same host sample as the Pad packet. Its shared Run/Cancel bit
 * can disappear during a transition and reappear as a false press.
 * Only the player's movement snapshot may see the restored level. */
static void player_run_input(RecvxPlayerBasicFrameInput *input,PlayerRunMode *mode)
{
    if(local_controls_blocked || !sys->p1per || inventory_active || message_pad.valid || options_active ||
       (sys->ss_flg&0x400000u) || !(sys->sp_flg&0x20u)) {
        run_modes.primary.latched=run_modes.classic_3d.latched=0;
        return;
    }
    /* Respect bhSysCallPad's script mask without resetting a toggle. */
    if(!player_gameplay_input_active() || (sys->cb_flg&4u) || quick_generation ||
       retry_loading || title_return_owner.active || player_actor.mode[0]!=1u ||
       player_actor.mode[1] || player_actor.mode[2]>13u || (input->pad_on&0x10u))return;
    if(!shoulder_enabled && (input->pad_on&2u)) {
        /* The original reverse actions inspect pad_ps. The adapter also
         * checks pad_on against pad_old. Both require a real turn press. */
        input->pad_on&=~0x400u;
        if(run_modes.sampled)input->pad_press&=~0x400u;
        if(weapon_input.turn) {
            input->pad_on|=0x400u;
            input->pad_press|=0x400u;
            input->pad_old&=~0x400u;
        }
        return;
    }
    if(run_modes.sampled && !run_modes.pressed)input->pad_press&=~0x400u;
    if(!run_modes.sampled && !mode->toggle && !mode->default_run)return;
    if(mode->toggle && (input->pad_press&0x400u) && player_actor.mode[2]!=12u &&
       !(sys->player_flags&0x4000000u))mode->latched=!mode->latched;
    const int held=run_modes.sampled ? run_modes.held : (input->pad_on&0x400u)!=0;
    const int invert=mode->toggle ? mode->latched : held;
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
    shoulder_view.focused=0;
    shoulder_view.votes=shoulder_view.clear_ticks=0u;
    shoulder_view.preview_swap=0;
    memset(&shoulder_mouse,0,sizeof(shoulder_mouse));
}

void recvx_monitor_clear_run_input(void)
{
    run_modes.sampled=run_modes.held=run_modes.pressed=0;
    weapon_input.turn=0;
}

static void shoulder_retire(void)
{
    run_modes.primary.latched=run_modes.classic_3d.latched=0;
    recvx_monitor_clear_run_input();
    classic_direction.generation=0;
    memset(&shoulder_view,0,sizeof(shoulder_view));
    recvx_monitor_release_shoulder_input();
}

void recvx_monitor_set_shoulder_view(int enabled)
{
    if (shoulder_enabled!=(enabled!=0)) {
        player_action_work.pickup_generation=0;
        if(room_actor_graph_active) {
            room_actor_graph_active->source.aim_primary=(RecvxActorSourceRef){0};
            room_actor_graph_active->source.aim_secondary=(RecvxActorSourceRef){0};
        }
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
    /* Options closes Player and CUT before its five-tick fade. Only the
     * in-game request can hold a pose until the menu owns the screen. */
    if (options_active && !options_ready && options_work.AppMode &&
        options_generation==room_resource_generation && (sys->state_flags&0x10000000u))
        return SHOULDER_HOLD;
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

static float shoulder_span(float blend)
{
    return 3.6f+2.15f*blend;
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
        const float lateral=v->side*fminf(v->clearance*shoulder_span(shoulder_blend(v)),span*0.8f);
        const float yaw=atan2f(-d[0],-d[2])*10430.378f+asinf(lateral/span)*10430.378f;
        const float turn=shoulder_wrap(yaw-v->yaw);
        const float pitch=atan2f(d[1]-(held && !cycle_target ? v->lift : 0.0f),
            sqrtf(span*span-lateral*lateral))*10430.378f;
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
static unsigned live_trigger_weapon(unsigned player_mode)
{
    const unsigned weapon=player_action_work.weapon_number;
    if(!sys || !player_host || !room_runtime.player_placement.valid || !player_weapons.initialized ||
       weapon!=(uint8_t)player_weapon || weapon!=player_weapons.installed_weapon ||
       weapon<2u || weapon>=23u || player_hp<=0 || player_actor.mode[0]!=player_mode ||
       !player_gameplay_input_active() || title_return_owner.active || options_active ||
       room_runtime.event_camera_active || retry_loading || (sys->cb_flg&4u) ||
       (sys->state_flags&1u) || (sys->ss_flg&0x400000u) || (sys->player_flags&0x4000000u) ||
       (shoulder_enabled && shoulder_camera_mode()!=SHOULDER_FOLLOW && !recvx_monitor_scope_active()))return 0;
    return weapon;
}

unsigned recvx_monitor_aim_weapon(void)
{
    const unsigned weapon=live_trigger_weapon(1u);
    if(!weapon)return 0u;
    if(player_actor.mode[1]==1u)return weapon;
    return player_can_ready() && player_actor.mode[2]<=13u ? weapon : 0u;
}

/* A fresh physical press during ground-to-raise may precede the ready
 * flag. This query never grants fire during damage or swaps. */
unsigned recvx_monitor_raise_weapon(void)
{
    const unsigned weapon=live_trigger_weapon(1u);
    if(!weapon || quick_generation || local_controls_blocked || player_actor.mode[1] ||
       player_actor.mode[2]>13u || (player_stflg&0x10480u))return 0u;
    return weapon;
}

/* Preserve an existing hold only. Damage is not an aiming state and
 * neither a throw nor an enemy-controlled reaction may inherit fire. */
int recvx_monitor_damage_fire_hold(unsigned weapon,int recovering)
{
    if(weapon<3u || quick_generation || local_controls_blocked)return 0;
    if(player_actor.mode[0]==2u)
        return player_actor.mode[1]<=1u && player_actor.mode[2]<=2u && player_actor.mode[3]<=1u &&
            live_trigger_weapon(2u)==weapon;
    /* bhCPM0_damage returns to 1/0/0/0. The old aim bit can survive
     * until bhControlPlayerPad clears it on the next ground update. */
    return recovering && !player_actor.mode[1] && !player_actor.mode[2] && !player_actor.mode[3] &&
        (player_stflg&0x10480u)==0x400u && live_trigger_weapon(1u)==weapon;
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
static int shoulder_start_aim(ShoulderView *v,float height);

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
    v->swap=aiming && weapon_input.swap && !local_controls_blocked;
    if (v->swap) {
        const int visible_left=v->side==0.0f ? v->active_left : v->side<0.0f;
        v->left_shoulder=!visible_left;
        v->active_left=v->left_shoulder;
        v->manual_lock=1;
        /* Only the convergence grace expires during this aim. */
        v->manual_hold=18u;
    }
    const int manual=shoulder_look(v,raw,aiming,ordinary && magnitude<0.08f,facing);
    v->manual=manual;
    shoulder_lens(v,aiming);
    /* Use the clamped look angles before target cycling or issuing a weapon command. */
    if (aiming && !v->adaptive && weapon!=2u && !v->swap &&
        auto_shoulder_swap && !local_controls_blocked) {
        if (v->weapon!=weapon) v->preview_swap=0;
        if (shoulder_start_aim(v,input->height)) return -1;
    }
    v->preview_swap=0;
    v->weapon=weapon;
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
    v->tail=shot_tail && !aiming;
    v->adaptive=v->aim && weapon!=2u;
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

/* The sphere encloses the entire near rectangle, including its corners.
 * Match the signed half-angle in camera_view_perspective and the scaling
 * of the last successful 640x480 world target, independent of Present. */
static float shoulder_output_ratio=1.0f;

void recvx_monitor_set_shoulder_output(unsigned width,unsigned height)
{
    shoulder_output_ratio=width && height ? (float)width*0.75f/(float)height : 1.0f;
}

static float shoulder_radius(const RecvxRoomCameraView *pose,float blend)
{
    const float aw=fNaViwAspectW>0.0f ? fNaViwAspectW : 1.0f;
    const float ah=fNaViwAspectH>0.0f ? fNaViwAspectH : 1.0f;
    const float ratio=_nj_screen_.w>0.0f && _nj_screen_.h>0.0f ? _nj_screen_.h/_nj_screen_.w : 0.75f;
    const float depth=pose->clip_near;
    const float span=depth*tanf(0.0000958738f*(float)(pose->perspective/2));
    const float half_w=span*fmaxf(1.0f,shoulder_output_ratio)/aw;
    const float half_h=span*ratio/(ah*fminf(1.0f,shoulder_output_ratio));
    const float corner=sqrtf(depth*depth+half_w*half_w+half_h*half_h);
    return fmaxf(1.35f-0.30f*blend,corner)+(0.20f-0.05f*blend);
}

/* A collision contracts immediately. Only a real obstruction arms the
 * release delay, not a lens change or a manual shoulder swap. */
static float shoulder_recover(float previous,float limit,float desired,unsigned *hold,int reset)
{
    if (reset || limit<=previous) {
        *hold=limit<desired ? 4u : 0u;
        return limit;
    }
    /* Three accepted ticks of grace, then state 1 until caught up.
     * Preserve the ordinary zoom-out response away from obstacles. */
    if (*hold>1u) {
        --*hold;
        return previous;
    }
    if (limit-previous<0.01f) {
        *hold=limit<desired ? 4u : 0u;
        return limit;
    }
    return previous+(limit-previous)*(*hold ? 0.28f : 0.19f);
}

typedef struct ShoulderBoom {
    RecvxActorSourceState *owner;
    float chest[3],pivot[3],side[3],back[3];
    float distance,radius,floor_y;
} ShoulderBoom;

static int shoulder_boom_setup(ShoulderBoom *boom,RecvxRoomCameraView *pose,
    const float player[3],float height,float blend,float *ceiling)
{
    pose->perspective=(int32_t)roundf(12743.0f-3277.0f*blend);
    pose->clip_near=1.0f;pose->clip_far=20000.0f;
    boom->owner=&room_runtime.actor_graph_owner->source;
    boom->distance=29.0f-18.5f*blend;
    boom->radius=shoulder_radius(pose,blend);
    boom->floor_y=player[1]+boom->radius;
    memcpy(boom->chest,player,sizeof(boom->chest));
    boom->chest[1]+=height*0.48f;
    const float rise[3]={0.0f,height*0.38f,0.0f};
    if (shoulder_sweep(boom->owner,boom->chest,rise,boom->radius+0.04f,ceiling)) return -1;
    boom_point(boom->pivot,boom->chest,rise,*ceiling);
    return 0;
}

static int shoulder_arm_limit(const ShoulderBoom *boom,float fraction,float *allowed)
{
    float origin[3],clear;
    boom_point(origin,boom->pivot,boom->side,fraction);
    if (shoulder_sweep(boom->owner,origin,boom->back,boom->radius,&clear)) return -1;
    /* Retain the standing surface guard across gaps in the floor mesh. */
    if (boom->back[1]<-0.001f)
        clear=fminf(clear,fmaxf(0.0f,(origin[1]-boom->floor_y)/-boom->back[1]));
    *allowed=boom->distance*clear;
    return 0;
}

/* Compare unclamped goals. The chosen path is swept again at the actual
 * interpolated offset, so trials never advance the recovery timers. */
typedef struct ShoulderChoice {
    float lateral,arm,width,sight,score;
} ShoulderChoice;

static int shoulder_candidate(const ShoulderBoom *base,const float right[3],float offset,
    ShoulderChoice *choice)
{
    ShoulderBoom trial=*base;
    float lateral;
    for (unsigned k=0;k<3;++k) trial.side[k]+=right[k]*offset;
    if (shoulder_sweep(trial.owner,trial.pivot,trial.side,trial.radius+0.02f,&lateral)) return -1;
    for (unsigned i=0;i<2u;++i) {
        ShoulderChoice c;
        float origin[3],ahead[3],gap;
        c.lateral=i ? lateral*0.60f : lateral;
        if (shoulder_arm_limit(&trial,c.lateral,&c.arm)) return -1;
        boom_point(origin,trial.pivot,trial.side,c.lateral);
        c.width=fabsf(boom_dot(trial.side,right)*c.lateral);
        for (unsigned k=0;k<3;++k) ahead[k]=-trial.back[k]*(6.0f/trial.distance);
        if (recvx_actor_shoulder_wall(trial.owner,origin,ahead,&gap)) return -1;
        c.sight=shoulder_mesh_hit(origin,ahead,gap);
        /* Keeping the reticle clear is worth more than a long centered arm. */
        c.score=fminf(c.width,4.5f)+0.16f*fminf(c.arm,10.5f)+2.0f*c.sight;
        if (!i || c.score>choice->score) *choice=c;
        if (lateral<0.1f || (c.arm>=trial.distance-1.0f && c.sight>=0.95f)) break;
    }
    return 0;
}

static int shoulder_clear_exit(const ShoulderChoice *choice)
{
    return choice->width>=3.6f && choice->sight>=0.65f &&
        (choice->arm>=4.05f || choice->width>=4.4f);
}

/* Walking only stages a hint. Check the preferred side first, so open
 * ground needs no second sweep and no full arm or line-of-sight search. */
static int shoulder_preview(ShoulderView *v,const ShoulderBoom *boom,const float right[3])
{
    const float span=shoulder_span(1.0f);
    float offset=v->left_shoulder ? -span : span;
    for (unsigned i=0;i<2u;++i) {
        const float side[3]={right[0]*offset,0.0f,right[2]*offset};
        float limit;
        if (shoulder_sweep(boom->owner,boom->pivot,side,boom->radius+0.02f,&limit)) return -1;
        if (!i && span*limit>=4.0f) return 0;
        if (i) v->preview_swap=span*limit>=3.6f;
        offset=-offset;
    }
    return 0;
}

/* Revalidate against the raised lens and current yaw, even on a cold
 * entry or a turn on the same tick. The actual eye is swept again. */
static int shoulder_start_aim(ShoulderView *v,float height)
{
    const float *player=room_runtime.player_state.position;
    RecvxRoomCameraView lens={0};
    ShoulderBoom boom={0};
    float ceiling;
    if (shoulder_boom_setup(&boom,&lens,player,height,1.0f,&ceiling)) return -1;
    float sy,cy,sp,cp;
    recvx_player_sincos((int32_t)roundf(v->yaw),&sy,&cy);
    recvx_player_sincos((int32_t)roundf(v->pitch),&sp,&cp);
    const float right[3]={cy,0.0f,-sy};
    const float length=boom.distance/sqrtf(cp*cp*(sy*sy+cy*cy)+sp*sp);
    boom.back[0]=sy*cp*length;boom.back[1]=-sp*length;boom.back[2]=cy*cp*length;
    const float offset=v->left_shoulder ? -shoulder_span(1.0f) : shoulder_span(1.0f);
    /* A quick re-raise can interrupt the return from the previous side. */
    v->active_left=v->left_shoulder;
    ShoulderChoice preferred={0},other={0};
    if (shoulder_candidate(&boom,right,offset,&preferred)) return -1;
    const int crowded=preferred.width<(v->preview_swap ? 4.0f : 3.6f) ||
        preferred.sight<0.30f || (preferred.arm<3.5f && preferred.width<3.85f);
    float lateral=preferred.lateral;
    if (crowded) {
        if (shoulder_candidate(&boom,right,-offset,&other)) return -1;
        if (shoulder_clear_exit(&other) && other.score>preferred.score+0.5f) {
            v->active_left=!v->left_shoulder;
            v->cooldown=30u;
            lateral=other.lateral;
        }
    }
    const float side=v->active_left ? -1.0f : 1.0f;
    if (v->side!=side) {
        v->side=side;
        v->clearance=lateral;
        v->side_hold=v->arm_hold=0u;
    }
    return 0;
}

typedef enum { SHOULDER_RETRACT, SHOULDER_STAY, SHOULDER_ADVANCE } ShoulderCloseStep;

static int shoulder_choose(ShoulderView *v,const ShoulderBoom *boom,const float right[3],
    float span,int reset,ShoulderCloseStep *close_step,float *goal_limit)
{
    *close_step=SHOULDER_RETRACT;
    *goal_limit=1.0f;
    if (reset) {
        v->compact=0.0f;
        v->votes=v->clear_ticks=0u;
        if (!v->swap) v->manual_hold=0u;
    }
    if (!v->adaptive) {
        v->active_left=v->left_shoulder;
        v->votes=v->cooldown=v->clear_ticks=0u;
        v->manual_lock=0;
    }
    if (v->adaptive) {
        ShoulderChoice side[2]={{0}};
        if (shoulder_candidate(boom,right,span,&side[0]) ||
            shoulder_candidate(boom,right,-span,&side[1])) return -1;
        const ShoulderChoice *current=&side[v->active_left],*other=&side[!v->active_left];
        /* A wider shoulder alone is not a reason to move the reticle.
         * Never reverse an unfinished crossing or restore preference mid-aim. */
        const int settled=v->side==(v->active_left ? -1.0f : 1.0f);
        const int blocked=current->width<2.5f || current->sight<0.30f ||
            (current->arm<3.5f && current->width<3.85f);
        const int escape=shoulder_clear_exit(other) && other->score>current->score+0.75f;
        const int can_swap=auto_shoulder_swap && !v->manual_lock && !v->tail &&
            !local_controls_blocked && !v->cooldown && settled;
        if (v->cooldown) --v->cooldown;
        /* A sustained clear exit can release a compact camera. A momentary
         * gap in a railing must not pull it out of cover on alternating sides. */
        const unsigned confirm=v->compact>0.0f ? 12u : 6u;
        if (!can_swap || !blocked || !escape) v->votes=0u;
        else if (++v->votes>=confirm) {
            v->active_left=!v->active_left;
            v->cooldown=30u;
            v->votes=0u;
            v->clear_ticks=0u;
        }
        const ShoulderChoice *chosen=&side[v->active_left];
        const float margin=v->compact>0.0f ? 0.55f : 0.0f;
        const int cramped=chosen->width<3.05f+margin ||
            (chosen->arm<3.5f+margin && chosen->width<3.85f+margin);
        *goal_limit=chosen->lateral;
        /* While confirming a clear alternative, avoid a forward lunge
         * immediately before crossing. Collision sweeps always stay live. */
        if (cramped) {
            v->clear_ticks=0u;
            if (!v->votes) *close_step=SHOULDER_ADVANCE;
            else if (v->compact>0.0f) *close_step=SHOULDER_STAY;
        } else if (v->compact>0.0f && v->clear_ticks<6u) {
            if (++v->clear_ticks<6u) *close_step=SHOULDER_STAY;
        }
    }
    if (!v->adaptive) v->manual_hold=0u;
    else if (v->manual_hold) --v->manual_hold;
    const float goal=v->active_left ? -1.0f : 1.0f;
    const float prior=v->side;
    v->side+=fmaxf(-0.25f,fminf(0.25f,goal-v->side));
    if (prior*v->side<=0.0f && prior!=v->side) {
        v->clearance=1.0f;
        v->side_hold=v->arm_hold=0u;
    }
    return 0;
}

/* Prefer a swept diagonal in front of the shoulder. Under a lintel or
 * close to the front wall, try the unobstructed component separately. */
static int shoulder_close(ShoulderBoom *boom,ShoulderView *v,float height,float *travel)
{
    const ShoulderBoom base=*boom;
    float best=-1.0f;
    for (unsigned i=0;i<3u;++i) {
        ShoulderBoom trial=base;
        const float reach=i==2u ? 0.0f : 3.4f;
        const float lift=i==1u ? 0.0f : height*0.085f;
        for (unsigned k=0;k<3;++k)
            trial.back[k]=-base.back[k]*(reach/base.distance);
        trial.back[1]+=lift;
        trial.distance=sqrtf(boom_dot(trial.back,trial.back));
        float limit;
        if (shoulder_arm_limit(&trial,v->clearance,&limit)) return -1;
        const float weight=(reach+0.65f*lift)*limit/trial.distance;
        if (weight>best) {
            best=weight;
            *boom=trial;
            v->lift=lift;
            *travel=limit*fmaxf(0.0f,2.0f*v->compact-1.0f);
        }
        if (limit>=trial.distance && !i) break;
    }
    return 0;
}

/* An unobstructed shoulder can still leave a post in the path behind
 * it. Prefer the smallest useful inward change and never change sides. */
static int shoulder_clearance(const ShoulderBoom *boom,ShoulderView *v,int reset,float *allowed)
{
    float lateral;
    /* Leave a small margin at each joint so a parallel slide does not
     * hit the next triangle on the same plane at the start of the arm. */
    if (shoulder_sweep(boom->owner,boom->pivot,boom->side,boom->radius+0.02f,&lateral) ||
        shoulder_arm_limit(boom,lateral,allowed)) return -1;
    const float outer=lateral;
    if (outer>0.05f && *allowed<boom->distance-1.0f) {
        for (unsigned i=1;i<=2u;++i) {
            const float trial=i==1u ? outer*0.5f : 0.0f;
            float arm;
            if (shoulder_arm_limit(boom,trial,&arm)) return -1;
            if (arm>*allowed+1.0f) {
                *allowed=arm;
                lateral=trial;
                if (arm>=boom->distance-1.0f) break;
            }
        }
    }
    v->clearance=shoulder_recover(v->clearance,lateral,1.0f,&v->side_hold,reset);
    /* A post may be between two clear arm paths. Check the actual offset
     * used during recovery, never interpolate their unobstructed lengths. */
    if (v->clearance!=lateral && shoulder_arm_limit(boom,v->clearance,allowed)) return -1;
    v->arm=shoulder_recover(v->arm,*allowed,boom->distance,&v->arm_hold,reset);
    return 0;
}

/* A clear boom on both ticks does not exclude a thin wall during
 * rotation. Test the chord, then retry along the current safe boom.
 * Keep the smaller endpoint envelope for a lens change. Both endpoints
 * were swept at their full radii, including their safety margins. */
static int shoulder_motion(const ShoulderBoom *boom,ShoulderView *v,int reset)
{
    float origin[3],eye[3];
    boom_point(origin,boom->pivot,boom->side,v->clearance);
    boom_point(eye,origin,boom->back,v->arm/boom->distance);
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    v->obstruction=0;
#endif
    if (!reset) {
        const float radius=fminf(v->eye_radius,boom->radius)-0.02f;
        const float desired=v->arm;
        for (unsigned retry=0;;++retry) {
            float travel[3],clear;
            for (unsigned k=0;k<3;++k) travel[k]=eye[k]-v->eye[k];
            if (shoulder_sweep(boom->owner,v->eye,travel,radius,&clear)) return -1;
            if (clear>=1.0f) break;
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
            v->obstruction|=4u;
#endif
            v->arm_hold=4u;
            if (retry==0u) v->arm=desired*fminf(0.90f,fmaxf(0.65f,clear));
            else if (retry==1u) v->arm=desired*0.35f;
            else if (retry==2u) v->arm=0.0f;
            else {
                /* A moving door may have cut off the old camera. Stay
                 * with the player at this tick's verified pivot. */
                v->clearance=0.0f;
                v->side_hold=4u;
                memcpy(eye,boom->pivot,sizeof(eye));
                break;
            }
            boom_point(eye,origin,boom->back,v->arm/boom->distance);
        }
    }
    /* An animated wall can start inside the envelope. Check the final
     * near plane even when there was no inter-frame motion. Keep the
     * rounding allowance strictly inside the extra safety margin. */
    const float guard=boom->radius-0.02f;
    if (boom_occupied(boom->owner,eye,guard)) {
        const float *fallback=NULL;
        if (v->arm>0.0f && !boom_occupied(boom->owner,origin,guard)) fallback=origin;
        else if (!boom_occupied(boom->owner,boom->pivot,guard)) fallback=boom->pivot;
        else if (!boom_occupied(boom->owner,boom->chest,guard)) fallback=boom->chest;
        if (fallback) {
            v->arm=0.0f;
            v->arm_hold=4u;
            if (fallback!=origin) {
                v->clearance=0.0f;
                v->side_hold=4u;
            }
            memcpy(eye,fallback,sizeof(eye));
        }
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
        v->obstruction|=fallback ? 8u : 16u;
#endif
    }
    memcpy(v->eye,eye,sizeof(eye));
    v->eye_radius=boom->radius;
    return 0;
}

/* The ray follows player translation, but not the automatic camera offset.
 * Sample world geometry once per adjustment. Never search for actors here. */
static int shoulder_converge(ShoulderView *v,RecvxShoulderCommand *cmd,
    RecvxActorSourceState *owner,int reset)
{
    const ShoulderView *old=&shoulder_view;
    const int moving=v->compact!=old->compact || v->forward!=old->forward ||
        (v->side!=old->side && !v->manual_hold) ||
        (v->adaptive && fabsf(v->clearance-old->clearance)>0.01f);
    const int release=reset || !v->adaptive || !old->adaptive || v->target_slot ||
        old->target_slot || v->swap || v->manual_hold || v->weapon!=old->weapon;
    if (release || v->manual || local_controls_blocked) v->focused=0;
    if (reset || v->target_slot || old->target_slot || v->weapon!=old->weapon ||
        (v->adaptive && !old->adaptive))
        v->pan=v->tilt=0.0f;
    else if (release) {
        v->pan=fabsf(v->pan)<1.0f ? 0.0f : v->pan*0.65f;
        v->tilt=fabsf(v->tilt)<1.0f ? 0.0f : v->tilt*0.65f;
    } else if (!v->manual && !local_controls_blocked && (moving || v->focused)) {
        if (!v->focused) {
            float sy,cy,sp,cp,gap;
            recvx_player_sincos(-old->pose.ay,&sy,&cy);
            recvx_player_sincos(-old->pose.ax,&sp,&cp);
            const float ray[3]={-sy*cp*100.0f,sp*100.0f,-cy*cp*100.0f};
            if (recvx_actor_shoulder_wall(owner,old->eye,ray,&gap)) return -1;
            gap=fmaxf(0.20f,shoulder_mesh_hit(old->eye,ray,gap));
            for (unsigned k=0;k<3u;++k)
                v->focus[k]=old->eye[k]-old->anchor[k]+gap*ray[k];
            v->focused=1;
        }
        float d[3];
        for (unsigned k=0;k<3u;++k) d[k]=v->focus[k]+v->anchor[k]-v->eye[k];
        const float horizontal=sqrtf(d[0]*d[0]+d[2]*d[2]);
        const float yaw=shoulder_wrap(atan2f(-d[0],-d[2])*10430.378f-v->yaw);
        const float pitch=atan2f(d[1],horizontal)*10430.378f-v->pitch;
        const float pan=fmaxf(-2400.0f,fminf(2400.0f,yaw));
        const float tilt=fmaxf(-1400.0f,fminf(1400.0f,pitch));
        v->pan+=fmaxf(-460.0f,fminf(460.0f,pan-v->pan));
        v->tilt+=fmaxf(-320.0f,fminf(320.0f,tilt-v->tilt));
        if (!moving && fabsf(pan-v->pan)<1.0f && fabsf(tilt-v->tilt)<1.0f) v->focused=0;
    }
    if (v->pan!=0.0f || v->tilt!=0.0f) {
        float sy,cy,sp,cp;
        v->pose.ay=-(int32_t)roundf(shoulder_wrap(v->yaw+v->pan));
        v->pose.ax=-(int32_t)roundf(fmaxf(-10923.0f,fminf(10012.0f,v->pitch+v->tilt)));
        recvx_player_sincos(-v->pose.ay,&sy,&cy);
        recvx_player_sincos(-v->pose.ax,&sp,&cp);
        const float len=sqrtf(cp*cp*(sy*sy+cy*cy)+sp*sp);
        cmd->direction[0]=-sy*cp/len;
        cmd->direction[1]=sp/len;
        cmd->direction[2]=-cy*cp/len;
    }
    return 0;
}

/* Only the final eye knows about chord retries, low ceilings and doors.
 * Keep the near-plane guard independent of a successful shoulder swap. */
static void shoulder_cover(ShoulderView *v,const float direction[3],float height,int reset)
{
    float d[3];
    for (unsigned k=0;k<3u;++k) d[k]=v->anchor[k]-v->eye[k];
    d[1]+=height*0.86f;
    const float depth=boom_dot(d,direction);
    const float distance2=boom_dot(d,d);
    const float miss=sqrtf(fmaxf(0.0f,distance2-depth*depth));
    /* The pivot can be forced down to the chest by a low ceiling. */
    const float vertical=fmaxf(d[1]-height*0.38f,fmaxf(-d[1],0.0f));
    const float body_gap=sqrtf(d[0]*d[0]+d[2]*d[2]+vertical*vertical);
    const float near_body=fminf(1.0f,fmaxf(0.0f,(5.5f-body_gap)*0.7f));
    const float center=fminf(1.0f,fmaxf(0.0f,(3.85f-miss)*0.85f));
    const float close=fminf(1.0f,fmaxf(0.0f,(16.0f-depth)*0.25f));
    const float need=fmaxf(near_body,depth>0.0f ? center*close : 0.0f);
    v->fade=reset ? need : fmaxf(need,v->fade-0.14f);
}

static int shoulder_pose(ShoulderView *v,RecvxShoulderCommand *cmd,const float player[3],
    float height,int initial)
{
    RecvxRoomCameraView *pose=&v->pose;
    const int32_t yaw=(int32_t)roundf(v->yaw),pitch=(int32_t)roundf(v->pitch);
    float sy,cy,sp,cp;
    recvx_player_sincos(yaw,&sy,&cy);
    recvx_player_sincos(pitch,&sp,&cp);
    const float blend=shoulder_blend(v);
    ShoulderBoom boom;
    float ceiling;
    if (shoulder_boom_setup(&boom,pose,player,height,blend,&ceiling)) return -1;
    const float span=shoulder_span(blend);
    const float right[3]={cy,0.0f,-sy};
    float jump[3];
    for (unsigned k=0;k<3;++k) jump[k]=player[k]-v->anchor[k];
    const int reset=initial || boom_dot(jump,jump)>14.0f*14.0f;
    memcpy(v->anchor,player,sizeof(v->anchor));
    const float shake[3]={cam.ofx,cam.ofy,cam.ofz};
    cmd->direction[0]=-sy*cp;cmd->direction[1]=sp;cmd->direction[2]=-cy*cp;
    const float len=sqrtf(cp*cp*(sy*sy+cy*cy)+sp*sp);
    for (unsigned k=0;k<3;++k) {
        const float lag=(k==1u ? 0.32f : 0.58f)+blend*(k==1u ? 0.58f : 0.42f);
        if (reset || (k==1u && ceiling<1.0f)) v->follow[k]=boom.pivot[k];
        else v->follow[k]+=(boom.pivot[k]-v->follow[k])*lag;
        boom.side[k]=v->follow[k]-boom.pivot[k]+shake[k];
        cmd->direction[k]/=len;
        boom.back[k]=-cmd->direction[k]*boom.distance;
    }
    if (!v->aim && !v->following_stair && auto_shoulder_swap && !local_controls_blocked &&
        v->weapon>=3u && v->weapon<23u && player_can_ready() && shoulder_preview(v,&boom,right)) return -1;
    ShoulderCloseStep close_step;
    float goal_limit,allowed;
    if (shoulder_choose(v,&boom,right,span,reset,&close_step,&goal_limit)) return -1;
    for (unsigned k=0;k<3;++k) boom.side[k]+=right[k]*(span*v->side);
    const float distance=boom.distance;
    v->lift=0.0f;
    if (!v->adaptive && v->compact<=0.125f) {
        v->compact=0.0f;
        if (shoulder_clearance(&boom,v,reset,&allowed)) return -1;
    } else {
        float lateral;
        if (v->adaptive && fabsf(v->side)==1.0f && (v->side<0.0f)==v->active_left)
            lateral=goal_limit;
        else if (shoulder_sweep(boom.owner,boom.pivot,boom.side,boom.radius+0.02f,&lateral)) return -1;
        v->clearance=shoulder_recover(v->clearance,lateral,1.0f,&v->side_hold,reset);
        if (shoulder_arm_limit(&boom,v->clearance,&allowed)) return -1;
        /* Shorten to the shoulder first, then extend forward. On release
         * retract along the same path before growing the rear arm. */
        if (close_step==SHOULDER_ADVANCE) v->compact=fminf(1.0f,v->compact+0.20f);
        else if (close_step==SHOULDER_RETRACT) v->compact=fmaxf(0.0f,v->compact-0.125f);
        if (v->compact>0.5f) {
            if (shoulder_close(&boom,v,height,&v->arm)) return -1;
            v->arm_hold=0u;
        } else {
            const float desired=distance*(1.0f-2.0f*v->compact);
            v->arm=shoulder_recover(v->arm,fminf(allowed,desired),desired,&v->arm_hold,reset);
        }
    }
    if (shoulder_motion(&boom,v,reset)) return -1;
    v->forward=v->compact>0.5f ? v->arm : 0.0f;
    /* Chord retries shorten both the forward step and the vertical lift. */
    v->lift*=v->forward/boom.distance;
    if (v->compact>0.5f) v->arm=0.0f;
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    if (v->clearance<1.0f) v->obstruction|=1u;
    if (allowed<distance) v->obstruction|=2u;
    if (ceiling<1.0f) v->obstruction|=32u;
#endif
    pose->px=v->eye[0]-shake[0];
    pose->py=v->eye[1]-shake[1];
    pose->pz=v->eye[2]-shake[2];
    pose->valid=1;pose->ax=-pitch;pose->ay=-yaw;
    if (shoulder_converge(v,cmd,boom.owner,reset)) return -1;
    shoulder_cover(v,cmd->direction,height,reset);
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    if (v->active_left!=v->left_shoulder) v->obstruction|=64u;
    if (v->compact>0.0f) v->obstruction|=128u;
    if (v->fade>0.0f) v->obstruction|=256u;
#endif
    /* Camera control reapplies shake once. The reticle and firearm must
     * use this same resolved eye, including the constrained shake. */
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
        v->clearance=1.0f;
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
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    if (shoulder_debug && shoulder_live(next) && (next->obstruction!=shoulder_view.obstruction ||
        next->active_left!=shoulder_view.active_left || next->manual_lock!=shoulder_view.manual_lock ||
        (next->compact==1.0f)!=(shoulder_view.compact==1.0f)))
        fprintf(stderr,"Shoulder sweep: room=%d/%d case=%d generation=%llu frame=%u task=%u pc=%u "
            "mask=0x%x radius=%.3f side=%.3f arm=%.3f eye=(%.3f,%.3f,%.3f) "
            "left=%d preferred=%d compact=%.2f travel=%.3f fade=%.2f correction=(%.1f,%.1f) "
            "auto_swap=%d manual_lock=%d cooldown=%u votes=%u clear_ticks=%u\n",
            sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)next->generation,
            (unsigned)sys->gfrm_ct,(unsigned)event_runtime.task,(unsigned)event_runtime.pc,
            next->obstruction,next->eye_radius,next->side*next->clearance,next->arm,
            next->eye[0],next->eye[1],next->eye[2],next->active_left,next->left_shoulder,
            next->compact,next->forward,next->fade,next->pan,next->tilt,
            auto_shoulder_swap,next->manual_lock,next->cooldown,next->votes,next->clear_ticks);
#endif
    shoulder_view=*next;
    shoulder_mouse.dx=shoulder_mouse.dy=0.0f;
}

static int shoulder_prepare_mesh(char *error,size_t error_size)
{
    if (shoulder_mesh_prepare(error,error_size)) {
        fprintf(stderr,"Native boundary failure: boundary=player.shoulder.room-mesh caller=bhControlPlayer "
            "room=%d/%d case=%d generation=%llu frame=%d task=%u pc=%u reason=%s\n",
            sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)room_resource_generation,sys->eor_ct,
            (unsigned)event_runtime.task,(unsigned)event_runtime.pc,error[0]?error:"static main MLD owner");
        return -1;
    }
    return 0;
}

static int shoulder_follow(ShoulderView *v,RecvxShoulderCommand *cmd,const float player[3],
    float height,int initial,const char *error)
{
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
    const int collision=recvx_room_actor_graph_shoulder_prepare(&room_runtime,error,error_size);
    if (!collision && shoulder_prepare_mesh(error,error_size)) return -1;
    if (collision || shoulder_input(v,input,reload)) {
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
        input->height,initial,error);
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
    next.aim=next.adaptive=next.tail=next.swap=next.manual=next.preview_swap=0;
#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    next.trace.weapon=0;
#endif
    next.previous_move=next.target_slot=0;
    next.walk_weight=0.0f;
    RecvxShoulderCommand ray={0};
    if (shoulder_prepare_mesh(error,error_size) ||
        shoulder_follow(&next,&ray,anchor,height,initial,error))return -1;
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
    view->shoulder_fade=shoulder_view.fade;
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
