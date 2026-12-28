// Included inside recvx::art. Artwork is optional; the original upload stays
// authoritative until every cell in the candidate atlas has been typeset.
namespace {
enum class Plate { Commands, Panels, Status, Map, File };
struct PlateKey {Plate kind;const char *group,*source,*clean;unsigned width,height;};
struct WideKey {const char *tree,*group,*source;unsigned width,height;};
#include "ui_plate_keys.inc"
#include "ui_plate_text.inc"

bool clean_image(const PlateKey &id, Image &out, std::vector<uint8_t> *png = nullptr)
{
    const auto folder=std::string(id.group)+"-clean";
    return load("ui",folder.c_str(),id.source,out,id.width,id.height,png) && key(out.view())==id.clean;
}

// Crop the ink, retaining its baseline relative to the common master em.
constexpr unsigned plate_master_em=50;
struct PlateMetrics {
    unsigned em;
    long baseline; // From the top of the cell, in 4x atlas pixels.
    unsigned inset=2; // Horizontal room for the outline and button bevel.
};
constexpr PlateMetrics profile_metrics{42,41};

PlateMetrics alphabet_metrics(PlateMetrics metrics)
{
    const auto lang=recvx_ui_language();
    if(recvx_ui_japanese_brand() || lang==RecvxUiLanguage::Korean || lang==RecvxUiLanguage::Arabic)
        return {};
    return metrics;
}

// A capital, its accent and a Cyrillic descender share the same baseline.
// Only the width of an overlong translation is constrained by its own cell.
PlateMetrics label_metrics(Word id,unsigned height)
{
    if(id<=Word::Item && height==16u)return alphabet_metrics({50,49,10});
    if(id>=Word::Equip && id<=Word::Manual)return alphabet_metrics({56,67,10});
    if(id==Word::Command)return alphabet_metrics({56,61,10});
    if(id==Word::Storage || id==Word::Security)return alphabet_metrics({55,56});
    if(id==Word::Equipment || id==Word::Standard || id==Word::List)return alphabet_metrics({38,37});
    if(id==Word::Data || id==Word::Condition)return alphabet_metrics({34,2L*long(height)+11L});
    if(id>=Word::Fine && id<=Word::Poison)return alphabet_metrics({54,57});
    return {}; // In particular, the separate FILE exit retains its original fit.
}

struct Ink {
    std::vector<uint8_t> coverage;
    unsigned width=0,height=0;
    float baseline=0;
    bool shape(const std::wstring &text,int spacing)
    {
        constexpr unsigned canvas=1280,rows=96;
        RecvxUiBitmap bitmap;
        RecvxUiLine line{text,0,0,int(canvas),int(rows),plate_master_em,0xffffffffu,false,false,500};
        line.decorated=false;
        line.letter_spacing=spacing;
        line.region=RecvxUiRegion::Inventory;
        recvx_ui_plate_face(line);
        if(!recvx_ui_raster(canvas,rows,{line},bitmap))return false;
        unsigned left=canvas,top=rows;
        unsigned right=0,bottom=0;
        for(unsigned y=0;y<rows;++y)for(unsigned x=0;x<canvas;++x) {
            if(!bitmap.rgba[(y*canvas+x)*4u+3u])continue;
            left=std::min(left,x);top=std::min(top,y);
            right=std::max(right,x+1u);bottom=std::max(bottom,y+1u);
        }
        if(right<=left || bottom<=top)return false;
        width=right-left;height=bottom-top;
        baseline=bitmap.baseline-float(top);
        coverage.resize(size_t(width)*height);
        for(unsigned y=0;y<height;++y)for(unsigned x=0;x<width;++x)
            coverage[y*width+x]=bitmap.rgba[((top+y)*canvas+left+x)*4u+3u];
        return true;
    }
    unsigned alpha(float x,float y) const
    {
        const unsigned u=std::min(unsigned(x),width-1u),v=std::min(unsigned(y),height-1u);
        return coverage[v*width+u];
    }
};

struct Painter {
    Image &image;
    unsigned ceiling;
    bool ok=true;
    // Share repeated states and labels only for this composition. No global
    // font/language invalidation or retained raster surfaces.
    std::map<std::pair<std::wstring,int>,Ink> runs{};
    void pixel(unsigned x,unsigned y,unsigned rgb,unsigned coverage)
    {
        if(!coverage)return;
        if(x>=image.width || y>=image.height){ok=false;return;}
        auto *p=&image.bytes[(size_t(y)*image.width+x)*4u];
        const unsigned old=p[3]*(255u-coverage),added=ceiling*coverage;
        for(unsigned i=0;i<3u;++i)
            p[i]=uint8_t((old*p[i]+added*((rgb>>(16u-8u*i))&255u))/(old+added));
        p[3]=uint8_t((old+added+127u)/255u);
    }
    // Cell units are decoded PS2 texels, not screen pixels. Anchors -1/0/1.
    void print(const std::wstring &text,unsigned x,unsigned y,unsigned w,unsigned h,
               unsigned color=0xeee8dcu,bool metal=false,int anchor=0,bool rotate=false,
               int spacing=0,float size_factor=1.0f,PlateMetrics metrics={},bool shift_left=false)
    {
        if(!ok)return;
        auto &ink=runs[{text,spacing}];
        if(ink.coverage.empty() && !ink.shape(text,spacing)){ok=false;return;}
        const unsigned max_w=w*4u-2u*metrics.inset,max_h=h*4u-4u;
        // A fixed em is independent of the ink bounds. Other scripts and the
        // separate FILE plate retain the existing cell-by-cell fit.
        const float fit=h>=28u || h<10u?1.0f:h>=21u?0.66f:h>=14u?0.76f:0.86f;
        const float scale=metrics.em?float(metrics.em)/float(plate_master_em):
            std::min(size_factor*fit*float(max_h)/float(ink.height),1.12f*float(max_w)/float(ink.width));
        const unsigned iw=std::clamp(unsigned(std::lround(scale*float(ink.width))),1u,max_w);
        const unsigned ih=std::clamp(unsigned(std::lround(scale*float(ink.height))),1u,max_h);
        unsigned dx=metrics.inset+(anchor<0?0u:anchor>0?max_w-iw:(max_w-iw)/2u);
        if(shift_left && dx>2u)--dx;
        const unsigned dy=metrics.em?unsigned(std::clamp(metrics.baseline-std::lround(ink.baseline*scale),2L,long(max_h-ih)+2L)):
            2u+(max_h-ih)/2u;
        // Build coverage at the final cell resolution. Colour the edge
        // separately so it cannot be mistaken for ink when tinting a label.
        const unsigned stride=iw+4u;
        std::vector<uint8_t> mask(size_t(stride)*(ih+4u));
        for(unsigned v=0;v<ih;++v)for(unsigned u=0;u<iw;++u) {
            unsigned sum=0;
            for(unsigned sy=0;sy<3;++sy)for(unsigned sx=0;sx<3;++sx)
                sum+=ink.alpha((float(u)+(float(sx)+0.5f)/3.0f)*float(ink.width)/float(iw),
                               (float(v)+(float(sy)+0.5f)/3.0f)*float(ink.height)/float(ih));
            mask[(v+2u)*stride+u+2u]=uint8_t(sum/9u);
        }
        // At least two texels of gutter belong to this cell, including rotated tabs.
        // FILE uses the original half-alpha ink without inventory decoration.
        const bool decorate=ceiling==255u;
        for(unsigned v=1;v<ih+4u;++v)for(unsigned u=1;u<iw+4u;++u) {
            const unsigned px=dx-2u+u,py=dy-2u+v;
            const unsigned tx=4u*x+(rotate?4u*h-1u-py:px);
            const unsigned ty=4u*y+(rotate?px:py);
            const size_t pos=size_t(v)*stride+u;
            const unsigned fill=mask[pos];
            if(!decorate){pixel(tx,ty,color,fill);continue;}
            unsigned edge=0;
            for(unsigned j=v-1u;j<=(std::min)(v+1u,ih+3u);++j)
                for(unsigned k=u-1u;k<=(std::min)(u+1u,iw+3u);++k)
                    edge=(std::max)(edge,unsigned(mask[j*stride+k]));
            const unsigned shade=u>=2u && v>=2u?mask[pos-2u*stride-2u]:0u;
            if(!edge && !shade)continue;
            pixel(tx,ty,0x050406u,shade*3u/4u);
            pixel(tx,ty,metal?0xffedb8u:0x090706u,edge*(metal?5u:7u)/8u);
            // Retain thin strokes after the atlas is reduced to the viewport.
            pixel(tx,ty,color,fill+fill*(255u-fill)/510u);
        }
    }
    void label(Word id,unsigned x,unsigned y,unsigned w,unsigned h,unsigned color=0xeee8dcu,bool metal=false)
    {
        const std::wstring text=word(id);
        // Space short controls only. Preserve joined Arabic and long translations.
        const bool button=(id<=Word::Manual && h<28u) || id==Word::Command;
        int spacing=0;
        if(button && recvx_ui_language()!=RecvxUiLanguage::Arabic) {
            if(text.size()==2u)spacing=18;
            else if(text.size()==3u)spacing=7;
            else if(text.size()==4u)spacing=4;
        }
        const bool health=id==Word::Condition || (id>=Word::Fine && id<=Word::Poison);
        const auto language=recvx_ui_language();
        const bool nudge=id==Word::Use && (language==RecvxUiLanguage::Chinese ||
                                          language==RecvxUiLanguage::TraditionalChinese);
        print(text,x,y,w,h,color,metal,0,false,spacing,health?0.85f:1.0f,label_metrics(id,h),nudge);
    }
    void navigation_well(unsigned left,unsigned top,unsigned bottom_rgb,unsigned top_rgb)
    {
        // PARTS00[0] and PARTS11[0] share a 56x16 opening inside a
        // 64x32 bevel. Composite underneath its antialiased inner edge.
        for(unsigned y=0;y<64u;++y)for(unsigned x=0;x<224u;++x) {
            auto *p=&image.bytes[((top*4u+y)*image.width+left*4u+x)*4u];
            if(p[3]==255u)continue;
            for(unsigned channel=0;channel<3u;++channel) {
                const unsigned shift=16u-8u*channel;
                const unsigned hi=(top_rgb>>shift)&255u,lo=(bottom_rgb>>shift)&255u;
                const unsigned base=(hi*(63u-y)+lo*y+31u)/63u;
                p[channel]=uint8_t((p[channel]*p[3]+base*(255u-p[3])+127u)/255u);
            }
            p[3]=255;
        }
    }
    void panels()
    {
        navigation_well(8,20,0x080806u,0x211f17u);
        navigation_well(64,272,0x140e05u,0x392b12u);
        constexpr Word menu[]={Word::Exit,Word::File,Word::Map,Word::Item};
        for(unsigned i=0;i<4u;++i) {
            label(menu[i],124u+i*56u,280,56,16);
            label(menu[i],400u+(i%2u)*56u,272u+(i/2u)*16u,56,16,0xffad1au);
            label(menu[i],400u+(i%2u)*56u,424u+(i/2u)*16u,56,16,0xcabb82u);
        }
        constexpr unsigned brown=0x34200au;
        label(Word::Condition,125,141,85,12,0x24201du,true);
        label(Word::Equipment,207,252,98,12,brown,true);
        label(Word::Standard,310,252,79,12,brown,true);
        label(Word::List,432,308,80,12,brown,true);
        label(Word::Command,435,350,74,21,brown,true);
        label(Word::Storage,402,396,107,19,brown,true);
        // parts_15b[31..37] assembles parts_10[13..19] in this order.
        Image strip;
        strip.width=168u*4u;strip.height=40u*4u;
        strip.bytes.resize(size_t(strip.width)*strip.height*4u);
        Painter title{strip,255};
        title.label(Word::Security,2,12,164,19,brown,true);
        if(!title.ok){ok=false;return;}
        unsigned start=0;
        for(const auto &piece:std::initializer_list<std::array<unsigned,3>>{
            {452,232,60},{452,192,60},{504,152,8},{504,112,8},{504,72,8},{504,32,8},{496,456,16}}) {
            for(unsigned v=0;v<160u;++v)for(unsigned u=0;u<piece[2]*4u;++u) {
                const auto *p=&strip.bytes[(v*strip.width+start+u)*4u];
                pixel(piece[0]*4u+u,piece[1]*4u+v,(unsigned(p[0])<<16)|(unsigned(p[1])<<8)|p[2],p[3]);
            }
            start+=piece[2]*4u;
        }
    }
    void status()
    {
        // PARTS14[22] ends the last three ECG rules at x152 to reserve
        // room for the original labels. Continue them from matching rows
        // three pitches above. PARTS19[0..4] stays transparent except for ink.
        // Coordinates are 4x texels of the verified 2048x2048 clean atlas.
        for(unsigned row=0;row<3u;++row) {
            for(unsigned y=1098u+28u*row;y<1106u+28u*row;++y) {
                auto *dst=image.bytes.data()+(size_t(y)*image.width+604u)*4u;
                const auto *src=dst-84u*image.width*4u;
                std::memcpy(dst,src,(893u-604u)*4u);
            }
        }
        using Lang=RecvxUiLanguage;
        const auto lang=recvx_ui_language();
        const bool english=lang==Lang::English;
        const bool rtl=lang==Lang::Arabic;
        const auto join=lang==Lang::Japanese?L"・":recvx_ui_japanese_brand()?L"·":L" ";
        // ITEM1/2[145] records are in decimal feet and pounds. Round just
        // once to the nearest cm and tenth kg, retaining the source precision in English.
        constexpr unsigned milli_ft[]={5545,5938,5676,6004},tenths_lb[]={1155,1775,1488,1863};
        constexpr const wchar_t *blood[]={L"O",L"O",L"AB",L"O"};
        const bool comma=lang==Lang::French || lang==Lang::German || lang==Lang::Spanish ||
            lang==Lang::Russian || lang==Lang::Italian || lang==Lang::PortugueseBrazil ||
            lang==Lang::Polish || lang==Lang::Turkish || lang==Lang::Ukrainian ||
            lang==Lang::PortuguesePortugal || lang==Lang::Czech;
        for(unsigned i=0;i<4u;++i) {
            const std::wstring name=i==3u?recvx_ui_text(RecvxUiText::Wesker):recvx_ui_player(i);
            const auto full=i==3u?std::wstring(word(Word::Albert))+join+name:
                name+join+word(i==2u?Word::Burnside:Word::Redfield);
            print(name,354,2+20*i,84,16,0xbcb553u,false,0,false,0,1.0f,alphabet_metrics({50,49}));
            const unsigned x=5+140*(i%2),y=90+60*(i/2);
            print(full,x,y,130,14,0xf5f0e8u,false,rtl?1:-1,false,0,1.0f,profile_metrics);
            const unsigned ft=milli_ft[i],lb=tenths_lb[i];
            const unsigned kg10=unsigned(std::lround(double(lb)*0.45359237));
            const auto stature=english?std::to_wstring(ft/1000)+L"."+std::to_wstring(1000u+ft%1000u).substr(1)+L" ft":
                std::to_wstring((ft*3048u+50000u)/100000u)+(rtl?L" سم":L" cm");
            const auto weight=english?lb:kg10;
            const std::wstring mass=std::to_wstring(weight/10)+(comma?L",":L".")+std::to_wstring(weight%10)+
                (english?L" lb":rtl?L" كغ":L" kg");
            const std::wstring values[]={stature,mass,blood[i]};
            constexpr Word fields[]={Word::Height,Word::Weight,Word::Blood};
            for(unsigned j=0;j<3;++j) {
                const unsigned row=y+14*(j+1),field=j==2?99u:66u;
                print(word(fields[j]),x+(rtl?130-field:0),row,field,14,0xf5f0e8u,false,rtl?1:-1,false,0,1.0f,profile_metrics);
                print(values[j],x+(rtl?0:field+2),row,128-field,14,0xf5f0e8u,false,rtl?-1:1,false,0,1.0f,profile_metrics);
            }
        }
        label(Word::Data,2,209,34,11,0xdac276u);
        print(word(Word::Condition),142,209,124,11,0xdac276u,false,-1,false,0,0.85f,label_metrics(Word::Condition,11));
        label(Word::Fine,216,328,68,20,0x22c12au);
        label(Word::Caution,284,328,68,20,0xe2ca12u);
        label(Word::Caution,216,348,68,20,0xff8b22u);
        label(Word::Danger,284,348,68,20,0xf41919u);
        label(Word::Poison,352,348,68,20,0xcf25bau);
        constexpr Word tabs[]={Word::File,Word::Item,Word::Status};
        // Each turn frame narrows the tab by two source texels.
        constexpr PlateMetrics frames[]={{38,37},{31,31},{24,24},{17,18}};
        for(unsigned i=0;i<3;++i)for(unsigned j=0;j<4;++j) {
            const unsigned height=12-2*j;
            print(word(tabs[i]),476+12*i+j,80*j,80,height,0xeeeefau,false,0,true,
                0,1.0f,alphabet_metrics(frames[j]));
        }
    }
    bool compose(Plate kind)
    {
        switch(kind) {
        case Plate::Commands: {
            // Copy the unlettered bevel to the unused cell directly above Equip.
            // Only the localized atlas has a separate tile for simultaneous bolts.
            for(unsigned y=0;y<28u*4u;++y) {
                const auto src=image.bytes.data()+((200u*4u+y)*image.width+180u*4u)*4u;
                auto *dst=image.bytes.data()+((60u*4u+y)*image.width+180u*4u)*4u;
                std::copy_n(src,76u*4u*4u,dst);
            }
            label(Word::Multi,182,62,73,24,0xcacacau);
            constexpr Word actions[]={Word::Equip,Word::Use,Word::Check,Word::Combine,Word::Auto,Word::Manual};
            for(unsigned i=0;i<6u;++i)label(actions[i],182,90+28*i,73,24,0xcacacau);
            break;
        }
        case Plate::Panels:panels();break;
        case Plate::Status:status();break;
        case Plate::Map:break; // Map text is drawn in the live UI pass.
        case Plate::File:label(Word::Exit,448,480,64,32);break;
        }
        return ok;
    }
};

bool compose_plate(const PlateKey &entry, Image &out, std::vector<uint8_t> *png)
{
    if (!clean_image(entry, out, png)) return false;
    Painter painter{out,entry.kind==Plate::File || entry.kind==Plate::Map?128u:255u};
    if(!painter.compose(entry.kind))return false;
    out.kind=ImageKind::Localized;
    return true;
}
} // namespace

bool wide_ready()
{
    Image scratch;
    for(const auto &item:wide_keys) {
        if(!load(item.tree,item.group,item.source,scratch,item.width,item.height)) {
            std::fprintf(stderr,"Native wide art missing or invalid: %s/%s\n",item.group,item.source);
            return false;
        }
    }
    for(const auto &item:plate_keys) {
        if(!clean_image(item,scratch)) {
            std::fprintf(stderr,"Native clean art missing or invalid: %s/%s\n",item.group,item.source);
            return false;
        }
    }
    return true;
}

const wchar_t *map_label(MapLabel label)
{
    constexpr Word words[]={Word::Item,Word::SavePoint,Word::Storage,Word::Change,Word::Zoom};
    return word(words[static_cast<unsigned>(label)]);
}
