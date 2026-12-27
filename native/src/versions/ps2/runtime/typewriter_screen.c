#include "versions/ps2/runtime/typewriter_screen.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

struct RecvxTypewriterScreen {
    unsigned char *messages;
    size_t message_size;
    RecvxInventoryResource *background;
    RecvxModelTexture fonts[4];
};

static unsigned char *read_range(RecvxDisc *disc, RecvxRange range)
{
    if (!range.size || range.size > 16u * 1024u * 1024u) return NULL;
    unsigned char *data = malloc((size_t)range.size);
    if (data && !recvx_disc_read(disc, range, 0, data, (size_t)range.size)) {
        free(data); data = NULL;
    }
    return data;
}

void recvx_typewriter_screen_destroy(RecvxTypewriterScreen *screen)
{
    if (!screen) return;
    recvx_inventory_resource_destroy(screen->background);
    for (unsigned i = 0; i < 4; ++i) free(screen->fonts[i].rgba);
    free(screen->messages);
    free(screen);
}

int recvx_typewriter_screen_create(RecvxDisc *disc, RecvxTypewriterScreen **output)
{
    if (!disc || !output || *output) return 0;
    RecvxTypewriterScreen *screen = calloc(1, sizeof(*screen));
    RecvxEffectRuntimeManifest *manifest = calloc(1, sizeof(*manifest));
    RecvxRange range, entry;
    RecvxAfs archive;
    unsigned char *bytes = NULL;
    int ok = 0;
    if (!screen || !manifest || !recvx_disc_find(disc, "SYSMES.ALD", &range) ||
        !(screen->messages = read_range(disc, range))) goto done;
    screen->message_size = (size_t)range.size;
    RecvxSystemMessageTables tables;
    if (recvx_message_system_tables(screen->messages, screen->message_size, &tables) ||
        !recvx_disc_find(disc, "ITEM1.AFS", &range) || !recvx_afs_open(disc, range, &archive) ||
        !recvx_afs_entry(disc, &archive, 144, &entry) || !(bytes = read_range(disc, entry)) ||
        recvx_inventory_resource_create(bytes, (size_t)entry.size, &screen->background) ||
        screen->background->count != 3u) goto done;
    free(bytes); bytes = NULL;
    if (!recvx_disc_find(disc, "SYSTEM.AFS", &range) || !recvx_afs_open(disc, range, &archive) ||
        !recvx_afs_entry(disc, &archive, 1, &entry) || !(bytes = read_range(disc, entry)) ||
        recvx_effect_build_runtime_manifest(bytes, (size_t)entry.size, manifest) ||
        manifest->texture_slot_count < 4u) goto done;
    for (unsigned i = 0; i < 4; ++i) {
        const RecvxEffectTextureSlot *slot = &manifest->slots[i];
        if (slot->texture_index >= manifest->texture_count) goto done;
        const RecvxEffectRuntimeTexture *texture = &manifest->textures[slot->texture_index];
        RecvxModelTexture *font = &screen->fonts[i];
        font->info.width = texture->width; font->info.height = texture->height;
        font->rgba_size = (size_t)texture->width * texture->height * 4u;
        if (!font->rgba_size || font->rgba_size > 4u * 1024u * 1024u ||
            !(font->rgba = malloc(font->rgba_size)) ||
            recvx_effect_runtime_decode_indexed(bytes, (size_t)entry.size, manifest,
                slot->texture_index, slot->palette_index, font->rgba, font->rgba_size)) goto done;
    }
    *output = screen; screen = NULL; ok = 1;
done:
    free(bytes); free(manifest); recvx_typewriter_screen_destroy(screen);
    return ok;
}

const RecvxInventoryResource *recvx_typewriter_screen_background(const RecvxTypewriterScreen *screen)
{ return screen ? screen->background : NULL; }
const RecvxModelTexture *recvx_typewriter_screen_font(const RecvxTypewriterScreen *screen, unsigned index)
{ return screen && index < 4u ? &screen->fonts[index] : NULL; }

static int message_prefix(const RecvxSystemMessageTables *tables, unsigned id,
    float x, float y, unsigned color, unsigned count, RecvxTypewriterDraw *draw)
{
    RecvxMessageDrawList line = {0};
    if (recvx_message_static_draw_prefix(tables->messages, tables->messages_size, id,
        x, y, color, count, 1024, &line) || line.count > RECVX_MESSAGE_MAX_GLYPHS - draw->text.count) return 0;
    for (unsigned i = 0; i < line.count; ++i) {
        /* Source Save/Load uses bhFontScaleSet(0.71,0.71,0.75). */
        line.glyphs[i].x = x + (line.glyphs[i].x - x) * draw->font_scale;
        line.glyphs[i].y = y + (line.glyphs[i].y - y) * 0.75f;
        draw->text.origins[draw->text.count]=line.origins[i];
        draw->text.glyphs[draw->text.count++] = line.glyphs[i];
    }
    return 1;
}

static int character(unsigned code, float x, float y, unsigned color, RecvxTypewriterDraw *draw)
{
    if (draw->text.count >= RECVX_MESSAGE_MAX_GLYPHS) return 0;
    draw->text.glyphs[draw->text.count++] = (RecvxMessageGlyph){x,y,(uint16_t)code,(uint16_t)color};
    return 1;
}

/* The reviewed US font starts at ASCII space (digits are codes16..25).
 * PC storage prompts use that existing atlas without altering source assets. */
static int native_text(const char *text, float x, float y, unsigned color, RecvxTypewriterDraw *draw)
{
    for (; *text; ++text) {
        const unsigned ch = (unsigned char)*text;
        if (ch < 32u || ch > 126u) return 0;
        const unsigned code = ch-32u;
        if (ch != 32u && !character(code,x,y,color,draw)) return 0;
        x += (recvx_message_font_size((uint16_t)code)+2.0f)*draw->font_scale;
    }
    return 1;
}

static int saved_row(const RecvxSystemMessageTables *tables, const RecvxSaveSlotInfo *info,
    unsigned printing, unsigned visible, float y, RecvxTypewriterDraw *draw)
{
    RecvxTypewriterRow row = {0};
    if (!recvx_typewriter_row(info,printing,visible,&row)) return 0;
    for (unsigned i=0;i<row.count;++i) {
        const RecvxTypewriterRowCommand *command=&row.commands[i];
        const unsigned color=command->color==0xff20ff20u ? 3u :
            command->color==0xffff2020u ? 2u : 0u;
        if (command->kind==RECVX_TYPEWRITER_ROW_MESSAGE) {
            if (!message_prefix(tables,command->code,(float)command->x,y,color,command->count,draw)) return 0;
        } else {
            const unsigned index=draw->text.count;
            if (!character(command->code,(float)command->x,y,color,draw)) return 0;
            draw->unscaled[index]=command->kind==RECVX_TYPEWRITER_ROW_MARKER;
        }
    }
    return 1;
}

static int number(unsigned value, float x, float y, unsigned color, int slot, RecvxTypewriterDraw *draw)
{
    if (value > 99u || draw->text.count > RECVX_MESSAGE_MAX_GLYPHS - 3u) return 0;
    if (!slot || value >= 10u)
        draw->text.glyphs[draw->text.count++] = (RecvxMessageGlyph){x,y,(uint16_t)(16u+value/10u),(uint16_t)color};
    draw->text.glyphs[draw->text.count++] = (RecvxMessageGlyph){x+26.0f,y,(uint16_t)(16u+value%10u),(uint16_t)color};
    if (slot) {
        draw->unscaled[draw->text.count]=1;
        draw->text.glyphs[draw->text.count++] = (RecvxMessageGlyph){x+58.0f,y,14,(uint16_t)color};
    }
    return 1;
}

int recvx_typewriter_screen_draw(const RecvxTypewriterScreen *screen,
    const RecvxTypewriterMenu *menu, RecvxTypewriterDraw *output)
{
    if (!screen || !menu || !output || menu->top > RECVX_TYPEWRITER_SLOTS-RECVX_TYPEWRITER_ROWS ||
        menu->selected >= RECVX_TYPEWRITER_SLOTS || menu->selected < menu->top ||
        menu->selected >= menu->top + 5u || menu->phase > RECVX_TYPEWRITER_PRINTING) return 0;
    RecvxSystemMessageTables tables;
    if (recvx_message_system_tables(screen->messages, screen->message_size, &tables)) return 0;
    RecvxTypewriterDraw draw = {0}; draw.font_scale = 0.71f;
    draw.quads[draw.count++] = (RecvxTypewriterQuad){0,0,512,480,0,0,1,0.93f,0xff909090u,0};
    draw.quads[draw.count++] = (RecvxTypewriterQuad){512,0,128,480,0,0,0.24f,0.93f,0xff909090u,1};
    draw.quads[draw.count++] = (RecvxTypewriterQuad){16,96,600,214,0,0,0,0,0x18808080u,-1};
    draw.quads[draw.count++] = (RecvxTypewriterQuad){32,103+40.0f*(menu->selected-menu->top),16,30,
        0.47070313f,0,0.5019531f,0.0625f,0xff808080u,2};
    char heading[32];
    snprintf(heading,sizeof(heading),"Slot %02u / %u",menu->selected+1u,RECVX_TYPEWRITER_SLOTS);
    if (!native_text(menu->loading ? "LOAD GAME" : "SAVE GAME",140,32,0,&draw) ||
        !native_text(heading,410,32,0,&draw)) return 0;
    /* Source DispUpDownCursol uses a 16x8 solid polygon at these positions.
     * Keep it as geometry so the PC presenter does not substitute a text glyph. */
    if (menu->top) {
        draw.triangles[draw.triangle_count++] =
            (RecvxTypewriterTriangle){320,82,16,8,0xffc0c0c0u,0};
    }
    if (menu->top+RECVX_TYPEWRITER_ROWS < RECVX_TYPEWRITER_SLOTS) {
        draw.triangles[draw.triangle_count++] =
            (RecvxTypewriterTriangle){320,316,16,8,0xffc0c0c0u,1};
    }
    for (unsigned row = 0; row < 5; ++row) {
        const unsigned index = menu->top + row;
        const RecvxSaveSlotInfo *info = &menu->slots[index];
        const float y = 108 + row*40.0f;
        if (!number(index+1,60,y,info->status == RECVX_SAVE_SLOT_EMPTY ? 4u : 0u,1,&draw)) return 0;
        if (menu->phase == RECVX_TYPEWRITER_PRINTING && index == menu->selected) {
            if (!saved_row(&tables,info,1,menu->printing.visible,y,&draw)) return 0;
            continue;
        }
        if (info->status != RECVX_SAVE_SLOT_READY) {
            if (!native_text(info->status == RECVX_SAVE_SLOT_EMPTY ? "EMPTY SLOT" :
                info->status == RECVX_SAVE_SLOT_DAMAGED ? "DAMAGED SAVE" : "UNAVAILABLE",132,y,
                info->status == RECVX_SAVE_SLOT_EMPTY ? 4u : 2u,&draw)) return 0;
        } else {
            if (!saved_row(&tables,info,0,0,y,&draw)) return 0;
        }
    }
    const char *prompt = NULL; float x = 100, y = 330;
    switch (menu->phase) {
    case RECVX_TYPEWRITER_CONFIRM:
        prompt = menu->loading ? "Load this save?" :
            menu->slots[menu->selected].status == RECVX_SAVE_SLOT_READY ? "Overwrite this save?" : "Save to this slot?";
        if (!native_text("Yes",290,360,0,&draw) || !native_text("No",290,390,0,&draw)) return 0;
        /* Keep the native confirmation marker flush with the shared text
         * anchor (Yes/No starts at x=290 in every locale). */
        draw.quads[draw.count++] = (RecvxTypewriterQuad){274,351+30.0f*menu->choice,16,30,
            0.47070313f,0,0.5019531f,0.0625f,0xff808080u,2};
        break;
    case RECVX_TYPEWRITER_TRANSFER:
        prompt = menu->loading ? "Loading game. Please wait..." : "Saving game. Please wait...";
        if (!native_text("Please keep the game open.",100,365,0,&draw)) return 0;
        break;
    case RECVX_TYPEWRITER_PRINTING: prompt = "Game saved. Updating slot..."; break;
    case RECVX_TYPEWRITER_SUCCESS: prompt = menu->loading ? "Save loaded." : "Game saved."; break;
    case RECVX_TYPEWRITER_ERROR:
        prompt = menu->loading && menu->slots[menu->selected].status == RECVX_SAVE_SLOT_EMPTY ? "This slot is empty." :
            menu->slots[menu->selected].status == RECVX_SAVE_SLOT_DAMAGED ? "This save is damaged." :
            menu->loading ? "Unable to load this save." : "Unable to save. Check the save folder.";
        break;
    default: break;
    }
    if (prompt && !native_text(prompt,x,y,0,&draw)) return 0;
    *output = draw;
    return 1;
}
