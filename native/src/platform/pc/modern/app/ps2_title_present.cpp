#include "platform/pc/modern/app/ps2_title_present.h"
#include <cmath>
#include <algorithm>

bool recvx_native_title_label(const RecvxTitleCommand &c,RecvxUiText &id)
{
    if (c.solid || c.texture!=1u || c.quad.u1!=0 || c.quad.v1*512!=std::floor(c.quad.v1*512)) return false;
    const float width=(c.quad.u2-c.quad.u1)*512+1;
    const float height=(c.quad.v2-c.quad.v1)*512+1;
    const unsigned row=unsigned(c.quad.v1*512);
    // Background, logo and copyright rectangles are deliberately absent.
    if (width==512 && height==32 && row==32) { id=RecvxUiText::PressStart;return true; }
    if (width==513 && height==33) {
        switch (row) {
        case 64: id=RecvxUiText::LoadGame;return true;
        case 96: id=RecvxUiText::NewGame;return true;
        case 128: id=RecvxUiText::Options;return true;
        case 160: id=RecvxUiText::Difficulty;return true;
        case 224: id=RecvxUiText::ExtraGame;return true;
        case 384: id=RecvxUiText::Battle;return true;
        case 416: id=RecvxUiText::Mercenaries;return true;
        case 448: id=RecvxUiText::ExitGame;return true;
        default: return false;
        }
    }
    if (width==193 && height==33) {
        switch (row) {
        case 352: id=RecvxUiText::Hard;return true;
        case 320: id=RecvxUiText::Normal;return true;
        case 288: id=RecvxUiText::Easy;return true;
        case 256: id=RecvxUiText::VeryEasy;return true;
        default: return false;
        }
    }
    return false;
}

void recvx_native_title_layout(const RecvxTitleFrame &source,RecvxTitleFrame &output)
{
    output=source;
    // The source Press Start plate is only 32 logical pixels high. The PC
    // rasterizer keeps a fixed logical size, so give this prompt the same
    // 40-pixel vertical budget while preserving its original center line.
    for (size_t i=0;i<source.count && i<RECVX_TITLE_MAX_COMMANDS;++i) {
        RecvxUiText id;
        if (!recvx_native_title_label(source.commands[i],id) || id!=RecvxUiText::PressStart)
            continue;
        auto &q=output.commands[i].quad;
        // Expand by four pixels on each side instead of recomputing the
        // center from an inclusive source rectangle; this keeps endpoints
        // integer for the title renderer's texel contract.
        q.y1-=4.0f;
        q.y2+=4.0f;
    }
    struct Label { RecvxUiText id;float x,y; };
    std::vector<Label> labels;
    bool difficulty=false;
    for (size_t i=0;i<source.count && i<RECVX_TITLE_MAX_COMMANDS;++i) {
        RecvxUiText id;const auto &c=source.commands[i];
        if (!recvx_native_title_label(c,id) || id==RecvxUiText::PressStart) continue;
        difficulty|=id==RecvxUiText::Difficulty || id==RecvxUiText::Normal ||
            id==RecvxUiText::Easy || id==RecvxUiText::VeryEasy || id==RecvxUiText::Hard;
        auto found=std::find_if(labels.begin(),labels.end(),[&](const Label &label) {return label.id==id;});
        if (found==labels.end()) labels.push_back({id,c.quad.x1,c.quad.y1});
        else {found->x=(std::min)(found->x,c.quad.x1);found->y=(std::min)(found->y,c.quad.y1);}
    }
    std::stable_sort(labels.begin(),labels.end(),[](const Label &a,const Label &b){return a.y<b.y;});
    for (size_t rank=0;rank<labels.size();++rank) {
        const auto &label=labels[rank];float y;
        if (difficulty) {
            // Keep the original row pitch below the restored X. The recording
            // policy follows the list, above the native copyright at y=428.
            if (label.id==RecvxUiText::Difficulty) y=223;
            else if (label.id==RecvxUiText::Normal) y=281;
            else if (label.id==RecvxUiText::Easy) y=308;
            else if (label.id==RecvxUiText::VeryEasy) y=335;
            else if (label.id==RecvxUiText::Hard) y=254;
            else continue;
            y+=14.0f;
        } else if (label.id==RecvxUiText::Battle || label.id==RecvxUiText::Mercenaries) {
            // Keep both choices stationary when the contextual footer changes.
            y=256.0f+34.0f*float(rank);
        } else {
            y=240.0f+29.0f*float(rank);
        }
        for (size_t i=0;i<source.count && i<RECVX_TITLE_MAX_COMMANDS;++i) {
            RecvxUiText id;const auto &c=source.commands[i];
            if (!recvx_native_title_label(c,id) || id!=label.id) continue;
            auto &q=output.commands[i].quad;
            // Preserve the source shadow offset and all nongeometry draw state.
            q.x1=100.0f+c.quad.x1-label.x;q.y1=y+c.quad.y1-label.y;
            q.x2=q.x1+439.0f;q.y2=q.y1+31.0f;
        }
    }
}

namespace {
bool legal_rect(const RecvxTitleCommand &c,bool &primary)
{
    if(c.solid || !c.transparent || c.texture!=1u)return false;
    const auto &q=c.quad;
    primary=q.u1==0 && q.v1*512==460 && q.u2*512==351 && q.v2*512==513;
    return primary || (q.u1*512==272 && q.v1*512==432 && q.u2*512==511 && q.v2*512==463);
}

bool draw_legal(recvx::QuadRenderer &renderer,RecvxUiTextTexture &cache,uint16_t depth)
{
    constexpr unsigned slot=recvx::QuadRenderer::title_legal_slot;
    RecvxUiLine legal{L"\u00a9 CAPCOM CO., LTD. 2000-2027  ALL RIGHTS RESERVED.",
        0,0,600,22,11,0xffe8e5dfu,true,true,500};
    legal.face=recvx_ui_sans_face(RecvxUiLanguage::English);
    return recvx_ui_text_prepare(renderer,slot,cache,{legal},600,22) &&
        renderer.select_texture(slot) &&
        renderer.draw_ui_text({20,435,620,457,0,0,1,1,{1,1,1,1}},0xffffffffu,depth);
}
}

bool recvx_native_title_present(recvx::QuadRenderer &renderer,const RecvxTitleFrame &frame,
    recvx::TitlePlan &plan,RecvxNativeTitlePresenter &presenter)
{
    RecvxTitleFrame layout;
    recvx_native_title_layout(frame,layout);
    presenter.targets.clear();
    if (!recvx::plan_title(layout,plan)) return false;
    const float black[4]={0,0,0,0};if (!renderer.clear(black) || !renderer.finish_scene()) return false;
    const auto artwork=presenter.artwork(renderer);
    for (size_t i=0;i<plan.count;++i) {
        const auto &submission=plan.draws[i];
        const auto &source_command=frame.commands[submission.source];
        const auto &c=layout.commands[submission.source];const auto &q=c.quad;
        recvx::Quad quad={q.x1,q.y1,q.x2,q.y2,q.u1,q.v1,q.u2,q.v2,{1,1,1,1}};
        RecvxUiText label;
        bool primary=false;
        constexpr unsigned art=recvx::QuadRenderer::title_art_slot;
        if(!c.solid && !c.transparent && c.texture==0u && q.x1==0 && q.y1==0 &&
           q.x2==1023 && q.y2==511 && c.color==0xffffffffu &&
           artwork!=RecvxNativeTitlePresenter::Artwork::Original) {
            const bool japan=artwork==RecvxNativeTitlePresenter::Artwork::JP;
            const unsigned logo=art+(japan?2u:1u);
            // Match the visible PS2 wordmark edges, excluding transparent padding.
            const float left=japan?57.0f:62.0f;
            const float top=japan?28.0f:35.0f;
            if(!renderer.select_texture(art) ||
               !renderer.draw_ui_text(renderer.artwork_rect(),c.color,submission.depth) ||
               !renderer.select_texture(logo) ||
               !renderer.draw_ui_text({left,top,left+500,top+203,0,0,1,1,{1,1,1,1}},c.color,submission.depth))return false;
        } else if(legal_rect(source_command,primary)) {
            // Two split sprites plus their source shadows become one native block.
            if(primary && c.color==0xffffffffu && !draw_legal(renderer,presenter.legal,submission.depth))return false;
        } else if (recvx_native_title_label(source_command,label)) {
            const unsigned width=unsigned(q.x2-q.x1)+1,height=unsigned(q.y2-q.y1)+1;
            if((c.color>>24) && (c.color&0xffffffu))
                presenter.targets.push_back({label,q.x1,q.y1,q.x2+1,q.y2+1});
            const unsigned index=label==RecvxUiText::ExitGame ? 13u : label>=RecvxUiText::Battle ?
                10u+unsigned(label)-unsigned(RecvxUiText::Battle) : unsigned(label);
            if(index>=presenter.text.size() || index>=recvx::QuadRenderer::title_text_texture_capacity)return false;
            const unsigned slot=recvx::QuadRenderer::title_text_texture_slot+index;
            auto &owner=presenter.text[index];
            const bool english=recvx_ui_language()==RecvxUiLanguage::English;
            // The former 46/40 requests were reduced by font-cell fitting.
            // Keep that smaller visual scale explicitly without auto-fitting.
            const unsigned pixels=label==RecvxUiText::PressStart ? (english ? 28u : 24u) : (english ? 22u : 20u);
            RecvxUiLine title_line={recvx_ui_text(label),0,0,int(width),int(height),pixels,0xffffffffu,true,true,700,1};
            recvx_ui_menu_style(title_line,RecvxMenuRole::Title);
            std::vector<RecvxUiLine> lines{std::move(title_line)};
            if(label==RecvxUiText::PressStart)recvx_ui_start_badge(lines);
            if(!recvx_ui_text_prepare(renderer,slot,owner,lines,width,height))return false;
            quad.u0=quad.v0=0;quad.u1=quad.v1=1;
            if (!renderer.select_texture(slot) || !renderer.draw_ui_text(quad,c.color,submission.depth)) return false;
        } else if (c.solid) {
            if (!renderer.draw_solid(quad,c.color,submission.depth)) return false;
        } else if (!renderer.select_texture(c.texture) || !renderer.draw_title(quad,c.color,submission.depth,c.transparent!=0)) return false;
    }
    if(presenter.play_style>=0) {
        using T=RecvxUiText;
        // The Exit atlas slot is idle on the difficulty and style pages.
        constexpr unsigned slot=recvx::QuadRenderer::title_text_texture_slot+13u;
        std::vector<RecvxUiLine> lines;
        if(!renderer.draw_solid({24,245,616,373,0,0,1,1,{1,1,1,1}},0xc0091019u,65535u))return false;
        for(int i=0;i<2;++i) {
            const bool selected=presenter.play_style==i;
            const float left=40.0f+280.0f*float(i);
            const T id=i?T::Modern:T::Classic;
            presenter.targets.push_back({id,left,250,left+280,296});
            const uint32_t color=selected?0xffffdc96u:0xffc2c6cbu;
            if(!renderer.draw_solid({left+10,294,left+270,selected?296.0f:295.0f,0,0,1,1,{1,1,1,1}},
                                    selected?color:0x60788088u,65535u))return false;
            lines.push_back({recvx_ui_text(id),16+i*280,5,280,42,21,color,true,true,700});
            recvx_ui_menu_style(lines.back(),RecvxMenuRole::Label);
            lines.push_back({recvx_ui_text(i?T::ModernHelp:T::ClassicHelp),6,55+i*33,580,34,
                15,selected?0xfffff5dfu:0xffb8bfc8u,true,false,400});
            recvx_ui_menu_style(lines.back(),RecvxMenuRole::Body);
        }
        if(!recvx_ui_text_prepare(renderer,slot,presenter.text[13],lines,592,128) ||
           !renderer.select_texture(slot) ||
           !renderer.draw_ui_text({24,245,616,373,0,0,1,1,{1,1,1,1}},0xffffffffu,65535u))return false;
    }
    return !renderer.debug_errors();
}
