#pragma once
#include "platform/pc/modern/app/ui_text.h"
#include <utility>

// Both panels use the same full-resolution UI pass and cached ink. Keep
// flat fills off the PS2 destination-reading solid strip path.
namespace recvx::menu {
inline constexpr uint32_t gold=0xffffd895u,ink=0xfff7f2e8u,muted=0xffb5c6cbu,teal=0xff87e1d4u;
inline constexpr unsigned white_slot=QuadRenderer::options_texture_slot+4u;
inline bool ensure_white(QuadRenderer &renderer) {
    static constexpr uint8_t pixel[]={255,255,255,255};
    return renderer.texture_available(white_slot) ||
        renderer.texture_slot(white_slot,1,1,pixel,sizeof(pixel));
}
inline bool box(QuadRenderer &renderer,int x,int y,int width,int height,uint32_t argb) {
    const Quad q={float(x),float(y),float(x+width),float(y+height),0,0,1,1,
        {float((argb>>16)&255u)/255.f,float((argb>>8)&255u)/255.f,
         float(argb&255u)/255.f,float(argb>>24)/255.f}};
    return renderer.draw(q,true,false);
}
inline void frame(std::vector<RecvxUiLine> &lines) {
    lines.push_back({L"",0,0,640,480});
    lines.back().prompt="menu.gilding";
}
inline void label(std::vector<RecvxUiLine> &lines,std::wstring text,int x,int y,int width,int height,
                  unsigned pixels,uint32_t color,bool center,RecvxMenuRole role) {
    // 紧凑行的底色和点击区域保持原尺寸。仅对称扩展文字框，给重音、下伸笔画和缩放取整留出余量。
    const int minimum_height=int(pixels)+10;
    const int padding=height<minimum_height?(minimum_height-height+1)/2:0;
    RecvxUiLine line{std::move(text),x,y-padding,width,height+2*padding,pixels,color,center};
    recvx_ui_menu_style(line,role);
    line.decorated=false;
    lines.push_back(std::move(line));
}
}
