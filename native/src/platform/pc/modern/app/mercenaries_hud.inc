// Draw on the final backbuffer only. The simulation owns time, actors and
// interaction. No state advances here, even on a repeated Present.
struct MercArenaHud {
    using Renderer=recvx::QuadRenderer;
    static constexpr unsigned base=Renderer::challenge_hud_slot;
    static_assert(Renderer::challenge_hud_capacity==4);
    struct Label {
        std::wstring text;
        unsigned pixels=0,limit=0,width=0,height=0;
        RecvxUiLanguage language=RecvxUiLanguage::Automatic;

        bool prepare(Renderer &renderer,unsigned slot,const std::wstring &value,unsigned size,unsigned max_width) {
            if(text==value && pixels==size && limit==max_width && language==recvx_ui_language() &&
               renderer.texture_available(slot))return true;
            RecvxUiBitmap bitmap;
            // Rasterize wide translated names before fitting them to a small window.
            if(!recvx_host_text_raster(value,size,(std::min)(16384u,max_width*2u),bitmap))return false;
            // The host raster already contains a translucent box. Darken the
            // backing while keeping the white ink coverage in straight alpha.
            for(size_t i=0;i<bitmap.rgba.size();i+=4) {
                const unsigned ink=unsigned(bitmap.rgba[i])*bitmap.rgba[i+3];
                const unsigned alpha=(std::max)(202u,unsigned(bitmap.rgba[i+3]));
                const auto shade=uint8_t((ink+alpha/2u)/alpha);
                bitmap.rgba[i]=bitmap.rgba[i+1]=bitmap.rgba[i+2]=shade;
                bitmap.rgba[i+3]=uint8_t(alpha);
            }
            if(!renderer.texture_slot(slot,bitmap.width,bitmap.height,bitmap.rgba.data(),bitmap.rgba.size()))return false;
            text=value;pixels=size;limit=max_width;language=recvx_ui_language();
            width=bitmap.width;height=bitmap.height;
            return true;
        }

        bool center(Renderer &renderer,unsigned slot,unsigned screen_width,float y,
                    float red=1,float green=1,float blue=1) const {
            const float span=float((std::min)(limit,width));
            const float x=std::floor((float(screen_width)-span)*0.5f);
            return renderer.select_texture(slot) && renderer.draw({x,y,x+span,y+float(height),
                0,0,1,1,{red,green,blue,1}},true,false);
        }
    };
    Label timer,score,prompt;
    bool allocated=false,reported=false;

    bool retire(Renderer &renderer) {
        if(!allocated)return true;
        for(unsigned i=0;i<Renderer::challenge_hud_capacity;++i)
            if(renderer.texture_available(base+i) && !renderer.release_texture(base+i))return false;
        *this=MercArenaHud{};
        return true;
    }

    // Fixed orientation. Z increases down the display and yaw zero faces -Z.
    // Markers indicate bearings only, without claiming a traversable path.
    static bool radar(Renderer &renderer,unsigned w,float scale,const RecvxMercHud &hud) {
        if(!hud.player.visible)return true;
        const float left=float(w)-118*scale,top=8*scale;
        auto rect=[&](float x,float y,float dx,float dy,float r,float g,float b,float a=1.0f) {
            return renderer.draw({left+x*scale,top+y*scale,left+(x+dx)*scale,top+(y+dy)*scale,
                0,0,1,1,{r,g,b,a}},true,false);
        };
        if(!rect(0,0,110,76,0.02f,0.06f,0.08f,0.8f) ||
           !rect(0,0,110,1,0.54f,0.72f,0.76f) ||
           !rect(55,1,1,75,0.42f,0.57f,0.64f,0.35f) ||
           !rect(0,38,110,1,0.42f,0.57f,0.64f,0.35f))return false;
        enum class Symbol { Enemy, Reserve, Time, Bonus, Exit, Forward, Back, Ammo, Herb, Radio, Player };
        auto mark=[&](const RecvxMercMarker &point,float r,float g,float b,Symbol kind) {
            if(!point.visible || !std::isfinite(point.x) || !std::isfinite(point.z))return true;
            const float x=std::clamp(hud.radar_x+point.x*hud.radar_scale,5.0f,105.0f);
            const float y=std::clamp(hud.radar_z+point.z*hud.radar_scale,5.0f,71.0f);
            if(kind==Symbol::Time)return rect(x-4,y-1,8,2,r,g,b) && rect(x-1,y-4,2,8,r,g,b);
            if(kind==Symbol::Reserve)return rect(x-1,y-5,2,2,r,g,b) && rect(x-1,y+3,2,2,r,g,b) &&
                rect(x-3,y-3,2,2,r,g,b) && rect(x+1,y-3,2,2,r,g,b) &&
                rect(x-5,y-1,2,2,r,g,b) && rect(x+3,y-1,2,2,r,g,b) &&
                rect(x-3,y+1,2,2,r,g,b) && rect(x+1,y+1,2,2,r,g,b);
            if(kind==Symbol::Bonus)return rect(x-4,y-4,8,8,r,g,b) && rect(x-2,y-2,4,4,0,0,0);
            if(kind==Symbol::Exit)return rect(x-4,y-5,8,10,r,g,b) && rect(x-2,y-3,4,8,0,0,0);
            if(kind==Symbol::Forward || kind==Symbol::Back) {
                const float sign=kind==Symbol::Forward?1.0f:-1.0f;
                return rect(x-5,y-1,10,2,r,g,b) &&
                    rect(x+sign*2-1,y-3,2,2,r,g,b) && rect(x+sign*2-1,y+1,2,2,r,g,b) &&
                    rect(x-1,y-5,2,2,r,g,b) && rect(x-1,y+3,2,2,r,g,b);
            }
            if(kind==Symbol::Ammo)return rect(x-3,y-3,2,6,r,g,b) && rect(x+1,y-3,2,6,r,g,b);
            if(kind==Symbol::Herb)return rect(x-3.5f,y-3.5f,7,7,r,g,b) &&
                rect(x-2.5f,y-0.5f,5,1,0,0,0) && rect(x-0.5f,y-2.5f,1,5,0,0,0);
            if(kind==Symbol::Radio)return rect(x-1,y-2,2,7,r,g,b) && rect(x-2,y-2,4,3,r,g,b) &&
                rect(x-5,y-3,1,5,r,g,b) && rect(x+4,y-3,1,5,r,g,b) &&
                rect(x-4,y-4,1,1,r,g,b) && rect(x+3,y-4,1,1,r,g,b);
            if(kind==Symbol::Player) {
                const float angle=float(hud.yaw&65535)*0.00009587379924f;
                return rect(x-2.5f,y-2.5f,5,5,r,g,b) &&
                    rect(x-1.5f-std::sin(angle)*6,y-1.5f-std::cos(angle)*6,3,3,r,g,b);
            }
            return rect(x-2,y-2,4,4,r,g,b);
        };
        for(const auto &drop:hud.drops) {
            if(drop.visible==1 && !mark(drop,1,0.86f,0.5f,Symbol::Ammo))return false;
            if(drop.visible==2 && !mark(drop,0.57f,1,0.38f,Symbol::Herb))return false;
        }
        if(!mark(hud.forward,0.45f,1,0.9f,Symbol::Forward) ||
           !mark(hud.back,0.84f,0.67f,1,Symbol::Back) ||
           !mark(hud.pillar,0.2f,0.85f,1,Symbol::Time) || !mark(hud.chest,1,0.78f,0.18f,Symbol::Bonus) ||
           !mark(hud.exit_point,0.24f,1,0.51f,Symbol::Exit))return false;
        for(const auto &enemy:hud.enemies) {
            if(enemy.visible==2) {
                if(!mark(enemy,1,0.48f,0.08f,Symbol::Reserve))return false;
            } else if(!mark(enemy,1,0.25f,0.21f,Symbol::Enemy))return false;
        }
        return mark(hud.rescue,1,0.65f,0.88f,Symbol::Radio) && mark(hud.player,1,1,1,Symbol::Player);
    }

    bool draw(Renderer &renderer,unsigned w,unsigned h,const RecvxMercHud &hud) {
        if(w<160 || h<120)return true;
        const float scale=(std::min)(float(w)/640.0f,float(h)/480.0f);
        const auto size=[&](float logical) {
            return unsigned(std::clamp(std::lround(logical*scale),12L,160L));
        };
        const unsigned limit=(std::min)(16384u,w-16u);
        const float margin=std::ceil(scale*6);
        const bool urgent=hud.seconds<=30;
        const bool hint=hud.hint!=RECVX_MERC_HINT_ACTIVE || hud.room!=0;
        struct Tint { float r,g,b; };
        Tint tint{0.55f,1,0.79f};
        if(hud.hint==RECVX_MERC_HINT_WAVE || hud.hint==RECVX_MERC_HINT_DISTANCE)tint={1,0.55f,0.23f};
        if(hud.hint==RECVX_MERC_HINT_RESCUE)tint={1,0.65f,0.88f};
        if(hud.hint==RECVX_MERC_HINT_BACK)tint={0.84f,0.67f,1};
        if(hud.hint==RECVX_MERC_HINT_FULL)tint={1,0.62f,0.33f};
        if(hud.hint==RECVX_MERC_HINT_ACTIVE)tint={0.84f,0.89f,0.95f};
        static constexpr uint8_t white[]={255,255,255,255};
        allocated=true;
        if((!renderer.texture_available(base) && !renderer.texture_slot(base,1,1,white,sizeof(white))) ||
           !timer.prepare(renderer,base+1,merc_clock_text(hud.seconds),size(24),limit) ||
           !score.prepare(renderer,base+2,merc_score_text(hud),size(12),limit) ||
           (hint && !prompt.prepare(renderer,base+3,merc_prompt_text(hud),size(15),limit)))return false;
        const float line_y=margin+float(timer.height);
        const float bottom=float(h)-margin;
        if(!timer.center(renderer,base+1,w,margin,1,urgent?0.33f:0.87f,urgent?0.28f:0.54f) ||
           !renderer.select_texture(base))return false;
        const float bar=float(timer.width)*float((std::min)(hud.seconds,180u))/180.0f;
        const float x=std::floor((float(w)-float(timer.width))*0.5f);
        if(bar>0 && !renderer.draw({x,line_y,x+bar,line_y+(std::max)(1.0f,2*scale),
            0,0,1,1,{1,urgent?0.24f:0.72f,0.2f,1}},true,false))return false;
        // Draw time-sensitive strips with the existing white texel. No per-tick text upload.
        const auto meter=[&](float y,float length,unsigned ticks,unsigned cap,Tint color) {
            const float start=std::floor((float(w)-length)*0.5f);
            const float finish=y+(std::max)(2.0f,3.0f*scale);
            const float filled=length*float((std::min)(ticks,cap))/float(cap);
            return renderer.draw({start,y,start+length,finish,0,0,1,1,{0.05f,0.08f,0.11f,0.88f}},true,false) &&
                (!ticks || renderer.draw({start,y,start+filled,finish,0,0,1,1,{color.r,color.g,color.b,1}},true,false));
        };
        const float above=bottom-float(score.height)-margin;
        if(hud.chain_ticks && !meter(line_y+6*scale,120*scale,hud.chain_ticks,
            RECVX_MERC_CHAIN_TICKS,{0.45f,1,0.9f}))return false;
        if(hud.chest_ticks && !meter(line_y+12*scale,120*scale,hud.chest_ticks,
            RECVX_MERC_CHEST_TICKS,{1,0.78f,0.18f}))return false;
        if(hud.hint==RECVX_MERC_HINT_RESCUE &&
           !meter(above-float(prompt.height)-margin,160*scale,hud.rescue_ticks,
                  RECVX_MERC_RESCUE_TICKS,tint))return false;
        if(!radar(renderer,w,scale,hud) ||
           !score.center(renderer,base+2,w,bottom-float(score.height)) ||
           (hint && !prompt.center(renderer,base+3,w,bottom-float(score.height+prompt.height)-margin,
               tint.r,tint.g,tint.b)))return false;
        if(!reported && hud.player.visible) {
            fprintf(stderr,"merc.arena.hud backbuffer=%ux%u clock=%ux%u seconds=%u kills=%u\n",
                w,h,timer.width,timer.height,hud.seconds,hud.kills);
            reported=true;
        }
        return true;
    }
};
