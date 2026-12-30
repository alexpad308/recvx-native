struct HealthTint { float red,green,blue; };

static HealthTint health_tint(float ratio,bool poisoned)
{
    const float red=poisoned ? 189.0f/255.0f : 1.0f-0.78f*(std::max)(0.0f,(ratio-0.45f)/0.55f);
    const float green=poisoned ? 0.0f : 0.035f+0.965f*(std::min)(1.0f,ratio/0.56f);
    const float blue=poisoned ? 140.0f/255.0f : 0.06f+0.32f*ratio;
    return {red,green,blue};
}

// A single straight-alpha atlas in the lifetime of this renderer. Keeping
// the reticle in the same atlas avoids a state change on the aiming pass.
struct ShoulderHud : WeaponSheet {
    RecvxUiTextTexture condition;
    int ammo=-2;
    bool infinite=false,has_picture=false;
    static constexpr unsigned width=576,height=192;
    static constexpr unsigned slot=recvx::QuadRenderer::shoulder_hud_slot;
    unsigned equipment=0;

    bool update(recvx::QuadRenderer &renderer,int rounds,bool unlimited,unsigned equipped,
                const RecvxMonitorDrawViewContext &view,Cache &icons)
    {
        const unsigned item=equipped&255u,type=equipped&0x7000u;
        const auto *stamp=icons.get(item,view);
        const bool picture=stamp && !stamp->empty();
        if (ammo==rounds && infinite==unlimited && equipment==equipped && has_picture==picture &&
            renderer.texture_available(slot)) return true;
        std::vector<uint8_t> pixels(width*height*4u,0);
        const auto paint=[&](unsigned x,unsigned y,Color color,float coverage=1.0f) {
            uint8_t *p=pixels.data()+(y*width+x)*4u;
            p[0]=color.r;p[1]=color.g;p[2]=color.b;
            p[3]=uint8_t(float(color.a)*(std::max)(0.0f,(std::min)(1.0f,coverage))+0.5f);
        };
        constexpr Color ivory{246,249,235,255},shadow{6,12,14,215};
        // Separate the bright arc into a tintable layer. Changes in
        // pulse or warning phase never invalidate or reupload the atlas.
        constexpr float tau=6.28318530718f;
        for (unsigned y=0;y<height;++y) for (unsigned x=0;x<height;++x) {
            const float dx=float(x)-95.5f,dy=float(y)-95.5f;
            const float radius=std::sqrt(dx*dx+dy*dy);
            if (radius>=93.0f) continue;
            float phase=std::atan2(dx,-dy)/tau;
            if (phase<0.0f) phase+=1.0f;
            const float nearest=std::round(phase*16.0f);
            const float tick=std::abs(phase*16.0f-nearest);
            const float gap=int(nearest)%4==0?0.052f:0.031f;
            if (radius>=89.0f) {
                paint(x,y,{201,223,212,180},91.0f-radius);
            } else if (radius>=86.0f && tick<=0.042f) {
                // Keep the scale outside the HP band, including the first and last HP.
                paint(x,y,{201,223,212,180});
            } else if (radius>=75.0f && radius<86.0f) {
                const float coverage=std::clamp((tick-gap)*22.0f+0.5f,0.0f,1.0f);
                paint(x,y,{39,50,52,220},coverage);
                paint(x+384u,y,{255,255,255,255},coverage);
            } else if (radius>=69.0f && radius<71.0f) paint(x,y,{176,196,186,142});
            else paint(x,y,{5,13,16,uint8_t(145.0f+radius*0.67f)});
        }
        if(picture) {
            for(const auto &s:*stamp) {
                auto *p=pixels.data()+(s.y*width+s.x)*4u;
                const unsigned a=s.ink.a,b=(255u-a)*p[3]/255u;
                paint(s.x,s.y,{uint8_t((s.ink.r*a+p[0]*b)/(a+b)),
                    uint8_t((s.ink.g*a+p[1]*b)/(a+b)),uint8_t((s.ink.b*a+p[2]*b)/(a+b)),uint8_t(a+b)});
            }
        }
        // BulletSet CLUT banks 10 (default), 9 (acid), 6 (fire), 7 (anti-BOW).
        Color ink=rounds<0?ivory:Color{115,125,208,255};
        if(item==6u && type==0x1000u)ink={178,180,0,255};
        if((item==6u && type==0x2000u) || (item==7u && (type&0x2000u)))ink={218,36,7,255};
        if(item==6u && type==0x4000u)ink={0,179,32,255};
        const auto mark=[&](unsigned x,unsigned y) {
            paint(x+1,y+2,shadow);
            paint(x,y,ink);
        };
        const float baseline=picture?124.0f:95.5f;
        if(unlimited) {
            const float center=picture?77.0f:95.5f;
            for(unsigned y=60;y<150;++y)for(unsigned x=36;x<156;++x) {
                const float u=(float(x)-center)/26.0f,v=(float(y)-baseline)/26.0f;
                const float q=u*u+v*v;
                if(std::abs(q*q-u*u+v*v)<=0.23f*std::sqrt(q))mark(x,y);
            }
        } else {
            constexpr unsigned glyphs[]={0x3f,0x06,0x5b,0x4f,0x66,0x6d,0x7d,0x07,0x7f,0x6f,0x40};
            const std::string label=rounds<0 ? "-" : std::to_string(rounds);
            const float spacing=(std::min)(22.0f,88.0f/float(label.size()));
            const float scale=spacing/37.0f;
            const float left=picture?51.0f:95.5f-float(label.size())*spacing*0.5f;
            for(size_t index=0;index<label.size();++index) {
                const unsigned mask=glyphs[rounds<0 ? 10u : unsigned(label[index]-'0')];
                const float cx=left+(float(index)+0.5f)*spacing;
                for(unsigned y=72;y<146;++y)for(unsigned x=40;x<152;++x) {
                    const float dx=(float(x)-cx)/scale,dy=(float(y)-baseline)/scale;
                    const float ax=std::abs(dx),ay=std::abs(dy);
                    const unsigned horizontal=ay<12.0f ? 0x40u : dy<0 ? 1u : 8u;
                    const unsigned vertical=dx<0 ? (dy<0 ? 32u : 16u) : (dy<0 ? 2u : 4u);
                    const float row=ay<12.0f ? ay : std::abs(ay-24.0f);
                    if(((mask&horizontal) && row<4.2f && ax+row<12.5f) ||
                       ((mask&vertical) && std::abs(ax-12.0f)<4.2f &&
                        std::abs(ay-12.0f)+std::abs(ax-12.0f)<12.5f))mark(x,y);
                }
            }
        }
        // Thin outer keyline stays visible against snow and dark interiors.
        for (unsigned y=0;y<96;++y) for (unsigned x=0;x<96;++x) {
            const float dx=std::abs(float(x)-47.5f),dy=std::abs(float(y)-47.5f);
            const float r=std::sqrt(dx*dx+dy*dy);
            const float along=(std::max)(dx,dy),across=(std::min)(dx,dy);
            if (r<6.0f || (along>=14 && along<37 && across<4))
                paint(x+192u,y,shadow);
            if (r<3.5f || (along>=16 && along<35 && across<2))
                paint(x+192u,y,ivory);
        }
        // A bolt and a cartridge in the free atlas strip. All three control
        // schemes draw one or three from the same command snapshot.
        for(unsigned y=0;y<48u;++y)for(unsigned x=0;x<32u;++x) {
            const float dx=std::abs(float(x)-15.5f);
            const float half=y<20u ? 0.64f*float(y) : 2.8f;
            if(dx<half+2.0f)paint(x+304u,y,shadow);
            if(y>1u && y<46u && dx<half)paint(x+304u,y,ivory);
            const float bullet=y<14u ? std::sqrt(196.0f-(14.0f-float(y))*(14.0f-float(y)))*0.58f :
                (y>=43u ? 10.0f : 8.0f);
            if(dx<bullet+2.0f)paint(x+344u,y,shadow);
            if(dx<bullet && y>1u && y<46u && y!=16u && y!=41u)paint(x+344u,y,ivory);
        }
        if (!renderer.texture_slot(slot,width,height,pixels.data(),pixels.size())) return false;
        ammo=rounds;infinite=unlimited;equipment=equipped;has_picture=picture;
        return true;
    }

    using Clock=std::chrono::steady_clock;
    Clock::time_point started{};
    uint64_t generation=0;
    int last_frame=0,capacity=0;
    float from=0,target=0,duration=0;

    float display_health(const RecvxMonitorDrawViewContext &view,float ratio)
    {
        const auto now=Clock::now();
        // A new room, rewind or change of maximum must not inherit another
        // player's animation. Returning from inventory may include a heal.
        if(generation!=view.generation || view.frame<last_frame || capacity!=view.shoulder_max_hp) {
            generation=view.generation;
            capacity=view.shoulder_max_hp;
            target=from=ratio;
            duration=0;
        }
        last_frame=view.frame;
        const float elapsed=std::chrono::duration<float>(now-started).count();
        const float t=duration>0?(std::min)(elapsed/duration,1.0f):1.0f;
        const float displayed=t>=1?target:from+(target-from)*t*t*(3.0f-2.0f*t);
        if(target!=ratio) {
            started=now;
            from=displayed;
            target=ratio;
            duration=0.12f+0.32f*std::sqrt(std::abs(target-from));
        }
        return displayed;
    }

    // Crop the prepainted circular band with radial trapezoids. One batch,
    // no rotating the gaps or re-uploading the atlas for intermediate HP.
    static bool draw_health(recvx::QuadRenderer &renderer,float cx,float fill,float red,float green,float blue,float opacity)
    {
        if(fill<=0.0f)return true;
        recvx::RotatedQuad sectors[16]={};
        unsigned count=0;
        for(unsigned n=0;n<16u && float(n)<fill*16.0f;++n) {
            auto &sector=sectors[count++];
            sector.color[0]=red;sector.color[1]=green;sector.color[2]=blue;sector.color[3]=opacity;
            for(unsigned j=0;j<4;++j) {
                const float phase=(std::min)(fill,float(n+(j==1 || j==2?1u:0u))/16.0f);
                const float angle=6.28318530718f*phase;
                const float radius=j<2?94.0f:70.0f;
                const float dx=radius*std::sin(angle),dy=-radius*std::cos(angle);
                sector.position[j][0]=cx+dx*(68.0f/192.0f);
                sector.position[j][1]=430.0f+dy*(68.0f/192.0f);
                sector.uv[j][0]=(480.0f+dx)/float(width);
                sector.uv[j][1]=(96.0f+dy)/float(height);
            }
        }
        return renderer.draw_rotated_batch(sectors,count,true,true,false);
    }

#if defined(_DEBUG) && !defined(RECVX_DISTRIBUTION)
    static bool draw_trace(recvx::QuadRenderer &renderer,const RecvxRoomCameraView &camera,
                           const RecvxShoulderTrace &shot)
    {
        // At most six 20-segment rings, four rails, two rays and two crosses.
        recvx::LineVertex vertices[260];
        unsigned used=0;
        const auto line=[&](const float *p,const float *q,uint32_t color) {
            for(unsigned i=0;i<3u;++i)
                if(!std::isfinite(p[i]) || !std::isfinite(q[i]))return;
            vertices[used++]={p[0],p[1],p[2],color};
            vertices[used++]={q[0],q[1],q[2],color};
        };
        const auto cross=[&](const float *point,float size,uint32_t color) {
            for(unsigned axis=0;axis<2u;++axis) {
                float p[3],q[3];
                for(unsigned k=0;k<3u;++k) {
                    const float shift=camera.view_matrix[k*4u+axis]*size;
                    p[k]=point[k]-shift;
                    q[k]=point[k]+shift;
                }
                line(p,q,color);
            }
        };
        constexpr uint32_t blue=0x640091ffu,green=0x8000ff61u;
        if(shot.radius>0.0f) {
            // End spheres and rails show the selected world-space capsule.
            for(const float *center:{shot.from,shot.to}) {
                for(unsigned axis=0;axis<3u;++axis) {
                    float p[3]={center[0],center[1],center[2]};
                    p[axis]+=shot.radius;
                    for(unsigned i=1;i<=20u;++i) {
                        const float angle=float(i)*0.314159265f;
                        float q[3]={center[0],center[1],center[2]};
                        q[axis]+=shot.radius*std::cos(angle);
                        q[(axis+1u)%3u]+=shot.radius*std::sin(angle);
                        line(p,q,blue);
                        std::copy_n(q,3,p);
                    }
                }
                if(std::equal(shot.from,shot.from+3,shot.to))break;
            }
            float axis[3],side[3],up[3];
            const auto normalize=[](float v[3]) {
                const float length=std::sqrt(v[0]*v[0]+v[1]*v[1]+v[2]*v[2]);
                if(length<0.0001f)return false;
                for(unsigned k=0;k<3u;++k)v[k]/=length;
                return true;
            };
            for(unsigned k=0;k<3u;++k)axis[k]=shot.to[k]-shot.from[k];
            if(normalize(axis)) {
                side[0]=axis[2];side[1]=0;side[2]=-axis[0];
                if(!normalize(side))side[0]=1.0f;
                for(unsigned k=0;k<3u;++k) {
                    const unsigned i=(k+1u)%3u,j=(k+2u)%3u;
                    up[k]=axis[i]*side[j]-axis[j]*side[i];
                }
                for(const float *v:{side,up})for(float sign:{-1.0f,1.0f}) {
                    float p[3],q[3];
                    for(unsigned k=0;k<3u;++k) {
                        p[k]=shot.from[k]+sign*shot.radius*v[k];
                        q[k]=shot.to[k]+sign*shot.radius*v[k];
                    }
                    line(p,q,blue);
                }
            }
        }
        line(shot.eye,shot.focus,green);
        line(shot.muzzle,shot.end,0x80ffdc00u);
        cross(shot.focus,0.32f,green);
        if(shot.hits)cross(shot.impact,0.21f,0x80ff3030u);
        // Reverse-Z, read-only depth. Keep impact marks inside a model visible.
        float projection[16];
        std::copy_n(camera.view_projection,16,projection);
        for(unsigned i=0;i<4u;++i)projection[4u*i+2u]=projection[4u*i+3u];
        return !used || renderer.draw_lines(vertices,used,projection);
    }
#endif

    bool draw(recvx::QuadRenderer &renderer,const RecvxMonitorDrawViewContext &view,float opacity,Cache &icons)
    {
        if ((!view.shoulder_hud && !view.fire_mode_count) || recvx_monitor_inventory_ui_active()) return true;
        if(!update(renderer,view.shoulder_hud ? view.shoulder_ammo : -1,
            view.shoulder_hud && view.shoulder_unlimited,view.shoulder_hud ? view.shoulder_equipment : 0u,view,icons) ||
            !renderer.select_texture(slot))return false;
        if(view.fire_mode_count && opacity>0.0f) {
            const float u=view.fire_mode_bolts ? 304.0f : 344.0f;
            const float center=renderer.artwork_rect().right-(view.shoulder_hud?102.0f:50.0f);
            for(unsigned i=0;i<view.fire_mode_count;++i) {
                const float x=center+11.0f*(float(i)-(view.fire_mode_count==3u?1.0f:0.0f));
                const recvx::Quad arrow={x-5,422,x+5,437,u/float(width),0,(u+32.0f)/float(width),0.25f,
                    {1,0.9f,0.61f,opacity}};
                if(view.fire_mode_bolts && view.fire_mode_count==3u) {
                    const float fan=float(i)-1.0f;
                    recvx::RotatedQuad bolt{};
                    const float color[]={1.0f,0.9f,0.61f,opacity};
                    if(!recvx::make_rotated_quad(center+fan*7.0f,429.5f+std::abs(fan)*1.5f,
                        9,18,fan*19.0f,arrow.u0,0,arrow.u1,0.25f,color,bolt) ||
                       !renderer.draw_rotated(bolt,true,true))return false;
                } else if(!renderer.draw(arrow,true,true))return false;
            }
            if(!view.shoulder_hud)return true;
        }
        // player_startup gives mode 2 twice the normal maximum.
        const int maximum=view.shoulder_max_hp;
        if (maximum!=160 && maximum!=320) return false;
        const int health=(std::max)(0,(std::min)(maximum,int(view.shoulder_hp)));
        const float edge=renderer.artwork_rect().right-16.0f;
        constexpr float split=192.0f/float(width);
        const recvx::Quad dial={edge-68,396,edge,464,0,0,split,1,{1,1,1,opacity}};
        const recvx::Quad sight={304,224,336,256,split,0,288.0f/float(width),0.5f,{1,1,1,1}};
        const float ratio=float(health)/float(maximum);
        const float glow=0.5f-0.5f*std::cos(view.shoulder_pulse);
        const float light=1.0f-(1.0f-glow)*(0.12f+0.35f*(1.0f-ratio));
        // PulseInit health 4 uses 0xBD008C. Keep the HP-based fill,
        // heartbeat and critical warning independent of the status tint.
        const bool poisoned=view.shoulder_poisoned!=0;
        const auto [red,green,blue]=health_tint(ratio,poisoned);
        // Keep a visible sliver for the final point even inside the 12 o'clock gap.
        const float fill=(std::max)(health>0?0.007f:0.0f,display_health(view,ratio));
        // 状态栏隐藏时仍跟踪生命值变化，准星和心跳保持各自的控制条件。
        if(opacity<=0.0f)return !view.shoulder_aim || renderer.draw(sight,true,true);
        if(!renderer.draw(dial,true,true) ||
           !draw_health(renderer,edge-34.0f,fill,red*light,green*light,blue*light,opacity))return false;
        if(health>0 && (poisoned || view.shoulder_health==2u || view.shoulder_health==3u)) {
            const bool danger=view.shoulder_health==3u;
            const float flash=0.65f+0.35f*std::sin(float(unsigned(view.frame)%(danger?15u:48u))*
                (6.2831853f/(danger?15.0f:48.0f)));
            const unsigned text_slot=recvx::QuadRenderer::condition_slot;
            RecvxUiLine label{recvx::art::condition_label(poisoned,danger),0,0,160,28,16,
                poisoned?0xffff59c8u:danger?0xffff3024u:0xffffa52au,true};
            label.region=RecvxUiRegion::Inventory;
            const recvx::Quad warning={edge-116,366,edge+44,394,0,0,1,1,{1,1,1,flash*opacity}};
            if(!recvx_ui_text_prepare(renderer,text_slot,condition,{label},160,28) ||
               !renderer.select_texture(text_slot) || !renderer.draw(warning,true,true) ||
               !renderer.select_texture(slot))return false;
        }
        return !view.shoulder_aim || renderer.draw(sight,true,true);
    }
};
