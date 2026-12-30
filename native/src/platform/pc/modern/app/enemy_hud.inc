// The world pass already applied framing and aspect. Map its clip coordinates
// back into the same extended logical viewport the HUD renderer will use.
struct EnemyHud {
    static constexpr unsigned slot=recvx::QuadRenderer::enemy_health_slot;
    struct Label {
        float x,y,width,height,scale;
        char digits[10];
        unsigned length;
    };

    static bool prepare(recvx::QuadRenderer &renderer) {
        if(!renderer.texture_available(slot)) {
            // Five by seven decimal glyphs with transparent gutters. The last
            // cell is solid white for the track, fill and number backing.
            static constexpr uint8_t rows[10][7]={
                {14,17,17,17,17,17,14},{4,12,4,4,4,4,14},
                {14,17,1,2,4,8,31},{30,1,1,14,1,1,30},
                {2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
                {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},
                {14,17,17,14,17,17,14},{14,17,17,15,1,1,14}
            };
            uint8_t pixels[10][88][4];
            std::memset(pixels,255,sizeof(pixels));
            for(unsigned y=0;y<10;++y)for(unsigned x=0;x<80;++x) {
                const unsigned col=x%8;
                pixels[y][x][3]=(y>=1 && y<=7 && col>=1 && col<=5 &&
                    (rows[x/8][y-1]&(32u>>col)))?255:0;
            }
            if(!renderer.texture_slot(slot,88,10,&pixels[0][0][0],sizeof(pixels)))return false;
        }
        return renderer.select_texture(slot);
    }

    static bool position(const EnemyBounds &body,const float *m,const recvx::Quad &screen,
                         bool bar,bool number,Label &label) {
        const auto clip=[&](const float *p,unsigned i) {
            return p[0]*m[i]+p[1]*m[4+i]+p[2]*m[8+i]+m[12+i];
        };
        const float sx=(screen.right-screen.left)*0.5f,sy=(screen.bottom-screen.top)*0.5f;
        float left=screen.right,right=screen.left,top=screen.bottom,bottom=screen.top;
        bool visible=false;
        const auto project=[&](const float *v) {
            if(v[3]<=0.00001f || v[2]<0)return;
            const float x=320+sx*v[0]/v[3],y=240-sy*v[1]/v[3];
            if(!std::isfinite(x) || !std::isfinite(y))return;
            left=(std::min)(left,x);right=(std::max)(right,x);
            top=(std::min)(top,y);bottom=(std::max)(bottom,y);
            visible=true;
        };
        // Clip crossing edges at the reverse-Z near plane. A head behind the
        // camera must not flip the label to the opposite side of the screen.
        float corners[8][4];
        for(unsigned k=0;k<8;++k) {
            float p[3];
            for(unsigned j=0;j<3;++j)p[j]=((k>>j)&1u)?body.hi[j]:body.lo[j];
            auto *v=corners[k];
            for(unsigned i=0;i<4;++i)v[i]=clip(p,i);
            const float d=v[3]-v[2];
            if(d>=0)project(v);
            for(unsigned bit=1;bit<8;bit*=2)if(k&bit) {
                const auto *u=corners[k^bit];
                const float other=u[3]-u[2];
                if((other<0)==(d<0))continue;
                float point[4];
                for(unsigned i=0;i<4;++i)point[i]=v[i]+(u[i]-v[i])*(d/(d-other));
                project(point);
            }
        }
        if(!visible || right<=screen.left || left>=screen.right ||
           bottom<=screen.top || top>=screen.bottom)return false;
        left=(std::max)(left,screen.left);right=(std::min)(right,screen.right);
        top=(std::max)(top,screen.top);bottom=(std::min)(bottom,screen.bottom);
        float x=(left+right)*0.5f;
        if(body.has_head) {
            const float w=clip(body.head,3);
            if(w>0.00001f && w>=clip(body.head,2)) {
                const float hx=320+sx*clip(body.head,0)/w;
                if(hx>=left && hx<=right)x+=0.8f*(hx-x);
            }
        }
        const float scale=std::clamp(0.82f+(bottom-top)*0.0018f,0.90f,1.35f);
        label.scale=scale;
        label.length=0;
        if(number) {
            unsigned value=static_cast<unsigned>(body.health.hp);
            do {
                label.digits[label.length++]=static_cast<char>(value%10u);
                value/=10;
            } while(value);
        }
        label.width=scale*(std::max)(bar?56.0f:0.0f,number?float(label.length)*9+6:0.0f);
        label.height=scale*((bar?6.0f:0.0f)+(number?15.0f:0.0f));
        const float margin=label.width*0.5f+4;
        label.x=std::clamp(x,screen.left+margin,screen.right-margin);
        label.y=std::clamp(top-label.height-5*scale,screen.top+5,screen.bottom-label.height-5);
        return true;
    }

    static bool paint(recvx::QuadRenderer &renderer,const Label &label,
                      const RecvxEnemyHealth &health,bool bar) {
        const float ratio=float(health.hp)/float(health.peak);
        const auto tint=health_tint(ratio,health.poisoned!=0);
        const float s=label.scale,x=label.x,y=label.y;
        const float color[4]={tint.red,tint.green,tint.blue,1};
        const float dark[4]={0.012f,0.014f,0.018f,0.86f};
        recvx::RotatedQuad backing[2]{},ink[11]{};
        unsigned bg=0,fg=0;
        const auto solid=[](recvx::RotatedQuad &quad,float cx,float cy,float w,float h,const float *rgba) {
            return recvx::make_rotated_quad(cx,cy,w,h,0,82.0f/88,0.2f,86.0f/88,0.8f,rgba,quad);
        };
        if(bar) {
            const float cy=y+label.height-3*s;
            if(!solid(backing[bg++],x,cy,56*s,6*s,dark))return false;
            const float fill=(std::max)(1.5f,54*ratio)*s;
            if(health.hp && !solid(ink[fg++],x-27*s+fill*0.5f,cy,fill,4*s,color))return false;
        }
        if(label.length) {
            const float width=9*s*float(label.length),cy=y+7.5f*s;
            if(!solid(backing[bg++],x,cy,width+6*s,15*s,dark))return false;
            for(unsigned i=0;i<label.length;++i) {
                const float u=8.0f*float(label.digits[i]);
                if(!recvx::make_rotated_quad(x+width*0.5f-(float(i)+0.5f)*9*s,cy,7.5f*s,10.5f*s,0,
                    (u+1)/88,0.1f,(u+6)/88,0.8f,color,ink[fg++]))return false;
            }
        }
        return renderer.draw_rotated_batch(backing,bg,true,true,false) &&
            (!fg || renderer.draw_rotated_batch(ink,fg,true,true,false));
    }

    static bool damage(recvx::QuadRenderer &renderer,const Label &label,
                       const RecvxEnemyHealth &health,const recvx::Quad &screen,bool alongside) {
        const float s=label.scale;
        for(unsigned i=0;i<RECVX_ENEMY_HIT_COUNT;++i) {
            const auto &hit=health.hits[i];
            if(!hit.ticks)continue;
            const float age=1-float(hit.ticks)/float(RECVX_ENEMY_HIT_TICKS);
            const float alpha=(std::min)(1.0f,float(hit.ticks)/8);
            const float color[4]={1,0.84f,0.54f,alpha};
            const float dark[4]={0.09f,0.025f,0.012f,alpha*0.9f};
            unsigned value=hit.loss,count=0;
            char digits[10];
            do {
                digits[count++]=static_cast<char>(value%10u);
                value/=10;
            } while(value);
            const float unit=s*(1+0.22f*(std::max)(0.0f,1-age*5));
            const float width=(float(count)*9+14)*unit;
            const float offset=alongside?(label.width+width)*0.5f+4*s:0.0f;
            const float cx=std::clamp(label.x+offset+width*0.5f>screen.right-4?
                label.x-offset:label.x+offset,screen.left+width*0.5f+4,screen.right-width*0.5f-4);
            const float rise=(age*15+float(i)*19)*s;
            const float cy=std::clamp(label.y+label.height*0.5f+
                (label.y<68*s?rise:-rise),screen.top+11*s,screen.bottom-11*s);
            recvx::RotatedQuad bg{},ink[11]{};
            const float start=cx-width*0.5f;
            if(!recvx::make_rotated_quad(cx,cy,width,15*unit,0,82.0f/88,0.2f,86.0f/88,0.8f,dark,bg) ||
               !recvx::make_rotated_quad(start+6*unit,cy,6*unit,1.6f*unit,0,
                   82.0f/88,0.2f,86.0f/88,0.8f,color,ink[0]))return false;
            for(unsigned j=0;j<count;++j) {
                const float u=8.0f*float(digits[j]);
                if(!recvx::make_rotated_quad(start+width-(float(j)*9+7)*unit,cy,7.5f*unit,10.5f*unit,0,
                    (u+1)/88,0.1f,(u+6)/88,0.8f,color,ink[j+1]))return false;
            }
            if(!renderer.draw_rotated(bg,true,true) ||
               !renderer.draw_rotated_batch(ink,count+1,true,true,false))return false;
        }
        return true;
    }

    static bool draw(recvx::QuadRenderer &renderer,const RecvxMonitorDrawViewContext &view,
                     const float *matrix,const RecvxKeyboardConfig &options) {
        if((options.enemy_health=="off" && !options.enemy_damage_numbers) ||
           view.mirror_phase || recvx_monitor_inventory_ui_active())return true;
        const bool bar=options.enemy_health_style!="number",number=options.enemy_health_style!="bar";
        const auto screen=renderer.hud_viewport();
        Label placed[RECVX_ROOM_RUNTIME_MAX_ENEMIES]{};
        unsigned used=0;
        for(const auto &body:enemy_bounds) {
            if(!body.valid || body.generation!=view.generation || body.serial!=view.view_serial)continue;
            const bool show=!body.health.dead && (options.enemy_health=="always" ||
                (options.enemy_health=="damaged" && body.health.damage_ticks));
            const bool hits=options.enemy_damage_numbers && body.health.hits[0].ticks;
            if(!show && !hits)continue;
            auto &label=placed[used];
            if(!position(body,matrix,screen,bar,number,label))continue;
            const float base=label.y;
            // Stable slot order. Keep crowded labels close to their own body.
            for(int step:{0,-1,1,-2,2}) {
                const float y=base+float(step)*(label.height+3);
                if(y<screen.top+4 || y+label.height>screen.bottom-4)continue;
                bool clear=true;
                for(unsigned i=0;i<used;++i) {
                    const auto &other=placed[i];
                    if(std::abs(label.x-other.x)<(label.width+other.width)*0.5f+2 &&
                       y<other.y+other.height+2 && y+label.height+2>other.y) {clear=false;break;}
                }
                if(clear) {label.y=y;break;}
            }
            if(!used && !prepare(renderer))return false;
            if(show && !paint(renderer,label,body.health,bar))return false;
            if(hits && !damage(renderer,label,body.health,screen,show))return false;
            ++used;
        }
        return true;
    }
};
