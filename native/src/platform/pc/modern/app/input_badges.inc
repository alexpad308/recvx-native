// Title, ADV menus and in-game HUDs share the same physical binding view.
// No input backend dependency for tools that only link the text rasterizer.
namespace {
RecvxPromptResolver prompt_resolver=nullptr;
void *prompt_context=nullptr;
}
void recvx_ui_prompt_source(RecvxPromptResolver resolver,void *context) {
    prompt_resolver=resolver;prompt_context=context;
}
RecvxUiPrompt recvx_ui_prompt(unsigned mask) {
    return prompt_resolver ? prompt_resolver(prompt_context,mask) : RecvxUiPrompt{};
}
RecvxUiPrompt recvx_ui_key(const std::string &name) {
    return {name,std::wstring(name.begin(),name.end())};
}

namespace {
bool paint_image(RecvxUiBitmap &target,const recvx::art::Image &atlas,unsigned left,unsigned top,
                 unsigned sw,unsigned sh,int x,int y,int width,int height,int crop,int end_y,unsigned fade) {
    if(width<1 || height<1 || atlas.bytes.empty())return false;
    const auto edge=[](int i,int extent,unsigned source){return unsigned((i*int(source)+extent/2)/extent);};
    for(int dy=crop;dy<end_y;++dy)for(int dx=0;dx<width;++dx) {
        if(unsigned(x+dx)>=target.width || unsigned(y+dy)>=target.height)continue;
        const unsigned u=edge(dx,width,sw),v=edge(dy,height,sh);
        const unsigned right=(std::max)(u+1,edge(dx+1,width,sw)),bottom=(std::max)(v+1,edge(dy+1,height,sh));
        unsigned sum[3]={},alpha=0;
        for(unsigned j=v;j<bottom;++j)for(unsigned i=u;i<right;++i) {
            const auto *p=&atlas.bytes[(size_t(top+(std::min)(sh-1,j))*atlas.width+
                left+(std::min)(sw-1,i))*4];
            alpha+=p[3];
            for(unsigned c=0;c<3;++c)sum[c]+=unsigned(p[c])*p[3];
        }
        if(!alpha)continue;
        auto *q=&target.rgba[(size_t(y+dy)*target.width+unsigned(x+dx))*4];
        const unsigned pixels=(right-u)*(bottom-v);
        const unsigned opacity=((alpha+pixels/2)/pixels)*fade/255u;
        const unsigned old=q[3]*(255u-opacity)/255u;
        if(opacity) {
            for(unsigned c=0;c<3;++c)q[c]=uint8_t(((sum[c]/alpha)*opacity+old*q[c])/(opacity+old));
            q[3]=uint8_t(opacity+old);
        }
    }
    return true;
}
namespace pad_art {
#include "pad_images.inc"
const recvx::art::Image &picture(const std::string &id) {
    const auto decode=[](unsigned char *bytes,unsigned count) {
        recvx::art::Image result;
        if(!recvx::art::embedded_png(bytes,count,result,1200,840))
            std::fputs("Options controller image unavailable\n",stderr);
        return result;
    };
    if(id=="pad.ps4") {static const auto image=decode(ps4,sizeof(ps4));return image;}
    if(id=="pad.ps5") {static const auto image=decode(ps5,sizeof(ps5));return image;}
    static const auto image=decode(xbox,sizeof(xbox));return image;
}
}
#ifdef RECVX_INPUT_ART
namespace artwork {
#include "input_prompts.inc"
recvx::art::Image decode_prompts() {
    recvx::art::Image image;
    if(!recvx::art::embedded_png(png,sizeof(png),image,columns*cell,rows*cell))
        std::fputs("Input prompts: atlas unavailable, using binding names\n",stderr);
    return image;
}
const recvx::art::Image &prompt_atlas() {
    static const auto atlas=decode_prompts();
    return atlas;
}
// The source cells have transparent gutters. Average premultiplied samples
// into straight RGBA at the actual UI density, including sub-1x windows.
bool paint_prompt(RecvxUiBitmap &target,const std::string &id,int x,int y,int width,int height,unsigned fade) {
    const bool wide=id=="Shift" || id=="Space" || id=="Tab" || id=="Ctrl" || id=="Backspace" ||
        id=="X.5" || id=="X.6" || id=="P5.5" || id=="P5.6";
    const int size=(std::min)(width,wide?height*3/2:height);
    x+=(width-size)/2;
    y+=(height-size)/2;
    const auto pos=std::find(std::begin(names),std::end(names),id);
    if(pos==std::end(names) || size<1)return false;
    const auto &atlas=prompt_atlas();
    if(atlas.bytes.empty())return false;
    const unsigned index=unsigned(pos-std::begin(names));
    const unsigned left=(index%columns)*cell,top=(index/columns)*cell;
    const int crop=(std::max)(0,(size-height)/2);
    return paint_image(target,atlas,left,top,cell,cell,x,y,size,size,crop,(std::min)(size,crop+height),fade);
}
} // namespace artwork
#endif
}

void recvx_ui_prefix(RecvxUiLine &line,const RecvxUiPrompt &button,bool named) {
#ifdef RECVX_INPUT_ART
    using namespace artwork;
    if(std::find(std::begin(names),std::end(names),button.icon)!=std::end(names) &&
       !prompt_atlas().bytes.empty()) {
        line.prompt="+"+button.icon;
        return;
    }
#endif
    if(!named && !button.label.empty())line.text=L"["+button.label+L"]  "+line.text;
}
void recvx_ui_start_badge(std::vector<RecvxUiLine> &lines) {
    if(!lines.empty())recvx_ui_prefix(lines.back(),recvx_ui_prompt(recvx_ui_fixed_start));
}

void recvx_ui_badge(std::vector<RecvxUiLine> &lines,const RecvxUiPrompt &prompt,
                    int center,int y,int width,int height) {
    if(prompt.label.empty())return;
    auto text=prompt.label;
    if(text==L"Space" && width<36)text=L"Sp";
    if(text==L"Shift" && width<36)text=L"Sh";
    if(text==L"Enter" && width<36)text=L"Ent";
    if(text==L"Backspace")text=L"Bk";
    if(text==L"NumSubtract")text=L"N-";
    if(text==L"NumAdd")text=L"N+";
    RecvxUiLine badge{text,center-width/2,y,width,height,12,0xfff7f2e8u,true,true,600};
    badge.decorated=false;
    // Text-only builds and generic DirectInput controls use compact labels.
    if(width<=38 && text.size()>3)badge.pixels=9;
    if(width<=24 && text==L"View")badge.text=L"V";
    if(width<=24 && text==L"Menu")badge.text=L"M";
    if(width<=24 && text.size()==2)badge.pixels=9;
    if(text==L"Options")badge.text=L"Opt";
    if(text==L"Create")badge.text=L"Cr";
    if(text==L"Delete")badge.text=L"Del";
    if(text==L"Insert")badge.text=L"Ins";
    badge.prompt=prompt.icon;
    // Text-only device names can also occupy a narrow alternative slot.
    badge.menu_fit=true;
    badge.region=RecvxUiRegion::Title;
    lines.push_back(std::move(badge));
}
