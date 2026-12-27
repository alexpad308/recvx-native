// Inventory atlas sampling shared by both modern HUD elements.
struct WeaponSheet {
    struct Color { uint8_t r,g,b,a; };

    struct Stamp { unsigned x,y; Color ink; };
    struct WeaponCell { unsigned item,cell,span; };
    // fv_ItemSet remaps 142 to 128, and skips the second half of wide items.
    static constexpr WeaponCell cells[]={
        {1,1,2},{2,3,2},{3,5,2},{4,8,1},{5,9,1},{6,10,1},{7,11,1},
        {8,12,1},{9,13,1},{10,14,1},{11,15,1},{32,36,1},{33,37,2},{34,39,2},
        {55,61,1},{131,67,1},{142,64,2}
    };
    // 两个 HUD 在同一会话共用 CPU 图块，不持有背包纹理或原游戏指针。
    struct Cache {
        using Icon=std::vector<Stamp>;
        const Icon *get(unsigned item,const RecvxMonitorDrawViewContext &view) {
            if(!item)return nullptr;
            for(const auto &entry:cells)if(entry.item==item) {
                auto &tile=tiles[&entry-cells];
                if(tile.ready)return &tile.icon;
                auto &page=pages[item>=64u];
                if((page.failed && page.generation==view.generation) ||
                   (tile.failed && tile.generation==view.generation))return nullptr;
#ifndef RECVX_DISTRIBUTION
                using Timer=std::chrono::steady_clock;
                using Milliseconds=std::chrono::duration<double,std::milli>;
                const auto start=Timer::now();
                const bool cold=!page.loaded;
#endif
                // 整页缺图或解码失败时只在下一代房间重试。合法空图也算已采样。
                if(!page.loaded) {
                    try {
                        page.loaded=read_page(item>=64u);
                    } catch(const std::bad_alloc &) {
                        // 未完成的页不发布，保留已有容量留待下次填充，不影响另一页。
                        page.loaded=false;
                    }
                    page.failed=!page.loaded;
                    page.generation=view.generation;
                }
#ifndef RECVX_DISTRIBUTION
                const auto decoded=Timer::now();
#endif
                if(page.loaded) {
                    try {
                        Icon staged;
                        std::vector<uint8_t> consumed;
                        sample(entry,tile.pixels.data(),staged);
                        tile.icon.swap(staged);
                        tile.ready=true;
                        tile.failed=false;
                        consumed.swap(tile.pixels);
                    } catch(const std::bad_alloc &) {
                        // 留住未采样成功的原图块，其余已完成的图标仍然可用。
                        tile.failed=true;
                        tile.generation=view.generation;
                    }
                }
#ifndef RECVX_DISTRIBUTION
                const auto sampled=Timer::now();
                std::fprintf(stderr,"Native HUD weapon icon: generation=%llu view=%llu frame=%d "
                    "item=%u page=%u cold=%u ready=%u pixels=%zu decode_copy_ms=%.3f sample_ms=%.3f\n",
                    static_cast<unsigned long long>(view.generation),static_cast<unsigned long long>(view.view_serial),
                    view.frame,item,unsigned(item>=64u),unsigned(cold),unsigned(tile.ready),tile.icon.size(),
                    Milliseconds(decoded-start).count(),Milliseconds(sampled-decoded).count());
#endif
                return tile.ready?&tile.icon:nullptr;
            }
            return nullptr;
        }

    private:
        struct Tile {
            std::vector<uint8_t> pixels;
            Icon icon;
            uint64_t generation=0;
            bool ready=false,failed=false;
        } tiles[sizeof(cells)/sizeof(cells[0])];
        struct Page {
            uint64_t generation=0;
            bool loaded=false,failed=false;
        } pages[2];

        bool read_page(bool alternate) {
            recvx::art::Image image;
            if(!recvx::art::weapon_sheet(alternate,image))return false;
            // 只留各武器原尺寸图块。下次选择新武器无需重新解码 2048 方图。
            for(const auto &entry:cells) {
                if((entry.item>=64u)!=alternate)continue;
                const unsigned left=(entry.cell%7u)*272u,top=(entry.cell/7u)*192u;
                const unsigned stride=272u*entry.span;
                if(left+stride>image.width || top+192u>image.height)return false;
                auto &pixels=tiles[&entry-cells].pixels;
                pixels.resize(stride*192u*4u);
                auto *const dst=pixels.data();
                const auto *const src=image.bytes.data()+(top*image.width+left)*4u;
                for(unsigned y=0;y<192u;++y)
                    std::memcpy(dst+y*stride*4u,src+y*image.width*4u,stride*4u);
            }
            return true;
        }

        static void sample(const WeaponCell &entry,const uint8_t *rgba,Icon &stamp) {
            const unsigned stride=272u*entry.span;
            const unsigned w=entry.span==2u?118u:100u,h=entry.span==2u?42u:71u;
            for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x) {
                const unsigned px=96u-w/2u+x,py=85u-h/2u+y;
                const int dx=int(px)-96,dy=int(py)-96;
                if(dx*dx+dy*dy>66*66)continue;
                // The inventory sheet bakes a navy well behind every weapon.
                // Key it before downsampling so the contour retains dark detail.
                unsigned red=0,green=0,blue=0,alpha=0;
                for(unsigned v=0;v<3;++v)for(unsigned u=0;u<3;++u) {
                    const unsigned sx=2u+((6*x+2*u+1)*(272*entry.span-4))/(6*w);
                    const unsigned sy=2u+((6*y+2*v+1)*188)/(6*h);
                    const auto *p=rgba+(sy*stride+sx)*4u;
                    const int navy=int(p[2])-(std::max)(int(p[0]),int(p[1]));
                    const unsigned a=unsigned(std::clamp(62-navy,0,36))*p[3]/36u;
                    red+=p[0]*a;green+=p[1]*a;blue+=p[2]*a;alpha+=a;
                }
                if(alpha>=9u)stamp.push_back({px,py,{uint8_t(red/alpha),uint8_t(green/alpha),
                    uint8_t(blue/alpha),uint8_t(alpha/9u)}});
            }
        }
    };
};
