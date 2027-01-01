/* Native services for the pinned Game Over source include. These services do
 * not own a second controller: SYS gov_* and GV_WORK remain authoritative. */
#include "versions/ps2/content/bgm_adx.h"
static RecvxGameOverDraw gvo_draw;
static unsigned gvo_failed;
static void *gvo_allocate(size_t size)
{
    void *p=bhGetFreeMemory((int)size,32);
    if(!p)recvx_title_required("gameover.GV_WORK-arena");
    return p;
}
static void monitor_gameover_reset(void)
{
    memset(&gvo_draw,0,sizeof(gvo_draw));gvo_failed=0;
    if(sys) {sys->gov_exp=NULL;sys->gov_md0=sys->gov_md1=sys->gov_md2=sys->gov_md3=0;sys->gov_ct=0;}
}
const RecvxGameOverDraw *recvx_monitor_gameover_draw(void)
{
    return sys && !(sys->ts_flg&0x4000u) && gvo_draw.generation==room_resource_generation ? &gvo_draw : NULL;
}
int recvx_monitor_retry_loading(void) {return retry_loading!=0;}
int recvx_monitor_title_handoff_ready(void)
{
    return !source && !monitor_failure && sys && !sys->ts_flg &&
        (sys->ss_flg&0x1000u) && (sys->tk_flg==0x300008u || sys->tk_flg==0x300004u);
}
static void gvo_clear_flag(uint32_t *flags,int bit) { flags[(unsigned)bit/32u]&=~(0x80000000u>>((unsigned)bit%32u)); }
static int gvo_check_flag(const uint32_t *flags,int bit) {return !!(flags[(unsigned)bit/32u]&(0x80000000u>>((unsigned)bit%32u)));}
static void gvo_timer_clear(void)
{
    /* Source display timer fields are distinct from Event_T_timer. */
    sys->evt_tmd=0;sys->evt_tim=0;
}
/* The explosion scene uses the current room. Clear real actor work before
 * reusing its slots, but keep the live effect request and texture owners. */
static int gvo_clear_effects(void)
{
    RecvxActorGraphRoomOwner *owner=room_runtime.actor_graph_owner;
    if(!owner || owner!=room_actor_graph_active || owner->room_generation!=room_resource_generation ||
       recvx_room_actor_graph_event_effect_pool(&room_runtime,&effect_instances) ||
       recvx_actor_source_effect_pool_sync(&owner->source) ||
       recvx_actor_source_effect_pool_clear(&owner->source)) {
        fprintf(stderr,"Native boundary failure: boundary=gameover.effect-clear caller=bhClearEffect "
            "room=%d/%d/%d generation=%llu frame=%d task=%d script_pc=0x%x\n",
            sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)room_resource_generation,
            sys->eor_ct,event_runtime.task,event_runtime.pc);
        gvo_failed=1;
        return 0;
    }
    monitor_clear_native_effect_work();
    return 1;
}
/* Explosion death case10: original CallPlayerActionSe routes through the live
 * game sound context (no actor source session exists in this task). */
static void gvo_action_se(unsigned number)
{
    if (recvx_game_sound_play_action(&game_sound_context,number,1u)) {
        fprintf(stderr,"Monitor boundary=gameover.explosion-sound number=%u\n",number);gvo_failed=1;
    }
}
/* Original bhSetExplosionEffect producer, through the established bind/submit
 * service (the generated weapon TU's sys/eff owners require a bound state). */
static void gvo_explosion(const float *position)
{
    if (monitor_event_explosion(NULL,0u,position)<0) {
        fprintf(stderr,"Monitor boundary=gameover.explosion-visual\n");gvo_failed=1;
    }
}
static void gvo_player_death_matrix(void)
{
    char error[192]={0};
    if (recvx_room_entity_matrix(&room_runtime.player_state,NULL,0,error,sizeof(error))) {
        fprintf(stderr,"Monitor boundary=gameover.explosion-matrix reason=%s\n",error);gvo_failed=1;
    }
}
/* Explosion death case10: original bhSetMotion(mtn_add)+bhCalcModel pair.  The
 * native body step is the same atomic clock/pose/tree publication. */
static void gvo_player_motion_step(void)
{
    char error[192]={0};
    RecvxRoomActorState staged=player_actor;
    /* bhSetMotion is called with mode 0 even if the interrupted action used a blend. */
    staged.motion_mode=0;
    if (!player_host || recvx_player_body_step(player_host,&staged,
        staged.motion_add,room_runtime.player_state.matrix,error,sizeof(error))) {
        fprintf(stderr,"Native boundary failure: boundary=gameover.explosion-motion reason=%s\n",error);
        gvo_failed=1;
        return;
    }
    staged.motion_mode=player_actor.motion_mode;
    player_actor=staged;
}
static void gvo_dead_voice(int player)
{
    char error[192]={0};
    /* adv.c::CallPlayerDeadVoice -> PlayBgmEx2(PatId[3],player+8,1,-45).
     * sdfunc's partition3 is ADV.AFS, not the room's BGM archive. */
    const unsigned voice_profile=recvx_player_appearance_profile(player_appearance,(unsigned)player);
    if(voice_profile>=4u || recvx_bgm_runtime_play(source,"ADV.AFS",voice_profile+8u,1,-45,error,sizeof(error))) {
        fprintf(stderr,"Monitor boundary=gameover.deadvoice reason=%s\n",error);gvo_failed=1;
    }
}
/* Only the original retry arrow calls this service. Keep its authored
 * blink color and selected side; font/placement belong to the native UI. */
static void gvo_font(const void *position,int code,uint32_t argb,float priority)
{
    const float *xy=(const float *)position;
    if(!position || code!=28 || priority!=-0.9f || xy[1]!=241.0f ||
       (xy[0]!=248.0f && xy[0]!=328.0f)) {gvo_failed=1;return;}
    gvo_draw.retry_cursor=1u;
    gvo_draw.retry_selected=xy[0]==248.0f ? 0u : 1u;
    RecvxMessageGlyph glyph={xy[0],xy[1],(uint16_t)code,0};
    RecvxMessageFontStyle style={1,1,1,priority,0,1};
    if(recvx_message_font_polygon_style(&glyph,&style,&gvo_draw.retry_arrow)) {gvo_failed=1;return;}
    gvo_draw.retry_arrow.argb=argb;
}
static void gvo_message(float x,float y,float priority,int table,int index,uint32_t argb,int count)
{
    /* Exact original cnt_mes caller. Do not turn its English glyphs into a
     * second message controller: source still owns count/input/continuation. */
    if(table!=2 || index!=0 || !sys->mes_tp || x!=264.0f || y!=211.0f ||
       priority!=-0.9f || count!=0) {gvo_failed=1;return;}
    gvo_draw.retry_prompt=1u;
    gvo_draw.retry_argb=argb;
}
static void gvo_material(void) { /* The presenter binds actual SYSTEM texture4 per synchronous draw. */ }
static void gvo_emit(const NJS_POINT3 *points,const void *colors,const void *uvs,int num,int count,unsigned flags)
{
    if(count!=30 || flags!=0x80000062u || num!=32 || gvo_draw.count>448u) {gvo_failed=1;return;}
    for(unsigned i=0;i<32u;++i) {
        uint16_t uv[2];uint32_t color;
        memcpy(uv,(const uint8_t *)uvs+i*4u,sizeof(uv));
        memcpy(&color,(const uint8_t *)colors+i*4u,sizeof(color));
        RecvxGameOverVertex *v=&gvo_draw.vertices[gvo_draw.count++];
        v->x=points[i].x;v->y=points[i].y;v->z=points[i].z;
        v->u=(float)uv[0]/256.0f;v->v=(float)uv[1]/256.0f;v->color=color;
    }
}
static void gvo_pop(void)
{
    if(!retry_checkpoint.valid) {gvo_failed=1;monitor_failure="bhPopGameData original freemem checkpoint required";return;}
    /* A story retry continues this run. RM5500 starts a new contestant. */
    const int practice = monitor_travel_practice;
    const int retry_triple = retry_checkpoint.triple;
    /* Durable copy before original ExitGame can retire CPU/source/GPU owners. */
    const uint64_t old_generation=room_resource_generation;
    uint8_t saved[RECVX_PS2_SAVE_PAYLOAD_SIZE];memcpy(saved,retry_checkpoint.bytes,sizeof(saved));
    const RecvxEnemyShotSource enemy_shot = retry_checkpoint.enemy_shot;
    const unsigned sound_key=retry_checkpoint.sound_key,sound_valid=retry_checkpoint.sound_valid;
    RecvxDisc *disc=source;
    RecvxMonitorModelTextures models=model_textures_publish;void *models_context=model_textures_context;
    RecvxMonitorRoomModelTextures room_models=room_model_textures_publish;void *room_context=room_model_textures_context;
    RecvxMonitorEffectFrameHost frame=effect_frame_host;void *frame_context=effect_frame_host_context;
    RecvxMonitorPalette palette=palette_publish;void *palette_ctx=palette_context;
    RecvxMonitorRoomRestore restore=room_restore_publish;void *restore_context=room_restore_context;
    RecvxMonitorDoorPresent door=door_present;void *door_context=door_present_context;
    sys->ss_flg|=0x20000u;
    bhExitGame();
    if(source || monitor_failure) {gvo_failed=1;return;} /* checked retirement refused */
    if(!recvx_monitor_attach(disc)) {gvo_failed=1;return;}
    if((models && !recvx_monitor_bind_model_textures(models,models_context)) ||
       (room_models && !recvx_monitor_bind_room_model_textures(room_models,room_context)) ||
       (frame.begin && !recvx_monitor_bind_effect_frame_host(&frame,frame_context)) ||
       (palette && !recvx_monitor_bind_palette(palette,palette_ctx)) ||
       (restore && !recvx_monitor_bind_room_restore(restore,restore_context)) ||
       (door && !recvx_monitor_bind_door_present(door,door_context)) ||
       !monitor_apply_save_span(saved,MONITOR_TITLE_RETURN_COPY_BYTES)) {gvo_failed=1;return;}
    /* Battle retries restore the selection checkpoint. SAVEFILE does not
     * carry the last contestant's costume or live eye-camera request. */
    if (sys->gm_mode == 3 && sys->stg_no == 5 && sys->rom_no == 50) {
        sys->costume = 0;
        sys->gm_flg &= ~0x10028c0u;
        /* The previous actor has retired. Like a fresh title handoff, load
         * selection and equipment with the original profile. The host keeps
         * the user's desired look for the next playable battle frame. */
        recvx_monitor_set_player_appearance(RECVX_PLAYER_APPEARANCE_ORIGINAL);
    }
    else {
        monitor_travel_practice = practice;
        crossbow_triple = retry_triple;
    }
    ++run_events.loads;
    monitor_countdown_restore_after_load(saved);
    memcpy(retry_checkpoint.bytes,saved,sizeof(saved));retry_checkpoint.valid=1u;
    retry_checkpoint.triple=crossbow_triple;
    retry_checkpoint.sound_key=sound_key;retry_checkpoint.sound_valid=sound_valid;
    retry_checkpoint.enemy_shot = enemy_shot;
    if (sound_valid) native_load_enemy_shot = enemy_shot;
    native_load_sound_key=sound_key;native_load_sound_valid=sound_valid;
    if(sys->retry_ct<99)++sys->retry_ct;
    sys->gm_flg|=2u;sys->ss_flg|=0x200u;
    sys->tk_flg=0x300020u;sys->ts_flg=0;
    sys->ss_flg&=~0x20000u;
    native_load_requested=1;native_load_applied=0;retry_loading=1;
    fprintf(stderr,"Monitor boundary=retry.restore caller=bhPopGameData from_generation=%llu room=%d/%d/%d hp=%d retries=%d retirement=accepted opening=pending\n",
        (unsigned long long)old_generation,sys->stg_no,sys->rom_no,sys->rcase,sys->ply_hp[(unsigned char)sys->ply_id],sys->retry_ct);
}
