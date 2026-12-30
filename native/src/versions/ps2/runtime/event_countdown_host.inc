/* Original system.c bhSetEventTimer, sync.c bhControlVSync and
 * player.c bhCheckEvtTimer fields share the persistent SYS owner.
 * The 0x60/0x61 script stopwatch remains independent. */
static int monitor_countdown_set(void *context,unsigned mode)
{
    (void)context;
    if(!sys || mode>2u)return -1;
    const unsigned bit=mode==0u?69u:mode==1u?67u:70u;
    /* Replaying the room initializer may reissue CB for this same active
     * marker. Only a cleared marker or a different event starts a new clock. */
    if(sys->countdown_reloading && sys->evt_tmd==(int32_t)mode+1 &&
       (sys->event_flags[bit/32u]&(0x80000000u>>(bit%32u)))) return 0;
    sys->countdown_reloading=0;
    sys->evt_tmd=(int32_t)mode+1;
    sys->event_flags[bit/32u]|=0x80000000u>>(bit%32u);
    sys->evt_tim=mode==0u?2700:18000;
    sys->evt_tdg=mode==0u?900:3600;
    if(mode==2u){sys->evt_fcd=900;sys->evt_fcdct=0;}
    fprintf(stderr,"Event display countdown started: mode=%u units=%d source=bhSetEventTimer owner=SYS\n",mode,sys->evt_tim);
    return 0;
}
static int monitor_countdown_check(void)
{
    const uint32_t tasks=0x4000u|0x1000u|0x200u|0x400u|0x800u|0x10000u;
    if(sys->countdown_reloading || sys->evt_tim || !(sys->sp_flg&0x200u) || !(sys->gm_flg&0x20000000u) ||
       (sys->ts_flg&0x80u) || (sys->ts_flg&tasks)!=tasks || (sys->cb_flg&1u))return 1;
    /* The expiry markers are also consulted on reload. Retire the expired
     * timers before entering either irreversible death transition. */
    const uint32_t expired=sys->event_flags[2]&0x16000000u;
    if(!expired)return 1;
    const int protected_player=recvx_actor_player_protected();
    fprintf(stderr,"Native boundary context: boundary=countdown.expire caller=bhCheckEvtTimer "
        "room=%d/%d/%d generation=%llu frame=%d tick=%u task=%d script_pc=0x%x "
        "mode=%d flags=0x%x weapon=%u protected=%d\n",
        sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)room_resource_generation,
        sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        sys->evt_tmd,expired,(unsigned)player_action_work.weapon_type,protected_player);
    if(protected_player) {
        sys->event_flags[2]&=~0x16000000u; /* ev67, ev69, ev70 */
        sys->evt_tmd=0;
        return 1;
    }
    if(sys->event_flags[2]&0x04000000u) { /* ev69: laboratory gas. */
        if(sys->state_flags&0x200u){sys->state_flags|=0x400000u;sys->cb_flg|=0x2000u;sys->cb_flg&=~0x1000u;}
        RecvxEffectSpawn spawn={0};spawn.flags=1;spawn.id=26;
        spawn.scale[0]=spawn.scale[1]=spawn.scale[2]=1;
        const int gas_slot=recvx_effect_set_table(&effect_instances,&spawn);
        fprintf(stderr,"Native boundary context: boundary=countdown.gas caller=bhCheckEvtTimer "
            "room=%d/%d/%d generation=%llu frame=%d id=26 result=%d\n",
            sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)room_resource_generation,
            sys->eor_ct,gas_slot);
        if(gas_slot==-2) {
            monitor_failure="countdown gas effect26 shared-pool owner required";return 0;
        }
        player_hp=-1;
        sys->event_flags[2]&=~0x04000000u;
    }
    const uint32_t bits[2]={0x10000000u,0x02000000u}; /* ev67/70 */
    for(unsigned i=0;i<2u;++i)if(sys->event_flags[2]&bits[i]) {
        if(i && recvx_voice_runtime_system(11u)) {
            monitor_failure="countdown terminal system voice required";return 0;
        }
        sys->sp_flg=0x20u;sys->state_flags&=~0x200u;sys->gm_flg|=0x400u;
        sys->ts_flg=(sys->ts_flg&~0x4000u)|0x100u;
        player_action_work.flags|=0x10002u;sys->player_flags=player_action_work.flags;
        sys->gov_md0=sys->gov_md1=sys->gov_md2=sys->gov_md3=0;
        sys->event_flags[2]&=~bits[i];
    }
    return 1;
}
/* bhSysCallScreenSaver owns announcements; render queries are read-only. */
int recvx_monitor_countdown_control(void)
{
    if(!sys)return 0;
    if(sys->countdown_reloading || !sys->evt_tim || !(sys->sp_flg&0x200u) || !(sys->ss_flg&0x40u))return 1;
    if(sys->evt_tmd==3 && sys->evt_fcd>=sys->evt_tim) {
        sys->evt_fcd=sys->evt_fcdct==0?600:sys->evt_fcd-60;
        if(!(sys->ts_flg&0x80u) && !(sys->cb_flg&1u) &&
           recvx_voice_runtime_system((unsigned)sys->evt_fcdct)) {
            monitor_failure="countdown announcement system voice required";return 0;
        }
        ++sys->evt_fcdct;
    }
    return 1;
}
/* A Native snapshot resumes even at zero (pending expiry). Older saves
 * carry just the event marker and retain the full-duration fallback. */
static void monitor_countdown_restore_after_load(const unsigned char *payload)
{
    const unsigned word = monitor_u32(payload + 0x10);
    sys->countdown_reloading=0;
    sys->evt_tmd=sys->evt_tim=sys->evt_tdg=sys->evt_fcd=sys->evt_fcdct=0;
    if (sys->gm_mode == 3) return;
    if ((word >> 24) == (RECVX_TIMER_TAG >> 24)) {
        sys->countdown_reloading=1;
        sys->evt_tmd=(int)((word>>22)&3u);
        sys->evt_tim=(int)((word>>4)&0x3fffu)*2;
        sys->evt_tdg=sys->evt_tmd==1?900:3600;
        if(sys->evt_tmd==3) {
            sys->evt_fcdct=(int)((word>>18)&15u);
            sys->evt_fcd=sys->evt_fcdct?660-60*sys->evt_fcdct:900;
        }
        fprintf(stderr,"Event countdown resumed: timer=%d units=%d spoken=%d source=native-save\n",
            sys->evt_tmd,sys->evt_tim,sys->evt_fcdct);
        return;
    }
    static const unsigned char bits[3]={69u,67u,70u},modes[3]={0u,1u,2u};
    for(unsigned i=0;i<3u;++i) {
        const unsigned bit=bits[i];
        if(!(sys->event_flags[bit/32u]&(0x80000000u>>(bit%32u))))continue;
        const unsigned mode=modes[i];
        sys->evt_tmd=(int32_t)mode+1;
        sys->evt_tim=mode==0u?2700:18000;
        sys->evt_tdg=mode==0u?900:3600;
        if(mode==2u){sys->evt_fcd=900;sys->evt_fcdct=0;}
        fprintf(stderr,"Event display countdown restored after load: mode=%u units=%d source=saved-ev-marker owner=SYS\n",mode,sys->evt_tim);
        return;
    }
}
int recvx_monitor_countdown_draw(RecvxMessageDrawList *draw)
{
    if(!sys || !draw)return 0;
    draw->count=0;
    const int battle=sys->gm_mode==3;
    if(!(sys->sp_flg&0x200u))return 1;
    if(battle) {
        if((sys->ts_flg&0x80u) || !(sys->gm_flg&0x80000000u))return 1;
    } else if(!sys->evt_tim || !(sys->ss_flg&0x40u))return 1;
    if(sys->edit_flags[349u/32u]&(0x80000000u>>(349u%32u)))return 1;
    const int t=battle?sys->save_time:sys->evt_tim;
    if(t<0)return 0;
    const int clamp=sys->gm_mode==3 && t>=216000;
    const int minutes=clamp?59:(t/3600)%60,seconds=clamp?59:(t/60)%60,
        hundredths=clamp?99:((t%60)*10)/6;
    const uint16_t codes[8]={(uint16_t)(16+minutes/10),(uint16_t)(16+minutes%10),7,
        (uint16_t)(16+seconds/10),(uint16_t)(16+seconds%10),2,
        (uint16_t)(16+hundredths/10),(uint16_t)(16+hundredths%10)};
    float x=222;const uint16_t color=!battle && t<sys->evt_tdg?2u:3u;
    for(unsigned i=0;i<8u;++i) {
        if(i || minutes/10) {
            draw->glyphs[draw->count]=(RecvxMessageGlyph){x,76,codes[i],color};
            draw->styles[draw->count]=(RecvxMessageFontStyle){1,1,1,-0.9f,0,1};
            memset(&draw->origins[draw->count],0,sizeof(draw->origins[draw->count]));
            ++draw->count;
        }
        x+=(i==2u || i==5u)?recvx_message_font_size(codes[i]):20.0f;
    }
    return 1;
}
