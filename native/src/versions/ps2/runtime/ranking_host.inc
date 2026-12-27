/* PS2 story and Battle results. Included by Monitor after gameover_source.inc. The
 * source owns SYS.typ_md0 and RankingWork. Only transport, presentation
 * captures and terminal failure belong to this host. */
#include "ranking_types.inc"
static RankingWork ranking_work;
static RankingFade ranking_fade;
static RecvxRankingFrame ranking_frame;
static const unsigned short ranking_digits[10]={16,17,18,19,20,21,22,23,24,25};
static unsigned ranking_save_state,ranking_confirmed,ranking_gpu;
static const char *ranking_failure;
static uint64_t ranking_generation;
static int ranking_task;
static uint32_t ranking_pc,ranking_tick;
static ADXF ranking_file;
static unsigned char *ranking_bytes;
static size_t ranking_size;
static RecvxTextureRegistryList *ranking_list;
static unsigned ranking_collect;
static RecvxSystemMessageTables ranking_tables;

static int ranking_reject(const char *reason)
{
    if(!ranking_failure) {
        ranking_failure=reason;
        fprintf(stderr,"Monitor boundary=%s caller=bhRankingCall room=%d/%d/%d generation=%llu "
            "task=%d pc=0x%x tick=%u mode=%u texture=%d gpu=%u prefix=retained replay=refused\n",
            reason,sys?sys->stg_no:-1,sys?sys->rom_no:-1,sys?sys->rcase:-1,(unsigned long long)room_resource_generation,
            ranking_task,ranking_pc,ranking_tick,sys?(unsigned)sys->typ_md0:0u,
            ranking_work.mode_00,ranking_gpu);
    }
    monitor_failure=ranking_failure;
    return 0;
}

static int ranking_retire(void)
{
    if(ranking_file) {
        ADXF_Stop(ranking_file);
        ADXF_Close(ranking_file);
        ranking_file=NULL;
    }
    if(ranking_gpu && (!model_textures_publish ||
       model_textures_publish(model_textures_context,7,NULL,0)))
        return ranking_reject("ranking.gpu-retire");
    ranking_gpu=0;
    if(ranking_list) {
        if(!recvx_texture_registry_list_release(ranking_list))
            return ranking_reject("ranking.registry-retire");
        ranking_list=NULL;ranking_collect=1;
    }
    if(ranking_collect && !recvx_texture_registry_collect(texture_registry))
        return ranking_reject("ranking.registry-collect");
    ranking_collect=0;
    free(ranking_bytes);ranking_bytes=NULL;ranking_size=0;
    ranking_tables=(RecvxSystemMessageTables){0};
    ranking_work=(RankingWork){0};ranking_fade=(RankingFade){0};
    memset(&ranking_frame,0,sizeof(ranking_frame));
    ranking_generation=0;ranking_save_state=ranking_confirmed=0;
    ranking_pc=ranking_tick=0;ranking_task=-1;
    ranking_failure=NULL;
    return 1;
}

static int ranking_release_room(void)
{
    /* No world pass may borrow the departure view once bhRankingCall rewinds
     * the arena. Mirror the established order for room and cold retirement. */
    if(!monitor_actor_graph_reset(0))return 0;
    monitor_room_borrows_retire();
    if(!monitor_room_textures_retire())return 0;
    memset(&light_frame,0,sizeof(light_frame));
    return 1;
}

static int ranking_message_size(void)
{
    if(!message_data || !message_size || monitor_startup_size(0)!=message_size)
        return ranking_reject("ranking.sysmes-identity");
    return (int)message_size;
}
static int ranking_messages(void)
{
    /* The same session already owns SYSMES.ALD. Reuse the verified bytes,
     * keeping the original request and split on distinct source scans. */
    sys->mes_ip=message_data;
    return 1;
}
static int ranking_split(void)
{
    if(sys->mes_ip!=message_data ||
       recvx_message_system_tables(message_data,message_size,&ranking_tables))
        return ranking_reject("ranking.sysmes-table");
    sys->mes_ip=ranking_tables.names;sys->mes_sp=ranking_tables.messages;
    return 1;
}
static int ranking_system_size(void)
{
    if(!effect_initialized || !system_texture_registrations || !system_size ||
       monitor_startup_size(1)!=system_size)
        return ranking_reject("ranking.font-identity");
    return (int)system_size;
}
static int ranking_font_ready(void)
{
    /* The arena can have overwritten raw SYSTEM.AFS input. Its registered
     * texture views, not the old pointer, are still owned by this session. */
    for(unsigned i=0;i<4u;++i) {
        uint32_t width=0,height=0;
        if(!recvx_monitor_font_texture(i,NULL,0,&width,&height) || !width || !height)
            return ranking_reject("ranking.font-binding");
    }
    return 1;
}
static int ranking_request(int index)
{
    RecvxRange range,entry;
    RecvxAfs archive;
    const char *name=(sys->ss_flg&1u)?"ITEM2.AFS":"ITEM1.AFS";
    if(ranking_file || ranking_bytes || index<277 || index>281 ||
       !recvx_disc_find(source,name,&range) || !recvx_afs_open(source,range,&archive) ||
       !recvx_afs_entry(source,&archive,(unsigned)index,&entry) || !entry.size ||
       entry.size>16u*1024u*1024u || !(ranking_file=ADXF_OpenRange(entry)))
        return ranking_reject("ranking.wallpaper-entry");
    const int sectors=ADXF_GetFsizeSct(ranking_file);
    if(sectors<=0 || sectors>8192 || (size_t)sectors*2048u<entry.size)
        return ranking_reject("ranking.wallpaper-extent");
    ranking_size=(size_t)entry.size;
    const size_t capacity=(size_t)sectors*2048u;
    ranking_bytes=malloc(capacity);
    if(!ranking_bytes || ADXF_ReadNw32Host(ranking_file,sectors,ranking_bytes,capacity)!=sectors)
        return ranking_reject("ranking.wallpaper-request");
    fprintf(stderr,"Ranking resource: archive=%s entry=%d bytes=%zu generation=%llu\n",
        name,index,ranking_size,(unsigned long long)ranking_generation);
    return 1;
}
static int ranking_read_complete(void)
{
    if(!ranking_file || !ranking_bytes)return ranking_reject("ranking.wallpaper-owner");
    const int status=ADXF_GetStat(ranking_file);
    if(status==ADXF_STAT_READING)return 0;
    if(status!=ADXF_STAT_READEND)return ranking_reject("ranking.wallpaper-read");
    ADXF_Close(ranking_file);ranking_file=NULL;
    return 1;
}
static int ranking_publish(void)
{
    if(ranking_file || !ranking_bytes || ranking_list || !source_palettes.active ||
       !texture_registry || !model_textures_publish || options_gpu || options_active)
        return ranking_reject("ranking.wallpaper-publish-owner");
    RecvxEffectRuntimeManifest *manifest=calloc(1,sizeof(*manifest));
    if(!manifest)return ranking_reject("ranking.wallpaper-manifest");
    ranking_list=recvx_texture_registry_model_list_create(texture_registry,2u);
    if(!ranking_list) {free(manifest);return ranking_reject("ranking.wallpaper-registry");}
    RecvxEffectPaletteOwner palettes={&sys->ef_pbnk,source_palettes.words,
        source_palettes.known,&sys->gm_flg,ranking_list};
    const int result=recvx_effect_append_texture_stream_live(ranking_bytes,ranking_size,0,manifest,&palettes);
    const unsigned count=manifest->texture_slot_count;
    monitor_source_palette_mark(ranking_generation,manifest->palette_count);
    free(manifest);
    if(result!=RECVX_EFFECT_OK || count!=2u || recvx_texture_registry_list_count(ranking_list)!=2u)
        return ranking_reject("ranking.wallpaper-tim2");
    RecvxModelTexture textures[2]={0};
    const RecvxModelTexture *refs[2]={textures,textures+1};
    for(unsigned i=0;i<2u;++i) {
        RecvxModelTexture *t=textures+i;
        uint32_t w=0,h=0;
        if(!recvx_texture_registry_global_index(ranking_list,i,&t->info.global_index) ||
           !monitor_live_registered_texture(ranking_list,i,NULL,0,&w,&h,&t->address_mode))goto done;
        t->info.width=(uint16_t)w;t->info.height=(uint16_t)h;
        t->rgba_size=(size_t)w*h*4u;
        t->rgba=malloc(t->rgba_size);
        if(!t->rgba || !monitor_live_registered_texture(ranking_list,i,t->rgba,t->rgba_size,&w,&h,NULL))
            goto done;
    }
    if(!model_textures_publish(model_textures_context,7,refs,2))ranking_gpu=1;
done:
    free(textures[0].rgba);free(textures[1].rgba);
    return ranking_gpu?1:ranking_reject("ranking.wallpaper-decode-upload");
}

static int ranking_MapScore(void);
static unsigned ranking_save(void)
{
    unsigned char config[RECVX_PS2_CONFIG_PAYLOAD_SIZE];
    monitor_encode_system(config);
    if(title_return_owner.active || (sys->ss_flg&0x400000u) ||
       !monitor_native_system_valid(config) || recvx_save_store_write_system(config,sizeof(config)))
        return (unsigned)ranking_reject("ranking.save-system");
    run_events.finish_ticks=sys->save_time;
    ++run_events.finishes;
    /* Still require a valid CONFIGFILE write. No finish record or rewards
     * for a run in which the host issued a practice door. */
    if(merc_title_session || monitor_travel_practice) {
        fprintf(stderr,"Ranking practice: system settings saved, result excluded mode=%d\n",sys->gm_mode);
        return 1u;
    }
    fprintf(stderr,"Ranking system saved: flags=0x%08x rank=%d score=%d time=%d saves=%d retries=%d\n",
        sys->ssd_flg,ranking_work.ranking,ranking_work.allscore,sys->save_time,sys->save_ct,sys->retry_ct);
    return 1u;
}
static void ranking_bgm(int number,int rate)
{
    if(recvx_game_sound_play_bgm_ex(&game_sound_context,number,rate,-45))
        ranking_reject("ranking.bgm-play");
}
static void ranking_stop(uint16_t rate)
{
    if(recvx_game_sound_stop_bgm(&game_sound_context,rate))
        ranking_reject("ranking.bgm-stop");
}
static void ranking_wallpaper(const QUAD *quad,int texture,uint32_t color,float depth)
{
    if(ranking_frame.background.count>=2u) {ranking_reject("ranking.wallpaper-count");return;}
    ranking_frame.background.draws[ranking_frame.background.count++]=
        (RecvxOptionsDraw){*quad,depth,color,color,texture,0,1};
}
static void ranking_font(const RankingPoint *p,int code,uint32_t argb,float priority)
{
    if(ranking_failure)return;
    if(code<0 || code>65535 || ranking_frame.count>=RECVX_MESSAGE_MAX_GLYPHS) {
        ranking_reject("ranking.glyph-capacity");return;
    }
    RecvxMessageGlyph glyph={p->x,p->y,(uint16_t)code,0};
    RecvxMessageFontStyle style={1,1,1,priority,0,1};
    RecvxMessageFontPolygon *polygon=&ranking_frame.glyphs[ranking_frame.count];
    if(recvx_message_font_polygon_style(&glyph,&style,polygon)!=RECVX_MESSAGE_OK) {
        ranking_reject("ranking.glyph");return;
    }
    polygon->argb=argb;
    ranking_frame.characters[ranking_frame.count]=glyph;
    ranking_frame.origins[ranking_frame.count]=(RecvxMessageTextOrigin){0};
    ++ranking_frame.count;
    if(priority< -1.5f)ranking_frame.notice_start=ranking_frame.count;
}
static void ranking_message(float x,float y,float priority,int table,unsigned id,uint32_t argb,unsigned count)
{
    if(ranking_failure)return;
    RecvxMessageDrawList text={0};
    if(table!=1 || recvx_message_static_draw_prefix(ranking_tables.messages,ranking_tables.messages_size,
            id,x,y,0,count,2048,&text)) {ranking_reject("ranking.message");return;}
    for(unsigned i=0;i<text.count;++i) {
        const RecvxMessageGlyph *g=text.glyphs+i;
        const RankingPoint pos={g->x,g->y};
        ranking_font(&pos,g->code,argb,priority);
        if(ranking_failure)return;
        ranking_frame.origins[ranking_frame.count-1u]=text.origins[i];
    }
}
#include "ranking_source.inc"

static int monitor_begin_ranking(void)
{
    if(!monitor_source_sound_task_result(1))return 0;
    /* Room retirement invalidates event_runtime. Record the consumed
     * task yield/end cursor before either resource owner can fail. */
    ranking_task=event_runtime.task;ranking_pc=event_runtime.pc;ranking_tick=event_runtime.timer;
    if(!sys || !source || (unsigned)sys->gm_mode>3u || !room_resource_generation || !sys->mempb ||
       (sys->gm_mode==3 && (!retry_checkpoint.valid || (unsigned)sys->costume>1u ||
          (sys->costume && sys->ply_id))) ||
       ranking_failure || ranking_generation || title_return_owner.active || (sys->ss_flg&0x400000u) ||
       options_active || inventory_active || sp_active ||
       typewriter_active || door_room_load_pending || queued_weapon_handle ||
       sys->mn_md || sys->mn_setct || monitor_pending_word() || sys->save_time<0 || (unsigned)sys->save_ct>99u ||
       (unsigned)sys->retry_ct>99u || (unsigned)sys->ply_id>=4u)
        return ranking_reject("ranking.entry");
    /* DispTime indexes the decimal glyph table. A checksummed system file
     * can still have a malformed signed time. Reject it before RankingInit. */
    if(sys->gm_mode==3 && sys->best_tm[sys->costume ? 4u : (unsigned char)sys->ply_id]<0)
        return ranking_reject("ranking.best-time");
    ranking_generation=room_resource_generation;
    if(!ranking_bhRankingCall())return ranking_reject(monitor_failure?monitor_failure:"ranking.entry-fade");
    /* Capture the finish line before ranking I/O. Only ranking_save commits it. */
    run_events.goal_ticks=sys->save_time;
    ++run_events.goals;
    fprintf(stderr,"Ranking entry: room=%d/%d/%d generation=%llu next_pc=0x%x task=%d tick=%u mask=0x%08x\n",
        sys->stg_no,sys->rom_no,sys->rcase,(unsigned long long)ranking_generation,
        ranking_pc,ranking_task,ranking_tick,sys->tk_flg);
    return 1;
}
int recvx_monitor_ranking_tick(void)
{
    if(!sys || !source || !ranking_generation || ranking_generation!=room_resource_generation ||
       ranking_failure || (unsigned)sys->gm_mode>3u || sys->typ_md0>=6u || sys->typ_md0==2u ||
       ranking_work.mode_00<0 || ranking_work.mode_00>8)
        return ranking_reject("ranking.dispatch");
    if(!sys->typ_md0 && ranking_work.mode_00<=5 && GetReadFileStatus()<0)
        return ranking_reject("ranking.file-service");
    ranking_frame.background.count=0;
    ranking_frame.count=ranking_frame.notice_start=0;
    /* Retain bhDrawScreenFade through the first call in the Event scan. */
    if(ranking_work.mode_00 || sys->typ_md0)ranking_frame.fade_argb=0;
    const unsigned mouse_edge=menu_mouse.owner==MouseRank && menu_mouse.click &&
        !((sys->pad_on|sys->pad_ps)&0x1800u)?0x800u:0;
    if(menu_mouse.owner==MouseRank)menu_mouse.owner=MouseNone;
    sys->pad_ps|=mouse_edge;
    if((merc_title_session || monitor_travel_practice) && !sys->typ_md0) {
        /* RankingInit computes the normal score. Keep its record writes local
         * to this call, before RankingSave, notifications or a re-selection.
         * Do not roll back input, fade, task or other source writes. */
        const unsigned flags=sys->ssd_flg;
        int times[8];
        memcpy(times,sys->best_tm,sizeof(times));
        ranking_bhSysCallEnding();
        sys->ssd_flg=flags;
        memcpy(sys->best_tm,times,sizeof(times));
        if(sys->typ_md0==1u) {
            ranking_work.mesloop=0;
            if(sys->gm_mode==3) {
                const unsigned actor=sys->costume?4u:(uint8_t)sys->ply_id;
                ranking_work.tmbk=times[actor]?times[actor]:0x354e4;
                ranking_work.col=0;
            }
        }
    } else ranking_bhSysCallEnding();
    sys->pad_ps&=~mouse_edge;
    return !ranking_failure;
}
int recvx_monitor_ranking_frame(const RecvxRankingFrame **frame)
{
    if(!ranking_generation || ranking_generation!=room_resource_generation || ranking_failure)return 0;
    if(frame)*frame=&ranking_frame;
    return 1;
}
