/* Native effects for the pinned sp_evt scanner family. No PS2 struct overlay. */
typedef struct SpQuad {float x1,y1,x2,y2,u1,v1,u2,v2;} SpQuad;
typedef struct SpLine {float px,py,pz,vx,vy,vz;} SpLine;
typedef struct SpPoint {float x,y;} SpPoint;
typedef union SpColor {uint32_t color;} SpColor;
typedef struct SpPointColors {SpPoint *p;SpColor *col;void *tex;int num;} SpPointColors;
typedef struct SpTextureList {void *textures;int nbTexture;} SpTextureList;
typedef struct SpDate {int hour,minute,second;} SpDate;
#include "sp_evt_types.inc"
/* Original COM_EVT_WORK size0x5d88, native pointers expand the tail. Never saved. */
_Static_assert(sizeof(((SpWork*)0)->txt)==0x4fcu,"Original computer text extent");
_Static_assert(sizeof(SpQuad)==32u && sizeof(SpLine)==24u,"Pointer-free source geometry");
_Static_assert(sizeof(SpWork) <= INT_MAX,"Computer work allocation fits source int API");
static uint64_t sp_work_generation; /* Derived room lifetime receipt; SYS owns work. */
static RecvxComputerFrame sp_frame;
static RecvxModelTexture sp_textures[3];
static RecvxTextureRegistryList *sp_registrations;
static unsigned sp_registry_collect_pending;
static RecvxTextureRegistrySave *sp_room_save;
static RecvxInventoryPalettes sp_palettes;
static unsigned sp_active,sp_ready,sp_gpu,sp_texture,sp_blend;
static uint32_t sp_color;
static const char *sp_failure;
static unsigned char *sp_saved_memory;
static uint64_t sp_generation;

/* Ordered physical presses only. The original controller still owns the
 * cursor, string, width, masking, sounds, validation and script branches. */
static unsigned char sp_keys[32];
static unsigned sp_key_count;
void recvx_monitor_terminal_clear(void) {sp_key_count=0;}
int recvx_monitor_terminal_open(void) {
    if(!sys || !sp_ready || !sp_active || sp_failure || !sys->com_exp ||
       sp_generation!=room_resource_generation || sp_work_generation!=sp_generation ||
       !event_runtime.special_event_pending || !(sys->cb_flg&0x400000u) ||
       sys->com_md0!=1u || sys->com_md1!=10u || (sys->com_flg&0x11u)!=0x11u)return 0;
    const SpWork *ce=sys->com_exp;
    return (ce->txflg&8u)!=0;
}
void recvx_monitor_terminal_key(unsigned key) {
    if(!recvx_monitor_terminal_open() || sp_key_count>=sizeof(sp_keys))return;
    unsigned cell;
    if(key>='0' && key<='9')cell=(key-'0'+9u)%10u;
    else if(key>='A' && key<='Z')cell=key-'A'+11u+(key>'H'?1u:0u)+(key>'Q'?1u:0u);
    else if(key=='\b')cell=19u;
    else if(key=='\r')cell=29u;
    else if(key==27u)cell=10u;
    else return;
    sp_keys[sp_key_count++]=(unsigned char)cell;
}

/* SYSTEM2 is submitted by mode7 and serviced only by the shared file tick. */
static ADXF sp_read_handle;
static unsigned char *sp_read_data;
static unsigned sp_read_size,sp_read_attempted,sp_read_complete;
static size_t sp_read_capacity;
static uint64_t sp_read_generation;
static RecvxRange sp_read_range;
static char sp_read_hash[65];

static void sp_read_retire(void) {
    if(sp_read_handle) {ADXF_Stop(sp_read_handle);ADXF_Close(sp_read_handle);}
    sp_read_handle=NULL;free(sp_read_data);sp_read_data=NULL;
    sp_read_size=sp_read_attempted=sp_read_complete=0;sp_read_capacity=0;
    sp_read_generation=0;sp_read_range=(RecvxRange){0};sp_read_hash[0]=0;
}

static void sp_required(const char *reason) {if(!sp_failure)sp_failure=reason;}
/* Request, Monitor mode7 and task17 retain one failed source/resource prefix. */
static int sp_refuse(const char *reason, const char *caller) {
    const int first=sp_failure==NULL;
    sp_required(reason);monitor_failure=sp_failure;
    if(first)fprintf(stderr,"Native boundary failure: boundary=computer.lifecycle caller=%s "
        "room=%d/%d generation=%llu work_generation=%llu computer_generation=%llu "
        "number=%u mode=%u/%u monitor=0x%08x pending=0x%08x count=%d "
        "active=%u ready=%u gpu=%u partial_writes=retained replay=refused reason=%s\n",
        caller,sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,
        (unsigned long long)sp_work_generation,(unsigned long long)sp_generation,
        sys->com_num,sys->com_md0,sys->com_md1,sys->mn_md,monitor_pending_word(),
        sys->mn_setct,sp_active,sp_ready,sp_gpu,sp_failure);
    return 0;
}
static float sp_sin(int angle) {return sinf((float)angle*(6.2831853071795864769f/65536.0f));}
static int sp_rand(void) {
    sys->random_state=sys->random_state*1103515245u+12345u;
    return (int)(sys->random_state&0x7fffffffu);
}
static void sp_sound(int bank,uint32_t number) {
    CallSystemSe(bank,(int)number);
    if(!recvx_system_sound_healthy())sp_required("sp_evt system sound delivery required");
}
static int sp_rtc_init(void) {return time(NULL)==(time_t)-1 ? -1 : 0;}
static void sp_rtc_date(SpDate *date) {
    time_t now=time(NULL);struct tm local;
    if(localtime_s(&local,&now)) {sp_required("sp_evt local RTC read failed");return;}
    date->hour=local.tm_hour;date->minute=local.tm_min;date->second=local.tm_sec;
}
static int sp_push_palette(void) {
    if(!source_palettes.active || sp_palettes.active) {
        sp_required("sp_evt palette backup owner required");return 0;
    }
    sp_palettes=source_palettes;sp_palettes.active=0;
    memcpy(sp_palettes.words+3072,sp_palettes.words,1024u*sizeof(uint32_t));
    memcpy(sp_palettes.known+3072,sp_palettes.known,1024u);
    sp_palettes.active=1;
    /* palbuf is shared: this copy is the immutable backup receipt only. */
    source_palettes=sp_palettes;return 1;
}
static int sp_registry_retire(void) {
    if(sp_registrations) {
        if(!recvx_texture_registry_list_release(sp_registrations)) {
            sp_required("sp_evt source texture release prefix retained");
            monitor_failure=sp_failure;return 0;
        }
        sp_registrations=NULL;
    }
    if(sp_registry_collect_pending) {
        if(!recvx_texture_registry_collect(texture_registry)) {
            sp_required("sp_evt shared texture collection required");
            monitor_failure=sp_failure;return 0;
        }
        sp_registry_collect_pending=0;
    }
    return 1;
}
static int sp_destroy(int retire_work, int reset_flags) {
    recvx_monitor_terminal_clear();
    if(sp_gpu && (!model_textures_publish ||
       model_textures_publish(model_textures_context,6,NULL,0))) {
        monitor_failure="sp_evt texture retirement failed";
        fprintf(stderr,"Native boundary failure: boundary=computer.texture-retirement caller=Monitor-room/session "
            "generation=%llu room_generation=%llu cpu=retained gpu=retained\n",
            (unsigned long long)sp_generation,(unsigned long long)room_resource_generation);
        return 0;
    }
    sp_gpu=0;
    if(!sp_registry_retire())return 0;
    /* Revoke the transport before freeing its host destination; GPU refusal
     * above retains both the source prefix and outstanding read owner. */
    sp_room_save=NULL;
    sp_read_retire();
    for(unsigned i=0;i<3u;++i){free(sp_textures[i].rgba);sp_textures[i]=(RecvxModelTexture){0};}
    sp_gpu=sp_active=sp_ready=0;sp_saved_memory=NULL;
    memset(&sp_frame,0,sizeof(sp_frame));
    memset(&sp_palettes,0,sizeof(sp_palettes));
    if(retire_work) {
        /* Revoke native arena borrows after checked GPU retirement. Room
         * replacement writes com_flg later at its original source point;
         * cold attach/detach also clear the flag here. */
        if(reset_flags)sys->com_flg=0;
        sys->com_exp=NULL;
        sp_work_generation=0;
        sp_failure=NULL;
    }
    return 1;
}
static int sp_room_retirement_ready(void) {
    if(sp_active) {
        monitor_failure="sp_evt active room replacement requires modal exit";
        return 0;
    }
    return 1;
}
static int sp_room_retire(void) {
    if(!sp_room_retirement_ready())return 0;
    return sp_destroy(1,0);
}
static int sp_read_submit(void) {
    RecvxRange archive_range,entry;RecvxAfs archive;
    if(sp_read_attempted || sp_read_handle || sp_read_data)
        return sp_refuse("sp_evt SYSTEM2 read prefix cannot be replayed","bhSysCallMonitor.mode7.read-submit");
    if(!source || !recvx_disc_find(source,"SYSTEM.AFS",&archive_range) ||
       !recvx_afs_open(source,archive_range,&archive) ||
       !recvx_afs_entry(source,&archive,2,&entry) || !entry.size ||
       entry.size>16u*1024u*1024u)
        return sp_refuse("sp_evt SYSTEM2 resource identity required","bhSysCallMonitor.mode7.read-submit");
    sp_read_attempted=1;sp_read_generation=room_resource_generation;
    sp_read_range=entry;sp_read_size=(unsigned)entry.size;
    sp_read_handle=ADXF_OpenRange(entry);
    if(!sp_read_handle)
        return sp_refuse("sp_evt SYSTEM2 ADXF open required","bhSysCallMonitor.mode7.read-submit");
    const int sectors=ADXF_GetFsizeSct(sp_read_handle);
    sp_read_capacity=sectors>0 ? (size_t)sectors*2048u : 0;
    if(!sp_read_capacity || sp_read_capacity>16u*1024u*1024u ||
       sp_read_capacity<sp_read_size)
        return sp_refuse("sp_evt SYSTEM2 sector span malformed","bhSysCallMonitor.mode7.read-submit");
    /* Host heap storage does not advance the source room arena. ADXF checks
     * this capacity on submission and on every shared service pass. */
    sp_read_data=malloc(sp_read_capacity);
    if(!sp_read_data || ADXF_ReadNw32Host(sp_read_handle,sectors,sp_read_data,sp_read_capacity)!=sectors)
        return sp_refuse("sp_evt SYSTEM2 ADXF submit required","bhSysCallMonitor.mode7.read-submit");
    return 1;
}
static int sp_read_status(void) {
    if(!sp_read_attempted || sp_read_generation!=room_resource_generation ||
       !sp_read_data || !sp_read_size || sp_read_capacity<sp_read_size) {
        sp_refuse("sp_evt SYSTEM2 read owner required","bhSysCallMonitor.mode7.read-status");return -1;
    }
    if(sp_read_complete)return 0;
    if(!sp_read_handle) {
        sp_refuse("sp_evt SYSTEM2 read handle required","bhSysCallMonitor.mode7.read-status");return -1;
    }
    const int status=ADXF_GetStat(sp_read_handle);
    if(status==ADXF_STAT_READING)return 1;
    if(status!=ADXF_STAT_READEND || !recvx_sha256_bytes(sp_read_data,sp_read_size,sp_read_hash)) {
        sp_refuse("sp_evt SYSTEM2 ADXF completion required","bhSysCallMonitor.mode7.read-status");return -1;
    }
    ADXF_Close(sp_read_handle);sp_read_handle=NULL;sp_read_complete=1;
    fprintf(stderr,"Computer file accepted: boundary=computer.read caller=bhSysCallMonitor.mode7 "
        "entry=2 room=%d/%d generation=%llu offset=%llu logical=%u capacity=%zu sha256=%s\n",
        sys->stg_no,sys->rom_no,(unsigned long long)sp_read_generation,
        (unsigned long long)sp_read_range.offset,sp_read_size,sp_read_capacity,sp_read_hash);
    return 0;
}
static int sp_read_texture_stream(unsigned char **out_data,unsigned *out_size) {
    if(!sp_read_complete || sp_read_handle || !sp_read_data ||
       sp_read_generation!=room_resource_generation || !sp_read_size)return 0;
    *out_data=sp_read_data;*out_size=sp_read_size;return 1;
}
static int sp_load_textures(void) {
    unsigned char *bytes=NULL;unsigned size=0;int ok=0;
    RecvxEffectRuntimeManifest *manifest=calloc(1,sizeof(*manifest));
    if(!manifest || !sp_read_texture_stream(&bytes,&size) || !texture_registry ||
       !source_palettes.active || !sp_palettes.active || sp_registrations ||
       sp_registry_collect_pending)goto done;
    sp_registrations=recvx_texture_registry_model_list_create(texture_registry,3u);
    if(!sp_registrations)goto done;
    sp_registry_collect_pending=1;
    RecvxEffectPaletteOwner live={&sys->ef_pbnk,source_palettes.words,
        source_palettes.known,&sys->gm_flg,sp_registrations};
    const int result=recvx_effect_append_texture_stream_live(bytes,size,0,manifest,&live);
    monitor_source_palette_mark(room_resource_generation,manifest->palette_count);
    if(result || manifest->texture_slot_count!=3u ||
       recvx_texture_registry_list_count(sp_registrations)!=3u)goto done;
    for(unsigned i=0;i<3u;++i) {
        uint32_t width=0,height=0;
        if(!monitor_live_registered_texture(sp_registrations,i,NULL,0,&width,&height,NULL))goto done;
        const uint64_t count=(uint64_t)width*height*4u;
        if(!count || count>16u*1024u*1024u)goto done;
        sp_textures[i].info.width=(uint16_t)width;sp_textures[i].info.height=(uint16_t)height;
        sp_textures[i].rgba_size=(size_t)count;sp_textures[i].rgba=malloc((size_t)count);
        if(!sp_textures[i].rgba || !monitor_live_registered_texture(sp_registrations,i,
            sp_textures[i].rgba,sp_textures[i].rgba_size,&width,&height,&sp_textures[i].address_mode))goto done;
    }
    const RecvxModelTexture *refs[3]={sp_textures,sp_textures+1,sp_textures+2};
    if(!model_textures_publish || model_textures_publish(model_textures_context,6,refs,3))goto done;
    sp_gpu=1;
    if(recvx_monitor_publish_palette())goto done;
    ok=1;
done:
    /* bytes remains borrowed from the mode7 owner until checked modal retirement. */
    free(manifest);
    fprintf(stderr,"Computer texture load: boundary=computer.texture-load caller=bhInitSpEvtComputer "
        "number=%u room=%d/%d generation=%llu entry=2 bytes=%u owner=mode7-adxf "
        "read_buffer_retained=true ok=%d gpu=%u\n",sys->com_num,sys->stg_no,sys->rom_no,
        (unsigned long long)sp_generation,size,ok,sp_gpu);
    if(!ok)sp_required("sp_evt SYSTEM2 texture/palette read/decode/publication required");
    return ok;
}
static void sp_bind_texture(void) {if(!sp_gpu)sp_required("sp_evt texture owner missing");}
static void sp_clip(int mode,const SpPoint *points) {
    if(!((mode==0 && points[0].x==0 && points[0].y==0 && points[1].x==20 && points[1].y==15) ||
         (mode==2 && points[0].x==14 && points[0].y==8 && points[1].x==18 && points[1].y==12)))
        sp_required("sp_evt character clipping service required");
}
static void sp_quad_start(int blend) {sp_blend=(unsigned)blend;}
static void sp_quad_end(void) { }
static void sp_quad_texture(int texture,uint32_t color) {sp_texture=(unsigned)texture;sp_color=color;}
static void sp_capture(const SpQuad *quad,float priority,int texture,uint32_t color,unsigned blend) {
    if(sp_frame.count>=RECVX_COMPUTER_MAX_DRAWS || !isfinite(priority) ||
       !isfinite(quad->x1) || !isfinite(quad->y1) || !isfinite(quad->x2) || !isfinite(quad->y2) ||
       texture>2 || texture< -1 || blend>1u) {
        sp_required("sp_evt draw capacity/geometry malformed");return;
    }
    RecvxComputerDraw *draw=&sp_frame.draws[sp_frame.count++];
    *draw=(RecvxComputerDraw){quad->x1,quad->y1,quad->x2,quad->y2,
        quad->u1,quad->v1,quad->u2,quad->v2,priority,color,texture,blend};
}
static void sp_quad(SpQuad *quad,float priority) {sp_capture(quad,priority,(int)sp_texture,sp_color,sp_blend);}
static void sp_polygon(SpPointColors *poly,int count,float priority,unsigned flags) {
    if(count!=4 || poly->num!=1 || poly->tex || (flags!=0x40u && flags!=0x60u)) {
        sp_required("sp_evt polygon contract required");return;
    }
    for(unsigned i=1;i<4u;++i)if(poly->col[i].color!=poly->col[0].color) {
        sp_required("sp_evt gradient polygon required");return;
    }
    SpQuad quad={poly->p[0].x,poly->p[0].y,poly->p[2].x,poly->p[2].y,0,0,0,0};
    /* njDrawPolygon2D clamps pri to-1; textured quads use-1/z. */
    sp_capture(&quad,priority> -1.0f ? 1.0f : -1.0f/priority,-1,poly->col[0].color,1);
}
static void sp_message(float x,float y,int message) {
    /* The original call uses mes_typ=0 (rom->mesp), not mes_typ=1
     * (SYSMES). The same small index otherwise names an item description. */
    if(message<0 || recvx_message_room_static_draw(&room_view,(unsigned)message,
        x,y,0,2048,&sp_frame.message)) {
        fprintf(stderr,"Native boundary failure: boundary=computer.caption caller=bhDispMessage "
            "number=%u room=%d/%d frame=%d generation=%llu table=room archive=%u index=%d\n",
            sys->com_num,sys->stg_no,sys->rom_no,sys->eor_ct,
            (unsigned long long)sp_generation,room_view.text_archive_entry,message);
        sp_required("sp_evt room message draw required");
        return;
    }
    RecvxMessageRuntime selected={0};uint32_t flags=0,callback=0;
    if(recvx_message_set_room(&room_view,(unsigned)message,&selected,&flags,&callback,NULL,0)) {
        sp_required("sp_evt caption source identity required");return;
    }
    sp_frame.caption=(RecvxMessageTextOrigin){0};
    sp_frame.caption.bytes=room_view.data+selected.offset;
    sp_frame.caption.size=selected.end-selected.offset;
    sp_frame.caption.archive_entry=room_view.text_archive_entry;
    sp_frame.caption.index=(unsigned)message;
    sp_frame.caption_x=x;sp_frame.caption_y=y;
}
/* Source exit services retain each accepted device/registry prefix. */
static int sp_exit_release(SpTextureList *list) {
    SpWork *work=sys->com_exp;
    if(!work || list!=&work->com_tlist || list->nbTexture!=3 || !sp_registrations) {
        sp_required("sp_evt source computer TEXLIST owner required");return 0;
    }
    if(!model_textures_publish || model_textures_publish(model_textures_context,6,NULL,0)) {
        sp_required("sp_evt texture retirement failed");return 0;
    }
    sp_gpu=0;
    if(!recvx_texture_registry_list_release(sp_registrations)) {
        sp_required("sp_evt source texture release prefix retained");return 0;
    }
    sp_registrations=NULL;return 1;
}
static int sp_exit_collect(void) {
    if(!sp_registry_collect_pending || !recvx_texture_registry_collect(texture_registry)) {
        sp_required("sp_evt source texture collection required");return 0;
    }
    sp_registry_collect_pending=0;return 1;
}
static int sp_exit_restore_room(void) {
    if(!recvx_texture_registry_restore(sp_room_save)) {
        sp_required("sp_evt room source texture restore prefix retained");return 0;
    }
    const RecvxModelTexture *refs[RECVX_ROOM_GPU_TEXTURE_CAPACITY];
    for(unsigned i=0;i<inventory_room_count;++i)refs[i]=&inventory_room_backup[i];
    if(!model_textures_publish ||
       model_textures_publish(model_textures_context,3,refs,inventory_room_count)) {
        sp_required("sp_evt room texture device restore required");return 0;
    }
    room_main_gpu_count=room_main_texture_count;return 1;
}
static int sp_exit_palette_copy(void) {
    if(!source_palettes.active || !sp_palettes.active) {
        sp_required("sp_evt source palette backup owner required");return 0;
    }
    memcpy(source_palettes.words,source_palettes.words+3072,1024u*sizeof(uint32_t));
    memcpy(source_palettes.known,source_palettes.known+3072,1024u);
    /* Source gm_flg4 below requests the existing EOR palette consumer. */
    monitor_source_palette_mark(room_resource_generation,1u);return 1;
}
/* Live player service runs after the generated SYS/fade/arena prefix. */
static void sp_exit_stand(void) {
    char error[192];
    if(monitor_player_event_stand_live(error,sizeof(error)))
        sp_required("sp_evt original player stand restoration required");
}
/* Original bhDrawSpEvtComCharacter scalar prefix and checked native Easy draw
 * capture. No motion/controller tick: the source only assigns mtn_no/frm_no. */
static void sp_character(void) {
    SpWork *ce=sys->com_exp;
    RecvxComputerCharacter *out=&sp_frame.character;
    out->active=0;
    RecvxActorGraphRoomOwner *owner=room_runtime.actor_graph_owner;
    if(!ce || !owner || ce->chr_no<0 || (unsigned)ce->chr_no>=room_runtime.enemy_count ||
       recvx_room_actor_graph_validate(&room_runtime,owner,NULL,0)) {
        sp_required("sp_evt character room owner required");return;
    }
    const unsigned record=(unsigned)ce->chr_no,slot=room_runtime.enemy_pool_slot[record];
    if(slot>=room_runtime.enemy_pool_count || !room_runtime.actor_source_valid[record] ||
       !recvx_room_actor_graph_link_parent_valid(&room_runtime,room_runtime.actor_source_identity[record],slot)) {
        sp_required("sp_evt character allocation required");return;
    }
    BH_PWORK *pp=&owner->source.actors[slot];
    pp->mtn_no=(unsigned short)ce->mtn_no;pp->frm_no=ce->frm_no;
    pp->ax=pp->ay=pp->az=0;pp->px=pp->py=pp->pz=0;
    const unsigned ordinal=pp->mdl_no,count=pp->mlwP?pp->mlwP->obj_num:0;
    if(ordinal>=room_runtime.enemy_models[record].model_count || count<2u || count>256u ||
       pp->mlwP->objP!=owner->model_nodes[slot][ordinal] ||
       count!=owner->model_node_counts[slot][ordinal] || !owner->model_poses[slot][ordinal]) {
        sp_required("sp_evt character model descriptor required");return;
    }
    NJS_CNK_OBJECT *nodes=pp->mlwP->objP;
    nodes[1].ang[0]=nodes[1].ang[1]=nodes[1].ang[2]=0;
    out->resource=room_view;
    const RecvxRoomEnemyModel *model=&room_runtime.enemy_models[record].models[ordinal];
    if(recvx_effect_parse_mld(room_view.data+model->offset,model->size,&out->resource.model) ||
       recvx_room_actor_graph_model_resource(&room_runtime,slot,ordinal,&out->resource)) {
        sp_required("sp_evt character model resource required");return;
    }
    for(unsigned n=0;n<count;++n) {
        out->pose[n]=owner->model_poses[slot][ordinal][n];
        memcpy(out->pose[n].position,nodes[n].pos,12);
        memcpy(out->pose[n].angles,nodes[n].ang,12);
        out->work[n]=(RecvxRoomObjectWork){0};
    }
    char error[160];
    if(recvx_room_calc_tree(out->pose,count,out->work,NULL,error,sizeof(error))) {
        sp_required("sp_evt character Easy tree required");return;
    }
    out->record=record;out->ordinal=ordinal;out->count=count;out->generation=room_resource_generation;
    out->position[0]=ce->cox;out->position[1]=ce->coy;out->position[2]=ce->coz;
    out->angles[0]=ce->cax;out->angles[1]=ce->cay;out->angles[2]=ce->caz;
    ce->cax=(short)(ce->cax+ce->caxn);ce->cay=(short)(ce->cay+ce->cayn);ce->caz=(short)(ce->caz+ce->cazn);
    room_runtime.actor_state[slot].motion_number=pp->mtn_no;room_runtime.actor_state[slot].frame=pp->frm_no;
    memset(room_runtime.enemy_state[slot].position,0,12);memset(room_runtime.enemy_state[slot].angles,0,12);
    memset(owner->model_poses[slot][ordinal][1].angles,0,12);memset(model->pose[1].angles,0,12);
    out->active=1;
}
static int sp_exit(void);
static void sp_dispatch_exit() { (void)sp_exit(); }
static int subtask_typewriter_begin(void);
static int subtask_computer_admit(void);
static int subtask_computer_keep(void);
static int subtask_computer_publish(void);
static int subtask_stop_enemies(void);
static int subtask_options_begin(void);
#include "sp_evt.inc"

static int subtask_computer_admit(void) {
    if(sp_failure) {monitor_failure=sp_failure;return 0;}
    if(sp_active) {monitor_failure="computer request already active";return 0;}
    /* Slot 0 is the test script. Slot 1 uses the original self-destruct
     * keyboard, retry labels and event flag in comevt_script_no1. */
    if(!event_runtime.special_event_pending || event_runtime.special_event_number<1u ||
        event_runtime.special_event_number>7u || inventory_active || inventory_palettes.active) {
        fprintf(stderr,"Native boundary failure: boundary=computer.request caller=bhCheckSubTask "
            "number=%u pending=%u room=%d/%d frame=%d script_pc=0x%x generation=%llu "
            "inventory_active=%u palette_active=%u\n",(unsigned)event_runtime.special_event_number,
            (unsigned)event_runtime.special_event_pending,sys->stg_no,sys->rom_no,sys->eor_ct,
            event_runtime.pc,(unsigned long long)room_resource_generation,inventory_active,inventory_palettes.active);
        monitor_failure="sp_evt requested computer family/owner required";return 0;
    }
    if((sys->com_flg&1u) && (!sys->com_exp ||
       sp_work_generation!=room_resource_generation)) {
        monitor_failure="sp_evt kept workspace generation required";return 0;
    }
    sys->com_num=event_runtime.special_event_number;
    return 1;
}
static int subtask_computer_keep(void) {
    sp_bhKeepSpEvtComputer();
    if(!sys->com_exp || !(sys->com_flg&1u))
        return sp_refuse("sp_evt source workspace reservation required","bhCheckSubTask.computer");
    sp_work_generation=room_resource_generation;return 1;
}
static int subtask_computer_publish(void) {
    if(!monitor_queue_publish(7u,"bhCheckSubTask.computer"))
        return sp_refuse(monitor_failure,"bhCheckSubTask.computer.queue");
    sp_active=1;sp_generation=room_resource_generation;return 1;
}
/* Reached mode7 services; the generated source switch owns every phase write. */
static int sp_monitor_healthy(void) {
    if(sp_failure) {monitor_failure=sp_failure;return 0;}
    return 1;
}
static int sp_monitor_file_status(void) {
    const int file_status=GetReadFileStatus();
    if(file_status!=0 && file_status!=1) {
        sp_refuse("sp_evt shared file status required","bhSysCallMonitor.mode7.file-status");return 1;
    }
    if(sp_read_attempted) {
        const int read_status=sp_read_status();
        if(read_status<0)return 1;
        if(read_status)return 1;
    }
    return file_status;
}
static int sp_monitor_backup(void) {
    /* The source has no independent bank producer. Reuse the established
     * slot2 replacement before entering its texture-save prefix. */
    if(monitor_backup_inventory_room())
        return sp_refuse("sp_evt room texture backup required","bhSysCallMonitor.mode7.backup");
    sp_saved_memory=inventory_saved_memory;
    if(!room_model_lists || !room_model_lists[0].registrations || sp_room_save)
        return sp_refuse("sp_evt room registry save owner required","bhSysCallMonitor.mode7.save");
    sp_room_save=recvx_texture_registry_save(room_model_lists[0].registrations);
    if(!recvx_texture_registry_save_ready(sp_room_save))
        return sp_refuse("sp_evt room source surface backup required","bhSysCallMonitor.mode7.save");
    if(!recvx_texture_registry_collect(texture_registry))
        return sp_refuse("sp_evt source collection before read required","bhSysCallMonitor.mode7.save");
    return 1;
}
static size_t sp_monitor_package_size(void) {
    const int status=GetReadFileStatus();
    if(status==1)return 0;
    if(status!=0) {
        sp_refuse("sp_evt shared file status required","bhSysCallMonitor.mode7.read-submit");return 0;
    }
    RecvxRange archive_range,entry;RecvxAfs archive;
    if(!source || !recvx_disc_find(source,"SYSTEM.AFS",&archive_range) ||
       !recvx_afs_open(source,archive_range,&archive) ||
       !recvx_afs_entry(source,&archive,2,&entry) || !entry.size || entry.size>16u*1024u*1024u) {
        sp_refuse("sp_evt SYSTEM2 resource identity required","bhSysCallMonitor.mode7.read-size");return 0;
    }
    return (size_t)entry.size;
}
static int sp_monitor_has_room_texture(void) {
    /* Current modal admission requires a real main TEXLIST. A future source
     * NULL branch must keep its distinct no-release/no-fade contract. */
    return room_model_lists && room_model_lists[0].registrations;
}
static int sp_monitor_release_room(void) {
    if(!sp_read_complete || sp_read_generation!=room_resource_generation)
        return sp_refuse("sp_evt SYSTEM2 accepted read required","bhSysCallMonitor.mode7.release");
    if(!model_textures_publish || model_textures_publish(model_textures_context,3,NULL,0))
        return sp_refuse("sp_evt room texture release required","bhSysCallMonitor.mode7.release");
    room_main_gpu_count=0;
    if(!recvx_texture_registry_suspend(sp_room_save))
        return sp_refuse("sp_evt room source suspend required","bhSysCallMonitor.mode7.release");
    return 1;
}
static int sp_monitor_collect(void) {
    if(!recvx_texture_registry_collect(texture_registry))
        return sp_refuse("sp_evt room source collection required","bhSysCallMonitor.mode7.release");
    return 1;
}
static void sp_monitor_clear_ot(void) {
    /* The computer presenter consumes this actual frame-local native queue.
     * No PS2 packet queue or room draw is retained after source GPU release. */
    memset(&sp_frame,0,sizeof(sp_frame));
}
static int sp_monitor_draw_fade(void) {
    uint32_t argb=0;
    if(recvx_screen_fade_color(&argb)<0)
        return sp_refuse("sp_evt source screen fade malformed","bhSysCallMonitor.mode7.fade");
    /* bhDrawScreenFade: four equal colors, 640x480, pri=-0.81, attr=96.
     * sp_polygon applies original njDrawPolygon2D's pri>-1 clamp. This is a
     * real command consumed by render_computer, then task17 clears the frame. */
    SpPoint points[4]={{0,0},{640,0},{640,480},{0,480}};
    SpColor colors[4]={{argb},{argb},{argb},{argb}};
    SpPointColors polygon={points,colors,NULL,1};
    sp_polygon(&polygon,4,-0.81f,0x60u);
    return sp_monitor_healthy();
}
static void sp_monitor_ready(void) {sp_ready=1;}
static int sp_monitor_tick(uint32_t *mode) {
    if(!sp_monitor_healthy())return 0;
    if(!mode || mode!=&sys->mn_md || (*mode&0xffff00ffu)!=7u || ((*mode>>8)&255u)>3u ||
       !sp_active || sp_generation!=room_resource_generation ||
       sp_work_generation!=room_resource_generation || !sys->com_exp || !(sys->com_flg&1u) ||
       !room_model_lists || !room_model_lists[0].registrations || !room_main_textures ||
       room_main_texture_generation!=room_resource_generation ||
       (((*mode>>8)&255u)!=0u && (!sp_saved_memory || !sp_room_save ||
           !inventory_room_backup || inventory_room_count!=room_main_texture_count)))
        return sp_refuse("sp_evt Monitor mode7 request/work owner malformed","bhSysCallMonitor.mode7");
    if(((*mode>>8)&255u)==0u) {
        if(GetReadFileStatus()==1)return 1;
        const int sound=recvx_game_sound_prepare_computer(&game_sound_context);
        if(sound==RECVX_GAME_SOUND_WAITING)return 1;
        if(sound)return sp_refuse("sp_evt room-bank2 MIDI preparation required","bhSysCallMonitor.mode7.sound");
    }
    return fv_MonitorComputerMode(mode);
}
static int sp_exit(void) {
    unsigned char *saved=NULL;
    if(!sp_saved_memory || recvx_title_state_prepare_rewind(sp_saved_memory,&saved) ||
       !inventory_room_backup || !inventory_room_count ||
       inventory_room_count>RECVX_ROOM_GPU_TEXTURE_CAPACITY ||
       !sp_palettes.active || !sp_room_save || !model_textures_publish ||
       !room_main_textures || room_main_texture_generation!=room_resource_generation ||
       room_main_texture_count!=inventory_room_count) {
        sp_required("sp_evt exit resource/allocator owner required");return 0;
    }
    sp_bhExitSpEvtComputer(saved);
    if(sp_failure)return 0;
    event_runtime.special_event_pending=0;
    recvx_model_textures_destroy(inventory_room_backup,inventory_room_count);
    inventory_room_backup=NULL;inventory_room_count=inventory_active=0;inventory_saved_memory=NULL;
    fprintf(stderr,"Computer retired: boundary=computer.exit caller=bhExitSpEvtComputer number=%u "
        "generation=%llu room_restored=true\n",sys->com_num,(unsigned long long)sp_generation);
    /* Keep source work/flag through same-room reopen; init clears its body. */
    return sp_destroy(0,0);
}
int recvx_monitor_computer_frame(const RecvxComputerFrame **frame) {
    if(!frame)return 0;
    *frame=sp_active && sp_ready ? &sp_frame : NULL;
    return *frame!=NULL;
}
