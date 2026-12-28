/* The live Map task borrows the published room and owns its decoded MRY assets.
 * Adapted from the pinned recvx-decomp map.c / system.c (AshfordFamily, MIT).
 * Map bytecode and live flags choose the original Ninja models and sprites.
 *
MIT License

Copyright (c) 2024-2026 AshfordFamily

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
typedef struct MonitorMapBlock {
    const unsigned char *bytes;
    size_t size;
} MonitorMapBlock;

typedef struct MonitorMapTag {
    int room;
    float position[3];
} MonitorMapTag;

enum MonitorMapMode { MAP_FROM_GAME, MAP_FROM_EVENT, MAP_FROM_INVENTORY };

typedef struct MonitorMapLink {
    unsigned adjacent[4]; /* page index + 1; zero ends a direction */
    int available;
} MonitorMapLink;

static struct {
    enum MonitorMapMode origin;
    MonitorMapLink links[66];
    unsigned signal_ready, signal_pending, page_entered;
    unsigned phase, ticks, stage, floor, page_room, player_floor, zoomed;
    uint64_t room_generation;
    unsigned pad_press;
    unsigned pointer_press,arrow_sprite[4];
    int wheel,pressure,held_zoom;
    unsigned char *index, *page, *rgba[2];
    const unsigned char *floor_table;
    unsigned floor_count, width[2], height[2];
    const unsigned char *code;
    unsigned code_words, node_count;
    unsigned char *instruction_starts;
    RecvxRoomGeometry **nodes, *markers[4];
    float (*matrices)[16];
    float position[3], home[3], target[3], zoom, home_zoom, target_zoom;
    unsigned initialized, tags_ready, tag_count, focus;
    MonitorMapTag tags[64];
    RecvxMapFrame frame;
} monitor_map;

static const unsigned char map_operands[]={0,0,0,1,1,4,3,3,1,1,1,1,2,6,2,4,4,5,3};
static const float map_identity[16]={1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
static uint64_t monitor_map_serial;

static int map_s16(const unsigned char *p)
{
    int value=p[0]+(int)p[1]*256;
    return value>=32768 ? value-65536 : value;
}

static float map_fixed(int value)
{
    return (float)value/32.0f;
}

static float map_float(const unsigned char *p)
{
    const uint32_t bits=monitor_u32(p);
    float result;
    memcpy(&result,&bits,sizeof(result));
    return result;
}

static int map_fail(const char *reason)
{
    monitor_failure=reason;
    fprintf(stderr,"Native boundary failure: boundary=map.event-task caller=bhSysCallMap "
        "room=%d/%d generation=%llu phase=%u map=%u floor=%u origin=%u serial=%llu tick=%u reason=%s\n",
        sys ? (int)sys->stg_no : -1,sys ? (int)sys->rom_no : -1,
        (unsigned long long)room_resource_generation,
        monitor_map.phase,monitor_map.stage,monitor_map.floor,(unsigned)monitor_map.origin,
        (unsigned long long)monitor_map_serial,monitor_map.ticks,reason);
    return 0;
}

static void map_release_page(void)
{
    if (monitor_map.nodes)
        for (unsigned i=0;i<monitor_map.node_count;++i) free(monitor_map.nodes[i]);
    free(monitor_map.nodes);
    free(monitor_map.matrices);
    free(monitor_map.instruction_starts);
    free(monitor_map.rgba[1]);
    free(monitor_map.page);
    monitor_map.nodes=NULL;
    monitor_map.matrices=NULL;
    monitor_map.instruction_starts=NULL;
    monitor_map.rgba[1]=NULL;
    monitor_map.page=NULL;
    monitor_map.code=NULL;
    monitor_map.node_count=monitor_map.code_words=0;
    monitor_map.width[1]=monitor_map.height[1]=monitor_map.signal_ready=0;
    monitor_map.focus=monitor_map.signal_pending=0;
    monitor_map.pressure=monitor_map.held_zoom=0;
    monitor_map.initialized=monitor_map.tags_ready=monitor_map.tag_count=monitor_map.zoomed=0;
    memset(&monitor_map.frame,0,sizeof(monitor_map.frame));
}

static void monitor_map_retire(void)
{
    map_release_page();
    for (unsigned i=0;i<4;++i) free(monitor_map.markers[i]);
    free(monitor_map.rgba[0]);
    free(monitor_map.index);
    memset(&monitor_map,0,sizeof(monitor_map));
}

static int map_read(unsigned entry, unsigned char **data, size_t *size)
{
    RecvxRange range,file;
    RecvxAfs archive;
    if (!source || !recvx_disc_find(source,"MRY.AFS",&range) ||
        !recvx_afs_open(source,range,&archive) || !recvx_afs_entry(source,&archive,entry,&file) ||
        !file.size || file.size>1024u*1024u) return 0;
    *size=(size_t)file.size;
    *data=malloc(*size);
    return *data && recvx_disc_read(source,file,0,*data,*size);
}

static int map_unpack(const unsigned char *data,size_t size,MonitorMapBlock *blocks,unsigned count)
{
    if (size<8u || memcmp(data,"MPAC",4)) return 0;
    size_t at=4ull+monitor_u32(data+4);
    for (unsigned i=0;i<count;++i) {
        if (at>size || size-at<4u) return 0;
        const uint32_t length=monitor_u32(data+at);
        at+=4u;
        if (!length || (length&3u) || length>size-at) return 0;
        blocks[i]=(MonitorMapBlock){data+at,length};
        at+=length;
    }
    return at<=size && size-at>=4u && monitor_u32(data+at)==UINT32_MAX;
}

static int map_texture(MonitorMapBlock block,unsigned slot)
{
    RecvxTextureChunkView chunk;
    RecvxTim2View tim2;
    /* Parse the MRY extent, then use the common indexed-8 room CLUT decoder. */
    if (block.size<32u || memcmp(block.bytes,"TIM2",4)) return 0;
    chunk=(RecvxTextureChunkView){block.bytes,block.bytes+32u,0,0x324d4954u,
        (uint32_t)(block.size-32u)};
    if (recvx_effect_parse_tim2(&chunk,&tim2) || !tim2.width || !tim2.height ||
        tim2.width>512u || tim2.height>512u) return 0;
    const size_t size=(size_t)tim2.width*tim2.height*4u;
    monitor_map.rgba[slot]=malloc(size);
    const RecvxRoomResourceView view={.data=block.bytes,.size=block.size};
    char error[192]={0};
    if (!monitor_map.rgba[slot] || recvx_room_decode_texture_at(&view,0,
        monitor_map.rgba[slot],size,error,sizeof(error))) {
        fprintf(stderr,"Map TIM2 atlas %u rejected: %s\n",slot,error);
        return 0;
    }
    monitor_map.width[slot]=tim2.width;
    monitor_map.height[slot]=tim2.height;
    return 1;
}

static int map_geometry(const RecvxRoomResourceView *view,unsigned node,RecvxRoomGeometry **out)
{
    RecvxMldObjectView object;
    if (recvx_effect_mld_object(&view->model,node,&object)) return 0;
    if (object.model_offset==UINT32_MAX) return 1;
    *out=malloc(sizeof(**out));
    char error[192]={0};
    if (!*out || recvx_room_decode_geometry(view,node,*out,error,sizeof(error))) {
        fprintf(stderr,"Map MDL node=%u rejected: %s\n",node,error);
        return 0;
    }
    return 1;
}

static int map_load_index(void)
{
    MonitorMapBlock part[16];
    size_t size;
    const unsigned player=(unsigned char)sys->ply_id;
    if (player>4u || !map_read(player,&monitor_map.index,&size) ||
        !map_unpack(monitor_map.index,size,part,16u) || !map_texture(part[4],0u)) return 0;
    for (unsigned i=0;i<4;++i) {
        RecvxRoomResourceView view={0};
        if (recvx_effect_parse_mld(part[i].bytes,part[i].size,&view.model) ||
            view.model.object_count!=1u || !map_geometry(&view,0,&monitor_map.markers[i])) return 0;
    }
    if (part[15].size<8u || memcmp(part[15].bytes,"FLR\0",4)) return 0;
    const int start=map_s16(part[15].bytes+4), count=map_s16(part[15].bytes+6);
    if (start<8 || count<2 || (size_t)start>part[15].size ||
        (size_t)count>(part[15].size-(size_t)start)/8u) return 0;
    monitor_map.floor_table=part[15].bytes+start;
    monitor_map.floor_count=(unsigned)count;
    return 1;
}

static int map_get_player_floor(unsigned *stage,unsigned *floor)
{
    unsigned low=0, high=monitor_map.floor_count-1u;
    const float key=100.0f*(float)(sys->rom_no+sys->stg_no*100);
    const float y=room_runtime.player_state.position[1];
    const unsigned char *table=monitor_map.floor_table;
    if (!isfinite(y)) return 0;
    while (high-low>1u) {
        const unsigned mid=(low+high)/2u;
        if (key+y<=map_float(table+mid*8u)) high=mid;
        else low=mid;
    }
    const int which=map_s16(table+high*8u+4u), level=map_s16(table+high*8u+6u);
    if (map_float(table+high*8u)<key) return 0;
    /* The final FLR record explicitly denotes an unmapped location. */
    if (which==99 && level==99) {
        *stage=*floor=99u;
        return 1;
    }
    if (which<0 || which>10 || level<0 || level>=6) return 0;
    *stage=(unsigned)which;
    *floor=(unsigned)level;
    return 1;
}

static int map_load_page(void)
{
    MonitorMapBlock part[3];
    size_t size;
    map_release_page();
    if (monitor_map.stage==99u && monitor_map.floor==99u) {
        monitor_map.zoom=monitor_map.target_zoom=600.0f;
        return 1;
    }
    const unsigned index=5u+6u*monitor_map.stage+monitor_map.floor;
    if (index>=71u || !map_read(index,&monitor_map.page,&size)) return 0;
    /* The original MP_MOD_WAIT_NOMAP is selected by a non-MPAC entry. */
    if (size>=4u && memcmp(monitor_map.page,"MPAC",4)) {
        monitor_map.zoom=monitor_map.target_zoom=600.0f;
        return 1;
    }
    if (!map_unpack(monitor_map.page,size,part,3u) ||
        part[0].size>16384u || !map_texture(part[2],1u)) return 0;
    monitor_map.frame.page_entry=index;
    monitor_map.code=part[0].bytes;
    monitor_map.code_words=(unsigned)(part[0].size/2u);
    monitor_map.instruction_starts=calloc(monitor_map.code_words,1);
    if (!monitor_map.instruction_starts) return 0;
    unsigned end=0;
    for (unsigned pc=0;pc<monitor_map.code_words;) {
        const unsigned raw=(unsigned)map_s16(monitor_map.code+pc*2u)&65535u;
        const unsigned op=raw&4095u;
        if (op>=sizeof(map_operands) || map_operands[op]>=monitor_map.code_words-pc) return 0;
        monitor_map.instruction_starts[pc]=1;
        if (raw==2u) {end=pc+1u;break;}
        pc+=1u+map_operands[op];
    }
    if (!end) return 0;
    for (unsigned pc=0;pc<end;) {
        const unsigned op=(unsigned)map_s16(monitor_map.code+pc*2u)&4095u;
        if (op>=8u && op<=10u) {
            const int jump=map_s16(monitor_map.code+pc*2u+2u);
            if (jump<0 || (unsigned)jump<=pc || (unsigned)jump>=end ||
                !monitor_map.instruction_starts[jump]) return 0;
        }
        pc+=1u+map_operands[op];
    }
    monitor_map.code_words=end;
    RecvxRoomResourceView view={0};
    RecvxRoomObjectPose poses[256];
    RecvxRoomObjectWork tree[256]={0};
    if (recvx_effect_parse_mld(part[1].bytes,part[1].size,&view.model) ||
        recvx_room_model_pose(&view.model,poses,256u,NULL,0) ||
        recvx_room_calc_tree(poses,view.model.object_count,tree,map_identity,NULL,0)) return 0;
    monitor_map.node_count=view.model.object_count;
    /* US/JP MRY[23], room 321: both wall draws name 39 in a 31-node
     * model. As in rooms 319/320, the wall is the floor's child (29).
     * Only correct these exact operands in our private page buffer. */
    if (index==23u && monitor_map.node_count==31u && part[0].size==1084u &&
        part[1].size==10268u && view.model.object_offset==0x21b4u &&
        monitor_u32(part[1].bytes+16u+0x21b4u+28u*52u+44u)==0x2798u) {
        static const unsigned char room321[]={
            3,0,27,0,16,0,65,1,128,7,0,0,192,3,11,0,65,1,9,0,17,1,
            3,0,28,0,4,0,2,0,3,0,39,0,4,0,8,0,10,0,25,1,
            3,0,28,0,4,0,1,0,3,0,39,0,4,0,7,0};
        unsigned char *code=monitor_map.page+(part[0].bytes-monitor_map.page);
        if (!memcmp(code+504u,room321,sizeof(room321))) {
            code[536]=29u;
            code[556]=29u;
        }
    }
    monitor_map.nodes=calloc(monitor_map.node_count,sizeof(*monitor_map.nodes));
    monitor_map.matrices=calloc(monitor_map.node_count,sizeof(*monitor_map.matrices));
    if (!monitor_map.nodes || !monitor_map.matrices) return 0;
    for (unsigned i=0;i<monitor_map.node_count;++i) {
        if (!map_geometry(&view,i,&monitor_map.nodes[i])) return 0;
        /* MapPurgeTree samples the hierarchy, extracts Euler angles, then
           MapCodeProcess reconstructs the now-flat object's rotation. */
        const float *m=tree[i].matrix;
        if (fabsf(m[2])>1.000001f) return 0;
        float (*flat)[16]=&monitor_map.matrices[i];
        memcpy(*flat,map_identity,sizeof(map_identity));
        njTranslate(flat,m[12],m[13],m[14]);
        njRotateXYZ(flat,(int)(10430.381f*atan2f(m[6],m[10])),
            (int)(10430.381f*asinf(fmaxf(-1.0f,fminf(1.0f,-m[2])))),
            (int)(10430.381f*atan2f(m[1],m[0])));
        for (unsigned k=0;k<4;++k) (*flat)[4u*k+1u]*=0.001f;
    }
    fprintf(stderr,"Native Map resource: generation=%llu entry=%u nodes=%u code_words=%u\n",
        (unsigned long long)monitor_map.room_generation,index,monitor_map.node_count,end);
    return 1;
}

static int map_flag(unsigned kind,unsigned bit,int set,int *value)
{
    static const unsigned mask10=1023u;
    if (kind!=1u && kind!=2u && kind!=3u && kind!=4u && kind!=5u &&
        kind!=6u && kind!=7u && kind!=8u && kind!=9u && kind!=11u) return 0;
    RecvxEventFlags *flags=&event_runtime.flags[kind];
    bit&=mask10;
    if (!flags->words || bit/32u>=flags->count) return 0;
    const uint32_t mask=0x80000000u>>(bit%32u);
    if (set>=0) {
        if (set) flags->words[bit/32u]|=mask;
        else flags->words[bit/32u]&=~mask;
    }
    *value=!!(flags->words[bit/32u]&mask);
    return 1;
}

static int map_convert_flags(void)
{
    static const unsigned items[][2]={{59,96},{86,96},{84,97},{56,98},{51,99},{67,100},
        {68,101},{33,102},{73,103},{62,104},{93,105},{76,106},{75,107},{89,108},{90,109},
        {81,110},{92,111},{105,112},{66,113},{44,114},{46,115},{108,116}};
    const unsigned player=(unsigned char)sys->ply_id;
    const unsigned id=player==3u ? 2u : player>3u ? 0u : player;
    int state;
    for (unsigned i=1;i<=3;++i)
        if (!map_flag(8u,i,(i==id+1u),&state)) return 0;
    for (unsigned i=0;i<sizeof(items)/sizeof(items[0]);++i) {
        if (!map_flag(9u,items[i][1],0,&state)) return 0;
    }
    for (unsigned i=0;i<sizeof(items)/sizeof(items[0]);++i)
        for (unsigned j=0;j<16;++j)
            if (((sys->itm[player*16u+j]>>16)&255u)==items[i][0]) {
                if (!map_flag(9u,items[i][1],1,&state)) return 0;
                break;
            }
    return 1;
}

static void map_color(unsigned palette,float color[4])
{
    /* MapPal RGB, then the four original pulse groups in MapPaletteMain. */
    static const float rgba[32][4]={
        {.7f,.7f,.7f,1},{.1f,.2f,.4f,1},{.4f,.1f,.2f,1},{1,.5f,0,.5f},
        {.6f,.1f,.5f,1},{.2f,.2f,.8f,.3f},{1,1,0,1},{0,.4f,.8f,1},
        {.8f,0,.4f,1},{1,.5f,0,.8f},{1,0,0,1},{1,0,1,1},
        {.8f,.8f,0,1},{.8f,0,.8f,1},{0,.8f,.8f,1},{.8f,.8f,0,1},
        {0,.8f,0,1},{1,1,1,1},{1,1,1,1},{.6f,.4f,0,.8f},
        {.8f,0,0,1},{0,.8f,0,1},{0,0,.8f,1},{0,1,1,1},
        {.5f,.1f,.1f,1},{.5f,.3f,.3f,1},{1,1,1,1},{1,1,1,1},
        {.8f,.8f,0,1},{.8f,0,.8f,1},{0,.8f,.8f,1},{.8f,.8f,0,1}};
    memcpy(color,rgba[palette],4u*sizeof(float));
    if (palette>=16u) {
        const unsigned group=(palette-16u)/4u;
        const unsigned shift=10u+(group<2u?group:2u);
        const unsigned count=monitor_map.ticks+(group==3u?0u:4u*(4u-(palette&3u)));
        float sine,cosine;
        recvx_player_sincos((int32_t)((count<<shift)&65535u),&sine,&cosine);
        const float rate=0.3333f*(2.0f+sine);
        for (unsigned axis=0;axis<(group==3u?4u:3u);++axis) color[axis]*=rate;
    }
}

static int map_draw(RecvxMapFrame *frame,const RecvxRoomGeometry *geometry,
    const float matrix[16],unsigned palette)
{
    if (!geometry) return 1;
    if (palette>=32u || frame->count>=RECVX_MAP_DRAW_CAPACITY) return 0;
    RecvxMapDraw *draw=&frame->draws[frame->count++];
    draw->geometry=geometry;
    memcpy(draw->matrix,matrix,sizeof(draw->matrix));
    map_color(palette,draw->color);
    return 1;
}

static int map_sprite(RecvxMapFrame *frame,unsigned sprite,float x,float y,uint32_t color)
{
    static const short metrics[][8]={
        {40,56,20,26,0,0,80,112},{32,16,16,8,192,0,256,32},
        {32,16,15,8,256,32,192,0},{16,32,8,15,160,0,192,64},
        {16,32,8,16,192,64,160,0},{24,24,12,12,208,80,256,128},
        {24,24,12,12,208,128,256,176},{24,24,12,12,208,32,256,80},
        {88,32,41,16,0,128,176,192},{88,16,0,8,0,192,176,224},
        {40,16,0,8,96,64,176,96},{40,16,0,8,96,96,176,128},
        {104,16,0,8,0,224,208,256},{16,16,7,7,224,224,256,256},
        {24,16,0,16,96,0,144,32},{24,16,0,0,96,0,144,32},
        {24,16,24,0,96,32,144,64},{128,128,0,0,0,0,256,256}};
    if (sprite>=sizeof(metrics)/sizeof(metrics[0]) || frame->sprite_count>=RECVX_MAP_SPRITE_CAPACITY)
        return 0;
    const short *p=metrics[sprite];
    const float left=x-(float)p[2],top=y-(float)p[3];
    frame->sprites[frame->sprite_count++]=(RecvxMapSprite){left,top,left+(float)p[0],top+(float)p[1],
        (float)p[4]/256.0f,(float)p[5]/256.0f,(float)p[6]/256.0f,(float)p[7]/256.0f,color,(unsigned)(sprite==17u)};
    return 1;
}

static int map_marker(RecvxMapFrame *frame,const float base[16],int id,const int *args,int palette)
{
    static const unsigned models[]={0,1,1,1,3,2};
    static const float sizes[]={3,3,3,3,1,2}, heights[]={24,20,16,12,12,8};
    static const unsigned palettes[]={16,28,13,14,30,31};
    if (id==6) return map_sprite(frame,17u,map_fixed(args[0]),map_fixed(args[1]),UINT32_MAX);
    if (id==7) return 1; /* Original MapDrawMarker has no case 7. */
    if (id<0 || id>5 || palette>=32) return 0;
    if (!id && monitor_map.player_floor!=monitor_map.floor) return 1;
    float matrix[16];
    memcpy(matrix,base,sizeof(matrix));
    if (!id) {
        const RecvxRoomEntityState *p=&room_runtime.player_state;
        njTranslate(&matrix,p->position[0],p->position[1]+heights[id],p->position[2]);
        njRotateXYZ(&matrix,p->angles[0],p->angles[1],p->angles[2]);
    } else njTranslate(&matrix,map_fixed(args[0]),map_fixed(args[1])+heights[id],map_fixed(args[2]));
    for (unsigned i=0;i<3;++i) {
        matrix[i]*=sizes[id];
        matrix[8u+i]*=sizes[id];
    }
    return map_draw(frame,monitor_map.markers[models[id]],matrix,
        palette<0 ? palettes[id] : (unsigned)palette);
}

static int map_process(RecvxMapFrame *frame)
{
    float matrix[16];
    memcpy(matrix,map_identity,sizeof(matrix));
    matrix[5]=0.001f;
    int object=-1,cond=0,checked_room=-1;
    for (unsigned pc=0;pc<monitor_map.code_words;) {
        const unsigned raw=(unsigned)map_s16(monitor_map.code+pc++*2u)&65535u;
        const unsigned op=raw&4095u;
        int a[6]={0};
        for (unsigned i=0;i<map_operands[op];++i) a[i]=map_s16(monitor_map.code+pc++*2u);
        int next=0;
        switch (op) {
        case 0: case 1: continue;
        case 2: return 1;
        case 3:
            if (a[0]<0 || (unsigned)a[0]>=monitor_map.node_count) return 0;
            object=a[0];
            memcpy(matrix,monitor_map.matrices[object],sizeof(matrix));
            continue;
        case 4:
            if (object<0 || a[0]<0 || a[0]>=32) return 0;
            if (monitor_map.zoomed && checked_room==monitor_map.tags[monitor_map.focus].room) {
                if (a[0]==1 || a[0]==2 || a[0]==24) a[0]=3;
                else if (a[0]==7 || a[0]==8 || a[0]==25) a[0]=9;
            }
            if (!map_draw(frame,monitor_map.nodes[object],matrix,(unsigned)a[0])) return 0;
            continue;
        case 5: case 17:
            if (!map_marker(frame,matrix,a[0],a+(op==5u?1u:2u),op==5u?-1:a[1])) return 0;
            continue;
        case 6: njTranslate(&matrix,map_fixed(a[0]),map_fixed(a[1]),map_fixed(a[2]));continue;
        case 7: njRotateXYZ(&matrix,a[0],a[1],a[2]);continue;
        case 8: if (cond) pc=(unsigned)a[0];continue;
        case 9: if (!cond) pc=(unsigned)a[0];continue;
        case 10: pc=(unsigned)a[0];continue;
        case 11:
            checked_room=a[0];
            next=monitor_map.player_floor==monitor_map.floor && monitor_map.page_room==(unsigned)a[0];
            break;
        case 12: case 14:
            if (!map_flag((unsigned)a[0],(unsigned)a[1],op==14u?1:-1,&next)) return 0;
            break;
        case 13:
            next=1;
            for (unsigned i=0;i<3;++i) {
                const float p=room_runtime.player_state.position[i];
                next=next && map_fixed(a[i])<=p && p<=map_fixed(a[i+3u]);
            }
            break;
        case 15:
            if (!monitor_map.initialized) {
                if (a[3]<=0) return 0;
                for (unsigned i=0;i<3;++i) monitor_map.position[i]=monitor_map.home[i]=monitor_map.target[i]=10.0f*map_fixed(a[i]);
                monitor_map.zoom=monitor_map.home_zoom=monitor_map.target_zoom=10.0f*map_fixed(a[3]);
                monitor_map.initialized=1;
            }
            continue;
        case 16:
            if (!monitor_map.tags_ready) {
                if (monitor_map.tag_count>=64u) return 0;
                MonitorMapTag *tag=&monitor_map.tags[monitor_map.tag_count++];
                tag->room=a[0];
                for (unsigned i=0;i<3;++i) tag->position[i]=matrix[12u+i]+
                    matrix[i]*map_fixed(a[1])+matrix[4u+i]*map_fixed(a[2])+matrix[8u+i]*map_fixed(a[3]);
            }
            continue;
        case 18:
            if (a[0]!=0 || a[1]<=0) return 0;
            if (((int64_t)a[2]+monitor_map.ticks)%a[1]==0) monitor_map.signal_pending=1;
            continue;
        default: return 0;
        }
        switch (raw&0xf000u) {
        case 0: cond=next;break;
        case 0x4000: cond&=next;break;
        case 0x8000: cond|=next;break;
        default:return 0;
        }
    }
    return 0;
}

static unsigned map_focus(void)
{
    float center[2]={0,0};
    float best=FLT_MAX;
    unsigned selected=0;
    for (unsigned i=0;i<monitor_map.tag_count;++i) {
        if ((unsigned)monitor_map.tags[i].room==monitor_map.page_room) selected=i+1u;
        center[0]+=monitor_map.tags[i].position[0];
        center[1]+=monitor_map.tags[i].position[2];
    }
    if (selected || !monitor_map.tag_count) return selected ? selected-1u : 0u;
    for (unsigned i=0;i<monitor_map.tag_count;++i) {
        const float x=monitor_map.tags[i].position[0]-center[0]/(float)monitor_map.tag_count;
        const float z=monitor_map.tags[i].position[2]-center[1]/(float)monitor_map.tag_count;
        if (x*x+z*z<best) {best=x*x+z*z;selected=i;}
    }
    return selected;
}

/* Original map.c MapCnc/MapCncConnect. Use the 66 actual records, not
 * the decompiler's multiplied outer loop bound. Directions are U,D,L,R. */
static unsigned map_axis(unsigned page)
{
    static const unsigned special[]={64,128,832};
    const unsigned area=page/6u;
    if (area==10u && page%6u<3u) return special[page%6u];
    return area==2u ? 896u : area*256u;
}

static void map_link(unsigned dst,unsigned src,int status)
{
    const unsigned a=map_axis(dst),b=map_axis(src);
    if (dst!=src)
        monitor_map.links[src].adjacent[a==b ? (dst>src?0:1) : (a<b?2:3)]=dst+1u;
    monitor_map.links[dst].available=status;
}

static int map_connect(void)
{
    static const unsigned short CncDatA[81] =
    {
        65284, 1, 65285, 256, 416, 65325, 40960, 40961, 41121, 65347, 41376, 41232, 41233, 41234, 65287, 4113, 65288, 4368, 4370, 4513, 4400,
        4401, 4402, 65289, 4625, 65294, 12337, 65295, 12592, 12594, 12560, 12561, 12562, 12706, 65296, 12849, 65345, 41520, 41521, 41522,
        41504, 41505, 41506, 41507, 65290, 8225, 8354, 8256, 8257, 65291, 8480, 8482, 65292, 8737, 8739, 65293, 8994, 65297, 16449, 16416,
        16417, 16418, 16419, 16464, 65298, 16704, 65299, 20544, 20545, 20576, 20577, 20578, 65300, 24673, 65301, 24928, 24930, 24912, 65302,
        25185, 65535
    };
    static const unsigned short CncDatB[49] =
    {
        65303, 28785, 65304, 29040, 29042, 65294, 29297, 29299, 65295, 29554, 29556, 29568, 29569, 65296, 29811, 65297, 32897, 32880, 32881,
        32882, 32883, 32884, 32912, 32913, 32914, 32915, 32916, 32917, 65298, 33152, 65305, 37009, 65306, 37264, 37266, 65307, 37521, 37523,
        65308, 37778, 37780, 65300, 38035, 38037, 65301, 38292, 38272, 38273, 65535
    };
    const unsigned short *data=sys->stg_no>=7 ? CncDatB : CncDatA;
    int status=0;
    for (;*data!=65535u;++data) {
        const unsigned dst=*data>>8,src=*data&255u;
        if (dst==255u) {
            if (!map_flag(8u,src,-1,&status)) return 0;
        } else {
            if (dst>0xa2u || src>0xa2u || (dst&15u)>=6u || (src&15u)>=6u) return 0;
            map_link((dst>>4)*6u+(dst&15u),(src>>4)*6u+(src&15u),status);
        }
    }
    return 1;
}

/* MapCheckNextMap follows a direction through undiscovered pages. */
static unsigned map_next(unsigned direction)
{
    unsigned current=monitor_map.stage*6u+monitor_map.floor;
    for (;;) {
        const unsigned link=monitor_map.links[current].adjacent[direction];
        if (!link || monitor_map.links[link-1u].available) return link;
        current=link-1u;
    }
}

static int map_change_page(unsigned direction,unsigned page)
{
    if (monitor_map_serial==UINT64_MAX || monitor_actor_system_sound(NULL,0,2)) return 0;
    if (direction>=2u) {
        /* FsprArrowDraw installs the route back on each linked floor. */
        const unsigned old=monitor_map.stage*6u+monitor_map.floor;
        unsigned from=page/6u==10u ? page : page-page%6u;
        for (;;) {
            map_link(old,from,monitor_map.links[old].available);
            const unsigned next=monitor_map.links[from].adjacent[0];
            if (!next) break;
            from=next-1u;
        }
    }
    monitor_map.stage=page/6u;
    monitor_map.floor=page%6u;
    ++monitor_map_serial;
    if (!map_load_page()) return 0;
    monitor_map.page_entered=1;
    return 1;
}

static unsigned map_neighbor(unsigned direction)
{
    const float *from=monitor_map.tags[monitor_map.focus].position;
    unsigned chosen=monitor_map.focus;
    float best=999999.0f;
    for (unsigned i=0;i<monitor_map.tag_count;++i) {
        if (i==monitor_map.focus) continue;
        const float x=monitor_map.tags[i].position[0]-from[0], z=monitor_map.tags[i].position[2]-from[2];
        const unsigned sector=(unsigned)(((int)(10430.381f*atan2f(z,x))+8192)/16384)&3u;
        if (sector==direction && x*x+z*z<best) {best=x*x+z*z;chosen=i;}
    }
    return chosen;
}

static int map_arrows(RecvxMapFrame *frame)
{
    static const unsigned sector[]={3,1,2,0};
    static const unsigned sprites[]={2,1,3,4}; /* MP_SPR_ARROW_UP precedes DOWN on screen. */
    static const float xy[][2]={{320,40},{320,443},{32,240},{610,240}};
    frame->zoom_controls=0;
    memset(monitor_map.arrow_sprite,0,sizeof(monitor_map.arrow_sprite));
    if (!monitor_map.code || monitor_map.phase!=2) return 1;
    frame->zoom_controls=monitor_map.zoomed;
    float wave,cosine;
    recvx_player_sincos((int32_t)((monitor_map.ticks*910u)&32767u),&wave,&cosine);
    for (unsigned i=0;i<4u;++i) {
        if (monitor_map.zoomed ? map_neighbor(sector[i])==monitor_map.focus : !map_next(i)) continue;
        const float delta=(i&1u ? 1.9f : -1.9f)*wave;
        if (!map_sprite(frame,sprites[i],floorf(xy[i][0]+(i>=2u?delta:0.0f)),
                floorf(xy[i][1]+(i<2u?delta:0.0f)),monitor_map.zoomed?0xff4050a0u:0xff008000u)) return 0;
        monitor_map.arrow_sprite[i]=(unsigned)frame->sprite_count;
    }
    return 1;
}

/* Fixed physical zoom is independent of bhSetPad's L1/L2 pressure pair.
 * The next map scan consumes it once. It never enters Game or Event Pad. */
void recvx_monitor_map_pressure(int pressure)
{
    monitor_map.pressure=monitor_map.phase==2 && recvx_monitor_map_frame() ? pressure : 0;
}

void recvx_monitor_map_mouse(float x,float y,int click,int steps)
{
    monitor_map.pointer_press=0;
    monitor_map.wheel=0;
    const RecvxMapFrame *frame=recvx_monitor_map_frame();
    if(!frame || monitor_map.phase!=2 || !monitor_map.ticks ||
       frame->generation!=monitor_map_serial)return;
    monitor_map.wheel=steps;
    if(click==2)monitor_map.pointer_press=0x1000u;
    if(click!=1)return;
    if(frame->zoom_controls && y>=64 && y<96 && x>=208 && x<432) {
        monitor_map.wheel=x<273?-1:x>=367?1:0;
        return;
    }
    monitor_map.pointer_press=0x100u;
    /* Hit only the animated arrows submitted on the previous page. */
    for(unsigned i=0;i<4u;++i) {
        const unsigned index=monitor_map.arrow_sprite[i];
        if(!index || index>frame->sprite_count)continue;
        const RecvxMapSprite *s=&frame->sprites[index-1u];
        if(x>=s->left-6 && x<s->right+6 && y>=s->top-6 && y<s->bottom+6) {
            monitor_map.pointer_press=1u<<i;
            return;
        }
    }
}

static int map_zoom_input(unsigned press,int steps,int pressure)
{
    /* First notch enters the source focus. Subsequent notches change
     * camera distance. Scrolling back through home restores the overview. */
    const int start=pressure>0 && !monitor_map.held_zoom;
    monitor_map.held_zoom=pressure>0;
    if(start && !monitor_map.zoomed && !press && !steps)steps=1;
    float distance=monitor_map.target_zoom;
    if(steps>0 && !monitor_map.zoomed) {
        press|=0x100u;
        distance=monitor_map.home_zoom*0.5f;
        --steps;
    }
    distance-=monitor_map.home_zoom*0.0625f*(float)steps;
    if(steps<0 && monitor_map.zoomed && distance>=monitor_map.home_zoom)press|=0x100u;
    if (press&0x100u && monitor_map.tag_count) {
        monitor_map.zoomed^=1u;
        if (monitor_map.zoomed) monitor_map.focus=map_focus();
        const float *target=monitor_map.zoomed?monitor_map.tags[monitor_map.focus].position:monitor_map.home;
        memcpy(monitor_map.target,target,sizeof(monitor_map.target));
        monitor_map.target_zoom=monitor_map.home_zoom*(monitor_map.zoomed?0.5f:1.0f);
        if (monitor_actor_system_sound(NULL,0,5)) return 0;
        if (!steps) return 1;
    }
    if (!monitor_map.zoomed) {
        if (!(press&0x100u) && monitor_map.code) {
            for (unsigned i=0;i<4u;++i) {
                if (!(press&(1u<<i))) continue;
                const unsigned link=map_next(i);
                if (link) return map_change_page(i,link-1u);
            }
        }
        return 1;
    }
    const int direction=(press&8u)?0:(press&2u)?1:(press&4u)?2:(press&1u)?3:-1;
    if (direction>=0) {
        const unsigned chosen=map_neighbor((unsigned)direction);
        if (chosen!=monitor_map.focus) {
            monitor_map.focus=chosen;
            memcpy(monitor_map.target,monitor_map.tags[chosen].position,sizeof(monitor_map.target));
            if (monitor_actor_system_sound(NULL,0,2)) return 0;
        }
    }
    if(steps)monitor_map.target_zoom=distance;
    monitor_map.target_zoom-=0.05f*(float)pressure;
    monitor_map.target_zoom=fminf(monitor_map.home_zoom*1.5f,
        fmaxf(monitor_map.home_zoom*0.3333f,monitor_map.target_zoom));
    return 1;
}

static uint32_t map_argb(unsigned palette)
{
    float c[4];
    map_color(palette,c);
    return ((uint32_t)(255.0f*c[3])<<24) | ((uint32_t)(255.0f*c[0])<<16) |
        ((uint32_t)(255.0f*c[1])<<8) | (uint32_t)(255.0f*c[2]);
}

/* FsubZoomInfomation and FsubGaugeDraw share the live view and palette. */
static int map_zoom_overlay(RecvxMapFrame *frame,float depth)
{
    frame->gauge_scale=0.0f;
    if (!monitor_map.zoomed) return 1;
    if (!(depth>0.0f)) return 0;
    const float scale=500.0f/depth;
    frame->gauge_scale=scale;
    frame->gauge_x=monitor_map.position[0];
    frame->gauge_z=monitor_map.position[2];
    frame->cursor_color=map_argb(19);
    static const unsigned colors[]={28,13,14};
    for (unsigned i=0;i<3u;++i) {
        const float y=369.0f+16.0f*(float)i;
        if(!map_sprite(frame,13,457,y,map_argb(colors[i])))return 0;
    }
    return 1;
}

static int map_publish(void)
{
    RecvxMapFrame *frame=&monitor_map.frame;
    frame->count=frame->sprite_count=0;
    frame->generation=monitor_map_serial;
    if (monitor_map.code && !map_process(frame)) return map_fail("map bytecode rejected");
    /* Case 18 is conditional even on the page carrying the transmitter.
     * Preserve a due pulse during transfer without replaying page writes. */
    if (monitor_map.signal_pending) {
        const int sound_ready=monitor_map.signal_ready ? 0 :
            recvx_game_sound_prepare_map(&game_sound_context);
        if (!sound_ready) {
            monitor_map.signal_ready=1;
            if (monitor_actor_system_sound(NULL,0,INT32_MIN+0x247))
                return map_fail("map signal playback rejected");
            monitor_map.signal_pending=0;
        } else if (sound_ready!=RECVX_GAME_SOUND_WAITING)
            return map_fail("map slot2 list71 preparation rejected");
    }
    if (!monitor_map.tags_ready) {
        monitor_map.focus=map_focus();
        monitor_map.tags_ready=1;
    }
    if (monitor_map.code && !monitor_map.initialized) return map_fail("map view initialization missing");
    const float *p=monitor_map.position;
    float view[16];
    memcpy(view,map_identity,sizeof(view));
    njRotateX(&view,32768);
    njTranslate(&view,0,0,-monitor_map.zoom);
    njRotateX(&view,16384);
    njTranslate(&view,-p[0],-p[1],-p[2]);
    for (unsigned i=0;i<4;++i) {
        frame->view_projection[4u*i]=view[4u*i]*(500.0f*1.174f/320.0f);
        frame->view_projection[4u*i+1u]=-view[4u*i+1u]*(500.0f/240.0f);
        frame->view_projection[4u*i+2u]=-view[4u*i+2u]*(2.0f/19998.0f)+(i==3u?40000.0f/19998.0f:0.0f);
        frame->view_projection[4u*i+3u]=view[4u*i+2u];
    }
    for (unsigned i=0;i<2;++i) {
        frame->rgba[i]=monitor_map.rgba[i];
        frame->width[i]=monitor_map.width[i];
        frame->height[i]=monitor_map.height[i];
    }
    const unsigned alpha=monitor_map.ticks>=128u ? 255u : monitor_map.ticks*2u;
    if (recvx_player_sincos((int32_t)((monitor_map.ticks*1456u)&65535u),
            &frame->compass_sin,&frame->compass_cos) ||
        !map_zoom_overlay(frame,view[14]) ||
        !map_sprite(frame,0u,585,66,(alpha<<24)|0x004000u) ||
        !map_arrows(frame))
        return map_fail("map sprite or gauge publication rejected");
    frame->visible=1;
    return 1;
}

static int monitor_map_begin(enum MonitorMapMode origin)
{
    if (!sys || monitor_map.phase || !room_resource_generation || monitor_map_serial==UINT64_MAX)
        return map_fail("map session owner required");
    if (origin==MAP_FROM_EVENT) {
        if (sys->mp_prm[0]!=0u || sys->mp_prm[1]>10u || sys->mp_prm[2]>=6u || sys->mp_prm[3]>=100u)
            return map_fail("map event parameters rejected");
        monitor_map.stage=sys->mp_prm[1];
        monitor_map.floor=sys->mp_prm[2];
        monitor_map.page_room=sys->mp_prm[3]+monitor_map.stage*100u;
    }
    monitor_map.origin=origin;
    monitor_map.room_generation=room_resource_generation;
    monitor_map.phase=1;
    ++monitor_map_serial;
    return 1;
}

static int subtask_map_begin(void)
{
    return monitor_map_begin(sys && (sys->cb_flg&0x10000u) ? MAP_FROM_EVENT : MAP_FROM_GAME);
}

static int inventory_map_begin(void)
{
    return monitor_map_begin(MAP_FROM_INVENTORY);
}

const RecvxMapFrame *recvx_monitor_map_frame(void)
{
    return monitor_map.frame.visible && monitor_map.room_generation==room_resource_generation
        ? &monitor_map.frame : NULL;
}

int recvx_monitor_map_tick(void)
{
    if (!sys || !monitor_map.phase || monitor_map.room_generation!=room_resource_generation)
        return map_fail("map room generation changed");
    if (monitor_map.phase==1) {
        /* bhSysCallMap cases 0 and 4 have different fade and return owners. */
        const int inventory=monitor_map.origin==MAP_FROM_INVENTORY;
        if (!inventory && (sys->cb_flg&2u)) return 1;
        if (inventory) sys->fade_pbk=0;
        else {
            sys->sp_flg|=0x20u;
            sys->ts_flg|=0x180u;
        }
        unsigned player_map,player_floor;
        if (!map_load_index() || !map_get_player_floor(&player_map,&player_floor))
            return map_fail("map player index or FLR lookup rejected");
        monitor_map.player_floor=player_floor;
        if (monitor_map.origin!=MAP_FROM_EVENT) {
            monitor_map.stage=player_map;
            monitor_map.floor=player_floor;
            monitor_map.page_room=(unsigned)sys->stg_no*100u+(unsigned)sys->rom_no;
        }
        if (!map_convert_flags() || !map_connect()) return map_fail("map flags or connections rejected");
        if (!map_load_page()) return map_fail("map MRY page rejected");
        if (!inventory && monitor_actor_system_sound(NULL,0,3)) return map_fail("map open sound required");
        monitor_map.phase=2;
        fprintf(stderr,"Native Map entered: generation=%llu map=%u/%u focus_room=%u player_map=%u/%u\n",
            (unsigned long long)room_resource_generation,monitor_map.stage,monitor_map.floor,
            monitor_map.page_room,player_map,player_floor);
        if (!inventory) return 1; /* Case 4 falls through to 5 on the same scan. */
    }
    if (monitor_map.phase==2) {
        if (!monitor_map.ticks) bhSetScreenFade(sys->fade_pbk,8.0f);
        const int entering=!monitor_map.ticks || monitor_map.page_entered;
        if (entering) {
            monitor_map.page_entered=0;
            /* First entry already has its opening cue. Keep page and zoom feedback. */
            if (monitor_map.ticks && monitor_map.code && monitor_actor_system_sound(NULL,0,5))
                return map_fail("map view sound required");
        }
        /* Bind the single source-mapped Pad sample to this modal owner.
         * The cinematic mask still governs Game and Event input. */
        unsigned press=monitor_map.pad_press;
        monitor_map.pad_press=recvx_game_pad_mapped_press();
        const int pressure=monitor_map.pressure;
        monitor_map.pressure=0;
        const int mouse=!press && !monitor_map.pad_press && !pressure;
        const int steps=mouse ? monitor_map.wheel : 0;
        if(mouse)press=monitor_map.pointer_press;
        monitor_map.pointer_press=0;
        monitor_map.wheel=0;
        if (press&0x3000u) {
            if (monitor_actor_system_sound(NULL,0,0)) return map_fail("map exit sound required");
            bhSetScreenFade(0xff000000u,8.0f);
            monitor_map.phase=3;
        } else if (!entering && !map_zoom_input(press,steps,pressure)) {
            return map_fail("map page or navigation rejected");
        }
    }
    /* Give the finished closing fade a publication before returning the
     * task to Game and Event on the following scan. */
    if (monitor_map.phase==3 && !(sys->cb_flg&2u)) {
        char error[192]={0};
        const int inventory=monitor_map.origin==MAP_FROM_INVENTORY;
        monitor_map_retire();
        sys->gm_flg&=~0x80000u;
        sys->state_flags&=~0x40000u;
        if (inventory) {
            sys->ts_flg=(sys->ts_flg|0x400u)&~0x200u;
            sys->tk_flg|=0x200u;
            sys->state_flags|=8u;
            return 1; /* ItemTaskCheck re-enters via subscreenmode 0x40. */
        }
        sys->sp_flg=~0u;
        sys->ts_flg=(sys->ts_flg|0x400u)&~0x180u;
        sys->gm_flg|=0x8010u;
        sys->bcl_ct=1;
        bhSetScreenFade(sys->fade_pbk,3.0f);
        if (monitor_player_event_stand(NULL,error,sizeof(error))) {
            fprintf(stderr,"Map return rejected: %s\n",error);
            return map_fail("map return player stand required");
        }
        fprintf(stderr,"Native Map closed: generation=%llu event_resume=source\n",
            (unsigned long long)room_resource_generation);
        return 1;
    }
    if (sys->cb_flg&2u) bhControlScreenFade();
    monitor_map.position[0]+=0.5f*(monitor_map.target[0]-monitor_map.position[0]);
    monitor_map.position[2]+=0.5f*(monitor_map.target[2]-monitor_map.position[2]);
    monitor_map.zoom+=0.5f*(monitor_map.target_zoom-monitor_map.zoom);
    ++monitor_map.ticks;
    return map_publish();
}
