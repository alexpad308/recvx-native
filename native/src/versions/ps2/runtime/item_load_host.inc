/* SITEM/Monitor mode6 services. Source functions own read phases and flags;
 * this transport holds bounded bytes, never a second display controller. */
static void item_load_reset(void) {
    /* Cold callers have checked GPU borrowers. Stop the shared file service
     * before releasing its destination/arena identity, including failed reads. */
    if(item_display_load.handle) {
        ADXF_Stop(item_display_load.handle);ADXF_Close(item_display_load.handle);
    }
    memset(&item_display_load,0,sizeof(item_display_load));
    inventory_work.statusflg&=~0x200u;
}
static int item_load_arena_valid(void) {
    unsigned char *validated=NULL;
    return item_display_load.arena && (inventory_work.statusflg&0x200u) &&
        !recvx_title_state_prepare_rewind(item_display_load.arena+ITEM_DISPLAY_ARENA_BYTES,&validated);
}
static int item_load_initialize(void) {
    if((inventory_work.statusflg&0x200u) && !item_load_arena_valid()) {
        monitor_failure="StatusInit item arena owner required";return 0;
    }
    if(item_display_load.flags || item_display_load.bytes || pickup_display_resource) {
        monitor_failure="StatusInit item arena has active borrowers";return 0;
    }
    fv_ItemArenaInit(&inventory_work,&item_display_load);
    if(!item_load_arena_valid()) {
        monitor_failure="StatusInit allocated item arena malformed";return 0;
    }
    fprintf(stderr,"Item display arena initialized: serial=%llu capacity=%u keep=%zu owner=StatusInit\n",
        (unsigned long long)item_display_load_serial,ITEM_DISPLAY_ARENA_BYTES,item_display_load.keep);
    return 1;
}
/* Room replacement and session recovery share the same checked GPU owner.
 * A refused release must retain its CPU resource/count for later retirement. */
static int item_load_textures_retire(void) {
    if(pickup_display_gpu_count && (!model_textures_publish ||
        model_textures_publish(model_textures_context,4,NULL,0))) {
        monitor_failure="StatusMain display texture retirement required";return 0;
    }
    pickup_display_gpu_count=0;
    return 1;
}
static int item_load_retire(void) {
    ItemDisplayLoadWork *load=&item_display_load;
    if(!load->arena && !load->handle && !load->failure &&
       !pickup_display_resource && !pickup_display_gpu_count &&
       !monitor_item_read_pending())return 1;
    if(load->failure || !item_load_arena_valid() || load->flags || monitor_item_read_pending() ||
       (load->handle && ADXF_GetStat(load->handle)!=ADXF_STAT_READEND)) {
        monitor_failure="StatusMain item arena retirement owner required";
        fprintf(stderr,"Native boundary failure: boundary=inventory.item-arena.retirement "
            "room=%d/%d frame=%d tick=%u task=%d script_pc=0x%x generation=%llu serial=%llu "
            "mode=0x%08x flags=0x%x status=0x%08x keep=%zu read=%zu/%zu capacity=%u partial_writes=retained\n",
            sys->stg_no,sys->rom_no,sys->eor_ct,event_runtime.timer,event_runtime.task,event_runtime.pc,
            (unsigned long long)room_resource_generation,(unsigned long long)item_display_load_serial,
            sys->mn_md,load->flags,inventory_work.statusflg,load->keep,
            load->read_offset,load->read_size,ITEM_DISPLAY_ARENA_BYTES);
        return 0;
    }
    if(!item_load_textures_retire())return 0;
    recvx_item_display_resource_destroy(pickup_display_resource);
    pickup_display_resource=NULL;pickup_display_id=0;
    if(load->handle) {ADXF_Stop(load->handle);ADXF_Close(load->handle);load->handle=NULL;}
    fv_ItemArenaReset(&inventory_work,load);
    unsigned char *arena=load->arena;
    memset(load,0,sizeof(*load));load->arena=arena;
    return 1;
}
static void item_load_work_publish(void *owner, unsigned char *work) {
    ((RecvxItemDisplayResource *)owner)->work=(RecvxRoomObjectWork *)work;
}
static int item_load_keep_work(RecvxItemDisplayResource *r) {
    ItemDisplayLoadWork *load=&item_display_load;
    const size_t aligned=load->keep<=ITEM_DISPLAY_ARENA_BYTES ?
        (load->keep+15u)&~(size_t)15u : ITEM_DISPLAY_ARENA_BYTES+1u;
    if(!item_load_arena_valid() || !r || !r->arena_backed || r->work ||
       !r->model.object_count || r->model.object_count>256u ||
       load->keep>ITEM_DISPLAY_ARENA_BYTES || aligned>ITEM_DISPLAY_ARENA_BYTES ||
       r->model.object_count>(ITEM_DISPLAY_ARENA_BYTES-aligned)/80u) {
        load->failure=RECVX_ROOM_BAD_OFFSET;
        file_source_failure="bhKeepObjWork item arena capacity/owner required";return 0;
    }
    unsigned char *next=fv_bhKeepObjWork(r,r->model.object_count,
        load->arena+load->keep,item_load_work_publish);
    load->keep=(size_t)(next-load->arena);
    return 1;
}
static int monitor_request_item_display(uint16_t item_id,int reuse) {
    uint16_t resource_id=0;
    if(!sys || !source || recvx_item_display_resource_id(item_id,&resource_id))return RECVX_ROOM_REQUIRED;
    if(item_display_load.failure)return item_display_load.failure;
    if(!(inventory_work.statusflg&0x200u) && !item_load_initialize())return RECVX_ROOM_REQUIRED;
    if(!item_load_arena_valid())return RECVX_ROOM_REQUIRED;
    if(reuse && !pickup_display_gpu_count && item_display_load.item_id==item_id &&
       (item_display_load.flags || item_display_load.bytes))return RECVX_ROOM_OK;
    if(item_display_load.flags || monitor_item_read_pending()) return RECVX_ROOM_REQUIRED;
    if(!item_load_retire())return RECVX_ROOM_REQUIRED;
    item_display_load.item_id=item_id;item_display_load.resource_id=resource_id;
    item_display_load.flags|=1u;++item_display_load_serial;
    fprintf(stderr,"Item display read requested: item=%u resource=%u serial=%llu owner=Model_Read_Start GPU=unpublished\n",
        item_id,resource_id,(unsigned long long)item_display_load_serial);
    return RECVX_ROOM_OK;
}
static size_t item_load_size(ItemDisplayLoadWork *load) {
    char archive_name[20];RecvxRange range;RecvxAfs archive;
    snprintf(archive_name,sizeof(archive_name),"ITEM%u.AFS",(sys->ss_flg&1u)?2:1);
    if(!load->read_id || !recvx_disc_find(source,archive_name,&range) ||
       !recvx_afs_open(source,range,&archive) ||
       !recvx_afs_entry(source,&archive,load->read_id-1u,&load->range) ||
       !load->range.size || load->range.size>16u*1024u*1024u) {
        load->failure=RECVX_ROOM_BAD_OFFSET;return 0;
    }
    return (size_t)load->range.size;
}
static int item_load_read(ItemDisplayLoadWork *load) {
    if(!item_load_arena_valid() || load->bytes || load->handle || !load->read_size ||
       load->read_offset>ITEM_DISPLAY_ARENA_BYTES ||
       load->read_size>ITEM_DISPLAY_ARENA_BYTES-load->read_offset) {
        load->failure=RECVX_ROOM_BAD_OFFSET;return 0;
    }
    load->bytes=load->arena+load->read_offset;
    /* ADXF transfers complete sectors; logical source size/cursor stay exact.
     * Refuse an arena span that cannot retain its padded destination. */
    load->read_capacity=(load->read_size+2047u)&~(size_t)2047u;
    load->disc=source;load->read_disc=sys->ss_flg&1u;
    load->generation=room_resource_generation;load->serial=item_display_load_serial;
    if(load->read_capacity>ITEM_DISPLAY_ARENA_BYTES-load->read_offset) {
        load->failure=RECVX_ROOM_BAD_OFFSET;return 0;
    }
    load->handle=ADXF_OpenRange(load->range);
    const int sectors=load->handle?ADXF_GetFsizeSct(load->handle):0;
    if(sectors<=0 || (size_t)sectors!=load->read_capacity/2048u ||
       ADXF_ReadNw32Host(load->handle,sectors,load->bytes,load->read_capacity)!=sectors) {
        load->failure=RECVX_ROOM_TRUNCATED;return 0;
    }
    fprintf(stderr,"Monitor boundary=inventory.item-read-submit caller=bhSysCallMonitor.mode6 "
        "generation=%llu serial=%llu disc=%u entry=%u offset=%llu logical=%zu capacity=%zu owner=ADXF\n",
        (unsigned long long)load->generation,(unsigned long long)load->serial,load->read_disc,
        (unsigned)load->read_id-1u,(unsigned long long)load->range.offset,load->read_size,load->read_capacity);
    return 1;
}
static int item_load_read_status(ItemDisplayLoadWork *load) {
    if(load->failure)return -1;
    if(!load->handle || !load->bytes || !item_load_arena_valid() ||
       load->disc!=source || load->generation!=room_resource_generation ||
       load->serial!=item_display_load_serial || load->read_disc!=(sys->ss_flg&1u)) {
        load->failure=RECVX_ROOM_BAD_ARGUMENT;return -1;
    }
    const int status=ADXF_GetStat(load->handle);
    if(status==ADXF_STAT_READING)return 1;
    if(status!=ADXF_STAT_READEND) {load->failure=RECVX_ROOM_TRUNCATED;return -1;}
    return GetReadFileStatus();
}
static const unsigned char *item_load_span(ItemDisplayLoadWork *load,size_t at,size_t size) {
    if(load->failure)return NULL;
    if(!load->bytes || at<load->read_offset || at-load->read_offset>load->read_size ||
       size>load->read_size-(at-load->read_offset)) {
        load->failure=RECVX_ROOM_TRUNCATED;return NULL;
    }
    return load->arena+at;
}
static uint32_t item_load_word(ItemDisplayLoadWork *load,size_t at) {
    const unsigned char *p=item_load_span(load,at,4);
    return p?(uint32_t)p[0]|(uint32_t)p[1]<<8|(uint32_t)p[2]<<16|(uint32_t)p[3]<<24:0u;
}
static int item_load_advance(ItemDisplayLoadWork *load) {
    if(load->keep>ITEM_DISPLAY_ARENA_BYTES || load->read_size>ITEM_DISPLAY_ARENA_BYTES-load->keep) {load->failure=RECVX_ROOM_BAD_OFFSET;return 0;}
    load->keep+=load->read_size;return 1;
}
/* Keep the validated PS2 transport and arena intact. Stage both DC faces
 * before replacing the decoded view, ahead of the one group-4 upload. */
static void item_load_steve_photo(const ItemDisplayLoadWork *load,RecvxItemDisplayResource *r) {
    if(load->item_id!=138u || load->resource_id!=138u || load->read_id!=138u ||
       r->model.object_count!=2u || r->texture_count!=1u)return;
    RecvxModelTexture *texture=&r->textures[0];
    if(!texture->rgba || texture->info.width!=256u || texture->info.height!=256u ||
       texture->rgba_size!=256u*256u*4u)return;
    RecvxRoomResourceView view={0};
    view.data=recvx_dc_steve_photo(load->bytes,load->read_size,&view.size);
    if(!view.data || recvx_effect_parse_mld(view.data,view.size,&view.model) ||
       view.model.object_count!=2u)return;
    RecvxRoomObjectPose pose[2]={0};
    char error[160]={0};
    if(recvx_room_model_pose(&view.model,pose,2u,error,sizeof(error)))return;
    for(unsigned i=0;i<2u;++i) {
        RecvxMldObjectView object;
        if(recvx_effect_mld_object(&view.model,i,&object) || object.eval_flags!=r->eval_flags[i] ||
           (object.model_offset==UINT32_MAX)!=(i==0u))return;
    }
    RecvxRoomGeometry *geometry=calloc(1,sizeof(*geometry));
    if(!geometry)return;
    if(!recvx_room_decode_geometry(&view,1u,geometry,error,sizeof(error)) &&
       geometry->vertex_count==8u && geometry->index_count==12u &&
       geometry->batch_count==1u && geometry->batches[0].texture_word==0x4000u &&
       geometry->batches[0].primitive_opcode==0x42u && geometry->batches[0].material_blend==0x25u) {
        r->model=view.model;
        memcpy(r->pose,pose,sizeof(pose));
        memcpy(&r->geometry[1],geometry,sizeof(*geometry));
        memcpy(texture->rgba,view.data+view.size,texture->rgba_size);
        fprintf(stderr,"Monitor boundary=inventory.steve-photo caller=Model_Read_Set "
            "generation=%llu serial=%llu item=138 resource=138 variant=dc\n",
            (unsigned long long)load->generation,(unsigned long long)load->serial);
    }
    free(geometry);
}
static int item_load_realize(RecvxItemDisplayResource **output) {
    ItemDisplayLoadWork *load=&item_display_load;char error[160]={0};
    if(!output || *output || load->failure || !load->bytes || load->read_size<8u || load->flags ||
       load->model!=load->read_model || load->texture!=load->read_texture ||
       load->model!=load->bytes+4 || !load->texture) {
        file_source_failure="Model_Read_Set completed transport required";return 0;
    }
    RecvxItemDisplayResource *r=NULL;
    const int result=recvx_item_display_resource_borrow(load->bytes,load->read_size,&r,error,sizeof(error));
    if(result) {load->failure=result;file_source_failure="Model_Read_Set CPU realization malformed/required";
        fprintf(stderr,"Item display realization rejected: result=%d reason=%s\n",result,error);return 0;}
    if(load->texture!=load->bytes+r->texture_offset || !r->texture_count || r->texture_count>8u) {
        recvx_item_display_resource_destroy(r);load->failure=RECVX_ROOM_BAD_MODEL;
        file_source_failure="Model_Read_Set transport/model texture mismatch";return 0;
    }
    item_load_steve_photo(load,r);
    r->display_resource_id=load->resource_id;*output=r;pickup_display_id=load->item_id;
    return 1;
}
