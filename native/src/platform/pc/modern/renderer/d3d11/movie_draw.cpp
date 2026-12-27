#include "platform/pc/modern/renderer/d3d11/movie_draw.h"
namespace recvx
{
bool draw_movie(QuadRenderer &renderer, const uint8_t *rgba, size_t bytes,
                std::string &error, uint8_t *readback, size_t readback_bytes)
{
    return draw_movie_frame(renderer,rgba,bytes,320,352,error,readback,readback_bytes);
}
bool draw_movie_frame(QuadRenderer &renderer, const uint8_t *rgba, size_t bytes,
                      unsigned width, unsigned height, std::string &error,
                      uint8_t *readback, size_t readback_bytes, bool hd, float display_aspect)
{
    if ((!hd && (width!=320 || (height!=176 && height!=352 && height!=240))) ||
        !width || !height || width>4096 || height>4096 || !rgba ||
        bytes!=size_t(width)*height*4) {
        error="movie frame does not match supported MovieDef source size";
        return false;
    }
    constexpr unsigned slot=QuadRenderer::movie_texture_slot;
    const float black[4]={0,0,0,1};
    const Quad rect={0,height==240?0.0f:64.0f,640,height==240?448.0f:384.0f,0,0,1,1,{1,1,1,1}};
    if (!renderer.texture_slot(slot,width,height,rgba,bytes) || !renderer.select_texture(slot) || !renderer.clear(black)) {
        error=renderer.error(); return false;
    }
    if (hd) renderer.movie_canvas();
    if (!renderer.finish_scene() || !renderer.draw_movie_image(rect,display_aspect) ||
        (readback && !renderer.readback(readback,readback_bytes)))
    {
        error=renderer.error(); return false;
    }
    return true;
}
}
