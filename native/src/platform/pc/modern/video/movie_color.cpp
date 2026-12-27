#include "platform/pc/modern/video/movie_color.h"
#include <new>
extern "C" {
#include <libswscale/swscale.h>
}
namespace recvx
{
bool movie_rgba(const MovieVideoFrame &f, std::vector<uint8_t> &rgba, std::string &error)
{
    error.clear();
    if (swscale_version()!=LIBSWSCALE_VERSION_INT || f.width<=0 || f.height<=0 ||
        f.width>(f.replacement?4096:1024) || f.height>(f.replacement?4096:1024) || (f.width&1) || (f.height&1) ||
        (!f.replacement && ((f.color_space!=5 && f.color_space!=6) || f.color_range!=1)) ||
        (f.replacement && ((f.color_space!=1 && f.color_space!=2 && f.color_space!=5 && f.color_space!=6) ||
                           (f.color_range!=0 && f.color_range!=1 && f.color_range!=2))) ||
        f.yuv420.size()!=size_t(f.width)*f.height*3/2)
    {
        error="movie color profile/dimensions/runtime unsupported";
        return false;
    }
    SwsContext *context=sws_getContext(f.width,f.height,AV_PIX_FMT_YUV420P,
        f.width,f.height,AV_PIX_FMT_RGBA,SWS_BILINEAR,nullptr,nullptr,nullptr);
    if (!context) { error="movie color allocation failed"; return false; }
    try
    {
        const int *matrix=sws_getCoefficients(f.color_space==1 ? SWS_CS_ITU709 : SWS_CS_ITU601);
        if (sws_setColorspaceDetails(context,matrix,f.color_range==2?1:0,matrix,1,0,1<<16,1<<16)<0)
        {
            sws_freeContext(context); error="movie color matrix rejected"; return false;
        }
        std::vector<uint8_t> staged(size_t(f.width)*f.height*4);
        const size_t ysize=size_t(f.width)*f.height;
        const uint8_t *src[4]={f.yuv420.data(),f.yuv420.data()+ysize,
                              f.yuv420.data()+ysize+ysize/4,nullptr};
        const int stride[4]={f.width,f.width/2,f.width/2,0};
        uint8_t *dst[4]={staged.data(),nullptr,nullptr,nullptr};
        const int dstride[4]={f.width*4,0,0,0};
        const int rows=sws_scale(context,src,stride,0,f.height,dst,dstride);
        sws_freeContext(context);
        if (rows!=f.height) {error="movie color conversion incomplete"; return false;}
        rgba=std::move(staged);
        return true;
    }
    catch (const std::bad_alloc &)
    {
        sws_freeContext(context); error="movie RGBA allocation failed"; return false;
    }
}
}
