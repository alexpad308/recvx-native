/* The geometry and UV consumer is the same room-generation mutable MLD
 * already owned by Monitor. Native pointer-bearing descriptors never enter it. */
static int source_object_water_span(RecvxActorGraphRoomOwner *owner,unsigned index,
    unsigned char **vertices,size_t *bytes)
{
    RecvxRoomRuntimeView *room=owner?owner->room_binding:NULL;
    if(!room || index<4u || index>=room->object_count || index>=128u ||
       recvx_room_actor_graph_validate(room,owner,NULL,0))return 0;
    RecvxMldBlockView model;int root;
    if(recvx_room_entity_model_view(room,0,index,&model,&root,NULL,0) || !root ||
       model.object_offset==UINT32_MAX)return 0;
    const RecvxRoomEntityView *entity=&room->objects[index];
    if(!entity->material_data || entity->material_size!=model.size)return 0;
    const size_t node=16u+(size_t)model.object_offset;
    if(node>model.size || model.size-node<8u)return 0;
    const uint32_t raw=bridge_word(entity->material_data+node+4u);
    const size_t descriptor=16u+(size_t)raw;
    if(raw==UINT32_MAX || descriptor>model.size || model.size-descriptor<24u)return 0;
    const uint32_t vraw=bridge_word(entity->material_data+descriptor);
    const size_t v=16u+(size_t)vraw;
    if(vraw==UINT32_MAX || v>model.size || model.size-v<64u)return 0;
    unsigned char *p=entity->material_data+v;
    const unsigned count=(unsigned)p[6]|(unsigned)p[7]<<8;
    /* PS2 bhObj005 explicitly consumes a 64-byte header + point/normal32.
     * Other CNK layouts stay required instead of interpreting their bytes. */
    if(p[0]!=51u || !count)return 0;
    const size_t size=72u+32u*count;
    if(size>model.size-v)return 0;
    *vertices=p;*bytes=size;
    return 1;
}

static int source_object_water_model(void *context,unsigned index,NJS_CNK_MODEL *model)
{
    RecvxActorGraphRoomOwner *owner=context;unsigned char *vertices;size_t bytes;
    if(!model || !source_object_water_span(owner,index,&vertices,&bytes))return 0;
    model->vlist=(int *)vertices;model->vlist_size=bytes;
    model->plist=NULL;model->plist_size=0;
    return 1;
}

static int source_object_water_publish(void *context,unsigned index,const void *vertices,size_t bytes)
{
    RecvxActorGraphRoomOwner *owner=context;unsigned char *destination;size_t capacity;
    if(!vertices || !source_object_water_span(owner,index,&destination,&capacity) || bytes!=capacity)return 0;
    memcpy(destination,vertices,bytes);
    return 1;
}

static int source_object_water_uv(void *context,unsigned index,int16_t u,int16_t v)
{
    RecvxActorGraphRoomOwner *owner=context;
    return owner && owner->room_binding &&
        !recvx_room_actor_graph_validate(owner->room_binding,owner,NULL,0) &&
        !recvx_room_offset_object_uv2_entered(owner->room_binding,index,u,v,NULL,0);
}
