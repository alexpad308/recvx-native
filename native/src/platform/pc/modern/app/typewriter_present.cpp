#include "platform/pc/modern/app/typewriter_present.h"
#include "platform/pc/modern/app/ui_art.h"
#include <cstdio>
#include "versions/ps2/runtime/game_pad.h"
#include <algorithm>
#include "platform/pc/modern/app/list_scroll.h"

bool recvx_native_typewriter_lines(const RecvxTypewriterMenu &menu,std::vector<RecvxUiLine> &output)
{
    if (menu.top>RECVX_TYPEWRITER_SLOTS-RECVX_TYPEWRITER_ROWS || menu.selected<menu.top ||
        menu.selected>=menu.top+RECVX_TYPEWRITER_ROWS || menu.phase>RECVX_TYPEWRITER_PRINTING) return false;
    std::vector<RecvxUiLine> lines;
    auto text=[&](std::wstring value,int x,int y,int width=520,uint32_t color=0xffffffffu,unsigned pixels=22) {
        lines.push_back({std::move(value),x,y,width,32,pixels,color,false});
    };
    auto label=[&](RecvxUiText id,int x,int y,int width=520) {text(recvx_ui_text(id),x,y,width);};
    label(menu.loading ? RecvxUiText::LoadGame : RecvxUiText::SaveGame,60,32,300);
    wchar_t number[32]={};swprintf_s(number,L" %02u/%u",menu.selected+1u,RECVX_TYPEWRITER_SLOTS);
    lines.push_back({std::wstring(recvx_ui_text(RecvxUiText::Slot))+number,400,32,200,32,22,0xffffffffu,true});
    // The source screen already submits the reviewed 16x8 up/down triangles
    // as geometry. Do not add caret glyphs on the PC text layer; doing so
    // produced a stray "v" below the slot list beside the real triangle.
    for (unsigned row=0;row<RECVX_TYPEWRITER_ROWS;++row) {
        const unsigned index=menu.top+row;const auto &info=menu.slots[index];const int y=104+int(row)*40;
        swprintf_s(number,L"%02u.",index+1u);
        text(number,60,y,52,info.status==RECVX_SAVE_SLOT_EMPTY ? 0xff808080u : 0xffffffffu);
        if (info.status!=RECVX_SAVE_SLOT_READY && !(menu.phase==RECVX_TYPEWRITER_PRINTING && index==menu.selected)) {
            const auto id=info.status==RECVX_SAVE_SLOT_EMPTY ? RecvxUiText::Empty :
                info.status==RECVX_SAVE_SLOT_DAMAGED ? RecvxUiText::Damaged : RecvxUiText::Unavailable;
            text(recvx_ui_text(id),120,y,480,info.status==RECVX_SAVE_SLOT_EMPTY ? 0xff808080u : 0xffff2020u);
            continue;
        }
        RecvxTypewriterRow source={};
        if (!recvx_typewriter_row(&info,menu.phase==RECVX_TYPEWRITER_PRINTING && index==menu.selected,
            menu.printing.visible,&source)) return false;
        std::wstring digits;uint32_t digit_color=0xffffffffu;
        for (unsigned i=0;i<source.count;++i) {
            const auto &command=source.commands[i];std::wstring value;
            if (command.kind!=RECVX_TYPEWRITER_ROW_MESSAGE && (command.x==262 || command.x==288)) {
                digits+=wchar_t(command.code+32u);digit_color=command.color;continue;
            }
            if (command.kind==RECVX_TYPEWRITER_ROW_MESSAGE) {
                value=command.code>=216u ? recvx_ui_save_room(command.code-215u) : recvx_ui_player(command.code-208u);
                if (command.count) {
                    // Keep source timing/cue boundaries; fit its reveal fraction to Unicode text.
                    static const unsigned room_lengths[19]={0,13,14,14,13,13,14,14,13,13,14,12,15,13,14,14,14,14,13};
                    const unsigned length=command.code>=216u ? room_lengths[command.code-215u] :
                        command.code==208u ? 6u : 5u;
                    value.resize((std::min)(value.size(),(value.size()*command.count+length-1u)/length));
                }
            } else value=std::wstring(1,wchar_t(command.code+32u));
            // PC columns retain source reveal/cue boundaries, not source glyph spacing.
            const int x=command.x==132 ? 120 : command.x==230 ? 222 : command.x==320 ? 286 : 310;
            const int width=command.x==132 ? 96 : command.x>=352 ? 290 : 20;
            text(std::move(value),x,y,width,command.color,20);
        }
        if (!digits.empty()) lines.push_back({std::move(digits),242,y,42,32,20,digit_color,true});
    }
    RecvxUiText prompt=RecvxUiText::Count;
    switch (menu.phase) {
    case RECVX_TYPEWRITER_CONFIRM:
        prompt=menu.loading ? RecvxUiText::LoadConfirm : menu.slots[menu.selected].status==RECVX_SAVE_SLOT_READY ?
            RecvxUiText::OverwriteConfirm : RecvxUiText::SaveConfirm;
        label(RecvxUiText::Yes,290,356,200);label(RecvxUiText::No,290,386,200);break;
    case RECVX_TYPEWRITER_TRANSFER:
        prompt=menu.loading ? RecvxUiText::Loading : RecvxUiText::Saving;
        lines.push_back({recvx_ui_text(RecvxUiText::KeepOpen),60,361,540,32,20,0xffffffffu,true});break;
    case RECVX_TYPEWRITER_PRINTING: prompt=RecvxUiText::Updating;break;
    case RECVX_TYPEWRITER_SUCCESS: prompt=menu.loading ? RecvxUiText::Loaded : RecvxUiText::Saved;break;
    case RECVX_TYPEWRITER_ERROR:
        prompt=menu.loading && menu.slots[menu.selected].status==RECVX_SAVE_SLOT_EMPTY ? RecvxUiText::EmptyError :
            menu.slots[menu.selected].status==RECVX_SAVE_SLOT_DAMAGED ? RecvxUiText::DamagedError :
            menu.loading ? RecvxUiText::LoadError : RecvxUiText::SaveError;break;
    default: break;
    }
    if (prompt!=RecvxUiText::Count) lines.push_back({recvx_ui_text(prompt),60,326,540,32,22,0xffffffffu,true});
    for(auto &line:lines) {
        recvx_ui_menu_style(line,line.y<100?RecvxMenuRole::Label:
            line.y==356 || line.y==386?RecvxMenuRole::Button:RecvxMenuRole::Body);
        // Explicit save-region overrides retain precedence.
        line.region=line.y<100 ? RecvxUiRegion::SaveHeader :
            line.y<320 ? RecvxUiRegion::SaveList : RecvxUiRegion::SavePrompt;
    }
    output=std::move(lines);return true;
}

bool recvx_native_typewriter_present(RecvxNativeTypewriterPresenter *presenter,
    const RecvxTypewriterScreen *screen, const RecvxTypewriterMenu *menu)
{
    if (!presenter || !presenter->renderer || (!screen != !menu)) return false;
    auto &renderer = *presenter->renderer;
    constexpr unsigned first = recvx::QuadRenderer::typewriter_texture_slot;
    constexpr unsigned capacity = recvx::QuadRenderer::typewriter_texture_capacity;
    if (!screen) {
        if (presenter->published && !renderer.texture_batch(first, capacity, nullptr, 0)) return false;
        if (!renderer.release_texture(recvx::QuadRenderer::ui_text_texture_slot)) return false;
        presenter->text = {};
        presenter->published = false;
        return true;
    }
    RecvxTypewriterDraw draw = {};
    const auto *background = recvx_typewriter_screen_background(screen);
    if (!background || background->count != 3u || !recvx_typewriter_screen_draw(screen, menu, &draw)) return false;
    if (!presenter->published) {
        recvx::TexturePixels images[capacity] = {};
        for (unsigned i = 0; i < capacity-1u; ++i) {
            const auto *texture = i < 3u ? &background->textures[i] : recvx_typewriter_screen_font(screen, i-3u);
            if (!texture) return false;
            images[i] = {texture->info.width, texture->info.height, texture->rgba, texture->rgba_size, texture->address_mode};
        }
        recvx::art::Image wall,cursor;
        recvx::art::atlas("save",images[2],cursor);
        const bool wide=recvx::art::wallpaper("save",images,wall);
        if(wide)images[capacity-1u]=wall.view();
        if (!renderer.texture_batch(first,capacity,images,wide?capacity:capacity-1u))return false;
        presenter->published = true;
    }
    const float black[4] = {0,0,0,1};
    if (!renderer.clear(black) || !renderer.finish_scene()) return false;
    const unsigned wall_slot=first+capacity-1u;
    const bool joined=draw.count>=2u && draw.quads[0].texture==0 && draw.quads[1].texture==1 &&
        draw.quads[0].color==draw.quads[1].color && renderer.artwork_available(wall_slot);
    if(joined) {
        auto wall=renderer.artwork_rect();
        const float tint=float((draw.quads[0].color>>16u)&255u)/255.0f;
        wall.color[0]=wall.color[1]=wall.color[2]=tint;
        if(!renderer.select_texture(wall_slot) || !renderer.draw(wall,false,true))return false;
    }
    for (unsigned i = joined?2u:0u; i < draw.count; ++i) {
        const auto &q = draw.quads[i];
        const float tint = float((q.color >> 16u) & 255u) / 255.0f;
        const recvx::Quad quad = {q.x,q.y,q.x+q.width,q.y+q.height,q.u0,q.v0,q.u1,q.v1,{tint,tint,tint,1}};
        if (q.texture < 0) {
            if (!renderer.draw_solid(quad,q.color,0)) return false;
        } else if (q.texture >= 3 || !renderer.select_texture(first+unsigned(q.texture)) ||
            !renderer.draw(quad,i>1,false)) return false;
    }
    if (draw.triangle_count > 2u) return false;
    for (unsigned i = 0; i < draw.triangle_count; ++i) {
        const auto &triangle = draw.triangles[i];
        if (!renderer.draw_solid_triangle(triangle.x, triangle.y, triangle.width,
                                          triangle.height, triangle.down != 0,
                                          triangle.color, 0)) return false;
    }
    std::vector<RecvxUiLine> lines;
    if(menu->phase==RECVX_TYPEWRITER_SELECT) {
        const auto box=[&](int x,int y,int w,int h,unsigned color) {
            return renderer.draw_solid({float(x),float(y),float(x+w),float(y+h),
                0,0,1,1,{1,1,1,1}},color,0);
        };
        if(!recvx::menu::save_scroll(int(menu->top),RECVX_TYPEWRITER_SLOTS,
            RECVX_TYPEWRITER_ROWS).draw(box,0xffd5b27cu))return false;
    }
    if(!recvx_native_typewriter_lines(*menu,lines))return false;
    if(menu->phase==RECVX_TYPEWRITER_SELECT || menu->phase==RECVX_TYPEWRITER_CONFIRM ||
       menu->phase==RECVX_TYPEWRITER_ERROR) {
        // Menu consumes SYS action bits 0x800/0x1000, not raw Pad bits.
        for(unsigned i=0;i<2;++i) {
            const auto button=recvx_ui_prompt(recvx_game_pad_action_mask(11u+i));
            if(button.label.empty())continue;
            const int x=190+int(i)*160;
            recvx_ui_badge(lines,button,x,432,44,26);
            lines.push_back({recvx_ui_text(i?RecvxUiText::MenuBack:RecvxUiText::MenuConfirm),
                x+24,430,124,30,15,0xfff7f2e8u,false,true,600});
            recvx_ui_menu_style(lines.back(),RecvxMenuRole::Button);
        }
    }
    return recvx_ui_text_draw(renderer,recvx::QuadRenderer::ui_text_texture_slot,presenter->text,lines) &&
        !renderer.debug_errors();
}
