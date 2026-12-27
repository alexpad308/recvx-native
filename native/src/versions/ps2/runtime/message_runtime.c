#include "versions/ps2/runtime/message_runtime.h"
#include <stdio.h>
#include <limits.h>
#include <string.h>
#include <math.h>

/* Host-only synchronous draw metadata; never a PS2/disk/save structure.
 * x64: 39056 bytes through the hit-test arrays, plus one borrowed page origin. */
_Static_assert(sizeof(RecvxMessageGlyph)==12u,"source glyph projection unchanged");
_Static_assert(sizeof(RecvxMessageFontStyle)==24u,"host call-time font style");
#if UINTPTR_MAX == UINT64_MAX
_Static_assert(sizeof(RecvxMessageTextOrigin)==40u,"x64 borrowed text origin");
_Static_assert(sizeof(RecvxMessageDrawList)==39096u,"x64 derived draw list");
#endif

static uint32_t read32(const unsigned char *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8 |
           (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}
static uint16_t read16(const unsigned char *p)
{
    return (uint16_t)((uint16_t)p[0] | (uint16_t)p[1]<<8);
}

/* Presentation metadata only. Source counters, geometry and control writes are
 * unchanged. Scan within the admitted range; FE08 retires a visible page. */
static struct RecvxMessageTextOrigin text_origin(const unsigned char *data,
    uint32_t start, uint32_t end, uint32_t word, uint32_t index, int names)
{
    struct RecvxMessageTextOrigin result={0};
    uint32_t cursor=start;
    while(cursor<word && end-cursor>=2u) {
        const uint16_t code=read16(data+cursor);cursor+=2u;
        if(code==0xfe08u)start=cursor;
        if(code==0xff02u || code==0xff03u) {
            if(end-cursor<2u)return result;
            if(code==0xff02u && !read16(data+cursor))start=cursor+2u;
            cursor+=2u;
        }
    }
    cursor=start;
    while(cursor<end && end-cursor>=2u) {
        const uint16_t code=read16(data+cursor);cursor+=2u;
        if(code==0xffffu || code==0xfe08u)break;
        if(code==0xff02u || code==0xff03u) {
            if(end-cursor<2u)return result;
            const int page_end=code==0xff02u && !read16(data+cursor);
            cursor+=2u;
            if(page_end)break;
        }
    }
    result.bytes=data+start;result.size=cursor-start;
    result.word=(word-start)/2u;result.index=index;result.names=(uint8_t)names;
    return result;
}

int recvx_message_system_tables(const unsigned char *data, size_t size,
                                RecvxSystemMessageTables *output)
{
    if (!data || !output || size < 8u) return RECVX_MESSAGE_MALFORMED;
    const uint32_t names_size = read32(data);
    if (names_size < 4u || (names_size & 3u) || names_size > size - 8u)
        return RECVX_MESSAGE_MALFORMED;
    const size_t second = 4u + (size_t)names_size;
    const uint32_t messages_size = read32(data + second);
    if (messages_size < 4u || messages_size > size - second - 4u)
        return RECVX_MESSAGE_MALFORMED;
    const RecvxSystemMessageTables prepared = {
        data + 4u, data + second + 4u, names_size, messages_size
    };
    *output = prepared;
    return RECVX_MESSAGE_OK;
}

/* Source initialization follows the original writes after checked table
 * admission. Bound offsets are host metadata, never guest pointer overlays. */
typedef struct MessageInitSource {
    RecvxMessageRuntime *state;
    uint32_t *flags,*callback;
    uint32_t offset,end;
    unsigned index;
    int table_type,phase,result;
} MessageInitSource;
static int message_init_table(MessageInitSource *init,int type)
{
    if(init->phase || type!=init->table_type) {
        init->result=RECVX_MESSAGE_REQUIRED;return 0;
    }
    init->phase=1;return 1;
}
static int message_init_cursor(MessageInitSource *init)
{
    if(init->phase!=1 || init->state->index!=init->index+1u ||
       init->offset>init->end || init->end-init->offset<2u) {
        init->result=RECVX_MESSAGE_MALFORMED;return 0;
    }
    init->state->offset=init->offset;init->phase=2;return 1;
}
#include "message_init.inc"

static int message_initialize_admitted(uint32_t offset,uint32_t end,unsigned index,int table_type,
    RecvxMessageRuntime *state,uint32_t *state_flags,uint32_t *callback_flags)
{
    if(index>(unsigned)INT_MAX-1u)return RECVX_MESSAGE_MALFORMED;
    RecvxMessageRuntime prepared={0};uint32_t flags=*state_flags,callback=*callback_flags;
    MessageInitSource init={0};init.state=&prepared;init.flags=&flags;init.callback=&callback;
    init.offset=offset;init.end=end;init.index=index;init.table_type=table_type;
    message_source_init(&init,table_type,(int)index);
    if(init.result)return init.result;
    if(init.phase!=2)return RECVX_MESSAGE_REQUIRED;
    /* Native section/lifetime metadata; source C owns index/counters/flag writes. */
    prepared.end=end;prepared.valid=1;prepared.system_table=(uint8_t)table_type;
    *state=prepared;*state_flags=flags;*callback_flags=callback;
    return RECVX_MESSAGE_OK;
}

int recvx_message_set_system(const unsigned char *table, size_t size, unsigned index,
                            RecvxMessageRuntime *state, uint32_t *state_flags,
                            uint32_t *callback_flags)
{
    if (!table || !state || !state_flags || !callback_flags || size < 4u ||
        size > UINT32_MAX)
        return RECVX_MESSAGE_MALFORMED;
    const uint32_t count = read32(table);
    if (!count || count > (size - 4u) / 4u || index >= count)
        return RECVX_MESSAGE_MALFORMED;
    const uint32_t header = (count + 1u) * 4u;
    const uint32_t selected = read32(table + (index + 1u) * 4u);
    uint32_t end = (uint32_t)size;
    for (uint32_t entry = 0; entry < count; ++entry) {
        const uint32_t offset = read32(table + (entry + 1u) * 4u);
        if ((offset & 1u) || offset < header || offset > size || size - offset < 2u)
            return RECVX_MESSAGE_MALFORMED;
        if (offset > selected && offset < end) end = offset;
    }
    return message_initialize_admitted(selected,end,index,1,state,state_flags,callback_flags);
}

/* Complete static caller pair, with source-authored control/count semantics.
 * Local cursor and staged glyphs never advance the live interactive message. */
typedef struct MessageStaticPoint { float x,y; } MessageStaticPoint;
typedef struct MessageStaticSource {
    const unsigned char *table;
    RecvxMessageRuntime selected;
    uint32_t start,archive_entry,index,argb;
    unsigned budget,words,color;
    int table_type,result;
    float scale_x,scale_cr;
    RecvxMessageDrawList draw;
} MessageStaticSource;
static int message_static_bind(MessageStaticSource *message_source,int type,int index)
{
    if(type!=message_source->table_type || type==2 || index<0 || (unsigned)index!=message_source->index) {
        message_source->result=RECVX_MESSAGE_REQUIRED;return 0;
    }
    return 1;
}
static int message_static_read(MessageStaticSource *message_source,unsigned short *code)
{
    if(message_source->words>=message_source->budget) {
        message_source->result=RECVX_MESSAGE_BUDGET;return 0;
    }
    if(message_source->selected.offset>message_source->selected.end ||
       message_source->selected.end-message_source->selected.offset<2u) {
        message_source->result=RECVX_MESSAGE_MALFORMED;return 0;
    }
    *code=read16(message_source->table+message_source->selected.offset);
    message_source->selected.offset+=2u;++message_source->words;return 1;
}
static int message_static_skip(MessageStaticSource *message_source)
{
    unsigned short operand;
    return message_static_read(message_source,&operand);
}
static int message_static_glyph(MessageStaticSource *message_source,const MessageStaticPoint *pos,
    unsigned short code,int color,float pri)
{
    if(color<0 || (unsigned)color!=message_source->color || pri!=-1.0f ||
       !isfinite(pos->x) || !isfinite(pos->y)) {
        message_source->result=RECVX_MESSAGE_MALFORMED;return 0;
    }
    if(code>=1296u){message_source->result=RECVX_MESSAGE_REQUIRED;return 0;}
    if(message_source->draw.count>=RECVX_MESSAGE_MAX_GLYPHS) {
        message_source->result=RECVX_MESSAGE_BUDGET;return 0;
    }
    const unsigned i=message_source->draw.count;
    message_source->draw.origins[i]=text_origin(message_source->table,message_source->start,
        message_source->selected.end,message_source->selected.offset-2u,message_source->index,0);
    message_source->draw.origins[i].archive_entry=message_source->archive_entry;
    message_source->draw.glyphs[i]=(RecvxMessageGlyph){pos->x,pos->y,code,(uint16_t)color};
    ++message_source->draw.count;return 1;
}
static int message_static_glyph_ex(MessageStaticSource *message_source,const MessageStaticPoint *pos,
    unsigned short code,unsigned argb,float pri)
{
    /* This API admits indexed colors only; arbitrary Ex colors stay unexposed. */
    if(argb!=message_source->argb){message_source->result=RECVX_MESSAGE_REQUIRED;return 0;}
    return message_static_glyph(message_source,pos,code,(int)message_source->color,pri);
}
#include "message_static.inc"

static int static_draw_selected(const unsigned char *table,RecvxMessageRuntime selected,
    uint32_t archive_entry,unsigned index,int table_type,int prefix,
    float x,float y,unsigned color,unsigned count,unsigned word_budget,RecvxMessageDrawList *draw)
{
    if(!table || !draw || !isfinite(x) || !isfinite(y) || color>=5u ||
       index>(unsigned)INT_MAX || count>(unsigned)INT_MAX || word_budget>(unsigned)INT_MAX)
        return RECVX_MESSAGE_MALFORMED;
    static const uint32_t palette[5]={0xffffffffu,0xff20e0ffu,0xffff2020u,0xff20ff20u,0xff606060u};
    MessageStaticSource message_source={0};
    message_source.table=table;message_source.selected=selected;message_source.start=selected.offset;
    message_source.archive_entry=archive_entry;message_source.index=index;message_source.table_type=table_type;
    message_source.color=color;message_source.argb=palette[color];message_source.budget=word_budget;
    message_source.scale_x=message_source.scale_cr=1.0f;
    const int result=prefix?
        message_source_static_ex(&message_source,x,y,-1.0f,table_type,(int)index,palette[color],(int)count):
        message_source_static(&message_source,x,y,-1.0f,table_type,(int)index,(int)color,(int)count);
    if(message_source.result)return message_source.result;
    if(result<0)return RECVX_MESSAGE_MALFORMED;
    *draw=message_source.draw;return RECVX_MESSAGE_OK;
}

int recvx_message_static_draw(const unsigned char *table,size_t size,unsigned index,
    float x,float y,unsigned color,unsigned word_budget,RecvxMessageDrawList *draw)
{
    RecvxMessageRuntime selected={0};uint32_t flags=0,callback=0;
    if(recvx_message_set_system(table,size,index,&selected,&flags,&callback))return RECVX_MESSAGE_MALFORMED;
    return static_draw_selected(table,selected,0,index,1,0,x,y,color,0,word_budget,draw);
}
int recvx_message_static_draw_prefix(const unsigned char *table,size_t size,unsigned index,
    float x,float y,unsigned color,unsigned count,unsigned word_budget,RecvxMessageDrawList *draw)
{
    RecvxMessageRuntime selected={0};uint32_t flags=0,callback=0;
    if(recvx_message_set_system(table,size,index,&selected,&flags,&callback))return RECVX_MESSAGE_MALFORMED;
    return static_draw_selected(table,selected,0,index,1,1,x,y,color,count,word_budget,draw);
}
int recvx_message_room_static_draw(const RecvxRoomResourceView *room,unsigned index,
    float x,float y,unsigned color,unsigned word_budget,RecvxMessageDrawList *draw)
{
    RecvxMessageRuntime selected={0};uint32_t flags=0,callback=0;
    const int result=recvx_message_set_room(room,index,&selected,&flags,&callback,NULL,0);
    if(result)return result;
    return static_draw_selected(room->data,selected,room->text_archive_entry,index,0,0,
        x,y,color,0,word_budget,draw);
}

/* Call-local Ninja contract consumed by the existing font texture backend.
 * Source geometry has one owner; no persistent renderer state is emulated. */
typedef struct MessageFontPoint { float x,y; } MessageFontPoint;
typedef struct MessageFontColor { uint32_t color; struct { int u,v; } tex; } MessageFontColor;
typedef struct MessageFontPolygon {
    MessageFontPoint *p;
    MessageFontColor *col,*tex;
    int num;
} MessageFontPolygon;
typedef struct MessageFontCapture {
    float scale_x,scale_y;
    unsigned phase,slot;
    int result,submitted;
    RecvxMessageFontPolygon polygon;
} MessageFontCapture;
static int message_font_filter(MessageFontCapture *capture,int mode)
{
    if(capture->phase!=0u || mode!=0)goto malformed;
    capture->phase=1u;return 1;
malformed:capture->result=RECVX_MESSAGE_MALFORMED;return 0;
}
static int message_font_blend(MessageFontCapture *capture,int target,int mode)
{
    if(!((capture->phase==1u && target==0 && mode==8) ||
         (capture->phase==2u && target==1 && mode==6)))goto malformed;
    ++capture->phase;return 1;
malformed:capture->result=RECVX_MESSAGE_MALFORMED;return 0;
}
static int message_font_texture(MessageFontCapture *capture)
{
    if(capture->phase!=3u){capture->result=RECVX_MESSAGE_MALFORMED;return 0;}
    capture->phase=4u;return 1;
}
static int message_font_slot(MessageFontCapture *capture,int slot)
{
    if(capture->phase!=4u || slot<0 || slot>=4) {
        capture->result=RECVX_MESSAGE_REQUIRED;return 0;
    }
    capture->slot=(unsigned)slot;capture->phase=5u;return 1;
}
static void message_font_polygon(MessageFontCapture *capture,const MessageFontPolygon *polygon,
    unsigned vertices,float priority,unsigned attributes)
{
    if(capture->phase!=5u || !polygon || !polygon->p || !polygon->col || !polygon->tex ||
       polygon->num!=1 || vertices!=4u || !isfinite(priority) || attributes!=0x80000060u)goto malformed;
    for(unsigned i=0;i<4u;++i) {
        if(!isfinite(polygon->p[i].x) || !isfinite(polygon->p[i].y) ||
           polygon->col[i].color!=polygon->col[0].color ||
           polygon->tex[i].tex.u<0 || polygon->tex[i].tex.u>252 ||
           polygon->tex[i].tex.v<0 || polygon->tex[i].tex.v>252)goto malformed;
        capture->polygon.vertices[i]=(RecvxMessageFontVertex){polygon->p[i].x,polygon->p[i].y,
            polygon->tex[i].tex.u,polygon->tex[i].tex.v};
    }
    capture->polygon.argb=polygon->col[0].color;
    capture->polygon.texture_slot=capture->slot;
    capture->polygon.priority=priority;capture->polygon.attributes=attributes;
    capture->submitted=1;return;
malformed:capture->result=RECVX_MESSAGE_MALFORMED;
}
#include "message_font_polygon.inc"

#include "message_font_scale.inc"
int recvx_message_font_style_set(RecvxMessageFontStyle *style,float x,float y,float cr)
{
    if(!style || !isfinite(x) || !isfinite(y) || !isfinite(cr) ||
       x<0.25f || y<0.25f || cr<0.25f || x>4.0f || y>4.0f || cr>4.0f)
        return RECVX_MESSAGE_MALFORMED;
    message_source_scale(style,x,y,cr);style->valid=1;
    return RECVX_MESSAGE_OK;
}
int recvx_message_font_polygon_style(const RecvxMessageGlyph *glyph,
    const RecvxMessageFontStyle *style,RecvxMessageFontPolygon *output)
{
    if(!glyph || !output || !isfinite(glyph->x) || !isfinite(glyph->y) || glyph->color>=5u)
        return RECVX_MESSAGE_MALFORMED;
    if(glyph->code>=1296u)return RECVX_MESSAGE_REQUIRED;
    MessageFontCapture capture={0};capture.scale_x=capture.scale_y=1.0f;
    float priority=-1.0f;
    if(style && style->valid) {
        if(!isfinite(style->scale_x) || !isfinite(style->scale_y) || !isfinite(style->priority) ||
           style->scale_x<0.25f || style->scale_y<0.25f || style->scale_x>4.0f || style->scale_y>4.0f)
            return RECVX_MESSAGE_MALFORMED;
        capture.scale_x=style->scale_x;capture.scale_y=style->scale_y;priority=style->priority;
    }
    const MessageFontPoint pos={glyph->x,glyph->y};
    message_source_font(&capture,&pos,(int)glyph->code,(int)glyph->color,priority);
    if(capture.result)return capture.result;
    if(!capture.submitted)return RECVX_MESSAGE_MALFORMED;
    *output=capture.polygon;return RECVX_MESSAGE_OK;
}

int recvx_message_font_polygon(const RecvxMessageGlyph *glyph,RecvxMessageFontPolygon *output)
{
    return recvx_message_font_polygon_style(glyph,NULL,output);
}

/* The complete source name loop is shared by full and count-limited APIs.
 * Legacy APIs retain unit glyphs; source call-time API also captures font style. */
typedef struct MessageNamePoint { float x,y; } MessageNamePoint;
typedef struct MessageNameSource {
    const unsigned char *table;
    size_t size,offset,end;
    unsigned budget,words,id;
    const RecvxMessageRuntime *admission;
    uint32_t start;
    float scale_x;
    RecvxMessageFontStyle style;
    int result;
    RecvxMessageDrawList draw;
} MessageNameSource;

static int message_name_bind(MessageNameSource *name_source,int id)
{
    const uint32_t count=read32(name_source->table);
    if(count>name_source->size/4u-1u || id<0 || (unsigned)id>=count)goto malformed;
    if(name_source->admission) {
        name_source->offset=name_source->admission->offset;
        name_source->end=name_source->admission->end;
        goto bound;
    }
    name_source->offset=read32(name_source->table+((size_t)(unsigned)id+1u)*4u);
    if((name_source->offset&1u) || name_source->offset<((size_t)count+1u)*4u ||
       name_source->offset>name_source->size)goto malformed;
    name_source->end=name_source->size;
    if((unsigned)id+1u<count) {
        name_source->end=read32(name_source->table+((size_t)(unsigned)id+2u)*4u);
        if((name_source->end&1u) || name_source->end<name_source->offset ||
           name_source->end>name_source->size)goto malformed;
    }
bound:
    name_source->id=(unsigned)id;
    name_source->start=(uint32_t)name_source->offset;
    return 1;
malformed:
    name_source->result=RECVX_MESSAGE_MALFORMED;return 0;
}
static int message_name_read(MessageNameSource *name_source,unsigned short *code)
{
    if(name_source->words>=name_source->budget) {
        name_source->result=RECVX_MESSAGE_BUDGET;return 0;
    }
    if(name_source->end-name_source->offset<2u) {
        name_source->result=RECVX_MESSAGE_MALFORMED;return 0;
    }
    *code=read16(name_source->table+name_source->offset);
    name_source->offset+=2u;++name_source->words;
    return 1;
}
static int message_name_glyph(MessageNameSource *name_source,const MessageNamePoint *pos,
    unsigned short code,int color,float pri)
{
    /* Legacy callers use unit style; the source caller captures immutable style. */
    if(color!=0 || !isfinite(pri) ||
       !isfinite(pos->x) || !isfinite(pos->y)) {
        name_source->result=RECVX_MESSAGE_MALFORMED;return 0;
    }
    if(code>=1296u){name_source->result=RECVX_MESSAGE_REQUIRED;return 0;}
    if(name_source->draw.count>=RECVX_MESSAGE_MAX_GLYPHS) {
        name_source->result=RECVX_MESSAGE_BUDGET;return 0;
    }
    const unsigned index=name_source->draw.count;
    name_source->draw.origins[index]=text_origin(name_source->table,name_source->start,
        (uint32_t)name_source->end,(uint32_t)name_source->offset-2u,name_source->id,1);
    name_source->draw.glyphs[index]=(RecvxMessageGlyph){pos->x,pos->y,code,0};
    if(name_source->style.valid) {
        name_source->draw.styles[index]=name_source->style;
        name_source->draw.styles[index].priority=pri;
    }
    ++name_source->draw.count;
    return 1;
}
#include "message_item_name.inc"

static int message_name_decode(const unsigned char *table,size_t size,unsigned id,
    float *x,float y,unsigned count,unsigned word_budget,RecvxMessageDrawList *draw,
    unsigned *consumed,const RecvxMessageRuntime *admission,const RecvxMessageFontStyle *style)
{
    if(!table || !draw || !x || !consumed || size<4u || size>UINT32_MAX ||
       id>(unsigned)INT_MAX || count>(unsigned)INT_MAX || word_budget>(unsigned)INT_MAX ||
       !isfinite(*x) || !isfinite(y))return RECVX_MESSAGE_MALFORMED;
    MessageNameSource name_source={0};
    name_source.table=table;name_source.size=size;name_source.budget=word_budget;
    name_source.scale_x=1.0f;name_source.admission=admission;
    if(style && style->valid) {
        if(!isfinite(style->scale_x) || style->scale_x<0.25f || style->scale_x>4.0f ||
           style->scale_y!=1.0f || style->scale_cr!=1.0f || !isfinite(style->priority))
            return RECVX_MESSAGE_MALFORMED;
        name_source.style=*style;name_source.scale_x=style->scale_x;
    }
    MessageNamePoint pos={*x,y};
    const int result=message_source_item_name(&name_source,&pos,(int)id,0,(int)count,style && style->valid?style->priority:-1.0f);
    if(name_source.result)return name_source.result;
    if(result<0)return RECVX_MESSAGE_MALFORMED;
    *draw=name_source.draw;*x=pos.x;*consumed=(unsigned)result;
    return RECVX_MESSAGE_OK;
}

int recvx_message_item_name(const unsigned char *table, size_t size, unsigned id,
                            float x, float y, unsigned word_budget,
                            RecvxMessageDrawList *draw)
{
    unsigned consumed=0;
    return message_name_decode(table,size,id,&x,y,0u,word_budget,draw,&consumed,NULL,NULL);
}

int recvx_message_item_name_style(const unsigned char *table,size_t size,unsigned id,
    float x,float y,unsigned word_budget,const RecvxMessageFontStyle *style,RecvxMessageDrawList *draw)
{
    unsigned consumed=0;
    if(!style || !style->valid)return RECVX_MESSAGE_MALFORMED;
    return message_name_decode(table,size,id,&x,y,0u,word_budget,draw,&consumed,NULL,style);
}

int recvx_message_item_name_reveal(const unsigned char *table, size_t size, unsigned id,
    float *x, float y, unsigned count, unsigned word_budget,
    RecvxMessageDrawList *draw, unsigned *consumed)
{
    /* Preserve this API's whole-table/minimum-greater-offset admission.
     * The full-name API retains its selected/next-entry admission instead. */
    RecvxMessageRuntime admission={0};uint32_t flags=0,callback=0;
    if(recvx_message_set_system(table,size,id,&admission,&flags,&callback))
        return RECVX_MESSAGE_MALFORMED;
    return message_name_decode(table,size,id,x,y,count,word_budget,draw,consumed,&admission,NULL);
}

int recvx_message_inventory_tick(uint32_t *state_flags,unsigned subscreen,uint32_t pad_press)
{
    if(!state_flags || subscreen>255u)return RECVX_MESSAGE_MALFORMED;
    uint32_t flags=*state_flags;
    if(subscreen!=0x80u && (flags&0x4000u) && (flags&0x1000u) &&
        ((pad_press&0x1800u) || (flags&0x8000u) ||
         ((pad_press&0x4000u) && !(subscreen&8u))))flags&=~0x200u;
    *state_flags=flags;
    return RECVX_MESSAGE_OK;
}

int recvx_message_game_tick(uint32_t *state_flags, uint32_t *callback_flags,
                            uint32_t pad_press)
{
    if (!state_flags || !callback_flags) return RECVX_MESSAGE_MALFORMED;
    uint32_t flags=*state_flags, callback=*callback_flags;
    /* game.c::bhMainSequence retires the previous completion request before
     * evaluating this frame's terminal input. Do not collapse the two frames. */
    if ((flags&0x400000u) && !(callback&1u)) {
        if (!(callback&0x200000u) && (flags&(0x2000u|0x80u)))
            return RECVX_MESSAGE_REQUIRED; /* Saved Pad/examine owners. */
        if (callback&0x20000000u) { callback|=0x1000u; callback&=~0x20000000u; }
        if (callback&0x200000u) flags&=~0x200u;
        else flags&=~0x400200u;
    }
    if ((flags&0x200u) && (flags&0x4000u) && (flags&0x1000u) &&
        ((pad_press&0x1800u) || ((callback&0x1000u) && !(callback&1u)))) {
        flags|=0x400000u;
        callback|=0x2000u;
        callback&=~0x1000u;
    }
    *state_flags=flags; *callback_flags=callback;
    return RECVX_MESSAGE_OK;
}

int recvx_message_modal_game_tick(uint32_t *state_flags, uint32_t *callback_flags,
    uint32_t *special_flags, RecvxMessageModalInput *input)
{
    if(!state_flags || !callback_flags || !special_flags || !input || input->valid>1u)
        return RECVX_MESSAGE_MALFORMED;
    uint32_t flags=*state_flags,callback=*callback_flags,special=*special_flags;
    RecvxMessageModalInput pad=*input;
    if((flags&0x2000u) && (flags&0x80u) && !pad.valid) return RECVX_MESSAGE_REQUIRED;
    if(((callback&0x20u) || ((flags&0x400000u) && !(callback&1u) &&
        !(callback&0x200000u) && (flags&0x2000u))) && !pad.valid)
        return RECVX_MESSAGE_REQUIRED;
    if((flags&0x400000u) && !(callback&1u) && !(callback&0x200000u) &&
        (flags&0x2000u) && !(flags&0x80u)) {
        flags&=~0x402200u;special=UINT32_MAX;
        if(!(callback&4u))flags&=~4u;
        pad.on=pad.saved_on;pad.press=pad.saved_press;pad.old=pad.saved_old;pad.valid=0;
        if(callback&0x20000000u){callback|=0x1000u;callback&=~0x20000000u;}
    }
    if(callback&0x20u){callback&=~0x20u;special=(flags&0x80u)?(special&0x8au)|0x30u:0x30u;}
    /* Fixed examine completion is retired by the camera/SYS owner above. */
    uint32_t message_flags=flags&~((flags&0x80u)?0x2080u:0u);
    const int result=recvx_message_game_tick(&message_flags,&callback,pad.press);
    if(result)return result;
    flags=message_flags|(flags&0x2080u);
    *state_flags=flags;*callback_flags=callback;*special_flags=special;*input=pad;
    return RECVX_MESSAGE_OK;
}

/* Complete original controller operates on the one existing message owner.
 * Production retains accepted writes on rejection; legacy APIs stage explicitly. */
typedef struct MessageControlPoint { float x,y; } MessageControlPoint;
typedef struct MessageControlSource {
    const RecvxRoomResourceView *room;
    RecvxMessageRuntime *state;
    uint32_t *flags,*callback,*special;
    RecvxMessageModalInput *pad;
    RecvxMessageDrawList *draw;
    const RecvxSystemMessageTables *tables;
    uint32_t cursor,start,game_flags,task_flags,task_suspended;
    unsigned budget,words;
    uint16_t item_id;
    float scale_x,scale_cr;
    MessageControlPoint anchors[16];
    int (*sound)(void *);
    void *sound_context;
    int result;
    const char *reason;
} MessageControlSource;
static int message_control_fail(MessageControlSource *control,int result,const char *reason)
{
    control->result=result;control->reason=reason;return 0;
}
static int message_control_read(MessageControlSource *control,unsigned short *code)
{
    if(control->words>=control->budget)
        return message_control_fail(control,RECVX_MESSAGE_BUDGET,"message word budget exhausted");
    if(control->cursor>control->state->end || control->state->end-control->cursor<2u)
        return message_control_fail(control,RECVX_MESSAGE_MALFORMED,"message code/operand truncated");
    *code=read16(control->room->data+control->cursor);control->cursor+=2u;++control->words;return 1;
}
static int message_control_skip(MessageControlSource *control)
{
    unsigned short ignored;
    return message_control_read(control,&ignored);
}
static int message_control_wait(MessageControlSource *control)
{
    unsigned short wait;
    if(!message_control_read(control,&wait))return 0;
    control->state->timer=(int)wait;return 1;
}
static int message_control_add(MessageControlSource *control,int32_t *value,int add)
{
    if((add>0 && *value>INT32_MAX-add) || (add<0 && *value<INT32_MIN-add))
        return message_control_fail(control,RECVX_MESSAGE_MALFORMED,"message counter overflow");
    *value+=add;return 1;
}
static int message_control_anchor(MessageControlSource *control,const MessageControlPoint *pos)
{
    if(!control->draw)return message_control_fail(control,RECVX_MESSAGE_REQUIRED,"message selection draw owner required");
    const int index=control->state->selection_count;
    if(index<0 || index>=16)return message_control_fail(control,RECVX_MESSAGE_BUDGET,"message selection capacity exhausted");
    control->anchors[index]=*pos;
    control->draw->choice_x[index]=pos->x;
    control->draw->choice_y[index]=pos->y;
    control->draw->choice_count=(uint8_t)(index+1);
    return 1;
}
static int message_control_selection(MessageControlSource *control)
{
    const int count=control->state->selection_count,index=control->state->selection;
    if(count<=0 || count>16 || index<0 || index>=count)
        return message_control_fail(control,RECVX_MESSAGE_MALFORMED,"message selected index invalid");
    return 1;
}
static int message_control_position(MessageControlSource *control,MessageControlPoint *pos)
{
    if(!message_control_selection(control))return 0;
    *pos=control->anchors[control->state->selection];return 1;
}
static int message_control_glyph(MessageControlSource *control,const MessageControlPoint *pos,
    unsigned short code,int color,int indicator)
{
    if(!control->draw)return message_control_fail(control,RECVX_MESSAGE_REQUIRED,"message glyph/control drawing required");
    if(code>=1296u)return message_control_fail(control,RECVX_MESSAGE_REQUIRED,"message font atlas required");
    if(color<0 || color>=5 || !isfinite(pos->x) || !isfinite(pos->y))
        return message_control_fail(control,RECVX_MESSAGE_MALFORMED,"message glyph malformed");
    if(control->draw->count>=RECVX_MESSAGE_MAX_GLYPHS)
        return message_control_fail(control,RECVX_MESSAGE_BUDGET,"message glyph capacity exhausted");
    const unsigned index=control->draw->count;
    if(!indicator) {
        control->draw->origins[index]=text_origin(control->room->data,control->start,
            control->state->end,control->cursor-2u,control->state->index-1u,0);
        control->draw->origins[index].archive_entry=control->state->system_table?0u:control->room->text_archive_entry;
    }
    control->draw->glyphs[index]=(RecvxMessageGlyph){pos->x,pos->y,code,(uint16_t)color};
    ++control->draw->count;return 1;
}
static int message_control_name(MessageControlSource *control,MessageControlPoint *pos,
    unsigned short id,int revealed,int *consumed)
{
    if(!control->tables || !control->draw)
        return message_control_fail(control,RECVX_MESSAGE_REQUIRED,"message item name owner required");
    if(revealed<0 || revealed>control->state->count || control->state->count-revealed==INT32_MAX)
        return message_control_fail(control,RECVX_MESSAGE_MALFORMED,"message item count overflow");
    RecvxMessageDrawList name={0};unsigned count=0;
    const int result=recvx_message_item_name_reveal(control->tables->names,control->tables->names_size,id,
        &pos->x,pos->y,(unsigned)(control->state->count-revealed)+1u,control->budget-control->words,&name,&count);
    if(result)return message_control_fail(control,result,"message item name decode failed");
    if(count>(unsigned)INT_MAX)return message_control_fail(control,RECVX_MESSAGE_MALFORMED,"message name count overflow");
    if(name.count>RECVX_MESSAGE_MAX_GLYPHS-control->draw->count)
        return message_control_fail(control,RECVX_MESSAGE_BUDGET,"message item glyph capacity exhausted");
    RecvxMessageTextOrigin parent=text_origin(control->room->data,control->start,
        control->state->end,control->cursor-4u,control->state->index-1u,0);
    if(name.count && !control->draw->count && parent.bytes && !parent.word) {
        parent.archive_entry=control->state->system_table?0u:control->room->text_archive_entry;
        control->draw->leading_item_page=parent;
    }
    for(unsigned i=0;i<name.count;++i)name.origins[i].parent_bytes=parent.bytes;
    memcpy(control->draw->origins+control->draw->count,name.origins,name.count*sizeof(name.origins[0]));
    memcpy(control->draw->glyphs+control->draw->count,name.glyphs,name.count*sizeof(name.glyphs[0]));
    memcpy(control->draw->styles+control->draw->count,name.styles,name.count*sizeof(name.styles[0]));
    control->draw->count+=name.count;*consumed=(int)count;return 1;
}
static int message_control_sound(MessageControlSource *control)
{
    if(!control->sound)return message_control_fail(control,RECVX_MESSAGE_REQUIRED,"message selection navigation sound owner required");
    if(control->sound(control->sound_context))
        return message_control_fail(control,RECVX_MESSAGE_REQUIRED,"message navigation device delivery failed");
    return 1;
}
#include "message_control.inc"

static int message_control_execute(MessageControlSource *control,unsigned mode,char *error,size_t error_size)
{
    if(error && error_size)error[0]=0;
    if(!control->room || !control->room->data || !control->state || !control->state->valid ||
       !control->flags || !control->callback || !control->special || !control->pad ||
       control->state->offset>control->state->end || control->state->end>control->room->size ||
       (control->state->offset&1u) || control->state->count<0 || control->state->timer<0 ||
       control->state->flash<0 || control->state->flash==INT32_MAX || mode>2u) {
        message_control_fail(control,RECVX_MESSAGE_MALFORMED,"message control owner/range/counter invalid");
        goto done;
    }
    if(!(*control->flags&0x200u)) {
        if(control->draw)*control->draw=(RecvxMessageDrawList){0};
        return RECVX_MESSAGE_OK;
    }
    if((*control->flags&0x2000u) && control->pad->valid!=1u) {
        message_control_fail(control,RECVX_MESSAGE_REQUIRED,"message modal Pad/fixed-camera owner required");goto done;
    }
    control->start=control->state->offset;control->scale_x=control->scale_cr=1.0f;
    if(control->draw) {
        *control->draw=(RecvxMessageDrawList){0};
        control->draw->resolved_item_id=control->item_id;
        control->draw->resolved_item_valid=control->tables && control->tables->names &&
            control->tables->names_size>=4u && control->item_id<read32(control->tables->names);
    }
    message_source_control(control,(int)mode);
    if(!control->result)++control->state->presentation_ticks;
done:
    if(control->result && error && error_size)snprintf(error,error_size,"%s",control->reason);
    return control->result;
}

int recvx_message_control_source(const RecvxRoomResourceView *room,RecvxMessageRuntime *state,
    uint32_t *state_flags,uint32_t *callback_flags,uint32_t game_flags,uint32_t task_flags,uint32_t task_suspended,
    unsigned mode,unsigned word_budget,RecvxMessageDrawList *draw,const RecvxSystemMessageTables *tables,
    unsigned item_id,int (*navigation_sound)(void *),void *sound_context,uint32_t *special_flags,
    RecvxMessageModalInput *input,char *error,size_t error_size)
{
    MessageControlSource control={0};
    control.room=room;control.state=state;control.flags=state_flags;control.callback=callback_flags;
    control.special=special_flags;control.pad=input;control.draw=draw;control.tables=tables;
    control.game_flags=game_flags;control.task_flags=task_flags;control.task_suspended=task_suspended;
    control.budget=word_budget;control.sound=navigation_sound;control.sound_context=sound_context;
    if(item_id>UINT16_MAX) {
        if(error && error_size)snprintf(error,error_size,"message item identity outside source ushort");
        return RECVX_MESSAGE_MALFORMED;
    }
    control.item_id=(uint16_t)item_id;
    return message_control_execute(&control,mode,error,error_size);
}

int recvx_message_control_draw_items_modal(const RecvxRoomResourceView *room,RecvxMessageRuntime *state,
    uint32_t *state_flags,uint32_t *callback_flags,uint32_t pad_on,uint32_t pad_press,unsigned mode,
    unsigned word_budget,RecvxMessageDrawList *draw,const RecvxSystemMessageTables *tables,unsigned item_id,
    int (*navigation_sound)(void *),void *sound_context,uint32_t *special_flags,RecvxMessageModalInput *input,
    char *error,size_t error_size)
{
    if(!state || !state_flags || !callback_flags) {
        if(error && error_size)snprintf(error,error_size,"message control owner missing");
        return RECVX_MESSAGE_MALFORMED;
    }
    if((*state_flags&0x2000u) && (!special_flags || !input)) {
        if(error && error_size)snprintf(error,error_size,"message modal Pad/fixed-camera owner required");
        return RECVX_MESSAGE_REQUIRED;
    }
    const int active=(*state_flags&0x200u)!=0;
    RecvxMessageRuntime staged=*state;uint32_t flags=*state_flags,callback=*callback_flags;
    uint32_t special=special_flags?*special_flags:0u;
    RecvxMessageModalInput pad=input?*input:(RecvxMessageModalInput){0};
    pad.on=pad_on;pad.press=pad_press;
    RecvxMessageDrawList batch={0};
    const int result=recvx_message_control_source(room,&staged,&flags,&callback,0u,0u,0u,mode,word_budget,
        draw?&batch:NULL,tables,item_id,navigation_sound,sound_context,&special,&pad,error,error_size);
    if(result)return result;
    *state=staged;*state_flags=flags;*callback_flags=callback;
    if(special_flags)*special_flags=special;
    if(input && active)*input=pad;
    if(draw)*draw=batch;
    return RECVX_MESSAGE_OK;
}

int recvx_message_control_draw_items(const RecvxRoomResourceView *room, RecvxMessageRuntime *state,
    uint32_t *state_flags, uint32_t *callback_flags, uint32_t pad_on, uint32_t pad_press,
    unsigned mode, unsigned word_budget, RecvxMessageDrawList *draw,
    const RecvxSystemMessageTables *tables, unsigned item_id,
    int (*navigation_sound)(void *), void *sound_context, char *error, size_t error_size)
{
    return recvx_message_control_draw_items_modal(room,state,state_flags,callback_flags,
        pad_on,pad_press,mode,word_budget,draw,tables,item_id,navigation_sound,sound_context,
        NULL,NULL,error,error_size);
}

int recvx_message_control_draw(const RecvxRoomResourceView *room, RecvxMessageRuntime *state,
    uint32_t *state_flags, uint32_t *callback_flags, uint32_t pad_on, uint32_t pad_press,
    unsigned mode, unsigned word_budget, RecvxMessageDrawList *draw, char *error, size_t error_size)
{
    return recvx_message_control_draw_items(room,state,state_flags,callback_flags,pad_on,pad_press,
        mode,word_budget,draw,NULL,0,NULL,NULL,error,error_size);
}

int recvx_message_control(const RecvxRoomResourceView *room, RecvxMessageRuntime *state,
                          uint32_t *state_flags, uint32_t *callback_flags,
                          uint32_t pad_on, unsigned word_budget, char *error, size_t error_size)
{
    return recvx_message_control_draw(room,state,state_flags,callback_flags,pad_on,0,0,
                                     word_budget,NULL,error,error_size);
}

static int failure(char *error, size_t size, const char *reason, int result)
{
    if (error && size) snprintf(error, size, "%s", reason);
    return result;
}

int recvx_message_set_room(const RecvxRoomResourceView *room, unsigned index,
                          RecvxMessageRuntime *state, uint32_t *state_flags,
                          uint32_t *callback_flags, char *error, size_t error_size)
{
    if (error && error_size) error[0] = 0;
    if (!room || !room->data || !state || !state_flags || !callback_flags)
        return failure(error, error_size, "message owner missing", RECVX_ROOM_BAD_ARGUMENT);
    if (room->size > UINT32_MAX || room->root_offset > room->size ||
        room->size - room->root_offset < 0xb4u)
        return failure(error, error_size, "message root truncated", RECVX_ROOM_TRUNCATED);
    const unsigned char *root = room->data + room->root_offset;
    const uint32_t base = read32(root + 0x38);
    const uint32_t count = read32(root + 0xb0);
    if (!count || index >= count || base < room->root_offset + 0xb4u ||
        base > room->size || room->size - base < 4)
        return failure(error, error_size, "message table/index invalid", RECVX_ROOM_BAD_OFFSET);
    /* Section ownership ends at the nearest following known room section.
     * Do not let a malformed string wander into event lights or model data. */
    uint32_t end = (uint32_t)room->size;
    for (unsigned i = 0; i < 16; ++i) {
        const uint32_t candidate = read32(root + i * 4u);
        if (candidate > base && candidate < end) end = candidate;
    }
    const uint32_t headers[] = {room->data_offset, room->event_offset, room->texture_offset};
    for (unsigned i = 0; i < 3; ++i)
        if (headers[i] > base && headers[i] < end) end = headers[i];
    const size_t span = (size_t)end - base;
    if (span < 4 || count > (span - 4) / 4 || read32(room->data + base) != count)
        return failure(error, error_size, "message table count/extent invalid", RECVX_ROOM_BAD_OFFSET);
    const uint32_t table_bytes = (count + 1u) * 4u;
    const uint32_t selected = read32(room->data + base + (index + 1u) * 4u);
    uint32_t limit = (uint32_t)span;
    for (uint32_t i = 0; i < count; ++i) {
        const uint32_t offset = read32(room->data + base + (i + 1u) * 4u);
        if ((offset & 1u) || offset < table_bytes || offset > span || span - offset < 2)
            return failure(error, error_size, "message relative offset invalid", RECVX_ROOM_BAD_OFFSET);
        if (offset > selected && offset < limit) limit = offset;
    }
    if (limit - selected < 2)
        return failure(error, error_size, "message stream truncated", RECVX_ROOM_TRUNCATED);
    if(message_initialize_admitted(base+selected,base+limit,index,0,state,state_flags,callback_flags))
        return failure(error,error_size,"message source initialization rejected",RECVX_ROOM_BAD_OFFSET);
    return RECVX_ROOM_OK;
}
