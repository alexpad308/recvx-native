/* Native service boundary for the generated PS2 fileview family.
 * FV_WORK owns reader control. No persistent handwritten page controller. */
static int file_book_nodes(const RecvxItemDisplayResource *r,unsigned nodes[4]) {
    if(!r || r!=pickup_display_resource || pickup_display_id!=139u ||
       r->display_resource_id!=139u || !r->pose ||
       r->model.object_count<4u || r->model.object_count>256u) {
        file_source_failure="FileSelect book resource owner malformed/required";return 0;
    }
    nodes[0]=0;nodes[1]=r->pose[0].child;
    for(unsigned i=1;i<4u;++i) {
        if(nodes[i]>=r->model.object_count) {
            file_source_failure="FileSelect book hierarchy malformed";return 0;
        }
        for(unsigned j=0;j<i;++j)if(nodes[i]==nodes[j]) {
            file_source_failure="FileSelect book hierarchy cycle malformed";return 0;
        }
        if(i<3u)nodes[i+1]=r->pose[nodes[i]].sibling;
    }
    return 1;
}
static int file_check_flag(const unsigned *flags,unsigned bit) {
    return (flags[bit/32]&(0x80000000u>>(bit&31)))!=0;
}
static void file_set_flag(unsigned *flags,unsigned bit) {
    flags[bit/32] |= 0x80000000u>>(bit&31);
}
static void file_clear_flag(unsigned *flags,unsigned bit) {
    flags[bit/32] &= ~(0x80000000u>>(bit&31));
}
/* Item 7 covers both ammunition types. Only item 10 owns event bit
 * 74. The original command tiles 11/12 show the current burst/single mode. */
static int fire_mode_item(unsigned item) {
    return item==7u || item==10u;
}
static int fire_mode_single(unsigned item) {
    return item==7u ? !crossbow_triple : file_check_flag(sys->event_flags,74u);
}
static void fire_mode_toggle(unsigned item) {
    if(item==7u)crossbow_triple=!crossbow_triple;
    else if(item==10u) {
        if(fire_mode_single(item))file_clear_flag(sys->event_flags,74u);
        else file_set_flag(sys->event_flags,74u);
    }
}
static signed char fire_mode_tile(unsigned item) {
    return (signed char)(fire_mode_single(item) ? 12 : 11);
}
static unsigned file_command_index(const MonitorInventoryWork *st) {
    /* Keep the original Use handler and the handgun order intact. */
    if(st->itemid==7u && st->maincsr>=3u)return 7u-st->maincsr;
    return st->maincsr;
}
static void file_sound(int bank,int program) {
    CallSystemSe(bank,program);
    if(!recvx_system_sound_healthy())
        file_source_failure="FileView CallSystemSe delivery required";
}
static int file_release_inventory(void) {
    if(!monitor_inventory_source_retire()) {
        file_source_failure=monitor_failure;return 0;
    }
    return 1;
}
static int file_release_wallpaper(void) {
    if(!model_textures_publish || model_textures_publish(model_textures_context,5,NULL,0)) {
        file_source_failure="FileView wallpaper texture retirement required";return 0;
    }
    file_gpu_count=0;file_page_visible=0;
    memset(&file_parts_frame,0,sizeof(file_parts_frame));
    return 1;
}
/* SbsTextureInit owns palette backup and FV_WORK flags. Native resources were
 * decoded by Monitor mode5; its texture binder publishes after palette push. */
static int file_sbs_push_palette(void) {
    RecvxInventoryPalettes staged=source_palettes;staged.active=0;
    const int production=inventory_read.data!=NULL;
    if(!inventory_resource || !source_palettes.active || inventory_palettes.active ||
       (production ? (!inventory_read.complete || !sys || (sys->mn_md&0xffffu)!=0x305u ||
           inventory_read.generation!=room_resource_generation || inventory_resource->count) :
           (!inventory_resource->count || inventory_gpu_count!=inventory_resource->count)) ||
       recvx_inventory_palettes_push(&staged,&inventory_resource->palettes)) {
        file_source_failure="SbsTextureInit palette backup required";return 0;
    }
    /* Production resource has only raw bytes here: palette backup precedes
     * the source parser's first CLUT write in the original texture binder. */
    inventory_palettes=staged;return 1;
}
static int file_bind_inventory_resource(const char *reason) {
    if(inventory_registrations && inventory_registration_generation!=room_resource_generation) {
        file_source_failure="Inventory source list generation required";return 0;
    }
    if(inventory_read.data && !monitor_inventory_bind_read())return 0;
    if(!inventory_resource || !inventory_resource->count || inventory_resource->count>5u ||
       (inventory_gpu_count!=inventory_resource->count && recvx_monitor_prepare_inventory())) {
        file_source_failure=reason;return 0;
    }
    for(unsigned i=0;i<inventory_resource->count;++i)
        inventory_work.subtx[i]=&inventory_resource->textures[i];
    inventory_work.subtx_list.nbTexture=(int)inventory_resource->count;
    return 1;
}
static int file_status_bind_inventory(void) {
    return file_bind_inventory_resource("StatusInit inventory texture publication required");
}
static int file_sbs_bind_inventory(void) {
    return file_bind_inventory_resource("SbsTextureInit inventory publication required");
}
static int file_restore_cursor(unsigned char *saved);
static int file_close_allocation(void) {
    FileReadSpan *span=&file_read_spans[1];
    if(!span->bytes || inventory_work.ssp!=span->bytes) {
        file_source_failure="ItemTaskCheck fileview allocation owner required";return 0;
    }
    return file_restore_cursor(inventory_work.ssp);
}
static int file_read_entry(unsigned entry,RecvxRange *range) {
    char name[20];RecvxRange archive_range;RecvxAfs archive;
    snprintf(name,sizeof(name),"ITEM%u.AFS",(sys->ss_flg&1u)?2:1);
    if(!source || !recvx_disc_find(source,name,&archive_range) ||
       !recvx_afs_open(source,archive_range,&archive) ||
       !recvx_afs_entry(source,&archive,entry,range) ||
       !range->size || range->size>16u*1024u*1024u) {
        file_source_failure="ReadFstx archive entry malformed/required";return 0;
    }
    return 1;
}
static int file_read_size(unsigned entry) {
    RecvxRange range;
    return file_read_entry(entry,&range)?(int)range.size:0;
}
static unsigned char *file_read_allocate(unsigned kind,int size) {
    if(kind>1u || size<=0 || size>16*1024*1024 || file_read_spans[kind].bytes ||
       file_read_spans[1].rewound) {
        file_source_failure="ReadFstx allocation owner malformed";return NULL;
    }
    unsigned char *bytes=bhGetFreeMemory(size,32);
    file_read_spans[kind]=(FileReadSpan){bytes,(size_t)size,0,0,0};
    return bytes;
}
static int file_read_span_valid(const FileReadSpan *span) {
    unsigned char *validated=NULL;
    /* FileExit01 rewinds before ReadFstx case8 in the same ControlFileView.
     * No allocator runs between these original call sites. The saved bytes
     * survive until bind and the second, mode02=0 rewind below. */
    if(span==&file_read_spans[1] && span->rewound)
        return span->bytes && span->size && span->size<=span->capacity &&
            fvwork.mode_02==8 && sys->memp==inventory_work.sspb;
    if(!span->bytes || recvx_title_state_prepare_rewind(span->bytes,&validated))return 0;
    const uintptr_t cursor=(uintptr_t)sys->memp,begin=(uintptr_t)validated;
    return span->capacity<=cursor-begin && span->size<=span->capacity;
}
static int file_read_request(unsigned kind,unsigned entry,unsigned char *bytes) {
    if(kind>1u){file_source_failure="ReadFstx request kind malformed";return 0;}
    FileReadSpan *span=&file_read_spans[kind];RecvxRange range;
    if(bytes!=span->bytes || !file_read_span_valid(span) ||
       !file_read_entry(entry,&range) || range.size>span->capacity || file_read_pending) {
        if(!file_source_failure)file_source_failure="ReadFstx request span malformed";return 0;
    }
    span->entry=entry;span->size=0;
    if(!recvx_disc_read(source,range,0,bytes,(size_t)range.size)) {
        file_source_failure="ReadFstx read truncated";return 0;
    }
    span->size=(size_t)range.size;file_read_pending=1;
    fprintf(stderr,"FileView source read: kind=%u entry=%u bytes=%zu capacity=%zu "
        "room=%d/%d tick=%u generation=%llu load_serial=%llu owner=title-arena\n",
        kind,entry,span->size,span->capacity,sys->stg_no,sys->rom_no,event_runtime.timer,
        (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial);
    return 1;
}
static int file_read_status(void) { return file_read_pending?1:0; }
static int file_bind_wallpaper(RecvxFileTexList *list) {
    const FileReadSpan *span=&file_read_spans[0];RecvxInventoryFilePage page;
    if(!file_read_span_valid(span) || !span->size || fvwork.fsp!=span->bytes ||
       recvx_ps2_inventory_file_page((unsigned)fvwork.filenum,0,sys->event_flags,32,&page) ||
       page.wallpaper!=span->entry || monitor_prepare_manual(&page,span->bytes,span->size) ||
       !file_resource || !model_textures_publish || !file_resource->count || file_resource->count>5u) {
        file_source_failure="FileView wallpaper read/decode owner malformed/required";return 0;
    }
    const RecvxModelTexture *textures[5];
    for(unsigned i=0;i<file_resource->count;++i)textures[i]=&file_resource->textures[i];
    if(model_textures_publish(model_textures_context,5,textures,file_resource->count)) {
        file_source_failure="FileView wallpaper GPU publication required";return 0;
    }
    file_gpu_count=file_resource->count;
    list->nbTexture=(int)file_resource->count;
    return 1;
}
static int file_bind_inventory(void) {
    const FileReadSpan *span=&file_read_spans[1];RecvxInventoryResource *staged=NULL;
    if(!file_read_span_valid(span) || !span->size || span->entry!=145u ||
       inventory_work.ssp!=span->bytes || inventory_gpu_count) {
        file_source_failure="ReadFstx inventory read/decode owner malformed/required";return 0;
    }
    if(inventory_room_save) {
        if(!monitor_inventory_raw_prepare(span->bytes,span->size) || !monitor_inventory_source_bind()) {
            if(!file_source_failure)file_source_failure=monitor_failure;return 0;
        }
        for(unsigned i=0;i<inventory_resource->count;++i)
            inventory_work.subtx[i]=&inventory_resource->textures[i];
        inventory_work.subtx_list.nbTexture=(int)inventory_resource->count;return 1;
    }
    if(recvx_inventory_resource_create(span->bytes,span->size,&staged)) {
        file_source_failure="ReadFstx isolated inventory decode required";return 0;
    }
    const int result=monitor_publish_inventory_resource(staged);
    if(result) {
        recvx_inventory_resource_destroy(staged);
        file_source_failure="ReadFstx inventory GPU restoration required";return 0;
    }
    RecvxInventoryResource *previous=inventory_resource;
    inventory_resource=staged;inventory_gpu_count=staged->count;
    for(unsigned i=0;i<staged->count;++i)inventory_work.subtx[i]=&staged->textures[i];
    inventory_work.subtx_list.nbTexture=(int)staged->count;
    recvx_inventory_resource_destroy(previous);
    return 1;
}
static int file_restore_cursor(unsigned char *saved) {
    unsigned char *validated=NULL;
    if(recvx_title_state_prepare_rewind(saved,&validated)) {
        file_source_failure="FileView saved source cursor malformed";return 0;
    }
    if(item_display_load.arena && (uintptr_t)validated<
            (uintptr_t)item_display_load.arena+ITEM_DISPLAY_ARENA_BYTES) {
        file_source_failure="FileView rewind crosses item arena owner";return 0;
    }
    /* Decoded textures own copies; only raw transport spans are invalidated.
     * Reject a partial-span rewind before changing the original cursor. */
    for(unsigned i=0;i<2u;++i) {
        const FileReadSpan *span=&file_read_spans[i];
        if(span->bytes && (uintptr_t)validated>(uintptr_t)span->bytes &&
           (uintptr_t)validated-(uintptr_t)span->bytes<span->capacity) {
            file_source_failure="FileView rewind splits read allocation";return 0;
        }
    }
    for(unsigned i=0;i<2u;++i) {
        FileReadSpan *span=&file_read_spans[i];
        if(span->bytes && (uintptr_t)validated<=(uintptr_t)span->bytes) {
            if(i==1u && fvwork.mode_02==8 && saved==inventory_work.sspb) {
                span->rewound=1;continue;
            }
            if(i==0u)fvwork.fsp=NULL;else inventory_work.ssp=NULL;
            memset(span,0,sizeof(*span));
        }
    }
    file_read_pending=0;sys->memp=validated;return 1;
}
static unsigned *file_find_item(unsigned id) {
    if(!inventory_work.pip || id>UINT16_MAX) {
        file_source_failure="ItemSearch live owner malformed";return NULL;
    }
    return recvx_source_inventory_search(inventory_work.pip,(uint16_t)id);
}
static int file_erase_item(unsigned *item) {
    /* Validate host pointer provenance without relational comparisons of
     * potentially unrelated C pointers; source receives only a proven slot. */
    const uintptr_t base=(uintptr_t)inventory_work.pip;
    const uintptr_t address=(uintptr_t)item;
    if(!inventory_work.pip || !item || address<base+sizeof(uint32_t) ||
       address-base>=12u*sizeof(uint32_t) || (address-base)%sizeof(uint32_t)) {
        file_source_failure="FileExit01 item pointer malformed";return 0;
    }
    /* Clear/decrement remain visible even if the later source sort rejects. */
    if(!monitor_erase_bag_item(inventory_work.pip,
        (unsigned)((address-base)/sizeof(uint32_t)),inventory_work.flgchk,&inventory_work.sakai)) {
        file_source_failure="FileExit01/EraseItem/ItemSort live malformed";return 0;
    }
    return 1;
}
static int file_manual_item_slot(unsigned offset) {
    /* FileExit01 scans four 16-word banks followed by the common box. */
    const unsigned slot=offset%16u;
    return offset<192u && (offset>=64u || (slot>=1u && slot<12u));
}
static int file_erase_manual(unsigned offset) {
    if(offset>=64u) {
        sys->itm[offset]=0;
        return 1;
    }
    const unsigned slot=offset%16u;
    uint32_t *const bag=sys->itm+(offset-slot);
    if(bag==inventory_work.pip)return file_erase_item(bag+slot);
    /* Never project the active actor's flags or menu boundary into another bag. */
    uint16_t boundary=0;
    if(!monitor_erase_bag_item(bag,slot,0,&boundary)) {
        file_source_failure="FileExit01 inactive manual inventory malformed";return 0;
    }
    return 1;
}
static int file_set_message(unsigned id) {
    RecvxSystemMessageTables tables;
    if(recvx_message_system_tables(message_data,message_size,&tables) ||
       recvx_message_set_system(tables.messages,tables.messages_size,id,&message_runtime,
         &sys->state_flags,&sys->cb_flg)) {
        file_source_failure="FileGetWait collection message required";return 0;
    }
    return 1;
}
static int file_draw_page(unsigned message,float x) {
    RecvxSystemMessageTables tables;
    if(recvx_message_system_tables(message_data,message_size,&tables) ||
       recvx_message_static_draw(tables.messages,tables.messages_size,message,x,64,0,2048,&file_page_draws)) {
        file_source_failure="FileView page message malformed/unsupported";return 0;
    }
    file_draw_message=message;
    file_draw_text_x=x;
    file_page_visible=(message>=280u && fvwork.mode_00==2);
    return 1;
}
static int file_display_service(int result,const char *reason) {
    if(!result)return 1;
    file_source_failure=reason;return 0;
}
static int file_display_publish(RecvxItemDisplayResource *r) {
    if(!r || !model_textures_publish || !r->texture_count || r->texture_count>8u) {
        file_source_failure="Model_Read_Set texture owner required";return 0;
    }
    const RecvxModelTexture *textures[8];
    for(unsigned i=0;i<r->texture_count;++i)textures[i]=&r->textures[i];
    if(model_textures_publish(model_textures_context,4,textures,r->texture_count)) {
        file_source_failure="Model_Read_Set texture publication required";return 0;
    }
    pickup_display_gpu_count=r->texture_count;return 1;
}
static int file_draw_name(unsigned id,float x,float y) {
    RecvxSystemMessageTables tables;
    if(recvx_message_system_tables(message_data,message_size,&tables) ||
       recvx_message_item_name(tables.names,tables.names_size,id,x,y,2048,&file_title_draws)) {
        file_source_failure="FileSelect title message malformed/unsupported";return 0;
    }
    return 1;
}
#include "item_draw_host.inc"
static int file_main_request(void) {
    const int result=monitor_request_item_display(139,0);
    if(result) {
        file_source_failure="MainCommand item139 request malformed/required";
        return 0;
    }
    return 1;
}
static int file_main_close(MonitorInventoryWork *st) {
    float centers[12][6];
    if(st!=&inventory_work || !monitor_inventory_prepare_close(centers)) {
        file_source_failure=monitor_failure?monitor_failure:"MainCommand close owner required";
        return 0;
    }
    fv_StatusCancel(st);
    return 1;
}
static int file_combination_weapon(MonitorInventoryWork *st,unsigned slot);
static int file_combination_recipe(MonitorInventoryWork *st);
static int file_combination_operands(MonitorInventoryWork *st,const unsigned *moto,
    const unsigned *aite,const char *function);
static int file_box_recipe(unsigned index);
static int file_command_use(MonitorInventoryWork *st);
static const uint8_t *file_use_floor(void);
static int file_use_close(MonitorInventoryWork *st);
static int file_use_pulse_init(MonitorInventoryWork *st);
static void file_use_spray_increment(void);
static int file_pickup_special(MonitorInventoryWork *st);
static int file_pickup_heal(MonitorInventoryWork *st);
static int file_pickup_weapon(MonitorInventoryWork *st,unsigned slot);
static int file_pickup_slot(MonitorInventoryWork *st,unsigned slot);
static int file_pickup_insert(MonitorInventoryWork *st,unsigned scan,unsigned resident,unsigned capacity);
static int file_command_request(MonitorInventoryWork *st,unsigned display_id);
static int file_command_display_id(MonitorInventoryWork *st,unsigned short *id);
static int monitor_inventory_combination_tick(void);
typedef struct FileBoxPoint {float x,y;} FileBoxPoint;
typedef union FileBoxColor {uint32_t word;struct {uint8_t b,g,r,a;} argb;} FileBoxColor;
typedef struct FileBoxPointColor {FileBoxPoint *p;FileBoxColor *col;void *tex;unsigned num;} FileBoxPointColor;
static void file_box_lines(MonitorInventoryWork *st,const FileBoxPointColor *lines,unsigned count)
{
    if(count>3u){file_source_failure="ItemBox border capacity malformed";return;}
    st->box_border_count=count;
    for(unsigned i=0;i<count;++i){
        st->box_border_y[i]=lines->p[2u*i].y;
        st->box_border_colors[i][0]=lines->col[2u*i].word;
        st->box_border_colors[i][1]=lines->col[2u*i+1u].word;
    }
}
static int file_pulse_texture(MonitorInventoryWork *st,const RecvxInventoryPulseVertex *vertices,
    unsigned count,unsigned texture,unsigned flags);
static int file_pulse_backing(MonitorInventoryWork *st,const RecvxFilePoint2 *positions,
    const RecvxFilePackedColor *colors,float priority,unsigned attributes,unsigned texture);
static int file_decoration_poly(MonitorInventoryWork *st,const RecvxFilePoint2 *positions,
    const RecvxFilePackedColor *colors,const RecvxFilePackedColor *uv,
    float priority,unsigned attributes,unsigned texture);
static int file_window_poly(RecvxInventoryPulseDraw *draw,const RecvxFilePoint2 *positions,
    const RecvxFilePackedColor *colors,float priority,unsigned attributes,unsigned texture);
typedef struct FileSourceSprite {
    struct {float x,y,z;} p;
    float sx,sy;
    int ang;
    const void *tlist;
    const RecvxInventoryMenuAtlas *tanim;
} FileSourceSprite;
_Static_assert((signed char)-1 < 0 && sizeof(((RecvxFilePart *)0)->anim)==1u,
    "PARTS anim is one signed byte; terminator is -1");
_Static_assert(sizeof(RecvxFilePart)==0x30u && offsetof(RecvxFilePart,ang)==0xcu &&
    offsetof(RecvxFilePart,col)==0x1cu,"Original pointer-free PARTS size/offsets");
_Static_assert(offsetof(FileSourceSprite,p)==0u && offsetof(FileSourceSprite,sx)==12u &&
    offsetof(FileSourceSprite,sy)==16u && offsetof(FileSourceSprite,ang)==20u,
    "Original sprite scalar prefix; native pointers are not serialized");
static int file_sprite_capture(RecvxInventoryShutterDraw *draw,const FileSourceSprite *sprite,
    int animation,float priority,unsigned attributes,const RecvxFileColor *color)
{
    if(!draw || !sprite || !sprite->tlist || !sprite->tanim || !color || animation<0 ||
       !isfinite(priority) || (attributes&~0x2fu) || !(attributes&0x20u) ||
       sprite->sx!=1.0f || sprite->sy!=1.0f)return 0;
    const RecvxInventoryMenuAtlas *atlas=&sprite->tanim[animation];
    draw->x=sprite->p.x-(float)atlas->cx;draw->y=sprite->p.y-(float)atlas->cy;
    draw->width=(float)atlas->sx;draw->height=(float)atlas->sy;
    draw->pivot_x=(float)atlas->cx;draw->pivot_y=(float)atlas->cy;
    draw->angle=(attributes&1u)?(float)sprite->ang*(360.0f/65536.0f):0.0f;
    /* njDrawSprite2D clamps priorities nearer than -1 before submission. */
    if(priority > -1.0f)priority=-1.0f;
    draw->priority=-priority;draw->sprite_attributes=attributes;draw->submitted=1;
    draw->u0=(float)atlas->u1;draw->u1=(float)atlas->u2;
    draw->v0=(float)atlas->v1;draw->v1=(float)atlas->v2;
    if(attributes&4u){const float value=draw->u0;draw->u0=draw->u1;draw->u1=value;}
    if(attributes&8u){const float value=draw->v0;draw->v0=draw->v1;draw->v1=value;}
    draw->color[0]=(attributes&2u)?color->r:1.0f;
    draw->color[1]=(attributes&2u)?color->g:1.0f;
    draw->color[2]=(attributes&2u)?color->b:1.0f;
    draw->color[3]=(attributes&2u)?color->a:1.0f;
    return 1;
}
/* ItemTaskCheck owns branches/flags; these services own only native effects. */
static int file_task_screen(NJS_SCREEN *screen) {
    if(!screen || !isfinite(screen->dist) || !isfinite(screen->w) || !isfinite(screen->h) ||
       !isfinite(screen->cx) || !isfinite(screen->cy) || screen->dist<=0.0f ||
       screen->w<=0.0f || screen->h<=0.0f) {
        file_source_failure="ItemTaskCheck screen malformed";return 0;
    }
    if(screen->dist!=500.0f ||
       !((screen->w==352.0f && screen->h==184.0f && screen->cx==235.0f && screen->cy==224.0f) ||
         (screen->w==640.0f && screen->h==480.0f && screen->cx==320.0f && screen->cy==240.0f))) {
        file_source_failure="ItemTaskCheck nondefault screen restoration required";return 0;
    }
    njSetScreen(screen);return 1;
}
static int file_task_aspect(float x,float y) {
    if(!isfinite(x) || !isfinite(y) || x<=0.0f || y<=0.0f) {
        file_source_failure="ItemTaskCheck aspect malformed";return 0;
    }
    /* ItemTaskCheck restores the authored BHD pair after a heat-room menu.
     * Keep menu1/1 and ordinary1.174/1 admission; no generic aspect fallback. */
    if(!((x==1.0f && y==1.0f) ||
         (x==1.174f && (y==1.0f || y==1.25f)))) {
        file_source_failure="ItemTaskCheck nondefault aspect restoration required";return 0;
    }
    njSetAspect(x,y);return 1;
}
static int file_task_stand(void) {
    char error[192]={0};
    if(!monitor_player_event_stand_live(error,sizeof(error)))return 1;
    file_source_failure="ItemTaskCheck original stand restoration required";
    fprintf(stderr,"ItemTaskCheck stand rejected: reason=%s partial_writes=retained\n",error);
    return 0;
}
static int file_task_reinitialize(unsigned char *saved) {
    unsigned char *validated=NULL;
    /* The source has already selected screen1/status200 and cleared its
     * completion/callback bits. Preserve those writes on every rejection. */
    if(saved!=inventory_work.subp || recvx_title_state_prepare_rewind(saved,&validated)) {
        file_source_failure="ItemTaskCheck reinitialize saved cursor malformed";return 0;
    }
    if(!inventory_resource || !inventory_resource->count ||
       inventory_gpu_count!=inventory_resource->count || !inventory_palettes.active ||
       !inventory_room_backup || !inventory_saved_memory ||
       inventory_work.subscreenmode!=1u || !(inventory_work.flgchk&2u) ||
       !(inventory_work.statusflg&0x200u) || inventory_work.flgtest>1u) {
        file_source_failure="ItemTaskCheck reinitialize session owner malformed";return 0;
    }
    /* Reentry keeps the menu session. FILE borrowers and outstanding Monitor
     * work need their own source lifetime; never use full-close teardown. */
    if(sys->mn_setct || monitor_dispatching || sys->mn_md ||
       sys->mn_mode0 || sys->mn_mode1 || sys->mn_mode2 || sys->mn_mode3 ||
       file_view_active || file_selection_active || file_gpu_count || file_read_pending ||
       (fvwork.afsmode&0xf80) || fvwork.fsp || inventory_work.ssp || item_display_load.failure ||
       file_read_spans[0].bytes || file_read_spans[1].bytes ||
       (!item_display_load.arena && (item_display_load.flags || item_display_load.bytes)) ||
       (item_display_load.arena && (uintptr_t)validated>(uintptr_t)item_display_load.arena)) {
        file_source_failure="ItemTaskCheck reinitialize StatusMain/borrower owner required";return 0;
    }
    if(!item_load_retire()) {
        file_source_failure=monitor_failure;return 0;
    }
    /* This is no longer a reserved arena after memp rewinds. The following
     * selected initializer owns source200 clearing and any new allocation. */
    memset(&item_display_load,0,sizeof(item_display_load));
    sys->memp=validated;
    inventory_work.status_initialized=0;
    fprintf(stderr,"Monitor ItemTaskCheck reinitialize: boundary=inventory.task.reinitialize "
        "caller=ItemTaskCheck room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
        "load_serial=%llu screen=0x%x flgtest=%u check=0x%x status=0x%08x "
        "gpu=%u/%u owner=source-next-case1 retirement=GPU/decode/arena partial_writes=retained\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
        inventory_work.subscreenmode,inventory_work.flgtest,inventory_work.flgchk,
        inventory_work.statusflg,inventory_gpu_count,pickup_display_gpu_count);
    return 1;
}
static int inventory_map_begin(void);
static int file_task_map(void) {
    /* ItemTaskCheck deliberately kept the menu textures on taskloop 0.
     * Retire only item display borrowers, retaining its arena for StatusInit. */
    if(!inventory_active || !inventory_resource || !inventory_resource->count ||
       inventory_gpu_count!=inventory_resource->count || !inventory_palettes.active ||
       !inventory_room_backup || !inventory_saved_memory || !item_display_load.arena ||
       file_view_active || file_selection_active || file_gpu_count || file_read_pending) {
        file_source_failure="ItemTaskCheck map return resources unavailable";return 0;
    }
    if(!item_load_retire() || !inventory_map_begin()) {
        file_source_failure=monitor_failure;return 0;
    }
    return 1;
}
static int file_task_render_target(void) {
    /* Original request survives until a real render-cut submission accepts it.
     * CPU menu teardown must not require a presentation callback on this tick. */
    if(!recvx_monitor_room_ready() || screen_effects.generation!=room_resource_generation) {
        file_source_failure="ItemTaskCheck render-target owner stale";return 0;
    }
    screen_effects.refresh=1;
    ++screen_effects.request_serial;
    return 1;
}
static int file_task_rewind(void) {
    unsigned char *validated=NULL;
    if(recvx_title_state_prepare_rewind(inventory_saved_memory,&validated)) {
        file_source_failure="ItemTaskCheck saved allocator cursor malformed";return 0;
    }
    /* Rewind invalidates source raw bytes/O_WORK: retire GPU and decoded
     * borrowers first, retaining any accepted retirement on later rejection. */
    if(!item_load_retire()) {
        file_source_failure=monitor_failure;return 0;
    }
    memset(&item_display_load,0,sizeof(item_display_load));
    memset(file_read_spans,0,sizeof(file_read_spans));
    fvwork.fsp=NULL;inventory_work.ssp=NULL;
    sys->memp=validated;
    return 1;
}
static int file_task_room_textures(void) {
    if(!model_textures_publish || !inventory_room_backup || !inventory_room_count ||
       inventory_room_count>RECVX_ROOM_GPU_TEXTURE_CAPACITY || !room_main_textures ||
       room_main_texture_generation!=room_resource_generation ||
       room_main_texture_count!=inventory_room_count) {
        file_source_failure="ItemTaskCheck room texture backing required";return 0;
    }
    if(!monitor_inventory_source_restore()) {
        file_source_failure=monitor_failure;return 0;
    }
    const RecvxModelTexture *textures[RECVX_ROOM_GPU_TEXTURE_CAPACITY];
    for(unsigned i=0;i<inventory_room_count;++i)textures[i]=&inventory_room_backup[i];
    if(model_textures_publish(model_textures_context,3,textures,inventory_room_count)) {
        file_source_failure="ItemTaskCheck room texture publication failed";return 0;
    }
    room_main_gpu_count=room_main_texture_count;inventory_room_save_restored=1;
    return 1;
}
static int file_task_apply_clip(const RecvxEventCameraClip *clip) {
    RecvxRoomCameraView reclipped,prepared;
    char error[192]={0};
    if(!clip || recvx_room_camera_reclip(&room_runtime.camera,-clip->near_z,-clip->far_z,&reclipped) ||
       recvx_room_camera_apply_clip(&reclipped,clip->volume_x,clip->volume_y,clip->ice,
           &prepared,error,sizeof(error))) {
        file_source_failure="ItemTaskCheck restored clip projection malformed";return 0;
    }
    njClipZ(clip->near_z,clip->far_z);
    room_runtime.camera=prepared;return 1;
}
static int file_task_clip(float near_z,float far_z) {
    /* bhSyukanModeSet keeps the Battle eye active even without a scope.
     * ItemTaskCheck restores depth after WeaponSet and the live stand. */
    const int battle_eye = recvx_camera_persistent_eye() && (sys->gm_flg & 0x1000040u) == 0x1000040u;
    const int scope = (sys->state_flags & 0x800000u) && !(sys->gm_flg & 0x1000000u);
    /* ItemTaskCheck can drain before the pickup script reaches InitCamSet.
     * Keep that live event pose until the script releases it. */
    const int battle_event=battle_eye && room_runtime.event_camera.valid &&
        room_runtime.event_camera.mode==0u && room_runtime.camera.valid;
    if ((sys->gm_flg & 0x40u) && ((!battle_eye && !scope) ||
        !room_runtime.static_camera.valid || (room_runtime.event_camera_active && !battle_event))) {
        file_source_failure="ItemTaskCheck special view restoration required";return 0;
    }
    if(!room_game_clip_valid || !isfinite(near_z) || !isfinite(far_z) ||
       near_z>=0.0f || far_z>=near_z) {
        file_source_failure="ItemTaskCheck room clip state malformed";return 0;
    }
    RecvxEventCameraClip clip;
    if(recvx_inventory_camera_clip((unsigned char)sys->stg_no,(unsigned char)sys->rom_no,
       (unsigned char)sys->rcase,0,sys->ts_flg,sys->gm_flg,player_stflg,
       (unsigned char)player_weapon,near_z,far_z,&clip)) {
        file_source_failure="ItemTaskCheck restored clip selector malformed";return 0;
    }
    if (battle_eye) {
        /* Only njClipZ runs here. Preserve the live eye or event pose, clip volume,
         * display crop and ice state, just as bhInitPlEyeCamera does. */
        RecvxRoomCameraView eye;
        if (recvx_room_camera_reclip(&room_runtime.camera,-clip.near_z,-clip.far_z,&eye)) {
            file_source_failure="ItemTaskCheck eye projection malformed";return 0;
        }
        njClipZ(clip.near_z,clip.far_z);
        room_runtime.camera=eye;
        return 1;
    }
    return file_task_apply_clip(&clip);
}
static int file_task_event_clip(int stage,int room,int variant,int event_camera) {
    if(!room_game_clip_valid) {
        file_source_failure="ItemTaskCheck room clip owner required";return 0;
    }
    RecvxEventCameraClip clip;
    if(recvx_inventory_camera_clip((unsigned char)stage,(unsigned char)room,
       (unsigned char)variant,(unsigned short)event_camera,sys->ts_flg,sys->gm_flg,
       player_stflg,(unsigned char)player_weapon,room_game_clip.near_z,room_game_clip.far_z,&clip)) {
        file_source_failure="ItemTaskCheck event clip selector malformed";return 0;
    }
    return file_task_apply_clip(&clip);
}
static int file_task_fog(uint32_t color) {
    if(movie_fog>0 && !room_runtime.published_fog.valid) {
        file_source_failure="ItemTaskCheck room fog table restoration required";return 0;
    }
    room_runtime.published_fog.color=color;return 1;
}
static int file_task_pop_palette(void) {
    RecvxInventoryPalettes restored=inventory_palettes;
    if(inventory_palettes.active!=1 || recvx_inventory_palettes_pop(&restored)) {
        file_source_failure="ItemTaskCheck palette pop malformed";return 0;
    }
    if(!palette_publish || palette_publish(palette_context,restored.words,restored.known,1024)) {
        file_source_failure="ItemTaskCheck palette publication failed";return 0;
    }
    source_palettes=restored;source_palettes.active=1;
    inventory_palettes=restored;return 1;
}
static int file_task_control_retired(void) {
    if(inventory_work.subscreenmode==0x40u) {
        /* Map suspends the menu. It does not restore room textures or camera. */
        if(!(sys->state_flags&0x40000u) || (sys->ts_flg&0x400u) ||
           pickup_display_resource || pickup_display_gpu_count) {
            file_source_failure="ItemTaskCheck map handoff inconsistent";return 0;
        }
        return 1;
    }
    /* Control3D(0) disables item selection. No item draw survives this call;
     * original nonzero/inherited Ninja state is not implemented by a setter. */
    if(pickup_display_resource || pickup_display_gpu_count || item_display_load.arena ||
       inventory_gpu_count || inventory_palettes.active) {
        file_source_failure="ItemTaskCheck render/resource retirement required";return 0;
    }
    if ((sys->gm_flg & 0x40u) && (sys->state_flags & 0x800000u) &&
        (!(sys->gm_flg & 0x1000000u) || recvx_camera_persistent_eye()) &&
        player_actor.mode[0] == 1u && !player_actor.mode[1]) {
        /* The menu can replace obwp while Game is frozen. ItemTaskCheck
         * already restored stand, screen and palette at this point. */
        float ground[3];
        char error[192]={0};
        /* The scope action ended at stand. Keep permanent eye bits for
         * bhCheckCut(1), which retires the reticle and resets zoom. */
        if (!(sys->gm_flg & 0x1000000u)) sys->gm_flg &= ~0xc0u;
        sys->gm_flg |= 0x800u;
        if (monitor_camera_ground(ground,error,sizeof(error)) ||
            recvx_camera_check_player_cut_forced(&room_runtime,ground,player_actor.floor,
                &player_action_work,error,sizeof(error)) || (sys->gm_flg & 0x800u)) {
            file_source_failure="ItemTaskCheck scope CUT restoration required";
            fprintf(stderr,"Native boundary failure: boundary=camera.scope.menu-restore caller=ItemTaskCheck "
                "room=%d/%d generation=%llu frame=%d reason=%s\n",sys->stg_no,sys->rom_no,
                (unsigned long long)room_resource_generation,sys->eor_ct,error);
            return 0;
        }
        /* bhInitPlEyeCamera already published eye depth. Only an ordinary
         * CUT return replaces the saved GameNear/GameFar here. */
        if (!(sys->gm_flg & 0x40u)) {
            room_game_clip.near_z=-room_runtime.camera.clip_near;
            room_game_clip.far_z=-room_runtime.camera.clip_far;
            room_game_clip.volume_x=room_runtime.camera.clip_volume_x;
            room_game_clip.volume_y=room_runtime.camera.clip_volume_y;
            room_game_clip.ice=room_runtime.camera.clip_ice;
            njClipZ(room_game_clip.near_z,room_game_clip.far_z);
        }
    }
    file_view_active=0;file_selection_active=0;
    file_page_visible=0;file_title_draws.count=0;
    memset(&inventory_work.pulse_frame,0,sizeof(inventory_work.pulse_frame));
    memset(&inventory_work.decoration_frame,0,sizeof(inventory_work.decoration_frame));
    return 1;
}
static int file_task_release_menu(void) {
    if(!monitor_inventory_source_retire()) {
        file_source_failure=monitor_failure;return 0;
    }
    return 1;
}
static int monitor_inventory_name_tables(unsigned id,RecvxSystemMessageTables *tables);
static int monitor_inventory_name_failure(unsigned id,int result,const char *reason);
/* Call-time style and name submissions retain accepted source writes. */
static int file_name_scale(float x,float y,float cr)
{
    const int result=recvx_message_font_style_set(&inventory_name_style,x,y,cr);
    if(!result)return 1;
    file_source_failure="SpriteOnOff font scale malformed";return 0;
}
static int file_name_submit(const RecvxFilePoint2 *pos,unsigned id,float priority,unsigned packed)
{
    RecvxSystemMessageTables tables;
    if(!monitor_inventory_name_tables(id,&tables))return 0;
    if(!pos || !isfinite(priority) || inventory_name_style.submission==UINT32_MAX)
        return monitor_inventory_name_failure(id,RECVX_MESSAGE_MALFORMED,"inventory name call state malformed");
    inventory_name_style.priority=priority;++inventory_name_style.submission;
    RecvxMessageDrawList name={0};
    const int result=recvx_message_item_name_style(tables.names,tables.names_size,id,
        pos->x,pos->y,1024u,&inventory_name_style,&name);
    if(result)return monitor_inventory_name_failure(id,result,"inventory source name decode rejected");
    if(name.count>RECVX_MESSAGE_MAX_GLYPHS-inventory_name_draws.count)
        return monitor_inventory_name_failure(id,RECVX_MESSAGE_BUDGET,"inventory source name capacity exhausted");
    if(id==8u && RECVX_AXE_WORD(packed))
        for(unsigned i=0;i<name.count;++i)name.origins[i].axe_variant=1;
    const unsigned at=inventory_name_draws.count;
    memcpy(inventory_name_draws.glyphs+at,name.glyphs,name.count*sizeof(name.glyphs[0]));
    memcpy(inventory_name_draws.origins+at,name.origins,name.count*sizeof(name.origins[0]));
    memcpy(inventory_name_draws.styles+at,name.styles,name.count*sizeof(name.styles[0]));
    inventory_name_draws.count+=name.count;return 1;
}
/* Live player alias and selected slot are admitted exactly before source
 * identity reads. CursorSet also calls this service before its own reads. */
static int monitor_inventory_cursor_set_tick(void);
static int file_sprite_selected_admit(MonitorInventoryWork *st)
{
    if(sys && st==&inventory_work && (unsigned char)sys->ply_id<4u &&
       st->pip==sys->itm+(unsigned char)sys->ply_id*16u &&
       st->listcsr_0>=1u && st->listcsr_0<12u &&
       ((st->pip[st->listcsr_0]>>16)&255u)<156u)return 1;
    monitor_failure="SpriteOnOff selected inventory owner malformed";
    if(sys)fprintf(stderr,"Native boundary failure: boundary=inventory.sprite.identity caller=SpriteOnOff/CursorSet "
        "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu serial=%llu "
        "screen=0x%x mode=%u/%u subcsr=%u cursor=%u/%u item=%u status=0x%08x "
        "partial_writes=retained reason=%s\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
        inventory_work.subscreenmode,inventory_work.mode,inventory_work.testmode,
        inventory_work.subcsr,inventory_work.listcsr_0,inventory_work.listcsr_2,
        inventory_work.itemid,inventory_work.statusflg,monitor_failure);
    return 0;
}
/* Defined after generated source; declaration order is explicit for MSVC C. */
static int file_status_initialize(void);
static int file_status_box_initialize(void);
static int file_status_display_id(unsigned id);
static int file_status_display_request(void);
static int file_status_subpack(void);
static int monitor_inventory_cursor_move_tick(void);
static int monitor_inventory_main_command_tick(void);
static int monitor_inventory_command_tick(void);
static int monitor_inventory_item_view_tick(void);
static int monitor_inventory_ordinary_tick(void);
static int monitor_inventory_label_tick(void);
static int monitor_inventory_background_service(void);
static int monitor_inventory_command_erase_tick(void);
static int monitor_pickup_confirmation_tick(void);
static int monitor_box_tick(void);
static int monitor_inventory_motion_tick(void);
static int monitor_inventory_pulse_service(void);
static int monitor_inventory_window_tick(void);
static int monitor_inventory_decoration_service(void);
static int file_status_model_start(void);
static int file_status_model_set(void);
static int file_status_model_draw(void);
static int file_status_model_retire(void);
static int monitor_inventory_visibility_tick(void);
static int monitor_inventory_box_content_tick(void);
static int monitor_inventory_sort_tick(void);
static int monitor_inventory_box_icon_tick(void);
static int monitor_inventory_item_set_tick(void);
typedef struct FileSourcePoint2Color {
    RecvxFilePoint2 *p;
    RecvxFilePackedColor *col,*tex;
    unsigned num;
} FileSourcePoint2Color;
_Static_assert(sizeof(RecvxFilePoint2)==8u && sizeof(RecvxFilePackedColor)==4u,
    "Original polygon point/packed-color widths; native aggregate is not disk ABI");
static int file_poly_texture(int texture,unsigned attributes)
{
    /* Source binds a texture even for untextured polygons; only textured
     * submissions consume its data. Actual resource/GPU owners stay shared. */
    if(texture<0 || (attributes!=0x60u && attributes!=0x80000060u)) {
        file_source_failure="DrawPoly2D texture/attribute profile required";return 0;
    }
    if((attributes&0x80000000u) && (!inventory_resource || texture>=5 ||
       (unsigned)texture>=inventory_resource->count || inventory_gpu_count!=inventory_resource->count ||
       inventory_work.subtx_list.nbTexture!=(int)inventory_resource->count ||
       inventory_work.subtx[texture]!=&inventory_resource->textures[texture])) {
        file_source_failure="DrawPoly2D published texture owner required";return 0;
    }
    return 1;
}
static int file_poly_capture(RecvxInventoryPulseDraw *draw,const FileSourcePoint2Color *polygon,
    unsigned vertices,float priority,unsigned attributes)
{
    const int textured=(attributes&0x80000000u)!=0;
    if(!draw || draw->count || !polygon || !polygon->p || !polygon->col ||
       polygon->num!=1u || vertices!=4u || !isfinite(priority) ||
       (attributes!=0x60u && attributes!=0x80000060u) ||
       (textured ? !polygon->tex : polygon->tex!=NULL)) {
        file_source_failure="DrawPoly2D polygon capture required";return 0;
    }
    for(unsigned i=0;i<vertices;++i) {
        if(!isfinite(polygon->p[i].x) || !isfinite(polygon->p[i].y)) {
            file_source_failure="DrawPoly2D vertex malformed";return 0;
        }
        draw->vertices[i]=(RecvxInventoryPulseVertex){polygon->p[i].x,polygon->p[i].y,0,
            textured?polygon->tex[i].tex.u/256.0f:0,
            textured?polygon->tex[i].tex.v/256.0f:0,polygon->col[i].color,0};
    }
    draw->count=vertices;
    return 1;
}
static int file_quantity_part(RecvxFilePart *part,unsigned glyph);
#include "file_view.inc"

/* All offsets are applied before the original floor operation. The caller
 * retains PARTS ownership; generated source consumes only this stack copy. */
static int monitor_part_snapshot(const RecvxFilePart *part,
    const RecvxInventoryMenuAtlas *atlas,unsigned extent,float offset_x,float offset_y,
    const void *texture_list,RecvxInventoryShutterDraw *draw)
{
    if(!part || !atlas || !texture_list || !draw || part->anim<0 || (unsigned)part->anim>=extent ||
       !isfinite(offset_x) || !isfinite(offset_y))goto rejected;
    memset(draw,0,sizeof(*draw));
    RecvxFilePart local=*part;local.pos[0]+=offset_x;local.pos[1]+=offset_y;
    for(unsigned i=0;i<3u;++i)if(!isfinite(local.pos[i]))goto rejected;
    /* The original int conversion must be defined before the source call. */
    const float angle=182.04445f*(float)local.ang;
    if(!isfinite(angle) || angle < -2147483648.0f || angle >=2147483520.0f)goto rejected;
    const float colors[4]={local.col.a,local.col.r,local.col.g,local.col.b};
    for(unsigned i=0;i<4u;++i)if(!isfinite(colors[i]))goto rejected;
    if(fv_SpriteSet2D(draw,&local,atlas,texture_list)) {
        draw->source_center=part->cen_no;
        return 1;
    }
rejected:
    monitor_failure="SpriteSet2D PARTS/submission malformed or required";
    if(sys)fprintf(stderr,"Native boundary failure: boundary=inventory.sprite.source caller=StatusMain/SpriteSet2D "
        "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu serial=%llu "
        "screen=0x%x mode=%u/%u status=0x%08x viewcnt=%u item=%u resource=%u anim=%d extent=%u "
        "attributes=0x%x center=%u parts=%u offset=%.9g/%.9g partial_writes=retained\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
        inventory_work.subscreenmode,inventory_work.mode,inventory_work.testmode,inventory_work.statusflg,
        (unsigned)ViewCnt,inventory_work.itemid,pickup_display_resource?pickup_display_resource->display_resource_id:0u,
        part?(int)part->anim:-1,extent,part?(unsigned)part->atr:0u,part?(unsigned)part->cen_no:0u,
        part?(unsigned)part->parts_num:0u,offset_x,offset_y);
    return 0;
}

/* Existing inventory callers retain their texture owner and exact arguments. */
static int monitor_inventory_part_snapshot(const RecvxFilePart *part,
    const RecvxInventoryMenuAtlas *atlas,unsigned extent,float offset_x,float offset_y,
    RecvxInventoryShutterDraw *draw)
{
    return monitor_part_snapshot(part,atlas,extent,offset_x,offset_y,&inventory_work.subtx_list,draw);
}

/* Shared StatusMain PARTS repeat walk: both counters advance independently.
 * This produces derived draws; no source PARTS, center or animation is written. */
static int monitor_inventory_part_repeats(const RecvxFilePart *part,
    const RecvxInventoryMenuAtlas *atlas,unsigned extent,
    RecvxInventoryShutterDraw *draws,unsigned capacity,unsigned *count)
{
    if(!part || !atlas || !draws || !count || *count>capacity ||
       part->anim<0 || (unsigned)part->anim>=extent || part->cen_no>=12u ||
       !isfinite(part->move))return 0;
    RecvxFilePart repeated=*part;
    repeated.pos[0]+=cen_pos[part->cen_no][0];
    repeated.pos[1]+=cen_pos[part->cen_no][1];
    return fv_StatusPartRepeats(repeated,atlas,extent,draws,capacity,count);
}

/* Resource admission shared by inventory atlas PARTS consumers. Box quantity
 * palette selection remains with its distinct existing owner. */
static int monitor_inventory_atlas_repeats(const RecvxFilePart *part,
    const RecvxInventoryMenuAtlas *atlas,unsigned extent,
    RecvxInventoryShutterDraw *draws,unsigned *slots,unsigned capacity,unsigned *count)
{
    if(!part || !atlas || !draws || !slots || !count || part->anim<0 ||
       (unsigned)part->anim>=extent) {
        monitor_failure="StatusMain atlas PARTS malformed";return 0;
    }
    const int texture_id=atlas[(unsigned)part->anim].texid;
    if(texture_id<0 || !inventory_resource || (unsigned)texture_id>=inventory_resource->count ||
       inventory_gpu_count!=inventory_resource->count) {
        monitor_failure="StatusMain atlas published texture required";return 0;
    }
    const unsigned first=*count;
    if(!monitor_inventory_part_repeats(part,atlas,extent,draws,capacity,count))return 0;
    for(unsigned i=first;i<*count;++i)slots[i]=(unsigned)texture_id;
    return 1;
}

static int monitor_inventory_background_navigation_snapshot(RecvxInventoryDrawSnapshot *snapshot)
{
    if(!snapshot)return 0;
    /* Common background keeps its existing admission before the box branch.
     * PARTS07 color is updated only by the original BgColorInit/BGFade owners. */
    for(unsigned i=0;i<6u;++i) {
        const RecvxFilePart *part=&parts_07b[i];
        if(part->parts_num!=7u || !monitor_inventory_atlas_repeats(part,parts_07,4u,
                snapshot->background_parts,snapshot->background_texture_slots,15u,
                &snapshot->background_part_count))return 0;
    }
    /* Preserve the prior presentation-only tint clamp; source RGB is untouched. */
    for(unsigned i=0;i<snapshot->background_part_count;++i)
        for(unsigned axis=0;axis<3u;++axis) {
            float *value=&snapshot->background_parts[i].color[axis];
            *value=fmaxf(0.0f,fminf(1.0f,*value));
        }
    if(inventory_work.subscreenmode&4u)return 1; /* Box has no ordinary navigation. */
    static const unsigned order[7]={4,8,10,9,7,6,5};
    RecvxInventoryShutterDraw grouped[17];
    unsigned slots[17],count=0;
    for(unsigned i=0;i<7u;++i) {
        const RecvxFilePart *part=&parts_00b[order[i]];
        if(part->parts_num!=0u || !monitor_inventory_atlas_repeats(part,parts_00,8u,
                grouped,slots,17u,&count))return 0;
    }
    if(count!=17u){monitor_failure="StatusMain navigation repeat count malformed";return 0;}
    /* Existing immediate renderer interleaves upper/side/lower strips per cell;
     * retain that order while all geometry comes from the source repeat walk. */
    static const unsigned present[17]={0,1,2,3,4,5,9,13,6,10,14,7,11,15,8,12,16};
    for(unsigned i=0;i<17u;++i) {
        snapshot->navigation_parts[i]=grouped[present[i]];
        snapshot->navigation_texture_slots[i]=slots[present[i]];
    }
    snapshot->navigation_part_count=count;
    return 1;
}

/* Complete ItemSet owns fixed/list icon PARTS and atlas18. Validate the
 * existing inventory domain before its direct source table/index accesses. */
static int monitor_inventory_item_set_tick(void)
{
    if(!sys || (unsigned char)sys->ply_id>=4u ||
       inventory_work.pip!=sys->itm+(unsigned char)sys->ply_id*16u) {
        monitor_failure="ItemSet live inventory owner malformed";return 0;
    }
    const unsigned capacity=(sys->gm_flg&0x8000000u)?10u:8u;
    for(unsigned slot=1u,display=0u;display<capacity+1u;++slot) {
        const unsigned id=(inventory_work.pip[slot]>>16)&255u;
        if(id>=156u || (id && !recvx_source_inventory_item_types[id])) {
            monitor_failure="ItemSet item id/type malformed";
            fprintf(stderr,"Native boundary failure: boundary=inventory.itemset.source caller=SpriteOnOff/ItemSet "
                "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
                "mode=%u/%u screen=0x%x slot=%u display=%u item=%u capacity=%u partial_writes=retained\n",
                sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
                (unsigned long long)room_resource_generation,inventory_work.mode,inventory_work.testmode,
                inventory_work.subscreenmode,slot,display,id,capacity);
            return 0;
        }
        display+=(recvx_source_inventory_item_types[id]&0x100u)?2u:1u;
    }
    fv_ItemSet(&inventory_work,0);
    return 1;
}

static int monitor_inventory_item_icon_capture(const RecvxFilePart *part,
    RecvxInventoryShutterDraw *draw,unsigned *slot)
{
    if(!part || part->parts_num!=18u || part->anim<0 || part->anim>=16 || !draw || !slot) {
        monitor_failure="ItemSet icon selector malformed";return 0;
    }
    const RecvxInventoryMenuAtlas *atlas=&parts_18[(unsigned)part->anim];
    if(atlas->texid<0 || !inventory_resource ||
       (unsigned)atlas->texid>=inventory_resource->count || atlas->sx<=0 || atlas->sy<=0 ||
       atlas->u1<0 || atlas->v1<0 || atlas->u2<atlas->u1 || atlas->v2<atlas->v1 ||
       atlas->u2>256 || atlas->v2>256 ||
       !inventory_resource->textures[(unsigned)atlas->texid].info.width ||
       !inventory_resource->textures[(unsigned)atlas->texid].info.height) {
        monitor_failure="ItemSet icon atlas/resource malformed or required";return 0;
    }
    unsigned count=0;
    if(!monitor_inventory_atlas_repeats(part,parts_18,16u,draw,slot,1u,&count))return 0;
    if(count!=1u){monitor_failure="ItemSet icon repeat count malformed";return 0;}
    return 1;
}

static int monitor_inventory_item_icons_snapshot(RecvxInventoryDrawSnapshot *snapshot)
{
    if(!snapshot)return 0;
    if(inventory_work.subscreenmode&4u)return 1; /* Box keeps its source composition. */
    const RecvxFilePart *part=&parts_14b[1];
    /* ItemSet also authors item 0: its atlas cell is the empty STANDARD blue
     * backing. Source visibility, not item occupancy, owns submission. */
    if((part->atr&0x20u) &&
       !monitor_inventory_item_icon_capture(part,&snapshot->fixed_icon,
            &snapshot->fixed_icon_texture_slot))return 0;
    for(unsigned i=2u;i<16u;++i) {
        part=&parts_14b[i];
        if(part->anim==-1)return 1;
        if(!(part->atr&0x20u))continue;
        const unsigned index=snapshot->item_icon_count;
        if(index>=10u){monitor_failure="ItemSet icon count malformed";return 0;}
        if(!monitor_inventory_item_icon_capture(part,&snapshot->item_icons[index],
                &snapshot->item_icon_texture_slots[index]))return 0;
        if(inventory_work.pip && i<12u)
            snapshot->item_icons[index].axe_icon=RECVX_AXE_WORD(inventory_work.pip[i]);
        ++snapshot->item_icon_count;
    }
    monitor_failure="ItemSet icon terminator malformed";return 0;
}

/* BulletSet writes only live quantity arrays, reserving their -1 terminator.
 * Check at each source emission so earlier PARTS writes survive rejection. */
static int file_quantity_part(RecvxFilePart *part,unsigned glyph)
{
    const uintptr_t value=(uintptr_t)part;
    const uintptr_t ordinary=(uintptr_t)parts_19b,box=(uintptr_t)parts_21b;
    if(glyph<12u &&
       ((value>=ordinary && value<ordinary+39u*sizeof(*part) && (value-ordinary)%sizeof(*part)==0u) ||
        (value>=box && value<box+39u*sizeof(*part) && (value-box)%sizeof(*part)==0u)))return 1;
    file_source_failure="BulletSet quantity span/glyph malformed";
    return 0;
}

/* Original SpriteOnOff order: Kazu0 publishes bag quantities, ordinary Kazu1
 * terminates the inactive box quantity list, then ArmsSet appends equipment.
 * Generated KazuSet makes its otherwise undefined ordinary flg1 range empty;
 * the source call, terminator and earlier partial writes are retained. */
static int monitor_inventory_quantity_arms_tick(void)
{
    const unsigned capacity=(sys->gm_flg&0x8000000u)?10u:8u;
    const unsigned cursor=inventory_work.pip[0];
    if(cursor>capacity+1u)goto malformed;
    for(unsigned i=1u;i<capacity+2u;++i) {
        const unsigned id=(inventory_work.pip[i]>>16)&255u;
        if(id>=156u || (id && !recvx_source_inventory_item_types[id]))goto malformed;
    }
    if(cursor && ((inventory_work.pip[cursor]>>16)&255u) &&
       (parts_14b[cursor].anim!=(int)cursor || parts_14b[cursor].parts_num!=18u))goto malformed;
    file_source_failure=NULL;
    fv_KazuSet(&inventory_work,0);
    if(file_source_failure)goto source_failure;
    fv_KazuSet(&inventory_work,1);
    if(file_source_failure)goto source_failure;
    fv_ArmsSet(&inventory_work,player_weapon);
    if(file_source_failure)goto source_failure;
    return 1;
malformed:
    file_source_failure="KazuSet/ArmsSet ordinary item/cursor malformed";
source_failure:
    monitor_failure=file_source_failure;
    fprintf(stderr,"Native boundary failure: boundary=inventory.sprite.kazu.range dependency=inventory.quantity-arms.source caller=SpriteOnOff/KazuSet0/KazuSet1/ArmsSet "
        "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu load_serial=%llu mode=%u/%u screen=0x%x "
        "cursor=%u capacity=%u partial_writes=retained reason=%s\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,inventory_work.mode,inventory_work.testmode,
        inventory_work.subscreenmode,cursor,capacity,monitor_failure);
    return 0;
}

/* Palette and overlay split are derived only from source-authored PARTS.
 * No quantity, digit, position or equipment controller is reconstructed. */
static int monitor_inventory_quantity_arms_snapshot(RecvxInventoryDrawSnapshot *snapshot)
{
    if(!snapshot)return 0;
    if(inventory_work.subscreenmode&4u)return 1;
    if((parts_14b[0].atr&0x20u) &&
       !monitor_inventory_item_icon_capture(&parts_14b[0],&snapshot->equipped_icon,
            &snapshot->equipped_icon_texture_slot))return 0;
    snapshot->equipped_icon.axe_icon=(unsigned)recvx_monitor_axe(1);
    unsigned terminated=0,equipment=0;
    for(unsigned i=0;i<40u;++i) {
        const RecvxFilePart *part=&parts_19b[i];
        if(part->anim==-1){terminated=1;break;}
        if(part->parts_num!=20u || part->anim<0 || part->anim>=12 || !(part->atr&0x20u) ||
           (part->cen_no!=3u && part->cen_no!=4u && part->cen_no!=5u) ||
           !inventory_resource || inventory_resource->quantity_count!=4u) {
            monitor_failure="BulletSet quantity PARTS/resource malformed or required";return 0;
        }
        if(part->cen_no==3u)equipment=1;
        else if(equipment){monitor_failure="ArmsSet quantity order malformed";return 0;}
        else ++snapshot->quantity_list_count;
        unsigned count=0,slot=0;
        if(!monitor_inventory_atlas_repeats(part,parts_20,16u,
            &snapshot->quantities[i],&slot,1u,&count))return 0;
        if(count!=1u){monitor_failure="BulletSet quantity repeat malformed";return 0;}
        switch(part->color&0x17u) {
        case 0:slot=0;break;
        case 1:slot=5;break;
        case 2:slot=6;break;
        case 4:slot=8;break;
        case 16:slot=7;break;
        default:monitor_failure="BulletSet quantity palette malformed";return 0;
        }
        if(slot>=9u || (slot<5u && slot>=inventory_resource->count) ||
           (slot>=5u && inventory_resource->quantity_count!=4u)) {
            monitor_failure="BulletSet palette resource required";return 0;
        }
        snapshot->quantity_texture_slots[i]=slot;
        ++snapshot->quantity_count;
    }
    if(!terminated){monitor_failure="BulletSet quantity terminator malformed";return 0;}
    return 1;
}

/* Read the single original cursor PARTS/atlas owner; no projection/writeback. */
static int monitor_inventory_cursors_snapshot(RecvxInventoryDrawSnapshot *snapshot)
{
    if(!snapshot)return 0;
    unsigned count=0;
    if(snapshot->combination_cursor_count!=0u && snapshot->combination_cursor_count!=2u)
        goto malformed;
    count=snapshot->combination_cursor_count?2u:(snapshot->cursor_visible?1u:0u);
    for(unsigned i=0;i<count;++i) {
        const RecvxFilePart *part=&parts_09b[i];
        if((part->anim!=0 && part->anim!=2) || parts_15[(unsigned)part->anim].sx<=0 ||
           parts_15[(unsigned)part->anim].sx>144)goto malformed;
        unsigned captured=0;
        if(part->parts_num!=15u || !monitor_inventory_atlas_repeats(part,parts_15,8u,
                &snapshot->cursor_draws[i],&snapshot->cursor_texture_slots[i],1u,&captured) ||
           captured!=1u)goto malformed;
    }
    return 1;
malformed:
    if(!monitor_failure)monitor_failure="StatusMain cursor PARTS owner malformed";
    fprintf(stderr,"Native boundary failure: boundary=inventory.cursor.draw-source caller=StatusMain/CursorSet/ItemCombination "
        "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu mode=%u/%u screen=0x%x "
        "subcsr=%u cursors=%u primary=%u partial_writes=retained reason=%s\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,inventory_work.mode,inventory_work.testmode,
        inventory_work.subscreenmode,inventory_work.subcsr,snapshot->combination_cursor_count,
        snapshot->cursor_visible,monitor_failure);
    return 0;
}

/* ItemModelCheck/FileViewMain own colors; SpriteOnOff owns atr visibility.
 * Retain the existing native panel composition while reading the same PARTS. */
static int monitor_inventory_inspection_hints_snapshot(RecvxInventoryDrawSnapshot *snapshot)
{
    if(!snapshot)return 0;
    if(file_view_active || file_selection_active || (inventory_work.subscreenmode&4u) ||
       inventory_work.mode!=8u)return 1;
    for(unsigned i=0;i<4u;++i) {
        const RecvxFilePart *part=&parts_10b[11u+i];
        if(!(part->atr&0x20u))continue;
        if(!pickup_display_resource || !pickup_display_gpu_count ||
           pickup_display_gpu_count!=pickup_display_resource->texture_count)goto malformed;
        unsigned captured=0;
        if(part->parts_num!=9u || part->cen_no!=2u || part->anim!=17 ||
           !monitor_inventory_atlas_repeats(part,parts_09,23u,
                &snapshot->inspection_parts[snapshot->inspection_part_count],
                &snapshot->inspection_texture_slots[snapshot->inspection_part_count],
                1u,&captured) || captured!=1u)goto malformed;
        ++snapshot->inspection_part_count;
    }
    return 1;
malformed:
    if(!monitor_failure)monitor_failure="ItemModelCheck hint PARTS/resource malformed or required";
    if(sys)fprintf(stderr,"Native boundary failure: boundary=inventory.inspection-hints.source caller=StatusMain/ItemModelCheck "
        "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu serial=%llu "
        "screen=0x%x mode=%u/%u status=0x%08x item=%u resource=%u count=%u "
        "partial_writes=retained reason=%s\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
        inventory_work.subscreenmode,inventory_work.mode,inventory_work.testmode,inventory_work.statusflg,
        inventory_work.itemid,pickup_display_resource?pickup_display_resource->display_resource_id:0u,
        snapshot->inspection_part_count,monitor_failure);
    return 0;
}

/* Source SidePackSet has already updated this frame's live geometry.
 * Preserve the immediate command overlay split after source parts0..3. */
static int monitor_inventory_list_frame_snapshot(RecvxInventoryDrawSnapshot *snapshot)
{
    if(!snapshot)return 0;
    if(inventory_work.subscreenmode&4u)return 1;
    for(unsigned i=0;i<15u;++i) {
        const RecvxFilePart *part=&parts_04b[i];
        const RecvxInventoryMenuAtlas *atlas=NULL;
        unsigned extent=0;
        if(part->parts_num==2u){atlas=parts_02;extent=8u;}
        else if(part->parts_num==3u){atlas=parts_03;extent=16u;}
        else {monitor_failure="StatusMain list frame atlas malformed";return 0;}
        if(!monitor_inventory_atlas_repeats(part,atlas,extent,snapshot->list_frame,
                snapshot->list_frame_texture_slots,24u,&snapshot->list_frame_count))return 0;
        if(i==3u)snapshot->list_frame_back_count=snapshot->list_frame_count;
    }
    return 1;
}

/* Existing ordinary panel admission remains until full SpriteOnOff closes.
 * Geometry comes from source groups2/3; box retains its separate composition. */
static int monitor_inventory_fixed_frames_snapshot(RecvxInventoryDrawSnapshot *snapshot)
{
    if(!snapshot)return 0;
    if(inventory_work.subscreenmode&4u)return 1;
    for(unsigned group=0;group<2u;++group) {
        const RecvxFilePart *parts=group?parts_03b:parts_02b;
        const unsigned size=group?6u:10u;
        RecvxInventoryShutterDraw *draws=group?snapshot->standard_frame:snapshot->equipment_frame;
        unsigned *slots=group?snapshot->standard_frame_texture_slots:snapshot->equipment_frame_texture_slots;
        unsigned *count=group?&snapshot->standard_frame_count:&snapshot->equipment_frame_count;
        const unsigned capacity=group?8u:16u;
        for(unsigned i=0;i<size;++i) {
            const RecvxFilePart *part=&parts[i];
            const RecvxInventoryMenuAtlas *atlas=NULL;
            unsigned extent=0;
            switch(part->parts_num) {
            case 2:atlas=parts_02;extent=8u;break;
            case 10:atlas=parts_10;extent=20u;break;
            case 11:atlas=parts_11;extent=4u;break;
            default:monitor_failure="StatusMain fixed frame atlas malformed";return 0;
            }
            if(!monitor_inventory_atlas_repeats(part,atlas,extent,draws,slots,capacity,count))return 0;
        }
    }
    return 1;
}

/* Keep existing ordinary panel admission until complete SpriteOnOff closes.
 * Source group5 owns description geometry; ArmsSet owns live group11. Capture
 * has no controller writes, resource borrows or box submissions. */
static int monitor_inventory_panel_backings_snapshot(RecvxInventoryDrawSnapshot *snapshot)
{
    if(!snapshot)return 0;
    if(inventory_work.subscreenmode&4u)return 1;
    RecvxInventoryShutterDraw grouped[32];
    unsigned slots[32],first[5],length[5],count=0,order[32],out=0;
    for(unsigned i=0;i<5u;++i) {
        const RecvxFilePart *part=&parts_05b[i];
        first[i]=count;
        if(part->parts_num!=4u || !monitor_inventory_atlas_repeats(part,parts_04,5u,
                grouped,slots,32u,&count))goto malformed;
        length[i]=count-first[i];
    }
    if(parts_05b[5].anim!=-1 || length[2]!=length[3])goto malformed;
    /* Preserve the existing immediate renderer's top/bottom interleaving.
     * All repeat lengths and positions come from source PARTS. */
    for(unsigned i=0;i<2u;++i)
        for(unsigned j=0;j<length[i];++j)order[out++]=first[i]+j;
    for(unsigned j=0;j<length[2];++j) {
        order[out++]=first[2]+j;
        order[out++]=first[3]+j;
    }
    for(unsigned j=0;j<length[4];++j)order[out++]=first[4]+j;
    if(out!=count)goto malformed;
    for(unsigned i=0;i<count;++i) {
        snapshot->description_panel[i]=grouped[order[i]];
        snapshot->description_panel_texture_slots[i]=slots[order[i]];
    }
    snapshot->description_panel_count=count;
    for(unsigned i=0;i<8u;++i) {
        const RecvxFilePart *part=&parts_11b[i];
        if(part->anim==-1)return 1;
        if(part->parts_num!=16u || !monitor_inventory_atlas_repeats(part,parts_16,16u,
                snapshot->equipment_backing,snapshot->equipment_backing_texture_slots,8u,
                &snapshot->equipment_backing_count))goto malformed;
    }
malformed:
    if(!monitor_failure)monitor_failure="StatusMain description/equipment PARTS malformed";
    fprintf(stderr,"Native boundary failure: boundary=inventory.panel-backings.source caller=StatusMain/ArmsSet "
        "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu mode=%u/%u screen=0x%x "
        "description=%u equipment=%u partial_writes=retained reason=%s\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,inventory_work.mode,inventory_work.testmode,
        inventory_work.subscreenmode,snapshot->description_panel_count,snapshot->equipment_backing_count,
        monitor_failure);
    return 0;
}

/* ItemCommand/TrigerSet own command frame geometry and visibility. Capture the
 * live records only; keep the existing immediate presenter's row interleaving. */
static int monitor_inventory_command_frame_snapshot(RecvxInventoryDrawSnapshot *snapshot)
{
    if(!snapshot)return 0;
    RecvxInventoryShutterDraw grouped[32];
    unsigned slots[32],first[13],length[13],count=0;
    for(unsigned i=0;i<13u;++i) {
        const RecvxFilePart *part=&parts_06b[i];
        first[i]=count;
        if(part->atr&0x20u) {
            if(part->parts_num!=5u || !monitor_inventory_atlas_repeats(part,parts_05,8u,
                    grouped,slots,32u,&count))return 0;
        }
        length[i]=count-first[i];
    }
    unsigned present[32],out=0;
    for(unsigned i=0;i<8u;++i)
        for(unsigned j=0;j<length[i];++j)present[out++]=first[i]+j;
    static const unsigned rails[3]={9,10,8};
    for(unsigned row=0;row<count;++row)
        for(unsigned k=0;k<3u;++k) {
            const unsigned i=rails[k];
            if(row<length[i])present[out++]=first[i]+row;
        }
    for(unsigned i=11u;i<13u;++i)
        for(unsigned j=0;j<length[i];++j)present[out++]=first[i]+j;
    if(out!=count){monitor_failure="StatusMain command frame repeat count malformed";return 0;}
    for(unsigned i=0;i<count;++i) {
        snapshot->command_frame[i]=grouped[present[i]];
        snapshot->command_frame_texture_slots[i]=slots[present[i]];
    }
    snapshot->command_frame_count=count;
    return 1;
}

static int monitor_inventory_status_border_snapshot(RecvxInventoryDrawSnapshot *snapshot)
{
    /* Keep the existing native presentation order until global OT closes.
     * Visibility admission stays with the existing common panel presenter. */
    static const unsigned order[14]={0,1,2,3,4,5,7,9,10,11,8,12,13,6};
    if(!snapshot)return 0;
    if(inventory_work.subscreenmode&4u)return 1; /* Box has its own composition. */
    for(unsigned i=0;i<14u;++i) {
        const RecvxFilePart *part=&parts_01b[order[i]];
        const RecvxInventoryMenuAtlas *atlas=NULL;
        unsigned extent=0;
        if(part->parts_num==1u){atlas=parts_01;extent=sizeof(parts_01)/sizeof(parts_01[0]);}
        else if(part->parts_num==11u){atlas=parts_11;extent=4u;}
        else return 0;
        if(!monitor_inventory_atlas_repeats(part,atlas,extent,snapshot->status_border,
                snapshot->status_border_texture_slots,48u,&snapshot->status_border_count))return 0;
    }
    return 1;
}

static int file_box_recipe(unsigned index)
{
    if(index+2u>=410u || fv_combidata[index+1u]<0 || fv_combidata[index+1u]>=156){
        file_source_failure="ItemBoxChange recipe range malformed";return 0;
    }
    return 1;
}
static unsigned monitor_box_capacity(void)
{return (sys->cb_flg&0x180000u)?32u:128u;}
static int monitor_box_admit(void)
{
    const unsigned offset=(sys->cb_flg&0x40000u)?
        ((sys->cb_flg&0x80000u)?192u:(sys->cb_flg&0x100000u)?224u:64u):64u;
    if(!(sys->cb_flg&0x40000u) || (sys->cb_flg&0x180000u)==0x180000u ||
       (unsigned char)sys->ply_id>=3u || inventory_work.bxp!=sys->itm+offset ||
       inventory_work.pip!=sys->itm+(unsigned char)sys->ply_id*16u ||
       inventory_work.ips1<0 || (unsigned)inventory_work.ips1>=monitor_box_capacity() || inventory_work.testmode>4u ||
       inventory_work.listcsr_0<1u || inventory_work.listcsr_0>=12u ||
       inventory_work.listcsr_2<1u || inventory_work.listcsr_2>=12u ||
       inventory_work.number< -19 || inventory_work.number>19 || inventory_work.pip[0]>=12u)
        goto invalid;
    for(unsigned i=0;i<monitor_box_capacity();++i)
        if(((inventory_work.bxp[i]>>16)&255u)>=156u)goto invalid;
    for(unsigned i=1;i<12u;++i)
        if(((inventory_work.pip[i]>>16)&255u)>=156u)goto invalid;
    return 1;
invalid:
    monitor_failure="inventory.box.owner: selector/storage/cursor malformed";
    fprintf(stderr,"Native boundary failure: boundary=inventory.box.owner dependency=itembox-family caller=ItemBox room=%d/%d tick=%u task=%d script_pc=0x%x generation=%llu callback=0x%08x offset=%u capacity=%u mode=%u/%u cursor=%u/%u index=%d scroll=%d partial_writes=retained\n",
        sys->stg_no,sys->rom_no,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,sys->cb_flg,offset,monitor_box_capacity(),
        inventory_work.mode,inventory_work.testmode,inventory_work.listcsr_0,inventory_work.listcsr_2,
        inventory_work.ips1,inventory_work.number);
    return 0;
}
static int monitor_box_tick(void)
{
    if(!monitor_box_admit())return 0;
    file_source_failure=NULL;
    if(inventory_work.testmode==2u && inventory_work.wait==0u &&
       !(sys->state_flags&0x200u) && (sys->pad_ps&0x800u)) {
        const unsigned id=(inventory_work.pip[inventory_work.listcsr_0]>>16)&255u;
        const unsigned box_id=(inventory_work.bxp[inventory_work.ips1]>>16)&255u;
        fprintf(stderr,"Inventory box transfer request: boundary=inventory.box.transfer caller=ItemBoxChange "
            "room=%d/%d frame=%d tick=%u generation=%llu callback=0x%08x offset=%u "
            "slot=%u box_index=%d item=%u type=0x%04x max=%u metal=%u box_item=%u "
            "decision=source-owned\n",
            sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,
            (unsigned long long)room_resource_generation,sys->cb_flg,
            (unsigned)(inventory_work.bxp-sys->itm),inventory_work.listcsr_0,
            inventory_work.ips1,id,(unsigned)recvx_source_inventory_item_types[id],
            (unsigned)recvx_source_inventory_item_max[id],
            (recvx_source_inventory_item_types[id]&0x400u)!=0,box_id);
    }
    fv_ItemBox(&inventory_work);
    if(file_source_failure){
        monitor_failure=file_source_failure;
        fprintf(stderr,"Native boundary failure: boundary=inventory.box.control dependency=itembox-family caller=ItemBox/ItemBoxChange room=%d/%d tick=%u task=%d script_pc=0x%x generation=%llu callback=0x%08x mode=%u/%u cursor=%u index=%d partial_writes=retained reason=%s\n",
            sys->stg_no,sys->rom_no,event_runtime.timer,event_runtime.task,event_runtime.pc,
            (unsigned long long)room_resource_generation,sys->cb_flg,inventory_work.mode,
            inventory_work.testmode,inventory_work.listcsr_0,inventory_work.ips1,file_source_failure);
        return 0;
    }
    return 1;
}
/* Admit the fixed source sentinel before executing its byte-index loop.
 * The loop alone owns status-group atr; consumers only read those attributes. */
static int monitor_inventory_visibility_tick(void)
{
    if(parts_10b[16].anim!=-1)goto malformed;
    for(unsigned i=0;i<16u;++i)if(parts_10b[i].anim==-1)goto malformed;
    fv_StatusVisibility(&inventory_work,item_display_load.resource_id);
    return 1;
malformed:
    monitor_failure="SpriteOnOff status PARTS sentinel malformed";
    fprintf(stderr,"Native boundary failure: boundary=inventory.status-visibility.source caller=SpriteOnOff "
        "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu serial=%llu "
        "screen=0x%x mode=%u/%u status=0x%08x resource=%u partial_writes=retained reason=%s\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
        inventory_work.subscreenmode,inventory_work.mode,inventory_work.testmode,inventory_work.statusflg,
        (unsigned)item_display_load.resource_id,monitor_failure);
    return 0;
}

/* SpriteOnOff reads this SYS.itm alias in every mode, before sorting.
 * No box cursor/item/scroll admission is required for this nonzero scan. */
static int monitor_inventory_box_content_tick(void)
{
    /* Read the source-selected alias rather than deriving another selection:
     * direct FILE case1 chooses64 before box callbacks are considered. */
    unsigned offset=0;
    if(inventory_work.bxp==sys->itm+64u)offset=64u;
    else if(inventory_work.bxp==sys->itm+192u)offset=192u;
    else if(inventory_work.bxp==sys->itm+224u)offset=224u;
    const unsigned capacity=((sys->cb_flg&0x40000u) && (sys->cb_flg&0x180000u))?32u:128u;
    if(!offset || offset+capacity>sizeof(sys->itm)/sizeof(sys->itm[0])) {
        monitor_failure="SpriteOnOff box-content storage owner malformed";
        fprintf(stderr,"Native boundary failure: boundary=inventory.box-content.source caller=SpriteOnOff "
            "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu serial=%llu "
            "screen=0x%x mode=%u/%u status=0x%08x callback=0x%08x offset=%u capacity=%u "
            "partial_writes=retained reason=%s\n",
            sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
            (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
            (unsigned)inventory_work.subscreenmode,(unsigned)inventory_work.mode,(unsigned)inventory_work.testmode,
            inventory_work.statusflg,sys->cb_flg,offset,capacity,monitor_failure);
        return 0;
    }
    fv_BoxContentSet(&inventory_work);
    return 1;
}

/* Original box-only icon slot precedes the shared ItemSet/SidePackSet slot.
 * Admit the existing box owner before the fallible source body; retain writes. */
static int monitor_inventory_box_icon_tick(void)
{
    if(!monitor_box_admit())return 0;
    file_source_failure=NULL;
    fv_ItemBoxIconSet(&inventory_work);
    if(file_source_failure){monitor_failure=file_source_failure;return 0;}
    return 1;
}

static int monitor_box_refresh(void)
{
    if(!monitor_box_admit())return 0;
    file_source_failure=NULL;
    fv_KazuSet(&inventory_work,0);
    if(file_source_failure){monitor_failure=file_source_failure;return 0;}
    fv_KazuSet(&inventory_work,1);
    if(file_source_failure){monitor_failure=file_source_failure;return 0;}
    fv_ArmsSet(&inventory_work,player_weapon);
    if(file_source_failure){monitor_failure=file_source_failure;return 0;}
    return 1;
}

static int monitor_box_snapshot(RecvxInventoryDrawSnapshot *snapshot)
{
    if(!monitor_box_admit())return 0;
    snapshot->box_active=1;
    snapshot->box_line_count=inventory_work.box_border_count;
    memcpy(snapshot->box_line_y,inventory_work.box_border_y,sizeof(snapshot->box_line_y));
    memcpy(snapshot->box_line_colors,inventory_work.box_border_colors,sizeof(snapshot->box_line_colors));
    /* StatusMain's itembox[] groups, excluding background (drawn by the
     * existing common presenter) and cursor (derived below). */
    const RecvxFilePart *groups[]={parts_04b,parts_05b,parts_11b,parts_15b,parts_16b,
        parts_17b,parts_18b,parts_21b,parts_03b,parts_14b,parts_19b,parts_20b};
    const unsigned counts[]={24,8,8,64,16,10,16,40,16,16,40,8};
    for(unsigned group=0;group<12u;++group)for(unsigned i=0;i<counts[group];++i){
        const RecvxFilePart *p=&groups[group][i];
        if(p->anim==-1)break;
        if(!(p->atr&0x20u))continue;
        const RecvxInventoryMenuAtlas *a=NULL;
        unsigned extent=0;
        switch(p->parts_num){
#define BOX_ATLAS(n) case n:a=parts_##n;extent=sizeof(parts_##n)/sizeof(parts_##n[0]);break
        case 0:a=parts_00;extent=sizeof(parts_00)/sizeof(parts_00[0]);break;
        case 1:a=parts_01;extent=sizeof(parts_01)/sizeof(parts_01[0]);break;
        case 2:a=parts_02;extent=sizeof(parts_02)/sizeof(parts_02[0]);break;
        case 3:a=parts_03;extent=sizeof(parts_03)/sizeof(parts_03[0]);break;
        case 4:a=parts_04;extent=sizeof(parts_04)/sizeof(parts_04[0]);break;
        case 6:case 11:case 17:a=parts_11;extent=4;break;
        case 9:a=parts_09;extent=sizeof(parts_09)/sizeof(parts_09[0]);break;
        BOX_ATLAS(10);BOX_ATLAS(12);BOX_ATLAS(13);BOX_ATLAS(16);
        BOX_ATLAS(18);BOX_ATLAS(20);BOX_ATLAS(21);
#undef BOX_ATLAS
        default:return 0;
        }
        const unsigned first=snapshot->box_part_count;
        if(!monitor_inventory_part_repeats(p,a,extent,snapshot->box_parts,256u,
                &snapshot->box_part_count))return 0;
        for(unsigned index=first;index<snapshot->box_part_count;++index) {
            snapshot->box_texture_slots[index]=(unsigned)a[(unsigned)p->anim].texid;
            /* Same circular window and slot mapping as ItemBoxIconSet,
             * ItemSet and ArmsSet. The packed variant survives each swap. */
            if(groups[group]==parts_20b && i<7u && p->parts_num==21u) {
                const unsigned mask=(sys->cb_flg&0x40000u) && (sys->cb_flg&0x180000u)?31u:127u;
                const unsigned slot=((unsigned)inventory_work.ipsdisp+i-3u)&mask;
                snapshot->box_parts[index].axe_icon=RECVX_AXE_WORD(inventory_work.bxp[slot]);
            } else if(groups[group]==parts_14b && i<12u && p->parts_num==18u) {
                snapshot->box_parts[index].axe_icon=i?RECVX_AXE_WORD(inventory_work.pip[i]):
                    (unsigned)recvx_monitor_axe(1);
            }
            if(p->parts_num==20u){
                switch(p->color&0x17u){
                case 1:snapshot->box_texture_slots[index]=5;break;
                case 2:snapshot->box_texture_slots[index]=6;break;
                case 4:snapshot->box_texture_slots[index]=8;break;
                case 16:snapshot->box_texture_slots[index]=7;break;
                default:break;
                }
            }
        }
    }
    return 1;
}
/* One checked text-resource seam for the complete source name caller.
 * Previously accepted source style/submissions survive a later rejection. */
static int monitor_inventory_name_failure(unsigned id,int result,const char *reason)
{
    monitor_failure=reason;
    fprintf(stderr,"Native boundary failure: boundary=inventory.name.source caller=SpriteOnOff/bhDispItemName "
        "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu serial=%llu "
        "screen=0x%x mode=%u/%u slot=%u item=%u name=%u status=0x%08x result=%d scale=%.3f/%.3f/%.3f priority=%.3f submission=%u glyphs=%u partial_writes=retained reason=%s\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
        (unsigned)inventory_work.subscreenmode,(unsigned)inventory_work.mode,(unsigned)inventory_work.testmode,
        (unsigned)inventory_work.listcsr_0,(unsigned)inventory_work.itemid,id,inventory_work.statusflg,result,
        inventory_name_style.scale_x,inventory_name_style.scale_y,inventory_name_style.scale_cr,
        inventory_name_style.priority,inventory_name_style.submission,inventory_name_draws.count,reason);
    return 0;
}
static int monitor_inventory_name_tables(unsigned id,RecvxSystemMessageTables *tables)
{
    if(!message_data)return monitor_inventory_name_failure(id,RECVX_MESSAGE_REQUIRED,"inventory name resource required");
    if(recvx_message_system_tables(message_data,message_size,tables))
        return monitor_inventory_name_failure(id,RECVX_MESSAGE_MALFORMED,"inventory name resource malformed");
    return 1;
}
static int monitor_inventory_names_tick(void)
{
    /* FILE titles keep their original owner. No name controller runs in a snapshot. */
    if(file_selection_active) return 1;
    if(inventory_work.subscreenmode==4u) {
        RecvxSystemMessageTables tables;
        if(!monitor_box_admit() || !monitor_inventory_name_tables(0u,&tables))return 0;
    }
    if((inventory_work.subscreenmode==2u || inventory_work.subscreenmode==4u ||
        inventory_work.subscreenmode==0x80u) &&
       (!inventory_work.pip || inventory_work.listcsr_0>=12u))
        return monitor_inventory_name_failure(0u,RECVX_MESSAGE_MALFORMED,"inventory source name cursor malformed");
    inventory_name_style.submission=0;
    if(!inventory_name_style.valid && !file_name_scale(1.0f,1.0f,1.0f))return 0;
    file_source_failure=NULL;
    if(!fv_SpriteNames(&inventory_work)) {
        if(file_source_failure)monitor_failure=file_source_failure;
        return 0;
    }
    inventory_name_generation=room_resource_generation;inventory_name_ready=1;
    return 1;
}

static int file_combination_weapon(MonitorInventoryWork *st,unsigned slot) {
    if(st!=&inventory_work || slot<1u || slot>=12u || !st->pip[slot] ||
       ((st->pip[slot]>>16)&255u)>=156u) {
        file_source_failure="ItemCombination WeaponSet slot malformed";return 0;
    }
    unsigned char modes[4] = {0,0,0,0};
    /* WeaponSet also runs outside ItemCommand. Never let the last bow
     * menu's Use tile or an old menu image overwrite live handgun bit 74. */
    if(((st->pip[slot]>>16)&255u)==10u)parts_06b[17].anim=fire_mode_tile(10u);
    fv_WeaponSet(st,slot,slot,&sys->gm_flg,sys->event_flags,
        (unsigned char *)&player_weapon,&player_actor.mode[3],modes);
    /* Both Glocks use weapon 3. WeaponSet sets EX for 131 but switching
     * directly back to item 5 must also retire the previous EX modifier. */
    if(((st->pip[slot]>>16)&255u)==5u)sys->gm_flg&=~0x10000000u;
    if (!file_source_failure && modes[0] && !monitor_queue_publish(
            (uint32_t)modes[0], "ItemCombination/WeaponSet")) return 0;
    return !file_source_failure;
}
static int file_combination_recipe(MonitorInventoryWork *st) {
    if(st->cmbitm<1u || st->cmbitm+2u>=410u ||
       fv_combidata[st->cmbitm+1u]<0 || fv_combidata[st->cmbitm+1u]>=156) {
        file_source_failure="ItemCombination recipe malformed";return 0;
    }
    if((unsigned char)fv_combidata[st->cmbitm+2u]>11u) {
        file_source_failure="ItemCombination selector unsupported";return 0;
    }
    return 1;
}
static int file_combination_operands(MonitorInventoryWork *st,const unsigned *moto,
    const unsigned *aite,const char *function) {
    if(!file_combination_recipe(st) || moto<st->pip+1 || moto>=st->pip+12 ||
       aite<st->pip+1 || aite>=st->pip+12 || moto==aite ||
       ((*moto>>16)&255u)>=156u || ((*aite>>16)&255u)>=156u ||
       (!strcmp(function,"Combi_05") && ((*moto&65535u)<1u || (*moto&65535u)>4u))) {
        if(!file_source_failure)file_source_failure="ItemCombination operands malformed";
        return 0;
    }
    return 1;
}


/* Full CursorInit/CursorMove use the existing menu and cursor PARTS owner.
 * Admission is read-only; all accepted source writes survive later failures. */
static int monitor_inventory_cursor_move_tick(void)
{
    MonitorInventoryWork *st=&inventory_work;
    size_t type_count=0;
    const uint16_t *types=recvx_ps2_us_inventory_item_types(&type_count);
    unsigned selected=0, initial=0;
    if (!sys) {monitor_failure="CursorMove SYS owner required";return 0;}
    if (!st->pip || !types || st->mode!=1u || st->testmode>2u ||
        st->listcsr_0<1u || st->listcsr_0>=12u ||
        st->listcsr_2<1u || st->listcsr_2>=12u || st->sakai<2u || st->sakai>12u)
        goto malformed;
    selected=(st->pip[st->listcsr_0]>>16)&255u;
    initial=(st->pip[2]>>16)&255u;
    if (selected>=type_count || initial>=type_count) goto malformed;
    /* The original close call needs the live centers. Do not roll back source
     * writes, nor defer malformed closure until after moving the shutter. */
    if (st->testmode<2u && !(st->statusflg&0x40u) &&
        !(sys->pad_ps&0x1800u) && (sys->pad_ps&0x4000u)) {
        float centers[12][6];
        if (!monitor_inventory_prepare_close(centers)) return 0;
    }
    file_source_failure=NULL;
    fv_CursorMove(st,parts_09b,types[initial],sys->mn_md);
    if (st->mode==0x20u) {
        fprintf(stderr,"Monitor StatusCancel shutter entered: open=%d/%d owner=CursorMove/source\n",
            st->open1,st->open2);
    }
    if (file_source_failure) {
        monitor_failure=file_source_failure;
        goto rejected;
    }
    if (st->listcsr_0<1u || st->listcsr_0>=12u ||
        st->listcsr_2<1u || st->listcsr_2>=12u ||
        ((st->pip[st->listcsr_0]>>16)&255u)>=type_count) goto malformed;
    return 1;
malformed:
    monitor_failure="CursorMove source state malformed";
rejected:
    fprintf(stderr,"Native boundary failure: boundary=inventory.cursor.move caller=CursorInit/CursorMove "
        "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
        "mode=%u/%u cursor=%u/%u sakai=%u status=0x%08x active=0x%08x "
        "pad_on=0x%08x pad_ps=0x%08x partial_writes=retained reason=%s\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,st->mode,st->testmode,
        st->listcsr_0,st->listcsr_2,st->sakai,st->statusflg,sys->mn_md,
        sys->pad_on,sys->pad_ps,monitor_failure);
    return 0;
}

/* Source caller dispatches once. Original cursor PARTS own visibility,
 * pulse/position and selected-id writes; no native hide or identity restore. */
static int monitor_inventory_cursor_set_tick(void)
{
    MonitorInventoryWork *st=&inventory_work;
    if(!file_sprite_selected_admit(st))return 0;
    if(st->listcsr_2<1u || st->listcsr_2>=12u ||
       !isfinite(st->cursor_brightness) || st->cursor_brightness<0.6f ||
       st->cursor_brightness>1.0f || st->cursor_colorcount>2u || st->cursor_rising>1u) {
        monitor_failure="CursorSet live menu state malformed";
        if(sys)fprintf(stderr,"Native boundary failure: boundary=inventory.cursor.set caller=SpriteOnOff/CursorSet "
            "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
            "mode=%u/%u subcsr=%u cursor=%u/%u status=0x%08x callback=0x%08x "
            "partial_writes=retained reason=%s\n",
            sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
            (unsigned long long)room_resource_generation,st->mode,st->testmode,st->subcsr,
            st->listcsr_0,st->listcsr_2,st->statusflg,sys->cb_flg,monitor_failure);
        return 0;
    }
    fv_CursorSet(st);
    return 1;
}

/* Complete source caller, borrowing existing menu and cursor fields. */
static int monitor_inventory_combination_tick(void)
{
    MonitorInventoryWork *st=&inventory_work;
    file_source_failure=NULL;
    if(!sys || !st->pip || st->mode!=4u || st->testmode!=2u || st->subcsr>5u ||
       st->sakai<2u || st->sakai>12u || st->listcsr_0<1u || st->listcsr_0>=12u ||
       st->listcsr_2<1u || st->listcsr_2>=12u || st->itemid>=156u ||
       (unsigned)sys->gm_mode>3u || st->pip[0]>=12u) {
        file_source_failure="ItemCombination menu owner malformed";
    } else {
        for(unsigned i=1;i<12u;++i)
            if(((st->pip[i]>>16)&255u)>=156u)file_source_failure="ItemCombination item identity malformed";
        if(st->subcsr && (st->combine_first_slot<1u || st->combine_first_slot>=12u ||
           st->combine_first_screen<1u || st->combine_first_screen>=12u))
            file_source_failure="ItemCombination saved cursor malformed";
        if(st->subcsr==3u && ((st->combine_animation.steps&0x7fu)>4u ||
           st->combine_animation.delay>4u || st->combine_animation.result<1u ||
           st->combine_animation.result>5u ||
           !isfinite(st->combine_animation.delta[0]) || !isfinite(st->combine_animation.delta[1])))
            file_source_failure="ItemCombination movement work malformed";
        if(!file_source_failure) {
            fv_ItemCombination(st);
            if(file_source_failure)goto source_failure;
            if(st->listcsr_0<1u || st->listcsr_0>=12u || st->listcsr_2<1u ||
               st->listcsr_2>=12u)file_source_failure="ItemCombination output cursor malformed";
        }
    }
source_failure:
    if(!file_source_failure)return 1;
    monitor_failure=file_source_failure;
    if(sys)fprintf(stderr,"Native boundary failure: boundary=inventory.combination.source caller=ItemCombination "
        "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
        "mode=%u/%u subcsr=%u recipe=%u cursor=%u/%u first=%u/%u sakai=%u "
        "status=0x%08x state=0x%08x callback=0x%08x message=%d steps=%u/%u result=%u "
        "pad_on=0x%08x pad_ps=0x%08x partial_writes=retained reason=%s\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,st->mode,st->testmode,st->subcsr,st->cmbitm,
        st->listcsr_0,st->listcsr_2,st->combine_first_slot,st->combine_first_screen,st->sakai,
        st->statusflg,sys->state_flags,sys->cb_flg,message_runtime.selection,st->combine_animation.steps,
        st->combine_animation.delay,st->combine_animation.result,sys->pad_on,sys->pad_ps,file_source_failure);
    return 0;
}

static int monitor_item_load_tick(uint32_t *mode) {
    const uint32_t before=mode?*mode:0;
    if(!mode || (item_display_load.flags&2u)==0 || item_display_load.failure ||
       ((*mode>>8)&255u)>1u) {
        if(!item_display_load.failure)item_display_load.failure=RECVX_ROOM_BAD_ARGUMENT;
    } else {
        fv_MonitorItemRead(&item_display_load,mode);
    }
    if(item_display_load.failure) {
        monitor_failure="Monitor mode6 item read malformed/required";
        fprintf(stderr,"Native boundary failure: boundary=inventory.item-load.source caller=bhSysCallMonitor.mode6 "
            "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu serial=%llu "
            "item=%u resource=%u mode=0x%08x flags=0x%x size=%zu wait=%u result=%d partial_writes=retained\n",
            sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
            (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
            item_display_load.item_id,item_display_load.read_id,mode?*mode:0u,item_display_load.flags,
            item_display_load.read_size,item_display_load.wait,item_display_load.failure);
        return 0;
    }
    if(*mode!=before)fprintf(stderr,"Item display read phase: serial=%llu item=%u resource=%u mode=0x%08x->0x%08x bytes=%zu wait=%u completion=%s\n",
        (unsigned long long)item_display_load_serial,item_display_load.item_id,item_display_load.read_id,
        before,*mode,item_display_load.read_size,item_display_load.wait,
        *mode?"pending":"Model_Read_Start");
    return 1;
}

static int monitor_inventory_draw_source(RecvxItemDisplayResource *r) {
    /* Invalidate an earlier publication even when admission fails. */
    r->draw_view.ready=0;r->draw_view.scissor_ready=0;
    if(inventory_work.itemid>=160u || inventory_work.subcsr>3u ||
       !r->pose || !r->model.data || !r->model.object_count || r->model.object_count>256u ||
       (r->display_resource_id==139u && (fvwork.filecsr<0 || fvwork.filecsr>2 || fvwork.tag<0 || fvwork.tag>7))) {
        file_source_failure="DrawSubItem source work malformed";return 0;
    }
    ItemDrawContext ctx={0};ctx.resource=r;
    memcpy(ctx.lights,fv_light_defaults,sizeof(ctx.lights));
    /* Source defaults for the active EasyMulti material input. Native plist
     * material processing remains a separate, explicitly approximate seam. */
    ctx.ambient_function=fv_NaCnkAmbientFunctionEm;
    ctx.ambient_material=fv_NaCnkAmbientMaterial;ctx.ambient=fv_NaCnkAmbientEm;
    memcpy(ctx.matrix,r->camera.cmat1,sizeof(ctx.matrix));
    r->draw_view.count=0;r->draw_view.object_instances=0;r->draw_view.light_count=0;r->draw_view.view_type=0;
    RecvxFilePoint2 clip[2];
    fv_ItemScreenClip(&inventory_work,clip);
    r->draw_view.screen[0]=inventory_work.screen.dist;
    r->draw_view.screen[1]=inventory_work.screen.w;r->draw_view.screen[2]=inventory_work.screen.h;
    r->draw_view.screen[3]=inventory_work.screen.cx;r->draw_view.screen[4]=inventory_work.screen.cy;
    /* A room draw can restore the world clip (e.g. near=10) between
     * StatusInit and DrawSubItem. Both pickup and inspect use the actual
     * original status projection, without changing the world's GS state. */
    memcpy(r->draw_view.clip_depth,inventory_model_depth,sizeof(inventory_model_depth));
    float checked_projection[16];
    if(recvx_item_display_projection_state(r->draw_view.screen,r->draw_view.clip_depth,checked_projection)) {
        ctx.failure=RECVX_ROOM_BAD_ARGUMENT;
        file_source_failure="StatusMain source depth projection malformed/required";
    } else if(!fv_UserClipping(&ctx,2,clip) || !file_clip_capture(&ctx)) {
        file_source_failure="StatusMain user clipping required";
    } else {
        /* ItemModelCheck owns direction, highlights and pad speed. Consume
         * mouse travel once, only for the axes admitted on this scan. */
        const int mouse=inventory_work.inspect_mouse_turn && inventory_work.testmode==2u &&
            inventory_work.mode==8u && inventory_work.subcsr==2u;
        const int pitch=inventory_work.inspect_pitch,yaw=inventory_work.inspect_yaw;
        const int turn_x=mouse && ((pitch>0 && r->camera.cax>0) || (pitch<0 && r->camera.cax<0));
        const int turn_y=mouse && ((yaw>0 && r->camera.cay>0) || (yaw<0 && r->camera.cay<0));
        if(turn_x)r->camera.cax=pitch;
        if(turn_y)r->camera.cay=yaw;
        fv_DrawSubItem(&inventory_work,r,&ctx);
        if(turn_x)r->camera.cax=0;
        if(turn_y)r->camera.cay=0;
        if(!ctx.failure && !file_source_failure) {
            /* Source marks display use before flush and mode0 restoration. */
            inventory_work.statusflg|=0x400000u;
            if(!fv_UserClipping(&ctx,0,clip))file_source_failure="StatusMain clip restoration required";
        }
    }
    if(ctx.failure) {
        if(!file_source_failure)file_source_failure=ctx.failure==RECVX_ROOM_REQUIRED?"DrawSubItem Ninja dependency required":"DrawSubItem matrix/model/polygon malformed";
        fprintf(stderr,"Native boundary failure: boundary=inventory.item-draw.source caller=StatusMain/njUserClipping/DrawSubItem/EasyMultiLight/MakeTag/njCnkEasyMultiDrawObjectI "
            "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu item=%u resource=%u "
            "node=%u flags=0x%08x result=%d subcsr=%u draws=%u view_type=%u clip_writes=%u scissor=0x%016llx clip=%.9g/%.9g zbuff=%.9g/%.9g light_count=%d light_state=%u light_mode=%u light_rr=%.9g/%.9g partial_writes=retained\n",
            sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
            (unsigned long long)room_resource_generation,inventory_work.itemid,r->display_resource_id,
            ctx.node,ctx.node<r->model.object_count?r->eval_flags[ctx.node]:0u,ctx.failure,inventory_work.subcsr,
            r->draw_view.count,r->draw_view.view_type,ctx.clip_writes,(unsigned long long)ctx.scissor,
            r->draw_view.clip_depth[0],r->draw_view.clip_depth[1],r->draw_view.clip_depth[2],r->draw_view.clip_depth[3],
            ctx.light_count,ctx.lights[0].ulState,ctx.lights[0].ulMode,ctx.lights[0].fNearRR,ctx.lights[0].fFarRR);
        return 0;
    }
    if(file_source_failure)return 0;
    r->draw_view.ready=1;return 1;
}

/* Services for the source model-tail scheduler below. They retain accepted
 * camera/draw writes and retire GPU/decoded borrowers before arena reset. */
static int file_status_model_start(void) {
    fv_Model_Read_Start(&inventory_work,&item_display_load);
    if(item_display_load.failure)file_source_failure="Model_Read_Start transport malformed";
    return !file_source_failure;
}
static int file_status_model_set(void) {
    fv_Model_Read_Set(&inventory_work,&pickup_display_resource);
    return !file_source_failure;
}
static int file_status_model_draw(void) {
    RecvxItemDisplayResource *r=pickup_display_resource;
    if(!r || pickup_display_gpu_count!=r->texture_count || !pickup_display_gpu_count) {
        file_source_failure="DrawSubItem published owner required";
        return 0;
    }
    if(!file_display_service(recvx_item_display_camera_set(r),
            "CameraSet owner malformed")) return 0;
    return monitor_inventory_draw_source(r);
}
static int file_status_model_retire(void) {
    if(!item_load_retire())
        file_source_failure=monitor_failure?monitor_failure:"StatusMain display retirement required";
    return !file_source_failure;
}

/* One StatusMain model publication/draw/retirement tail for CHECK, FILE and
 * pickup. Shared ADXF advances transport; generated source owns control gates. */
static int monitor_inventory_display_tick(void) {
    if(!inventory_work.status_initialized)return 1;
    file_source_failure=NULL;
    const int accepted=fv_StatusMainModelTail(&inventory_work,sys->mn_md);
    if(!accepted) {
        monitor_failure=file_source_failure;
        fprintf(stderr,"Native boundary failure: boundary=inventory.model-read.source caller=StatusMain/Model_Read_Set/DrawSubItem "
            "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
            "mode=%u/%u item=%u resource=%u subcsr=%u status=0x%08x gpu=%u serial=%llu load_flags=0x%x read_size=%zu result=%d partial_writes=retained reason=%s\n",
            sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
            (unsigned long long)room_resource_generation,inventory_work.mode,inventory_work.testmode,
            inventory_work.itemid,pickup_display_resource?pickup_display_resource->display_resource_id:0,
            inventory_work.subcsr,inventory_work.statusflg,pickup_display_gpu_count,
            (unsigned long long)item_display_load_serial,item_display_load.flags,
            item_display_load.read_size,item_display_load.failure,file_source_failure);
        return 0;
    }
    return 1;
}

/* Remaining StatusInit PARTS projections; the pre-scalar block runs earlier. */
static void monitor_inventory_motion_init(void) {
    /* StatusInit PARTS/visibility owns all source groups in one generated
     * helper; no host-side fixed visibility projection remains here. */
    fv_StatusPartsMenuInit();
}

/* One source wait_/number_/flag_ owner for ItemCommand and its common erase.
 * Validate before dispatch; accepted source partial writes are never rolled back. */
static int monitor_inventory_command_admit(void) {
    if (inventory_work.flag_>1u || inventory_work.number_>4u ||
        (inventory_work.flag_ && inventory_work.wait_!=24u) ||
        !isfinite(cen_pos[11][0]) || !isfinite(cen_pos[11][1])) {
        monitor_failure="ItemCommand source motion malformed";
        fprintf(stderr,"Native boundary failure: boundary=inventory.command.source caller=StatusMain/ItemCommandErase "
            "room=%u/%u frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
            "mode=%u/%u status=0x%08x motion=%u/%u/%u center=%.2f,%.2f partial_writes=retained\n",
            (unsigned)sys->stg_no,(unsigned)sys->rom_no,sys->eor_ct,event_runtime.timer,
            event_runtime.task,event_runtime.pc,(unsigned long long)room_resource_generation,
            (unsigned)inventory_work.mode,(unsigned)inventory_work.testmode,inventory_work.statusflg,
            (unsigned)inventory_work.wait_,(unsigned)inventory_work.number_,(unsigned)inventory_work.flag_,
            cen_pos[11][0],cen_pos[11][1]);
        return 0;
    }
    return 1;
}
static int monitor_inventory_command_erase_tick(void) {
    if (!monitor_inventory_command_admit()) return 0;
    fv_ItemCommandErase(&inventory_work,0);
    return 1;
}

/* Native admission protects the source table indices; arithmetic and byte
 * wrap remain in WindowJyoutai and the existing S_WORK field owner. */
static int monitor_inventory_label_tick(void) {
    if (inventory_work.wn>2u || inventory_work.sprflg>2u || inventory_work.dflg>4u ||
        (inventory_work.dnum!=0u && inventory_work.dnum!=1u && inventory_work.dnum!=255u) ||
        inventory_work.wn_num>2u || (inventory_work.dnum==255u && !inventory_work.dflg)) {
        monitor_failure="WindowJyoutai source state malformed";
        fprintf(stderr,"Native boundary failure: boundary=inventory.label.source caller=StatusMain/WindowJyoutai "
            "room=%u/%u frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
            "target=%u group=%u frame_index=%u direction=%u wait=%u\n",
            (unsigned)sys->stg_no,(unsigned)sys->rom_no,sys->eor_ct,event_runtime.timer,
            event_runtime.task,event_runtime.pc,(unsigned long long)room_resource_generation,
            (unsigned)inventory_work.wn,(unsigned)inventory_work.sprflg,(unsigned)inventory_work.dflg,
            (unsigned)inventory_work.dnum,(unsigned)inventory_work.wn_num);
        return 0;
    }
    fv_WindowJyoutai(&inventory_work);
    return 1;
}

static int monitor_inventory_motion_tick(void) {
    if (cnt>8u || inventory_work.open1<0 || inventory_work.open1>23 ||
        inventory_work.open2<0 || inventory_work.open2>46) {
        monitor_failure="SpriteH/SpriteUV state malformed";return 0;
    }
    for (unsigned i=0;i<12u;++i)
        for (unsigned j=0;j<6u;++j)
            if (!isfinite(cen_pos[i][j])) {
                monitor_failure="SpriteH center state malformed";return 0;
            }
    fv_SpriteH(&inventory_work);
    if(file_source_failure)goto source_failure;
    if (!(inventory_work.subscreenmode&4u)) fv_SpriteUV(&inventory_work);
    /* Accepted source writes survive a subsequent sound-delivery rejection. */
source_failure:
    if (file_source_failure) {
        monitor_failure=file_source_failure;
        fprintf(stderr,"Native boundary failure: boundary=inventory.motion.source caller=StatusMain/SpriteH/SpriteUV "
            "room=%u/%u frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
            "status=0x%08x count=%u open=%d/%d partial_writes=retained reason=%s\n",
            (unsigned)sys->stg_no,(unsigned)sys->rom_no,sys->eor_ct,event_runtime.timer,
            event_runtime.task,event_runtime.pc,(unsigned long long)room_resource_generation,
            inventory_work.statusflg,(unsigned)cnt,inventory_work.open1,inventory_work.open2,file_source_failure);
        return 0;
    }
    return 1;
}

static void monitor_file_reset_reader_parts(void) {
    const float pos[5][3]={{60,0,2},{162,80,20},{16,224,2},{592,224,2},{560,224,2}};
    for(unsigned i=0;i<5;++i) {
        memcpy(parts_22b[i].pos,pos[i],sizeof(pos[i]));parts_22b[i].atr&=~0x20u;
    }
    parts_22b[4].color=8;parts_22b[4].col=(RecvxFileColor){1,1,1,1};
    fvwork.scrol=0;fvwork.pagewait00=fvwork.pagewait01=0;fvwork.bufnum=0;
    file_page_visible=0;file_draw_message=0;file_title_draws.count=0;
}
static void monitor_file_selection_attach(void) {
    monitor_file_reset_reader_parts();
    inventory_work.sspb=sys->memp;
    inventory_work.statusflg|=0x40u;
    inventory_work.statusflg&=~0x410u;
    inspection_transition=0;
    file_selection_active=1;file_view_active=0;cnt=0;
}

static int monitor_inventory_main_command_tick(void) {
    MonitorInventoryWork *st=&inventory_work;
    if(!sys) {monitor_failure="MainCommand SYS owner required";return 0;}
    file_source_failure=NULL;
    if(st->mode!=2u || st->testmode>2u || st->maincsr>3u ||
       st->number>2u || st->wait>4u || st->wn>2u || st->sprflg>2u) {
        file_source_failure="MainCommand source state malformed";
    } else {
        fv_MainCommand(st);
        if(st->mode==8u && st->testmode==8u && !file_source_failure) {
            monitor_file_selection_attach();
        }
    }
    if(!file_source_failure)return 1;
    monitor_failure=file_source_failure;
    fprintf(stderr,"Native boundary failure: boundary=inventory.main-command.source caller=MainCommand "
        "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
        "mode=%u/%u maincsr=%u wait=%u number=%u status=0x%08x check=0x%x "
        "state=0x%08x game_mode=%d pad_on=0x%08x pad_ps=0x%08x "
        "partial_writes=retained reason=%s\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,st->mode,st->testmode,st->maincsr,
        st->wait,st->number,st->statusflg,st->flgchk,sys->state_flags,sys->gm_mode,
        sys->pad_on,sys->pad_ps,file_source_failure);
    return 0;
}

/* Source USE services act at the original call sites, on existing owners. */
static const uint8_t *file_use_floor(void)
{
    if(!room_runtime.collision.records[2] ||
       event_runtime.floor_index>=room_runtime.collision.counts[2]) {
        file_source_failure="ItemUse floor owner required";return NULL;
    }
    return room_runtime.collision.records[2][event_runtime.floor_index].parameters;
}
static int file_use_close(MonitorInventoryWork *st)
{
    float centers[12][6];
    if(st!=&inventory_work || !monitor_inventory_prepare_close(centers)) {
        file_source_failure=monitor_failure?monitor_failure:"ItemUse close owner required";return 0;
    }
    /* Execute StatusCancel before Use_01/05's remaining flag/testmode writes. */
    fv_StatusCancel(st);
    return 1;
}
static void file_use_spray_increment(void)
{
    const uint32_t bits=((uint32_t)(uint16_t)sys->spray_ct+1u)&0xffffu;
    sys->spray_ct=(int16_t)(bits<0x8000u?(int32_t)bits:(int32_t)bits-0x10000);
}
static int file_use_pulse_init(MonitorInventoryWork *st)
{
    if(st!=&inventory_work || st->previous_health>4u) {
        file_source_failure="PulseInit live owner malformed";return 0;
    }
    fv_PulseInit(st);
    st->healing_draw.count=0;
    memset(&st->pulse_frame,0,sizeof(st->pulse_frame));
    return 1;
}
/* Only derived geometry is copied. Original pulse work remains authoritative. */
static int file_pulse_texture(MonitorInventoryWork *st,const RecvxInventoryPulseVertex *vertices,
    unsigned count,unsigned texture,unsigned flags)
{
    if(st!=&inventory_work || !vertices || count!=4u || texture!=200004u || flags!=1u ||
       st->pulse_frame.strip_count>=5u) {
        file_source_failure="PulseMain textured capture required";return 0;
    }
    for(unsigned i=0;i<count;++i) {
        const RecvxInventoryPulseVertex *v=&vertices[i];
        if(!isfinite(v->x) || !isfinite(v->y) || !isfinite(v->z) || !isfinite(v->u) || !isfinite(v->v)) {
            file_source_failure="PulseMain textured vertex malformed";return 0;
        }
    }
    RecvxInventoryPulseDraw *draw=&st->pulse_frame.strips[st->pulse_frame.strip_count++];
    draw->count=count;memcpy(draw->vertices,vertices,count*sizeof(*vertices));
    return 1;
}
static int file_pulse_backing(MonitorInventoryWork *st,const RecvxFilePoint2 *positions,
    const RecvxFilePackedColor *colors,float priority,unsigned attributes,unsigned texture)
{
    /* Source untextured DrawPoly2D never reads the uninitialized UV argument. */
    if(st!=&inventory_work || !positions || !colors || priority!=-23.0f ||
       attributes!=0x60u || texture || st->pulse_frame.backing_count) {
        file_source_failure="PulseMain backing capture required";return 0;
    }
    RecvxInventoryPulseDraw draw={0};
    if(!fv_DrawPoly2D(&draw,positions,colors,NULL,priority,attributes,(int)texture))return 0;
    for(unsigned i=0;i<draw.count;++i) {
        st->pulse_frame.backing[i].x=draw.vertices[i].x;
        st->pulse_frame.backing[i].y=draw.vertices[i].y;
        st->pulse_frame.backing[i].color=draw.vertices[i].base_color;
    }
    st->pulse_frame.backing_count=draw.count;
    return 1;
}
static int monitor_inventory_pulse_tick(unsigned health)
{
    MonitorInventoryWork *st=&inventory_work;
    const RecvxPulseWork *pw=&st->pulse_work;
    const int was_healing=(st->statusflg&0x20u)!=0;
    const unsigned kind=pw->pulseflg&0xc0u;
    if(health>4u || health!=st->previous_health || (pw->pulseflg&~0xffu) || (pw->fadeflg&~0x1fu))return 2;
    if(was_healing && kind!=0x40u && kind!=0x80u)return 1;
    if(!was_healing && kind)return 2;
    if(was_healing) {
        const float left=kind==0x80u?pw->heal_pos00.y:pw->heal_pos00.x;
        const float right=kind==0x80u?pw->heal_pos01.y:pw->heal_pos01.x;
        if(!isfinite(left) || !isfinite(right) || left<0 || right<left ||
           right>(kind==0x80u?88.0f:232.0f))return 2;
    }
    for(unsigned i=0;i<5u;++i) {
        if(!isfinite(pw->pos_00[i].x) || !isfinite(pw->pos_01[i].x) ||
           !isfinite(pw->pos_02[i].x) || pw->pos_00[i].x<0 ||
           pw->pos_01[i].x<pw->pos_00[i].x || pw->pos_01[i].x>216 ||
           pw->pos_02[i].x!=fv_pulse_panelpos[health][i] ||
           pw->uv_00[i].tex.u>216u || pw->uv_01[i].tex.u>216u)return 2;
    }
    file_source_failure=NULL;
    memset(&st->pulse_frame,0,sizeof(st->pulse_frame));
    fv_PulseMain(st);
    st->pulse_frame.health_animation=(unsigned char)parts_10b[10].anim;
    if(file_source_failure || st->pulse_frame.strip_count!=(was_healing?1u:5u) ||
       st->pulse_frame.backing_count!=4u || st->pulse_frame.health_animation>4u)return 1;
    return 0;
}
static void monitor_inventory_pulse_snapshot(RecvxInventoryPulse *pulse,
    RecvxInventoryHealingPulse *healing)
{
    const RecvxPulseWork *pw=&inventory_work.pulse_work;
    memset(pulse,0,sizeof(*pulse));
    pulse->pulse_flags=pw->pulseflg&0x3fu;pulse->fade_flags=pw->fadeflg;
    for(unsigned i=0;i<5u;++i) {
        pulse->left[i]=pw->pos_00[i].x;pulse->right[i]=pw->pos_01[i].x;
        pulse->target[i]=pw->pos_02[i].x;pulse->left_color[i]=pw->col00[i].color;
        pulse->right_color[i]=pw->col01[i].color;pulse->left_u[i]=pw->uv_00[i].tex.u;
        pulse->right_u[i]=pw->uv_01[i].tex.u;pulse->left_offset_color[i]=pw->ocol00[i];
        pulse->right_offset_color[i]=pw->ocol01[i];
    }
    const int poison=(pw->pulseflg&0x80u)!=0;
    *healing=(RecvxInventoryHealingPulse){poison?pw->heal_pos00.y:pw->heal_pos00.x,
        poison?pw->heal_pos01.y:pw->heal_pos01.x,pw->pulseflg,inventory_work.statusflg};
}
/* Original visual controllers mutate only the live PARTS/menu owner. */
static int monitor_inventory_background_tick(void)
{
    for(unsigned i=0;i<6u;++i)
        if(!isfinite(parts_07b[i].col.r) || !isfinite(parts_07b[i].col.g) ||
           !isfinite(parts_07b[i].col.b))return 2;
    fv_BGFadeIn(&inventory_work);
    fv_BGFadeOut(&inventory_work);
    return 0;
}
/* Checked fade admission/diagnostic retained at the source call boundary. */
static int monitor_inventory_background_service(void)
{
    const int background_result = monitor_inventory_background_tick();
    if (background_result) {
        monitor_failure = background_result == 2 ? "BGFade state malformed" :
            "BGFade source owner required";
        fprintf(stderr, "Native boundary failure: boundary=inventory.background.fade "
            "dependency=parts07-color-owner caller=StatusMain/BGFadeIn/BGFadeOut "
            "room=%u/%u frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
            "result=%d status=0x%08x screen=0x%x\n",
            (unsigned)sys->stg_no, (unsigned)sys->rom_no, sys->eor_ct,
            event_runtime.timer, event_runtime.task, event_runtime.pc,
            (unsigned long long)room_resource_generation, background_result,
            inventory_work.statusflg, (unsigned)inventory_work.subscreenmode);
        return 0;
    }
    return 1;
}
static int file_decoration_poly(MonitorInventoryWork *st,const RecvxFilePoint2 *positions,
    const RecvxFilePackedColor *colors,const RecvxFilePackedColor *uv,
    float priority,unsigned attributes,unsigned texture)
{
    if(st!=&inventory_work || !positions || !colors || !uv || priority!=-21.0f ||
       attributes!=0x80000060u || texture!=2u || st->decoration_frame.count>=4u) {
        file_source_failure="KazariAnim draw profile required";return 0;
    }
    RecvxInventoryPulseDraw *draw=&st->decoration_frame.strips[st->decoration_frame.count];
    if(!fv_DrawPoly2D(draw,positions,colors,uv,priority,attributes,(int)texture))return 0;
    ++st->decoration_frame.count;
    return 1;
}
static int file_window_poly(RecvxInventoryPulseDraw *draw,const RecvxFilePoint2 *positions,
    const RecvxFilePackedColor *colors,float priority,unsigned attributes,unsigned texture)
{
    /* Untextured source path never reads UV; pure snapshot generation cannot tick. */
    if(!draw || !positions || !colors || draw->count || priority!=-31.0f ||
       attributes!=0x60u || texture)return 0;
    return fv_DrawPoly2D(draw,positions,colors,NULL,priority,attributes,(int)texture);
}
static int monitor_inventory_decoration_tick(void)
{
    MonitorInventoryWork *st=&inventory_work;
    file_source_failure=NULL;
    if(st->decoration.tick>4u || st->decoration.frame>10u || st->decoration.cycle>10u)return 2;
    memset(&st->decoration_frame,0,sizeof(st->decoration_frame));
    fv_KazariAnim(st);
    return file_source_failure || st->decoration_frame.count!=4u?1:0;
}
/* Pickup services share live owners and run at the original call sites. */
static int file_pickup_slot(MonitorInventoryWork *st,unsigned slot)
{
    if(st!=&inventory_work || slot>=12u || ((st->pip[slot]>>16)&255u)>=156u) {
        file_source_failure="GetItem slot/id malformed";return 0;
    }
    return 1;
}
static int file_pickup_insert(MonitorInventoryWork *st,unsigned scan,unsigned resident,unsigned capacity)
{
    unsigned occupied=0;
    for(unsigned slot=2;slot<capacity+2u;++slot) {
        if(!file_pickup_slot(st,slot))return 0;
        const unsigned id=(st->pip[slot]>>16)&255u;
        occupied+=(recvx_source_inventory_item_types[id]&0x100u)?2u:id!=0u;
    }
    const unsigned needed=(recvx_source_inventory_item_types[player_interaction_item_id]&0x100u)?2u:1u;
    if(scan+1u>=capacity+2u || resident || occupied>capacity || capacity-occupied<needed) {
        file_source_failure="GetItem insertion capacity malformed";return 0;
    }
    return 1;
}
static int file_pickup_weapon(MonitorInventoryWork *st,unsigned slot)
{
    if(!player_host || sys->mn_md || sys->mn_mode0 || sys->mn_mode1 ||
       sys->mn_mode2 || sys->mn_mode3) {
        file_source_failure="GetItem WeaponSet resource owner required";return 0;
    }
    return file_combination_weapon(st,slot);
}
static int file_pickup_special(MonitorInventoryWork *st)
{
    /* Original GetItem replaces pip[1], independently of ordinary capacity.
     * Its equipped-slot branch clears the old arms and publishes Monitor3;
     * the shared asynchronous owner performs the actual resource/GPU change. */
    if(!sys || st!=&inventory_work || (unsigned char)sys->ply_id>=4u ||
       st->pip!=sys->itm+(unsigned char)sys->ply_id*16u ||
       !player_interaction_item_id || player_interaction_item_id>=156u ||
       (unsigned)sys->gm_mode>3u || !file_pickup_slot(st,1u)) {
        if(!file_source_failure)file_source_failure="GetItem fixed-slot live owner malformed";
        return 0;
    }
    /* No arms request is authored when another slot (or none) is equipped.
     * Preflight only the branch that will publish, before its source writes. */
    if(st->pip[0]==1u && (!player_host || !source || sys->mn_md ||
       monitor_pending_word() || sys->mn_setct<0 || sys->mn_setct>=8)) {
        file_source_failure="GetItem fixed-slot arms queue owner required";return 0;
    }
    return 1;
}
static int file_pickup_heal(MonitorInventoryWork *st)
{
    const unsigned id=player_interaction_item_id;
    if((id!=20u && id!=21u && id!=23u) || (unsigned)sys->gm_mode>3u ||
       st->health>4u || st->previous_health>4u || player_hp<0) {
        file_source_failure="GetItem healing state malformed";return 0;
    }
    const unsigned heal=fv_curedata[id-20u]&15u;
    const int32_t add=heal==1u?(sys->gm_mode==2?100:50):
        heal==2u?(sys->gm_mode==2?200:100):0;
    if(player_hp>INT32_MAX-add) {
        file_source_failure="GetItem HP overflow malformed";return 0;
    }
    return 1;
}
/* ItemCommand consumes the complete original ItemUse return. There is no
 * call-scoped S_WORK/SYS/player projection or deferred message/close request. */
static int file_command_use(MonitorInventoryWork *st)
{
    const unsigned player=(unsigned char)sys->ply_id;
    const unsigned id=st->itemid;
    if(st!=&inventory_work || player>=4u || st->pip!=sys->itm+player*16u ||
       st->listcsr_0<1u || st->listcsr_0>=12u || id>=156u ||
       ((st->pip[st->listcsr_0]>>16)&255u)!=id) {
        file_source_failure="ItemUse live owner malformed";
    } else {
        const unsigned kind=recvx_source_inventory_item_types[id]&0x5fu;
        if(kind==8u) {
            if(id<20u || id>=30u || (unsigned)sys->gm_mode>3u ||
               st->health>4u || st->previous_health>4u || player_hp<0) {
                file_source_failure="ItemUse healing state malformed";
            } else {
                const unsigned heal=fv_curedata[id-20u]&15u;
                const int32_t add=heal==1u?(sys->gm_mode==2?100:50):
                    heal==2u?(sys->gm_mode==2?200:100):0;
                if(player_hp>INT32_MAX-add)file_source_failure="ItemUse HP overflow malformed";
            }
        } else if(kind!=1u && kind!=2u && kind!=4u && kind!=0x10u &&
                  kind!=0x20u && kind!=0x40u) {
            file_source_failure="ItemUse dispatch required";
        }
        if(!file_source_failure) {
            const unsigned result=fv_ItemUse(st);
            if(!file_source_failure) {
                fprintf(stderr,"Monitor ItemUse source: item=%u slot=%u room=%d/%d generation=%llu "
                    "floor=%u callback=0x%08x result=%u owner=live-ItemUse/Use_00_01_02_04_05\n",
                    id,st->listcsr_0,sys->stg_no,sys->rom_no,(unsigned long long)room_resource_generation,
                    event_runtime.floor_index,sys->cb_flg,result);
                return (int)result;
            }
        }
    }
    fprintf(stderr,"Native boundary failure: boundary=%s caller=ItemCommand/ItemUse "
        "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
        "item=%u slot=%u floor=%u hp=%d player_status=0x%08x status=0x%08x "
        "callback=0x%08x state=0x%08x pad_ps=0x%08x load_serial=%llu "
        "partial_writes=retained reason=%s\n",
        !strcmp(file_source_failure,"Use_00 defined return required")?
            "inventory.use.source-return":"inventory.use.source",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,id,st->listcsr_0,event_runtime.floor_index,
        player_hp,player_stflg,st->statusflg,sys->cb_flg,sys->state_flags,sys->pad_ps,
        (unsigned long long)item_display_load_serial,file_source_failure);
    return -1;
}
static int file_command_display_id(MonitorInventoryWork *st,unsigned short *id) {
    if(st->itemid>=156u || recvx_source_dsptbl[st->itemid].hide>=41u ||
       recvx_source_itemflg[recvx_source_dsptbl[st->itemid].hide][6]>=16u) {
        file_source_failure="ItemCommand display table malformed";return 0;
    }
    *id=recvx_source_itemidtbl[recvx_source_itemflg[recvx_source_dsptbl[st->itemid].hide][6]];
    return 1;
}
static int file_command_request(MonitorInventoryWork *st,unsigned display_id) {
    uint16_t expected=0;
    /* Original request aliases131/136 after lookup, before flag publication. */
    if(display_id==131u)display_id=5u;
    if(display_id==136u)display_id=33u;
    if(st!=&inventory_work || recvx_item_display_resource_id(st->itemid,&expected) || expected!=display_id) {
        file_source_failure="ItemCommand display identity malformed";return 0;
    }
    if(monitor_request_item_display(st->itemid,0)) {
        file_source_failure=monitor_failure?monitor_failure:"ItemCommand display request required";return 0;
    }
    return 1;
}
static int monitor_inventory_command_tick(void) {
    MonitorInventoryWork *st=&inventory_work;
    file_source_failure=NULL;
    if(!sys){monitor_failure="ItemCommand SYS owner required";return 0;}
    if(!monitor_inventory_command_admit())return 0;
    if(st->mode!=4u || st->testmode>4u || st->itemid>=156u || st->maincsr>4u ||
       !st->pip || st->listcsr_0<1u || st->listcsr_0>=12u) {
        file_source_failure="ItemCommand source state malformed";
    } else {
        const unsigned maximum=(recvx_source_inventory_item_types[st->itemid]&1u)?
            (fire_mode_item(st->itemid)?4u:3u):2u;
        if(st->testmode==1u && st->maincsr>maximum) {
            file_source_failure="ItemCommand source command cursor malformed";
        }
        const unsigned before_mode=st->mode;
        if(!file_source_failure)fv_ItemCommand(st,sys->mn_md);
        if(!file_source_failure && st->mode==8u && st->testmode==8u)
            monitor_file_selection_attach();
        if(before_mode!=st->mode)inspection_transition=1;
    }
    if(!file_source_failure)return 1;
    monitor_failure=file_source_failure;
    fprintf(stderr,"Native boundary failure: boundary=inventory.command.control caller=ItemCommand "
        "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu "
        "mode=%u/%u cursor=%u command=%u item=%u status=0x%08x state=0x%08x "
        "active=0x%08x pad_on=0x%08x pad_ps=0x%08x partial_writes=retained reason=%s\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,st->mode,st->testmode,st->listcsr_0,st->maincsr,
        st->itemid,st->statusflg,sys->state_flags,sys->mn_md,sys->pad_on,sys->pad_ps,file_source_failure);
    return 0;
}
static int monitor_file_tick(void) {
    file_source_failure=NULL;file_read_pending=0;file_title_draws.count=0;
    /* bhDispMessage is a per-frame submission. Capture its coordinates at
     * the call, and do not replay a prior page when PageScroll returns early. */
    file_page_draws.count=0;
    const unsigned before_page=fvwork.page,before_scroll=fvwork.scrol;
    const int before_wait=fvwork.pagewait00,before_afs=fvwork.afsmode;
    const int before_input_wait=fvwork.pagewait01;
    const int before_read_mode=fvwork.mode_02;
    if(file_read_spans[1].rewound) {
        monitor_failure="ReadFstx rewound bytes escaped source call";return 0;
    }
    if(fvwork.mode_00<0 || fvwork.mode_00>4 || fvwork.filenum<0 || fvwork.filenum>=24 ||
       fvwork.tag<0 || fvwork.tag>7 || fvwork.filecsr<0 || fvwork.filecsr>2 ||
       fvwork.j<0 || fvwork.j>=16 || fvwork.mode_02<0 || fvwork.mode_02>9) {
        monitor_failure="FileView source work malformed";return 0;
    }
    const int pickup=(sys->cb_flg&0x20000u)!=0;
    const unsigned before_mode=(unsigned)fvwork.mode_00;
    if(file_selection_active) {
        /* Folder selection is case2, including its full source visual tail. */
        if ((inventory_work.subscreenmode&0xbfu)!=2u) {
            monitor_failure="StatusMain FILE selection screen owner required";return 0;
        }
        if (!fv_StatusMainContinuous(&inventory_work,&fvwork)) {
            if(file_source_failure)goto source_failure;
            return 0;
        }
        if(inventory_work.subscreenmode==0x80u) {
            file_view_active=1;file_selection_active=0;cnt=0;
            inventory_work.statusflg|=0x40000u;file_page_visible=0;
        } else if(inventory_work.mode!=8u) {
            /* SelectFile hands ownership to MainCommand as soon as it writes
             * mode2. The following ticks must dispatch that owner even while
             * SpriteUV still holds bit0x40. MainCommand owns display closure. */
            file_selection_active=0;
            fprintf(stderr,"FileSelect dispatch retired: mode=%u/%u status=0x%08x source=StatusMain next=menu-control\n",
                inventory_work.mode,inventory_work.testmode,inventory_work.statusflg);
        }
        if(file_source_failure)goto source_failure;
    } else {
        /* StatusMain case0x80 retains the FILE owner through task drain.
         * Only ControlFileView stops at status80000; motion/common tails
         * continue until ItemTaskCheck retires the session. */
        const int was_closing=(inventory_work.statusflg&0x80000u)!=0;
        if ((inventory_work.subscreenmode&0xbfu)!=0x80u) {
            monitor_failure="StatusMain FILE reader screen owner required";return 0;
        }
        if (!fv_StatusMainContinuous(&inventory_work,&fvwork)) {
            if(file_source_failure)goto source_failure;
            return 0;
        }
        if(fvwork.mode_00==3 && (inventory_work.statusflg&0x80000u) && pickup) {
            file_page_visible=0;
            if (!was_closing)
                fprintf(stderr,"FileView close drain: boundary=inventory.file-close.dispatch "
                    "caller=StatusMain/case80/FileExit00 room=%d/%d frame=%d tick=%u "
                    "task=%d script_pc=0x%x generation=%llu load_serial=%llu file=%d page=%u "
                    "screen=0x%x mode=%u/%u status=0x%08x taskloop=%u callback=0x%08x "
                    "owner=FILE until=ItemTaskCheck-retirement\n",
                    sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
                    (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
                    fvwork.filenum,fvwork.page,inventory_work.subscreenmode,inventory_work.mode,
                    inventory_work.testmode,inventory_work.statusflg,inventory_work.taskloop,sys->cb_flg);
        } else if(before_mode==3 && !pickup &&
                  (inventory_work.subscreenmode&0xbfu)==2u) {
            /* mode_02 also becomes zero during FileExit01's asynchronous
             * drain, before it owns the screen switch. Follow the source
             * screen write; do not detach FILE one frame too early. */
            file_view_active=0;file_page_visible=0;
            /* item85 comes directly from ItemView's transformation, so its
             * source FileExit01 returns to inventory rather than item139. */
            file_selection_active=inventory_work.itemid!=85u;
        }
    }
source_failure:
    if(file_source_failure) {
        monitor_failure=file_source_failure;
        fprintf(stderr,"Native boundary failure: boundary=inventory.file-view.source caller=ControlFileView/ReadFstx room=%d/%d tick=%u frame=%d task=%d script_pc=0x%x generation=%llu file=%d page=%u mode=%d/%d/%d callback=0x%08x load_serial=%llu afs=0x%x wallpaper=%zu/%zu inventory=%zu/%zu rewound=%u reason=%s partial_writes=retained\n",
            sys->stg_no,sys->rom_no,event_runtime.timer,sys->eor_ct,event_runtime.task,event_runtime.pc,
            (unsigned long long)room_resource_generation,fvwork.filenum,fvwork.page,fvwork.mode_00,
            fvwork.mode_01,fvwork.mode_02,sys->cb_flg,(unsigned long long)item_display_load_serial,
            fvwork.afsmode,file_read_spans[0].size,file_read_spans[0].capacity,
            file_read_spans[1].size,file_read_spans[1].capacity,file_read_spans[1].rewound,file_source_failure);
        return 0;
    }
    if(file_view_active && fvwork.mode_00==2 &&
       (before_page!=fvwork.page || before_scroll!=fvwork.scrol ||
        before_wait!=fvwork.pagewait00 || before_input_wait!=fvwork.pagewait01 ||
        before_afs!=fvwork.afsmode || before_read_mode!=fvwork.mode_02))
        fprintf(stderr,"FileView page submission: boundary=inventory.file-page.source caller=FileScrollSet/PageScroll/ReadFstx "
            "room=%d/%d frame=%d tick=%u generation=%llu load_serial=%llu file=%d page=%u scroll=%u "
            "wait=%d/%d read_mode=%d afs=0x%x message=%u glyphs=%u source_x=%.1f draw_x=%.1f pending=%d\n",
            sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,(unsigned long long)room_resource_generation,
            (unsigned long long)item_display_load_serial,fvwork.filenum,fvwork.page,(unsigned)fvwork.scrol,
            fvwork.pagewait00,fvwork.pagewait01,fvwork.mode_02,(unsigned)fvwork.afsmode,file_draw_message,
            file_page_draws.count,parts_22b[0].pos[0],file_page_draws.count?file_page_draws.glyphs[0].x:0.0f,file_read_pending);
    static unsigned previous=~0u;
    const unsigned state=(unsigned)fvwork.mode_00|((unsigned)fvwork.mode_01<<4)|((unsigned)fvwork.mode_02<<8)|((unsigned)fvwork.z<<12)|((unsigned)inventory_work.testmode<<16)|(file_selection_active?0x1000000u:0u);
    if(state!=previous) {
        fprintf(stderr,"FileView source transition: state=0x%x file=%d page=%u scroll=%d afs=0x%x status=0x%x center3=%.1f cnt=%u manual=%u\n",state,fvwork.filenum,fvwork.page,fvwork.scrol,fvwork.afsmode,inventory_work.statusflg,cen_pos[3][0],cnt,!!(sys->ic_flg[15]&0x80000000u));previous=state;
    }
    return 1;
}
/* Capture the supported fstx_list records after the common source refresh.
 * Part0 uses fbtx_list, whose framebuffer dependency is not implemented here. */
static int monitor_file_parts_tick(void)
{
    const RecvxFilePart *part=NULL;
    unsigned row=0;
    if(!file_view_active || !file_page_visible || ViewCnt ||
       (inventory_work.statusflg&0x80000u) || (inventory_work.subscreenmode&1u))return 1;
    if((inventory_work.statusflg&0x2000800u)!=0x2000800u ||
       !file_resource || !file_resource_generation || !file_gpu_count ||
       file_gpu_count!=file_resource->count || fvwork.fstx_list.nbTexture!=(int)file_gpu_count) {
        monitor_failure="StatusMain FILE sprite published wallpaper owner required";goto rejected;
    }
    for(row=1u;row<5u;++row) {
        part=&parts_22b[row];
        if(!(part->atr&0x20u))continue;
        if(part->parts_num!=22u || part->anim<0 || (unsigned)part->anim>=8u ||
           (part->atr&0xc0u)!=0x40u || part->cen_no>=12u || part->setnum!=0u) {
            monitor_failure="StatusMain FILE sprite PARTS/atlas profile malformed";goto rejected;
        }
        const int texture=parts_22[(unsigned)part->anim].texid;
        if(texture<0 || (unsigned)texture>=file_gpu_count) {
            monitor_failure="StatusMain FILE sprite texture extent malformed";goto rejected;
        }
        if(!monitor_part_snapshot(part,parts_22,8u,cen_pos[part->cen_no][0],
                cen_pos[part->cen_no][1],&fvwork.fstx_list,&file_parts_frame.parts[row-1u]))goto rejected;
        file_parts_frame.texture_slots[row-1u]=(unsigned)texture;
    }
    file_parts_frame.generation=file_resource_generation;
    return 1;
rejected:
    fprintf(stderr,"Native boundary failure: boundary=inventory.file-parts.source caller=StatusMain/SpriteSet2D "
        "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu serial=%llu "
        "file=%d page=%u mode=%d/%d/%d screen=0x%x status=0x%08x row=%u anim=%d atlas=%u "
        "gpu=%u cpu=%u wallpaper_generation=%llu partial_writes=retained reason=%s\n",
        sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
        (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
        fvwork.filenum,(unsigned)fvwork.page,fvwork.mode_00,fvwork.mode_01,fvwork.mode_02,
        (unsigned)inventory_work.subscreenmode,inventory_work.statusflg,row,part?(int)part->anim:-1,
        part?(unsigned)part->parts_num:0u,file_gpu_count,file_resource?file_resource->count:0u,
        (unsigned long long)file_resource_generation,monitor_failure);
    return 0;
}
static int monitor_file_page_snapshot(RecvxManualPageSnapshot *snapshot) {
    RecvxInventoryFilePage page;
    if(!file_page_visible || ViewCnt || !file_gpu_count || !file_resource || recvx_ps2_inventory_file_page((unsigned)fvwork.filenum,
        fvwork.page,sys->event_flags,32,&page))return 0;
    if(file_parts_frame.generation!=file_resource_generation)return 0;
    memcpy(snapshot->parts,file_parts_frame.parts,sizeof(snapshot->parts));
    memcpy(snapshot->texture_slots,file_parts_frame.texture_slots,sizeof(snapshot->texture_slots));
    snapshot->wallpaper=file_resource;snapshot->text=&file_page_draws;
    snapshot->page=fvwork.page;snapshot->last_page=page.last_page;snapshot->message=file_draw_message;
    snapshot->file=(unsigned)fvwork.filenum;
    /* Text already carries bhDispMessage's source-call position. ReadFstx
     * can move PARTS after that call; applying its later X changes the frame. */
    snapshot->text_offset_x=0;snapshot->scroll=fvwork.scrol;
    snapshot->text_scroll_x=file_draw_text_x-68.0f;
    snapshot->title_page=file_draw_message==page.message-fvwork.page;
    snapshot->tab_color=parts_22b[4].color;snapshot->tab_attributes=parts_22b[4].atr;
    snapshot->tab_x=parts_22b[4].pos[0];snapshot->left_attributes=parts_22b[2].atr;
    snapshot->right_attributes=parts_22b[3].atr;
    snapshot->input_ready=!fvwork.mode_02 && !fvwork.scrol && !fvwork.pagewait01 &&
        !(fvwork.afsmode&0x800) && !(inventory_work.statusflg&0x40u);
    snapshot->wallpaper_generation=file_resource_generation;return 1;
}

int recvx_monitor_file_view_snapshot(RecvxFileViewSnapshot *snapshot) {
    if(!snapshot)return 0;
    memset(snapshot,0,sizeof(*snapshot));
    if(!file_view_active && !file_selection_active)return 0;
    snapshot->active=1;snapshot->selecting=(unsigned)file_selection_active;
    snapshot->group=(unsigned)fvwork.filecsr;snapshot->tag=(unsigned)fvwork.tag;
    snapshot->file=(unsigned)fvwork.filenum;snapshot->collected=sys->itm[383];
    snapshot->mode=(unsigned)fvwork.mode_00;snapshot->phase=(unsigned)inventory_work.testmode;
    snapshot->resource_phase=(unsigned)fvwork.mode_02;snapshot->animation=(unsigned)fvwork.z;
    snapshot->input_ready=!fvwork.mode_02 && !fvwork.z && !(fvwork.afsmode&0x40u) && !(inventory_work.statusflg&0x40u);
    snapshot->book_only=(fvwork.afsmode&0x20u)!=0;snapshot->book_angle=fvwork.ang00;
    snapshot->title=&file_title_draws;return 1;
}
