// Gilded borders shared by the two host panels. Work in the same 640 x 480
// space as the type, after density selection. Cache sparse spans so moving
// the cursor never regenerates the ornament or allocates another GPU slot.
static void recvx_menu_gilding(RecvxUiBitmap &bitmap,float density)
{
    struct Dot {size_t offset;uint8_t r,g,b,a;};
    struct Frame {unsigned width=0,height=0;std::vector<Dot> dots;};
    static thread_local Frame frame;
    const int width=int(bitmap.width),height=int(bitmap.height);
    auto *pixels=bitmap.rgba.data();
    if(frame.width==bitmap.width && frame.height==bitmap.height) {
        for(const auto &dot:frame.dots) {
            auto *p=pixels+dot.offset;
            p[0]=dot.r;p[1]=dot.g;p[2]=dot.b;p[3]=dot.a;
        }
        return;
    }
    frame.dots.clear();
    // Small antialiased gold nibs. Keep the strongest coverage at joins.
    const auto dab=[&](float x,float y,float radius,float sheen) {
        x*=density;y*=density;radius*=density;
        const int reach=int(std::ceil(radius+0.5f));
        for(int j=(std::max)(0,int(y)-reach);j<=(std::min)(height-1,int(y)+reach);++j)
        for(int i=(std::max)(0,int(x)-reach);i<=(std::min)(width-1,int(x)+reach);++i) {
            const float dx=float(i)+0.5f-x,dy=float(j)+0.5f-y;
            const float coverage=std::clamp(radius+0.5f-std::sqrt(dx*dx+dy*dy),0.f,1.f);
            const auto alpha=uint8_t(coverage*245.f);
            const size_t index=4u*(size_t(j)*bitmap.width+unsigned(i));
            auto *p=pixels+index;
            if(alpha<=p[3])continue;
            if(!p[3])frame.dots.push_back({index,0,0,0,0});
            p[0]=uint8_t(150+105*sheen);p[1]=uint8_t(98+128*sheen);
            p[2]=uint8_t(41+119*sheen);p[3]=alpha;
        }
    };
    for(int corner=0;corner<4;++corner) {
        const auto point=[&](float x,float y,float radius,float sheen) {
            dab(corner&1?640-x:x,corner&2?480-y:y,radius,sheen);
        };
        // A pair of mirrored stems and a tapered leaf either side of the bud.
        for(int axis=0;axis<2;++axis) {
            const auto mark=[&](float x,float y,float radius,float sheen) {
                point(axis?y:x,axis?x:y,radius,sheen);
            };
            const float end=axis?240.f:320.f;
            const float stride=0.55f/density;
            for(float x=24;x<end+stride;x+=stride) {
                const float glint=0.58f+0.25f*std::cos(x*0.05f);
                mark(x,24,0.54f,glint);
                if(x>32)mark(x,27,0.32f,glint*0.65f);
            }
            const auto stem=[&](float ax,float ay,float bx,float by,float cx,float cy,
                                float dx,float dy,float thickness,bool leaf) {
                const int samples=int(90*density)+1;
                for(int i=0;i<=samples;++i) {
                    const float t=float(i)/float(samples),u=1-t;
                    const float x=u*u*u*ax+3*u*u*t*bx+3*u*t*t*cx+t*t*t*dx;
                    const float y=u*u*u*ay+3*u*u*t*by+3*u*t*t*cy+t*t*t*dy;
                    const float swell=4*t*u;
                    mark(x,y,0.19f+thickness*(leaf?swell:0.85f),0.32f+0.63f*swell);
                }
            };
            stem(23,24,37,7,50,25,75,24,0.37f,false);
            stem(29,20,41,12,47,20,40,21,0.33f,false);
            stem(30,20,37,18,42,13,43,12,1.14f,true);
            stem(46,20,54,24,58,17,65,20,0.93f,true);
            stem(25,26,31,33,42,31,53,27,0.32f,false);
            stem(23,23,25,20,23,14,20,12,1.15f,true);
            mark(40,21,0.93f,0.95f);mark(69,21,0.72f,0.75f);
            mark(77,24,1.27f,0.94f);
            for(float t=0;t<1;t+=stride/12) {
                mark(end-10+10*t,24-3*t,0.43f,0.87f);
                mark(end-10+10*t,24+3*t,0.43f,0.62f);
            }
            mark(end,24,1.45f,1.f);
        }
        for(int petal=0;petal<5;++petal) {
            const float angle=0.785398f+float(petal)*1.256637f;
            for(float t=0;t<=1;t+=0.08f/density) {
                const float r=1.25f+4.f*t;
                point(23+r*std::cos(angle),23+r*std::sin(angle),0.34f+4.5f*t*(1-t),0.38f+0.55f*t);
            }
        }
        point(23,23,1.75f,1.f);
    }
    for(auto &dot:frame.dots) {
        const auto *p=pixels+dot.offset;
        dot.r=p[0];dot.g=p[1];dot.b=p[2];dot.a=p[3];
    }
    frame.width=bitmap.width;frame.height=bitmap.height;
}
