/* Original ADV Options owns navigation/settings; host services own IO/devices. */
#include "versions/ps2/runtime/runtime_fault.h"
typedef struct OptionsPoint {float x,y,z;} OptionsPoint;
typedef struct OptionsPolygon {float x,y,z;uint32_t col;} OptionsPolygon;
static ADV_WORK options_work;
static QUAD options_quads[16];
static RecvxOptionsFrame options_frame;
static RecvxModelTexture options_textures[3];
static RecvxModelTexture options_fonts[4];
static unsigned options_font_count;
static RecvxRange options_font_range;
static RecvxInventoryPalettes options_palettes;
static RecvxTextureRegistrySave *options_room_save;
static RecvxTextureRegistryList *options_registrations;
static unsigned options_registry_collect_pending;
static int options_source_texture_count;
static size_t options_texture_offsets[3],options_texture_sizes[3];
static unsigned options_texture_prepared[3];
static unsigned options_texture_palette_banks[1][3];
static unsigned char *options_input;
static size_t options_input_size;
static unsigned options_active,options_ready,options_gpu,options_filter_mode;
static unsigned options_read_pending,options_save_state;
/* Both source read branches share one persistent input/transport owner.
 * Only recvx_title_state_service_files advances ADXF; queries never pump it. */
static ADXF options_read_handle;
static RecvxRange options_read_range;
static size_t options_read_capacity;
static uint64_t options_read_generation;
static unsigned options_read_role,options_read_attempted,options_read_complete;
static unsigned options_palette_mode;
static int options_save_result;
static uint64_t options_generation;
static const char *options_failure;
static void options_required(const char *reason) {if(!options_failure)options_failure=reason;}
static int options_sound_mode(void) {return recvx_pcm_sound_mode();}
static void options_set_sound(int mode,int flag) {
    if((mode!=0 && mode!=1) || flag || recvx_pcm_sound_mode_set(mode)) {
        options_required("Options stereo/mono device delivery required");return;
    }
}
static void options_commit_sound(void) {
    if(options_work.SoundMode>=0) {
        if(recvx_pcm_sound_mode_set(options_work.SoundMode)) {
            options_required("Options final sound mode delivery required");return;
        }
        options_work.SoundMode=-1;
    }
}
static void options_set_vibration(int enabled) {
    if(enabled!=0 && enabled!=1){options_required("Options vibration setting malformed");return;}
    sys->vibration=(char)enabled;
    if(!enabled)recvx_title_vibration_stop();
}
static int options_vibration_ready(int port) {
    if(port!=2){options_required("Options vibration port required");return 0;}
    const int ready=recvx_pc_vibration_ready();
    if(ready<0 && recvx_fault_decide(RECVX_FAULT_PAD_QUERY,2)!=RECVX_FAULT_OMIT)
        options_required("Options vibration device query failed");
    return ready>0;
}
static void options_vibration_start(int port,int pattern) {
    if(port || pattern){options_required("Options vibration test malformed");return;}
    if(recvx_title_weapon_vibration(NULL,0,0))options_required("Options vibration test delivery required");
}
static void options_adjust(int x,int y) {
    if(x< -10 || x>10 || y< -10 || y>10){options_required("Options display adjustment malformed");return;}
    sys->adjust_x=(char)x;sys->adjust_y=(char)y;
}
static int options_port(void) {
    if(CurrentPortId!=0)options_required("Options current input port required");
    return 0;
}
static unsigned options_ok_button(void) {
    static const unsigned buttons[3]={192,96,160};
    if((unsigned char)sys->keytype>=3u){options_required("Options key table malformed");return 0;}
    return buttons[(unsigned char)sys->keytype];
}
static unsigned options_cancel_button(void) {
    static const unsigned buttons[3]={32,128,64};
    if((unsigned char)sys->keytype>=3u){options_required("Options key table malformed");return 0;}
    return buttons[(unsigned char)sys->keytype];
}
static void options_soft_reset(void) {
    if(!options_work.SrFlag && !(sys->ss_flg&0x20000u) && CheckSoftResetKeyFlag(-1)) {
        options_work.Mode2=-1;options_commit_sound();
    }
}
static void options_background(unsigned a,unsigned b,unsigned c) {
    if(a || b || c)options_required("Options nonblack background required");
    movie_background=0;movie_background_valid=1;
}
static void options_fog(int enabled) {movie_fog=enabled;}
static void options_reentry(void) {options_required("Options ADV work already active");}
static void options_sound(int bank,int number) {
    CallSystemSe(bank,number);
    if(!recvx_system_sound_healthy())options_required("Options system sound delivery required");
}
static void options_filter(int mode) {
    if(mode!=0 && mode!=1)options_required("Options texture filter malformed");
    options_filter_mode=(unsigned)mode;
}
static RecvxOptionsDraw *options_capture(const QUAD *quad,float z,int texture,unsigned blend) {
    if(options_frame.count>=RECVX_OPTIONS_MAX_DRAWS || !quad || !isfinite(z) ||
       z<0 || z>2 || texture< -1 || texture>2 || blend>1u) {
        options_required("Options draw capacity/state malformed");return NULL;
    }
    const float *values=(const float*)quad;
    for(unsigned i=0;i<8u;++i)if(!isfinite(values[i])) {
        options_required("Options draw coordinates malformed");return NULL;
    }
    RecvxOptionsDraw *draw=&options_frame.draws[options_frame.count++];
    *draw=(RecvxOptionsDraw){*quad,z,0,0,texture,blend,options_filter_mode};return draw;
}
static void options_uv(float u,float v,float w,float h,unsigned list,unsigned texture,QUAD *quad) {
    if(list || texture>=3u || !options_textures[texture].rgba) {
        options_required("Options texture dimensions missing");return;
    }
    const float width=(float)options_textures[texture].info.width;
    const float height=(float)options_textures[texture].info.height;
    quad->u1=u/width;quad->v1=v/height;quad->u2=(u+w-1)/width;quad->v2=(v+h-1)/height;
}
static void options_draw(int texture,unsigned color,QUAD *quad,float z,int blend) {
    RecvxOptionsDraw *draw=options_capture(quad,z,texture,(unsigned)blend);
    if(draw)draw->top_color=draw->bottom_color=color;
}
static void options_polygon(OptionsPolygon *p,int count,int blend) {
    if(count!=4 || !p || p[0].x!=p[1].x || p[2].x!=p[3].x ||
       p[0].y!=p[2].y || p[1].y!=p[3].y || p[0].col!=p[2].col || p[1].col!=p[3].col ||
       p[0].z!=p[1].z || p[0].z!=p[2].z || p[0].z!=p[3].z) {
        options_required("Options polygon strip malformed");return;
    }
    QUAD quad={p[0].x,p[0].y,p[3].x,p[3].y,0,0,1,1};
    RecvxOptionsDraw *draw=options_capture(&quad,p[0].z,-1,(unsigned)blend);
    if(draw){draw->top_color=p[0].col;draw->bottom_color=p[1].col;}
}
static void options_input_retire(void) {
    /* Revoke the shared service's destination before releasing host storage. */
    if(options_read_handle) {ADXF_Stop(options_read_handle);ADXF_Close(options_read_handle);}
    options_read_handle=NULL;
    free(options_input);options_input=NULL;options_input_size=0;options_work.ptr[0]=NULL;
    options_read_range=(RecvxRange){0};options_read_capacity=0;options_read_generation=0;
    options_read_role=options_read_attempted=options_read_complete=options_read_pending=0;
}
static void options_free_input(void) {
    /* A failed decoder/binder may have consumed the current input prefix.
     * Only checked cold retirement can discard that evidence. */
    if(options_failure)return;
    options_input_retire();
}
static int options_read_prepare(RecvxRange range,unsigned role) {
    if(options_failure)return 0;
    if(!options_active || options_generation!=room_resource_generation ||
       options_input || options_read_handle || options_read_pending || options_read_attempted ||
       !range.size || range.size>16u*1024u*1024u || (role!=1u && role!=4u)) {
        options_required("Options read identity/owner required");return 0;
    }
    options_read_range=range;options_read_role=role;
    options_read_generation=options_generation;
    options_read_handle=ADXF_OpenRange(range);
    if(!options_read_handle) {options_required("Options ADXF open required");return 0;}
    const int sectors=ADXF_GetFsizeSct(options_read_handle);
    options_read_capacity=sectors>0 ? (size_t)sectors*2048u : 0;
    if(options_read_capacity<range.size || options_read_capacity>16u*1024u*1024u) {
        options_required("Options ADXF sector span malformed");return 0;
    }
    options_input=malloc(options_read_capacity);
    if(!options_input) {options_required("Options read allocation failed");return 0;}
    options_input_size=(size_t)range.size;options_work.ptr[0]=options_input;return 1;
}
static int options_read_submit(unsigned role) {
    if(options_failure)return 0;
    if(!options_read_handle || !options_input || options_read_attempted || options_read_pending ||
       options_read_complete || options_read_role!=role || options_read_generation!=room_resource_generation ||
       options_read_generation!=options_generation || options_input_size!=options_read_range.size ||
       options_read_capacity<options_input_size) {
        options_required("Options ADXF submit owner required");return 0;
    }
    options_read_attempted=1;
    const int sectors=ADXF_GetFsizeSct(options_read_handle);
    if(sectors<=0 || ADXF_ReadNw32Host(options_read_handle,sectors,options_input,options_read_capacity)!=sectors) {
        options_required("Options ADXF submit required");return 0;
    }
    options_read_pending=1;return 1;
}
static void options_read(int entry,int block) {
    RecvxRange archive_range,range;RecvxAfs archive;
    if(options_failure)return;
    if(entry!=4 || block || !source || !recvx_disc_find(source,"ADV.AFS",&archive_range) ||
       !recvx_afs_open(source,archive_range,&archive) || !recvx_afs_entry(source,&archive,4,&range)) {
        options_required("Options ADV.AFS entry4 ownership required");return;
    }
    if(options_read_prepare(range,4u)) (void)options_read_submit(4u);
}
static void options_read_end(int next,int flag) {
    if(options_failure)return;
    if(!options_input || !options_read_pending || !options_read_handle || !options_read_attempted ||
       options_read_complete || options_read_generation!=room_resource_generation ||
       options_read_generation!=options_generation || flag!=1 ||
       ((options_read_role==1u && next!=5) ||
        (options_read_role==4u && next!=(options_work.AppMode==0 ? 8 : 1))) ||
       (options_read_role!=1u && options_read_role!=4u)) {
        options_required("Options read completion owner malformed");return;
    }
    const int status=ADXF_GetStat(options_read_handle);
    if(status==ADXF_STAT_READING)return;
    if(status!=ADXF_STAT_READEND) {
        options_required("Options ADXF read completion required");return;
    }
    char digest[65];
    if(!recvx_sha256_bytes(options_input,options_input_size,digest)) {
        options_required("Options completed input identity required");return;
    }
    ADXF_Close(options_read_handle);options_read_handle=NULL;
    options_read_pending=0;options_read_complete=1;options_work.Mode2=next;
    fprintf(stderr,"Options file accepted: boundary=options.read caller=Adv_GameOptionScreen "
        "role=%u offset=%llu logical=%zu capacity=%zu room=%d/%d generation=%llu sha256=%s\n",
        options_read_role,(unsigned long long)options_read_range.offset,options_input_size,
        options_read_capacity,sys->stg_no,sys->rom_no,(unsigned long long)options_read_generation,digest);
}
static unsigned char *options_resource(unsigned char *base,unsigned index) {
    if(base!=options_input || index>=5u || options_input_size<32u ||
       !options_read_complete || options_read_pending || options_read_handle ||
       options_read_role!=4u || options_read_generation!=room_resource_generation) {
        options_required("Options resource table malformed");return NULL;
    }
    const unsigned off=monitor_u32(base+index*4u);
    const unsigned end=index<4u ? monitor_u32(base+(index+1u)*4u) : (unsigned)options_input_size;
    if(off<32u || end<=off || end>options_input_size) {
        options_required("Options resource range malformed");return NULL;
    }
    return base+off;
}
static int options_push_palette(void) {
    if(!source_palettes.active || options_palettes.active) {
        options_required("Options palette backup owner required");return 0;
    }
    options_palettes=source_palettes;options_palettes.active=0;
    memcpy(options_palettes.words+3072,options_palettes.words,4096);
    memcpy(options_palettes.known+3072,options_palettes.known,1024);
    options_palettes.active=1;return 1;
}
static int options_room_present(void) {
    return room_model_lists && room_model_lists[0].registrations;
}
static void options_push_room(int bytes) {
    if(options_failure)return;
    options_work.TexFlag=0;
    if(bytes!=0xc0000 || options_room_save || !options_room_present() ||
       options_generation!=room_resource_generation || monitor_backup_inventory_room()) {
        options_required("Options room texture backup required");return;
    }
    options_work.SysMemPtr=inventory_saved_memory;
    options_room_save=recvx_texture_registry_save(room_model_lists[0].registrations);
    if(!recvx_texture_registry_save_ready(options_room_save)) {
        options_required("Options room source surface backup required");return;
    }
    if(!model_textures_publish || model_textures_publish(model_textures_context,3,NULL,0)) {
        options_required("Options room texture retirement required");return;
    }
    room_main_gpu_count=0;
    if(!recvx_texture_registry_suspend(options_room_save) ||
       !recvx_texture_registry_collect(texture_registry)) {
        options_required("Options room source suspend/collection prefix retained");return;
    }
    options_work.TexFlag=1;
}
static unsigned options_read_pvpl(const unsigned char *resource,size_t size,int mode) {
    if(options_failure)return UINT32_MAX;
    if(!resource || size<16u) {
        options_required("Options PVPL extent malformed");return UINT32_MAX;
    }
    /* TransPvpData returns -1 for a non-PVPL header without changing mode. */
    if(memcmp(resource,"PVPL",4))return UINT32_MAX;
    const unsigned category=(unsigned)resource[8]|((unsigned)resource[9]<<8);
    const unsigned raw_bank=(unsigned)resource[10]|((unsigned)resource[11]<<8);
    const int bank=raw_bank<0x8000u ? (int)raw_bank : (int)raw_bank-65536;
    /* Existing native mode observation only. The pinned setter is empty and
     * getter has no return; device mode/save/restore parity remains open. */
    if(mode)options_palette_mode=category;
    return (unsigned)bank;
}
static int options_texture_span(unsigned char *resource,size_t *off,size_t *size) {
    if(options_failure)return 0;
    for(unsigned i=0;i<3u;++i) {
        if(resource==options_resource(options_input,i+2u)) {
            *off=(size_t)(resource-options_input);
            const size_t end=i<2u ? monitor_u32(options_input+(i+3u)*4u) : options_input_size;
            *size=end-*off;return 1;
        }
        if(options_failure)return 0;
    }
    options_required("Options texture wrapper owner required");return 0;
}
static unsigned options_setup_palette(unsigned char *resource,uint32_t offset,int flag) {
    size_t off=0,size=0;
    if(!options_texture_span(resource,&off,&size))return UINT32_MAX;
    if(offset<8u || offset>size || size-offset<16u) {
        options_required("Options embedded PVPL offset malformed");return UINT32_MAX;
    }
    return options_read_pvpl(resource+offset,size-offset,flag);
}
static int options_prepare_tim2(unsigned char *resource,uint32_t texoff,int list,int slot) {
    size_t off=0,span=0;
    if(options_failure)return 0;
    if(list || slot<0 || slot>=3 || !options_texture_span(resource,&off,&span) ||
       options_texture_prepared[slot] || texoff<8u || texoff>span) {
        options_required("Options TIM2 prepared owner/offset malformed");return 0;
    }
    RecvxTextureChunkView chunk={0};chunk.code=0x324d4954u;
    chunk.payload=resource+texoff;chunk.offset=off+texoff;chunk.size=(uint32_t)(span-texoff);
    RecvxTim2View *info=&options_textures[slot].info;
    if(recvx_effect_parse_tim2(&chunk,info) || info->clut_type!=3u ||
       (info->image_type!=4u && info->image_type!=5u) || info->org_color_type!=6u) {
        options_required("Options TIM2 indexed format required");return 0;
    }
    const uint64_t size=(uint64_t)info->width*info->height*4u;
    if(!size || size>16u*1024u*1024u) {
        options_required("Options TIM2 extent malformed");return 0;
    }
    options_texture_offsets[slot]=off+texoff;options_texture_sizes[slot]=span-texoff;
    options_texture_prepared[slot]=1;return 1;
}
static void options_setup_texture(unsigned char *resource,int list,int slot);
static unsigned options_palette(unsigned char *resource,int flag) {
    if(options_failure)return UINT32_MAX;
    if(resource!=options_resource(options_input,1) || !resource || !options_palettes.active) {
        options_required("Options palette resource required");return UINT32_MAX;
    }
    const unsigned begin=monitor_u32(options_input+4),end=monitor_u32(options_input+8);
    return options_read_pvpl(resource,end-begin,flag);
}
static int options_load_source_list(int list,int count) {
    if(options_failure)return 0;
    if(list || count!=3 || options_registrations ||
       options_registry_collect_pending || !options_read_complete || options_read_handle ||
       options_read_role!=4u || options_read_generation!=room_resource_generation) {
        options_required("Options prepared source TEXLIST owner required");return 0;
    }
    /* Title reaches Options before SYSTEM/room texture registration. Reuse
     * the same session registry and its checked common cold retirement. */
    if(!texture_registry)texture_registry=recvx_texture_registry_create();
    if(!texture_registry){options_required("Options session texture registry allocation failed");return 0;}
    options_registrations=recvx_texture_registry_model_list_create(texture_registry,3u);
    if(!options_registrations){options_required("Options source TEXLIST allocation failed");return 0;}
    options_registry_collect_pending=1;
    for(unsigned i=0;i<3u;++i) {
        const size_t off=options_texture_offsets[i],size=options_texture_sizes[i];
        if(!options_texture_prepared[i] || off>options_input_size || size>options_input_size-off ||
           !recvx_texture_registry_adv_append(options_registrations,options_input+off,size)) {
            options_required("Options source texture registration prefix retained");return 0;
        }
    }
    return 1;
}
static int options_bind_source_list(int list) {
    if(options_failure)return 0;
    if(list || !options_registrations || recvx_texture_registry_list_count(options_registrations)!=3u) {
        options_required("Options source texture list binding required");return 0;
    }
    for(unsigned i=0;i<3u;++i) {
        const unsigned char *data=NULL;size_t size=0;const RecvxEffectRuntimeTexture *texture=NULL;uint32_t bank=0;
        if(!recvx_texture_registry_view(options_registrations,i,&data,&size,&texture,&bank) ||
           texture->pict_format || texture->org_color_type!=6u || texture->image_offset>size ||
           texture->image_size>size-texture->image_offset || texture->clut_offset>size ||
           texture->clut_size>size-texture->clut_offset) {
            options_required("Options live source texture view required");return 0;
        }
        const size_t bytes=(size_t)texture->width*texture->height*4u;
        if(!bytes || bytes>16u*1024u*1024u) {
            options_required("Options live source texture extent required");return 0;
        }
        options_textures[i].info.width=texture->width;options_textures[i].info.height=texture->height;
        RecvxTextureAddressMode address_mode;
        if(!recvx_texture_registry_address_mode(options_registrations,i,&address_mode)) {
            options_required("Options source texture address mode required");return 0;
        }
        options_textures[i].address_mode=(uint8_t)address_mode;
        options_textures[i].rgba=malloc(bytes);options_textures[i].rgba_size=bytes;
        uint32_t width=0,height=0;
        if(!options_textures[i].rgba || !recvx_texture_registry_decode(options_registrations,i,
           NULL,NULL,options_textures[i].rgba,bytes,&width,&height) ||
           width!=texture->width || height!=texture->height) {
            options_required("Options live source texture decode failed");return 0;
        }
        /* UI sampling uses byte255; source CLUT alpha already owns byte128. */
        for(size_t p=3;p<bytes;p+=4u)
            options_textures[i].rgba[p]=(unsigned char)(((unsigned)options_textures[i].rgba[p]*255u+64u)/128u);
    }
    const RecvxModelTexture *refs[3]={options_textures,options_textures+1,options_textures+2};
    if(!model_textures_publish || model_textures_publish(model_textures_context,7,refs,3)) {
        options_required("Options texture publication required");return 0;
    }
    options_gpu=1;
    if(!palette_publish || palette_publish(palette_context,options_palettes.words,options_palettes.known,1024)) {
        options_required("Options palette publication required");return 0;
    }
    fprintf(stderr,"Options resource accepted: boundary=options.resource entry=4 bytes=%zu textures=3 "
        "owner=source-registry room=%d/%d generation=%llu\n",options_input_size,sys->stg_no,sys->rom_no,
        (unsigned long long)options_generation);
    return 1;
}
static void options_upload(int list,int count,int flag);
static int options_release_gpu(void) {
    if(options_gpu && (!model_textures_publish || model_textures_publish(model_textures_context,7,NULL,0))) {
        options_required("Options GPU texture retirement failed");return 0;
    }
    options_gpu=0;return 1;
}
static int options_release_source_list(int list) {
    if(list || !options_registrations) {
        options_required("Options source release list owner required");return 0;
    }
    if(!recvx_texture_registry_list_release(options_registrations)) {
        options_required("Options source texture release prefix retained");return 0;
    }
    options_registrations=NULL;return 1;
}
static int options_collect_source(void) {
    options_registry_collect_pending=1;
    if(!recvx_texture_registry_collect(texture_registry)) {
        options_required("Options source texture collection required");return 0;
    }
    options_registry_collect_pending=0;return 1;
}
static void options_free_texture_views(void) {
    memset(options_texture_prepared,0,sizeof(options_texture_prepared));
    if(options_font_count && !options_work.AppMode)sys->ss_flg&=~0x40u;
    for(unsigned i=0;i<3u;++i){free(options_textures[i].rgba);options_textures[i]=(RecvxModelTexture){0};}
}
static int options_retire_texture_prefix(void) {
    /* Cold retirement must also release a partial load before source SetTexture
     * was published. It cannot use the normal source gate for that prefix. */
    if(!options_release_gpu())return 0;
    if(options_registrations && !options_release_source_list(0))return 0;
    if(options_registry_collect_pending && !options_collect_source())return 0;
    options_free_texture_views();options_work.SetTexture[0]=0;return 1;
}
static int options_reset_source_registry(void) {
    /* AdvEasyReleaseAllTexture clears its two source bindings first. The
     * checked registry reset then requires every CPU/GPU borrower and every
     * source list in this shared owner to have retired; it is not a lane-free
     * shortcut and it retains failure prefixes. */
    if(options_registrations && !options_release_source_list(0))return 0;
    /* Free only derived views here: source ss_flg is the generated body's
     * tail and must survive a refusal at this reached reset service. */
    for(unsigned i=0;i<3u;++i){free(options_textures[i].rgba);options_textures[i]=(RecvxModelTexture){0};}
    memset(options_texture_prepared,0,sizeof(options_texture_prepared));
    if(texture_registry && !options_collect_source())return 0;
    if(!texture_registry || !recvx_texture_registry_reset(texture_registry)) {
        options_required("Options global texture reset owner required");return 0;
    }
    options_registry_collect_pending=0;
    return 1;
}
static int options_AdvEasyReleaseAllTexture(void);
static int options_title_release_all(void) {
    if(options_failure)return 0;
    if(options_work.AppMode || !sys || !options_active || options_generation!=room_resource_generation ||
       room_view.data || room_main_textures || room_model_lists || room_effect_lists ||
       system_texture_registrations || inventory_active || inventory_registrations ||
       inventory_room_backup || inventory_room_save || options_room_save ||
       sp_active || sp_gpu || sp_registrations || sp_room_save) {
        options_required("Options title release-all requires retired shared borrowers");return 0;
    }
    if(!options_release_gpu())return 0;
    return options_AdvEasyReleaseAllTexture();
}
static void options_release_textures(void);
static int options_restore_room(void) {
    unsigned char *saved=NULL;const RecvxModelTexture *refs[RECVX_ROOM_GPU_TEXTURE_CAPACITY];
    if(options_failure)return 0;
    if(!options_room_save || !options_room_present() || options_generation!=room_resource_generation ||
       !inventory_room_backup || !inventory_room_count || inventory_room_count>RECVX_ROOM_GPU_TEXTURE_CAPACITY ||
       options_work.SysMemPtr!=inventory_saved_memory ||
       recvx_title_state_prepare_rewind(options_work.SysMemPtr,&saved) || saved!=options_work.SysMemPtr ||
       !options_palettes.active || !room_main_textures || room_main_texture_generation!=room_resource_generation ||
       room_main_texture_count!=inventory_room_count) {
        options_required("Options room restoration owner required");return 0;
    }
    RecvxInventoryPalettes restored=options_palettes;
    if(recvx_inventory_palettes_pop(&restored)){options_required("Options saved palette malformed");return 0;}
    if(!recvx_texture_registry_restore(options_room_save)) {
        options_required("Options room source restore prefix retained");return 0;
    }
    for(unsigned i=0;i<inventory_room_count;++i)refs[i]=&inventory_room_backup[i];
    if(!room_restore_publish || room_restore_publish(room_restore_context,refs,inventory_room_count,
       restored.words,restored.known,1024)) {options_required("Options room restoration failed");return 0;}
    room_main_gpu_count=room_main_texture_count;return 1;
}
static void options_pop_room(void);
static void options_pop_palette(void) {
    if(options_failure)return;
    if(recvx_inventory_palettes_pop(&options_palettes)) {
        options_required("Options palette restoration malformed");return;
    }
    source_palettes=options_palettes;source_palettes.active=1;
    sys->gm_flg|=0x8004u;if(sys->state_flags&2u)options_fog(1);
}
static void options_save_begin(void) {options_save_result=0;}
static int options_save_step(void) {
    unsigned char config[RECVX_PS2_CONFIG_PAYLOAD_SIZE];
    monitor_encode_system(config);
    const uint32_t checksum=monitor_u32(config+48);
    if(recvx_save_store_write_system(config,sizeof(config))) {
        options_required("Options native system configuration write failed");return 0;
    }
    fprintf(stderr,"Options system save committed: boundary=options.save bytes=%zu checksum=0x%08x "
        "keytype=%d sound=%u adjust=%d/%d vibration=%d owner=save_store\n",sizeof(config),checksum,
        (int)sys->keytype,sys->ssd_reserve,(int)sys->adjust_x,(int)sys->adjust_y,(int)sys->vibration);
    return 1;
}
static void options_save_warning(unsigned message) {
    (void)message;options_required("Options unexpected console card warning branch");
}
static void options_read_font(void) {
    RecvxRange archive_range;RecvxAfs archive;
    if(options_failure)return;
    if(options_work.AppMode || options_font_count || !source ||
       !recvx_disc_find(source,"SYSTEM.AFS",&archive_range) ||
       !recvx_afs_open(source,archive_range,&archive) ||
       !recvx_afs_entry(source,&archive,1,&options_font_range) || options_font_range.size!=1100316u) {
        options_required("Options title font resource identity required");return;
    }
    (void)options_read_prepare(options_font_range,1u);
}
static void options_request_font(void) {
    if(options_failure)return;
    if(options_input_size!=options_font_range.size || options_read_role!=1u) {
        options_required("Options title font read identity required");return;
    }
    (void)options_read_submit(1u);
}
static void options_bind_font(void) {
    char digest[65];
    if(options_work.AppMode || !options_input || options_input_size!=1100316u ||
       !options_read_complete || options_read_pending || options_read_handle ||
       options_read_role!=1u || options_read_generation!=room_resource_generation ||
       options_font_count || options_palettes.active ||
       !recvx_sha256_bytes(options_input,options_input_size,digest) ||
       strcmp(digest,"e28b265583075675ef6dcb16ac7014d071463b12635cbe4f7a298f90b793d723")) {
        options_required("Options title font binding identity malformed");return;
    }
    RecvxEffectRuntimeManifest *font=calloc(1,sizeof(*font));
    RecvxEffectPaletteBankSnapshot *palettes=calloc(1,sizeof(*palettes));
    if(!font || !palettes){options_required("Options title font metadata allocation failed");goto done;}
    if(recvx_effect_build_runtime_manifest(options_input,options_input_size,font) || font->texture_slot_count<4u) {
        options_required("Options title font texture stream malformed");goto done;
    }
    /* bhSetFontTexture registers the first four slots only. Decode owned
     * pages before source case5 frees its temporary SYSTEM.AFS input. */
    unsigned texture_count=0;
    for(unsigned i=0;i<4u;++i) {
        const RecvxEffectTextureSlot *slot=&font->slots[i];
        uint32_t width=0,height=0;
        if(slot->texture_index>=font->texture_count ||
           !monitor_registered_texture(options_input,options_input_size,font,slot,NULL,0,&width,&height) ||
           !width || !height || width>1024u || height>1024u) {
            options_required("Options title font page malformed");goto done;
        }
        RecvxModelTexture *page=&options_fonts[i];
        page->rgba_size=(size_t)width*height*4u;page->rgba=malloc(page->rgba_size);
        page->info.width=(uint16_t)width;page->info.height=(uint16_t)height;
        if(!page->rgba || !monitor_registered_texture(options_input,options_input_size,font,slot,
                page->rgba,page->rgba_size,&width,&height)) {
            options_required("Options title font decode failed");goto done;
        }
        options_font_count=i+1u;
        if(texture_count<=slot->texture_index)texture_count=(unsigned)slot->texture_index+1u;
    }
    font->texture_count=(uint16_t)texture_count;
    if(recvx_effect_runtime_stage_source_palettes(options_input,options_input_size,font,palettes) ||
       recvx_inventory_palettes_merge(&options_palettes,palettes)) {
        options_required("Options title font palette binding failed");goto done;
    }
    options_palettes.active=1;
    sys->ss_flg|=0x40u;
    fprintf(stderr,"Options title font accepted: boundary=options.title-font entry=1 pages=%u "
        "bytes=%zu owner=options-decoded source_input=temporary\n",options_font_count,options_input_size);
done:
    free(palettes);free(font);
}
static int options_font_texture(unsigned slot,unsigned char *rgba,size_t size,uint32_t *width,uint32_t *height) {
    if(!options_active || options_work.AppMode || slot>=options_font_count || !width || !height)return 0;
    const RecvxModelTexture *page=&options_fonts[slot];
    if(!page->rgba || (rgba && size<page->rgba_size))return 0;
    if(rgba)memcpy(rgba,page->rgba,page->rgba_size);
    *width=page->info.width;*height=page->info.height;return 1;
}
static unsigned options_task_completed;
static int options_task_screen(void);
static int options_task_stand(void);
static int options_task_clip(void);
static int options_root_plate(int port,int interactive);
#include "options.inc"

static RecvxOptionsPage options_page;
static void *options_context;
int recvx_monitor_options_active(void) {return options_active!=0;}
void recvx_monitor_options_activity(void) {
    // The host panel handles all pointer input. ADV still owns idle time.
    if(options_active && options_work.Mode2==10 && options_work.PortId==0)
        options_StopAdvScreenSaver(0);
}

void recvx_monitor_options_page(RecvxOptionsPage page,void *context) {
    options_page=page;
    options_context=context;
}

static int options_root_plate(int port,int interactive) {
    // Source-only callers have no attached PC window. An interactive Native
    // scan always supplies the same enhanced page for the full task.
    if(!options_page)return options_DisplayOptionPlateLevel0(port,interactive);
    if(port!=0 || !options_context) {
        options_required("Options title page owner malformed");return 0;
    }
    const unsigned ok=options_ok_button(),cancel=options_cancel_button();
    if(options_failure)return 0;
    int action=interactive ? RECVX_OPTIONS_IDLE : RECVX_OPTIONS_PREVIEW;
    if(interactive) {
        const unsigned press=Pad[port].press,repeat=Pad[port].Rept;
        if(press & (0x100u|cancel))action=RECVX_OPTIONS_CANCEL;
        else if(press & ok)action=RECVX_OPTIONS_CONFIRM;
        else if(press & 4u)action=RECVX_OPTIONS_PREV;
        else if(press & 8u)action=RECVX_OPTIONS_NEXT;
        else if(repeat & 0x1000u)action=RECVX_OPTIONS_UP;
        else if(repeat & 0x4000u)action=RECVX_OPTIONS_DOWN;
        else if(repeat & 0x8000u)action=RECVX_OPTIONS_LEFT;
        else if(repeat & 0x2000u)action=RECVX_OPTIONS_RIGHT;
    }
    const int reply=options_page(options_context,action,ok,cancel);
    switch(reply) {
    case RECVX_OPTIONS_STAY:break;
    case RECVX_OPTIONS_MOVE:options_sound(0,2);break;
    case RECVX_OPTIONS_PAGE:options_sound(0,4);break; /* FILE page turn */
    case RECVX_OPTIONS_ACCEPT:options_sound(0,3);break;
    case RECVX_OPTIONS_BACK:options_sound(0,0);break;
    case RECVX_OPTIONS_SAVED:
        options_work.OptFadeType=0;options_sound(0,3);return -1;
    case RECVX_OPTIONS_LEAVE:
        /* Return through ADV's normal -1 plate, save, release and task 16 exit. */
        options_work.OptFadeType=0;options_sound(0,0);return -1;
    default:options_required("Options title page reply malformed");break;
    }
    return 0;
}
static void options_release_textures(void) {
    if(options_failure)return;
    if(!options_work.AppMode) {
        /* Title uses the adopted source release-all caller; it may succeed twice. */
        if(!options_title_release_all()) options_required("Options title source release-all failed");
        return;
    }
    if(!options_release_gpu())return;
    if(!options_work.SetTexture[0] && options_registrations) {
        options_required("Options unpublished source list requires cold retirement");return;
    }
    if(!options_AdvEasyReleaseTextureEx(0))return;
    options_free_texture_views();
}
static void options_setup_texture(unsigned char *resource,int list,int slot) {
    if(options_failure)return;
    if(list || slot<0 || slot>=3 || !resource ||
       resource!=options_resource(options_input,(unsigned)slot+2u)) {
        options_required("Options setup resource owner malformed");return;
    }
    size_t off=0,size=0;
    if(!options_texture_span(resource,&off,&size))return;
    if(size<8u){options_required("Options setup wrapper truncated");return;}
    const uint32_t offsets[2]={monitor_u32(resource),monitor_u32(resource+4)};
    (void)options_AdvEasySetupTextureBasic(resource,list,slot,offsets);
}
static void options_upload(int list,int count,int flag) {
    if(options_failure)return;
    if(list || count!=3 || flag!=1) {
        options_required("Options source texture upload arguments required");return;
    }
    (void)options_AdvEasyTransTextureBasic(list,count,flag);
}
static void options_pop_room(void) {
    if(options_failure)return;
    /* A retained source flag requires the same room list; do not silently take
     * the source absent-list branch after a native borrower has disappeared. */
    if(options_work.TexFlag && !options_room_present()) {
        options_required("Options saved room list owner required");return;
    }
    if(!options_AdvPopRoomTexture())return;
    recvx_model_textures_destroy(inventory_room_backup,inventory_room_count);
    inventory_room_backup=NULL;inventory_room_count=inventory_active=0;inventory_saved_memory=NULL;
}
static int options_task_screen(void) {
    /* The common continuation scan has already advanced the actuator. */
    const int completed=options_Adv_GameOptionScreen();
    if(options_failure)return 0;
    options_task_completed=(unsigned)(completed!=0);return completed;
}
static int options_task_stand(void) {
    char error[192];
    if(monitor_player_event_stand_live(error,sizeof(error))) {
        options_required("Options original player stand restoration required");return 0;
    }
    return 1;
}
static int options_task_clip(void) {
    RecvxRoomCameraView reclipped,prepared;char error[192]={0};
    if(!room_game_clip_valid ||
       recvx_room_camera_reclip(&room_runtime.camera,-room_game_clip.near_z,
           -room_game_clip.far_z,&reclipped) ||
       recvx_room_camera_apply_clip(&reclipped,room_runtime.camera.clip_volume_x,
           room_runtime.camera.clip_volume_y,room_runtime.camera.clip_ice,
           &prepared,error,sizeof(error))) {
        options_required("Options saved GameNear/GameFar owner required");return 0;
    }
    njClipZ(room_game_clip.near_z,room_game_clip.far_z);
    room_runtime.camera=prepared;return 1;
}
_Static_assert(sizeof(OPTION)==9u && sizeof(COLBAR_DEF)==8u,"Original pointer-free Options tables");

static void options_destroy(void) {
    (void)options_retire_texture_prefix();
    if(options_gpu || options_registrations || options_registry_collect_pending) {
        fprintf(stderr,"Native boundary failure: boundary=options.retirement generation=%llu reason=%s\n",
            (unsigned long long)options_generation,options_failure ? options_failure : "Options GPU retirement failed");
        return;
    }
    options_input_retire();
    /* Registry-lifetime snapshots are reclaimed by the common cold registry owner. */
    options_room_save=NULL;
    for(unsigned i=0;i<4u;++i){free(options_fonts[i].rgba);options_fonts[i]=(RecvxModelTexture){0};}
    options_font_count=0;options_font_range=(RecvxRange){0};
    if(options_active)recvx_title_vibration_stop();
    memset(&options_work,0,sizeof(options_work));memset(&options_frame,0,sizeof(options_frame));
    memset(&options_palettes,0,sizeof(options_palettes));
    options_active=options_ready=options_read_pending=options_save_state=0;options_save_result=0;
    options_palette_mode=0;options_filter_mode=0;options_failure=NULL;
}
static int options_cold_retire(void) {
    /* Failed screen/stand/clip prefixes can be retired only after GPU release.
     * A refused release must leave all native/session borrowers intact. */
    options_destroy();
    if(options_gpu || options_registrations || options_registry_collect_pending) {monitor_failure=options_failure;return 0;}
    return 1;
}
static int subtask_options_begin(void) {
    if(options_failure) {monitor_failure=options_failure;return 0;}
    if(options_active || options_gpu || options_input || options_read_handle || sp_active || inventory_active || inventory_palettes.active ||
       (unsigned char)sys->keytype>=3u || sys->ssd_reserve>1u ||
       sys->adjust_x< -10 || sys->adjust_x>10 || sys->adjust_y< -10 || sys->adjust_y>10 ||
       (unsigned char)sys->vibration>1u) {
        monitor_failure="Options request/settings owner malformed";return 0;
    }
    options_failure=NULL;options_active=1;options_generation=room_resource_generation;
    options_work.AppMode=1;options_work.Mode2=0;options_save_state=0;options_save_result=0;
    sys->opt_md0=0;
    fprintf(stderr,"Options requested: boundary=options.request caller=bhCheckSubTask room=%d/%d "
        "frame=%d tick=%u task=%d script_pc=0x%x generation=%llu input=0x%08x\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)options_generation,sys->pad_ps);
    return 1;
}
int recvx_monitor_options_title_begin(void) {
    if(options_failure) {monitor_failure=options_failure;return 0;}
    if(!sys || !source || sys->tk_flg!=0x310000u || sys->ts_flg || AdvWork.AppMode || AdvWork.FromTitle!=2 ||
       options_active || options_gpu || options_input || options_read_handle || options_font_count || inventory_active || inventory_palettes.active ||
       sp_active || room_view.data || (unsigned char)sys->keytype>=3u || sys->ssd_reserve>1u ||
       sys->adjust_x< -10 || sys->adjust_x>10 || sys->adjust_y< -10 || sys->adjust_y>10 ||
       (unsigned char)sys->vibration>1u) {
        monitor_failure="Options title task/settings owner malformed";return 0;
    }
    /* A title soft reset can reach release-all before its first texture load.
     * Give that path the same empty registry owner as the later upload. */
    if(!texture_registry)texture_registry=recvx_texture_registry_create();
    if(!texture_registry){monitor_failure="Options title texture registry allocation failed";return 0;}
    options_failure=NULL;options_active=options_ready=1;options_generation=room_resource_generation;
    options_work.AppMode=0;options_work.Mode2=0;options_save_state=0;options_save_result=0;
    fprintf(stderr,"Options requested: boundary=options.title-request caller=bhSysCallFirstmovie "
        "tasks=0x%08x from_title=%d generation=%llu\n",sys->tk_flg,AdvWork.FromTitle,
        (unsigned long long)options_generation);
    return 1;
}
int recvx_monitor_options_tick(void) {
    if(options_failure) {monitor_failure=options_failure;return 0;}
    if(!sys || !options_active || options_generation!=room_resource_generation ||
       (options_work.AppMode ? !(sys->tk_flg&0x80u) : sys->tk_flg!=0x310000u)) {
        options_required("Options task/resource owner required");
        monitor_failure=options_failure;return 0;
    }
    options_frame.count=0;options_task_completed=0;
    const int before=options_work.Mode2;
    const int accepted=options_bhSysCallOption();
    if(!accepted || options_failure)goto refused;
    if(before!=options_work.Mode2)fprintf(stderr,"Options source transition: mode=%d->%d level=%d "
        "draws=%u generation=%llu\n",before,options_work.Mode2,options_work.OptLevel,
        options_frame.count,(unsigned long long)options_generation);
    if(options_task_completed) {
        /* Soft reset may finish ADV before its normal resource release states.
         * Keep these checked host lifetimes after the complete source task. */
        if(options_work.AppMode && inventory_room_backup) {
            options_release_textures();options_pop_room();options_pop_palette();
            if(options_failure)goto refused;
        }
        options_destroy();
        if(options_failure)goto refused;
        fprintf(stderr,"Options retired: boundary=options.exit room=%d/%d generation=%llu "
            "tasks=0x%08x owner=complete-source-task\n",sys->stg_no,sys->rom_no,
            (unsigned long long)options_generation,sys->tk_flg);
    }
    return 1;
refused:
    if(!options_failure)options_required("Options complete source task service required");
    monitor_failure=options_failure;
    fprintf(stderr,"Native boundary failure: boundary=options.source caller=bhSysCallOption "
        "room=%d/%d frame=%d tick=%u task=16 script_pc=0x%x generation=%llu mode=%d level=%d "
        "partial_writes=retained replay=refused reason=%s\n",sys->stg_no,sys->rom_no,sys->eor_ct,
        event_runtime.timer,event_runtime.pc,(unsigned long long)options_generation,
        options_work.Mode2,options_work.OptLevel,options_failure);
    return 0;
}
int recvx_monitor_options_frame(const RecvxOptionsFrame **frame) {
    if(!frame)return 0;
    *frame=options_active && options_ready ? &options_frame : NULL;return *frame!=NULL;
}
