#ifndef RECVX_MESSAGE_RUNTIME_H
#define RECVX_MESSAGE_RUNTIME_H
#include "versions/ps2/runtime/room_resource.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Host-owned state; no SYS_WORK or message-table pointer overlay. Offsets
 * remain relative to the bound room. Lifetime ends before room detachment. */
typedef struct RecvxMessageRuntime {
    uint32_t offset, end, index;
    int32_t count, timer, flash, selection;
    int32_t selection_count;
    uint8_t valid, system_table;
    /* Derived presentation clock, advanced only by accepted source controls.
     * Reset by every source message initializer; not saved or PS2 ABI. */
    uint64_t presentation_ticks;
} RecvxMessageRuntime;

/* Source Pad backup shared by message and fixed-camera bhCheckExmAtari
 * type3. SYS flags and CAM_WORK own the fixed examination lifetime. */
typedef struct RecvxMessageModalInput {
    uint32_t on, press, old;
    uint32_t saved_on, saved_press, saved_old;
    uint8_t valid;
} RecvxMessageModalInput;

typedef struct RecvxSystemMessageTables {
    const unsigned char *names, *messages;
    size_t names_size, messages_size;
} RecvxSystemMessageTables;

int recvx_message_system_tables(const unsigned char *data, size_t size,
                                RecvxSystemMessageTables *output);

/* Implements bhSetMessage(0,index). All output, including flag banks, is
 * unchanged on failure. Control/drawing is a distinct per-frame service. */
int recvx_message_set_room(const RecvxRoomResourceView *room, unsigned index,
                          RecvxMessageRuntime *state, uint32_t *state_flags,
                          uint32_t *callback_flags, char *error, size_t error_size);
int recvx_message_set_system(const unsigned char *table, size_t size, unsigned index,
                            RecvxMessageRuntime *state, uint32_t *state_flags,
                            uint32_t *callback_flags);
enum RecvxMessageControlResult {
    RECVX_MESSAGE_OK=0, RECVX_MESSAGE_MALFORMED=1,
    RECVX_MESSAGE_REQUIRED=2, RECVX_MESSAGE_BUDGET=3
};
/* bhMainSequence: retire last frame's message, then accept terminal input.
 * Modal/examine restoration requires additional owners and stays atomic. */
int recvx_message_game_tick(uint32_t *state_flags, uint32_t *callback_flags,
                            uint32_t pad_press);
/* sub1.c::SpriteOnOff inventory tail; never substitutes callback completion. */
int recvx_message_inventory_tick(uint32_t *state_flags, unsigned subscreen,
    uint32_t pad_press);
int recvx_message_modal_game_tick(uint32_t *state_flags, uint32_t *callback_flags,
    uint32_t *special_flags, RecvxMessageModalInput *input);
enum { RECVX_MESSAGE_MAX_GLYPHS = 512 };
typedef struct RecvxMessageGlyph {
    float x, y;
    uint16_t code, color;
} RecvxMessageGlyph;
/* Frame-local immutable host borrows, never PS2 pointers or serialized ABI.
     * Kept separately so source glyph differential probes remain unchanged.
     * Each glyph references its exact source page, including name substitutions.
     * The resource owner outlives synchronous presentation of this draw list. */
typedef struct RecvxMessageTextOrigin {
        const unsigned char *bytes;
        /* Non-null only for a name substituted into this exact body page. */
        const unsigned char *parent_bytes;
        uint32_t size, word, index, archive_entry;
        uint8_t names, axe_variant;
} RecvxMessageTextOrigin;
/* Call-time derived font state, never disk/PS2 ABI. A zero valid byte
 * preserves the established unit-font API. Priority is retained; global OT
 * submission remains a separate renderer boundary. */
typedef struct RecvxMessageFontStyle {
    float scale_x,scale_y,scale_cr,priority;
    uint32_t submission;
    uint8_t valid;
} RecvxMessageFontStyle;
typedef struct RecvxMessageDrawList {
    uint32_t count;
    RecvxMessageGlyph glyphs[RECVX_MESSAGE_MAX_GLYPHS];
    RecvxMessageTextOrigin origins[RECVX_MESSAGE_MAX_GLYPHS];
    RecvxMessageFontStyle styles[RECVX_MESSAGE_MAX_GLYPHS];
    /* Source item argument, available before reveal reaches FF03/FFFF. */
    uint32_t resolved_item_id;
    uint8_t resolved_item_valid, axe_variant;
    /* Previous submitted FF04 cells, for inventory pointer hit-testing. */
    uint8_t choice_count;
    float choice_x[16],choice_y[16];
    /* A leading FF03 can reveal its name before any body glyph exists. */
    RecvxMessageTextOrigin leading_item_page;
} RecvxMessageDrawList;
/* Derived pointer-free font polygon, not a serialized Ninja/PS2 structure.
 * Unit legacy API or captured call-time style; priority retains no global OT claim. */
typedef struct RecvxMessageFontVertex { float x,y; int32_t u,v; } RecvxMessageFontVertex;
typedef struct RecvxMessageFontPolygon {
    RecvxMessageFontVertex vertices[4];
    uint32_t argb,texture_slot,attributes;
    float priority;
} RecvxMessageFontPolygon;
int recvx_message_font_polygon(const RecvxMessageGlyph *glyph,RecvxMessageFontPolygon *output);
int recvx_message_font_polygon_style(const RecvxMessageGlyph *glyph,
    const RecvxMessageFontStyle *style,RecvxMessageFontPolygon *output);
/* Complete source setter over an explicitly owned call context. No shadow SYS. */
int recvx_message_font_style_set(RecvxMessageFontStyle *style,float x,float y,float cr);
int recvx_message_item_name_style(const unsigned char *table,size_t size,unsigned id,
    float x,float y,unsigned word_budget,const RecvxMessageFontStyle *style,
    RecvxMessageDrawList *draw);
/* Original US metrics and start positions, extracted from pinned message.c. */
float recvx_message_font_size(uint16_t code);
int recvx_message_static_draw(const unsigned char *table, size_t size, unsigned index,
                              float x, float y, unsigned color, unsigned word_budget,
                              RecvxMessageDrawList *draw);
/* bhDispMessage mes_typ=0: checked room table and room localization identity,
 * without writes to the live interactive message state. */
int recvx_message_room_static_draw(const RecvxRoomResourceView *room, unsigned index,
    float x, float y, unsigned color, unsigned word_budget, RecvxMessageDrawList *draw);
/* bhDispMessageEx prefix count includes ff01 spaces. Zero means full text. */
int recvx_message_static_draw_prefix(const unsigned char *table, size_t size, unsigned index,
    float x, float y, unsigned color, unsigned count, unsigned word_budget,
    RecvxMessageDrawList *draw);
int recvx_message_item_name(const unsigned char *table, size_t size, unsigned id,
                            float x, float y, unsigned word_budget,
                            RecvxMessageDrawList *draw);
/* bhDispItemName count: spaces count as characters; a count-limited prefix
 * returns consumed=0 until the terminator is reached. Outputs are atomic. */
int recvx_message_item_name_reveal(const unsigned char *table, size_t size, unsigned id,
    float *x, float y, unsigned count, unsigned word_budget,
    RecvxMessageDrawList *draw, unsigned *consumed);
extern const float recvx_message_positions[3][4];
/* Bounded bhControlMessage text lane, unit-font compatibility scope; original initialization is bhInitSystem.
 * mode already includes the Movie task's mode0->2 override. Full frame draw
 * list and state publish together. NULL output retains the no-draw seam.
 * Item names, selections and modal restoration remain explicit required. */
int recvx_message_control_draw(const RecvxRoomResourceView *room, RecvxMessageRuntime *state,
                          uint32_t *state_flags, uint32_t *callback_flags,
                          uint32_t pad_on, uint32_t pad_press, unsigned mode,
                          unsigned word_budget, RecvxMessageDrawList *draw,
                          char *error, size_t error_size);
int recvx_message_control_draw_items(const RecvxRoomResourceView *room, RecvxMessageRuntime *state,
    uint32_t *state_flags, uint32_t *callback_flags, uint32_t pad_on, uint32_t pad_press,
    unsigned mode, unsigned word_budget, RecvxMessageDrawList *draw,
    const RecvxSystemMessageTables *tables, unsigned item_id,
    int (*navigation_sound)(void *), void *sound_context, char *error, size_t error_size);
/* Complete source controller over existing authoritative owners. Production
 * rejection retains accepted state/Pad/draw writes and prior sound submissions.
 * The source Movie mode override and modal gm/sp flags are consumed here. */
int recvx_message_control_source(const RecvxRoomResourceView *room,RecvxMessageRuntime *state,
    uint32_t *state_flags,uint32_t *callback_flags,uint32_t game_flags,uint32_t task_flags,uint32_t task_suspended,
    unsigned mode,unsigned word_budget,RecvxMessageDrawList *draw,const RecvxSystemMessageTables *tables,
    unsigned item_id,int (*navigation_sound)(void *),void *sound_context,uint32_t *special_flags,
    RecvxMessageModalInput *input,char *error,size_t error_size);
int recvx_message_control_draw_items_modal(const RecvxRoomResourceView *room, RecvxMessageRuntime *state,
    uint32_t *state_flags, uint32_t *callback_flags, uint32_t pad_on, uint32_t pad_press,
    unsigned mode, unsigned word_budget, RecvxMessageDrawList *draw,
    const RecvxSystemMessageTables *tables, unsigned item_id,
    int (*navigation_sound)(void *), void *sound_context,
    uint32_t *special_flags, RecvxMessageModalInput *input, char *error, size_t error_size);
/* Source wait/terminal control without drawing. Unsupported glyph/selection/
 * modal input paths do not publish partial state. Timer is decremented at
 * frame tail, never completed eagerly. Re-scan from mes_dp each source frame. */
int recvx_message_control(const RecvxRoomResourceView *room, RecvxMessageRuntime *state,
                          uint32_t *state_flags, uint32_t *callback_flags,
                          uint32_t pad_on, unsigned word_budget, char *error, size_t error_size);
#ifdef __cplusplus
}
#endif
#endif
