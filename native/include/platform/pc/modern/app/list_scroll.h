#pragma once
#include <algorithm>

namespace recvx::menu {
// Geometry and input use the same 640 x 480 menu coordinates.
struct ListScroll {
    int x,top,height,count,visible,first;
    int limit() const {return (std::max)(0,count-visible);}
    int thumb() const {return limit()?(std::max)(12,height*visible/count):height;}
    int start() const {return top+(limit()?(height-thumb())*first/limit():0);}
    bool hit(int u,int v) const {
        return limit()>0 && u>=x-4 && u<x+7 && v>=top && v<top+height;
    }
    int grab(int v) const {
        const int offset=v-start();
        return offset>=0 && offset<thumb()?offset:thumb()/2;
    }
    int position(int v,int offset) const {
        const int travel=height-thumb();
        return travel>0?(std::clamp(v-top-offset,0,travel)*limit()+travel/2)/travel:0;
    }
    template<class Box>
    bool draw(Box &box,unsigned ink,unsigned track=0xff38464au) const {
        return !limit() || (box(x,top,2,height,track) && box(x-1,start(),4,thumb(),ink));
    }
};
inline ListScroll save_scroll(int first,int count,int rows) {
    return {607,103,200,count,rows,first};
}
}
