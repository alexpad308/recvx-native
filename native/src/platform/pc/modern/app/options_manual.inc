// The manual does not commit the settings draft. The original ADV task
// still owns input sampling, system sounds and the save/return decision.
    static constexpr int guide_top=128,guide_step=28,guide_visible=8;
    static_assert(chapters>=size_t(guide_visible));
    int guide_first_=0;
    static constexpr int body_top=108,line_pitch=20,visible_lines=13;
    static constexpr int track_height=visible_lines*line_pitch;
    static constexpr unsigned plate_slot=recvx::QuadRenderer::manual_plate_slot;
    bool reading_=false,plate_missing_=false;
    size_t chapter_=0,plate_chapter_=chapters;
    int guide_hover_=-1,guide_scroll_=0,guide_rows_=0;
    std::vector<RecvxUiLine> guide_lines_;
    size_t measured_chapter_=chapters;
    float measured_density_=0;
    uint64_t measured_revision_=0;
    RecvxUiLanguage measured_language_=RecvxUiLanguage::Automatic;

    static std::wstring guide_number(size_t value) {
        return (value<10?L"0":L"")+std::to_wstring(value);
    }
    void frame_contents() {
        guide_first_=std::clamp(guide_first_,guide_hover_-guide_visible+1,guide_hover_);
    }
    void scroll_contents(int first) {
        if(guide_hover_>=0)guide_hover_+=first-guide_first_;
        guide_first_=first;
    }
    int scroll_end() const {return (std::max)(0,guide_rows_-visible_lines);}
    void open_chapter(size_t index) {
        chapter_=index;
        guide_hover_=-1;
        reading_=true;
        guide_scroll_=guide_rows_=0;
        measured_chapter_=chapters;
    }
    int read_input(int action) {
        int delta=0;
        if(action==RECVX_OPTIONS_IDLE) {
            if(click_==2)action=RECVX_OPTIONS_CANCEL;
            else if(wheel_)delta=-3*std::clamp(wheel_,-visible_lines,visible_lines);
            else if(click_==1 && pointer_x_>=24 && pointer_x_<616) {
                if(pointer_y_>=416 && pointer_y_<465) {
                    if(pointer_x_>=450)action=RECVX_OPTIONS_CANCEL;
                    else if(pointer_x_>=218)delta=pointer_x_<269?-1:1;
                    else action=pointer_x_<79?RECVX_OPTIONS_PREV:RECVX_OPTIONS_NEXT;
                } else if(pointer_y_>=16 && pointer_y_<408)
                    action=pointer_x_<320?RECVX_OPTIONS_PREV:RECVX_OPTIONS_NEXT;
            }
        }
        if(action==RECVX_OPTIONS_CANCEL) {
            reading_=false;
            guide_hover_=int(chapter_);
            frame_contents();
            return RECVX_OPTIONS_BACK;
        }
        if(action==RECVX_OPTIONS_UP || action==RECVX_OPTIONS_DOWN)
            delta=action==RECVX_OPTIONS_UP?-1:1;
        if(delta) {
            guide_scroll_=std::clamp(guide_scroll_+delta,0,scroll_end());
            return RECVX_OPTIONS_STAY;
        }
        const bool forward=action==RECVX_OPTIONS_NEXT || action==RECVX_OPTIONS_RIGHT || action==RECVX_OPTIONS_CONFIRM;
        if(!forward && action!=RECVX_OPTIONS_PREV && action!=RECVX_OPTIONS_LEFT)return RECVX_OPTIONS_STAY;
        open_chapter(cycle(chapter_,chapters,forward));
        return RECVX_OPTIONS_PAGE;
    }

    // Keep the illustration resident while the text changes. A missing
    // optional plate leaves the contrasting paper and header underneath.
    bool release_plate(recvx::QuadRenderer &renderer) {
        if(plate_chapter_!=chapters && renderer.texture_available(plate_slot) &&
           !renderer.release_texture(plate_slot))return false;
        plate_chapter_=chapters;
        return true;
    }
    bool draw_plate(unsigned white) {
        if(plate_chapter_!=chapter_ || (!plate_missing_ && !renderer_.texture_available(plate_slot))) {
            if(!release_plate(renderer_))return false;
            recvx::art::Image image;
            plate_missing_=!recvx::art::manual_plate(guide_art[chapter_],image);
            if(!plate_missing_ && !renderer_.texture_slot(plate_slot,image.width,image.height,
                image.bytes.data(),image.bytes.size()))return false;
            plate_chapter_=chapter_;
        }
        if(plate_missing_)return true;
        const recvx::Quad page={24,16,616,408,0,0,1,1,{1,1,1,1}};
        return renderer_.select_texture(plate_slot) && renderer_.draw(page,true,true) &&
               renderer_.select_texture(white);
    }

    // Paragraphs are measured once in logical coordinates. Only complete
    // visible lines are submitted to the shared 640 x 480 text surface.
    bool measure_guide(float density) {
        const auto language=recvx_ui_language();
        const auto revision=recvx_ui_font_revision();
        if(measured_chapter_==chapter_ && measured_density_==density &&
           measured_revision_==revision && measured_language_==language)return true;
        measured_chapter_=chapters;
        guide_lines_.clear();
        guide_rows_=0;
        const auto paragraph=[&](std::wstring text,bool heading) {
            const unsigned pixels=heading?15u:14u;
            // Reserve the leading edge of the first row only, including RTL.
            const bool favorite=!heading && text.compare(0,2,L"★ ")==0;
            constexpr int marker=20;
            if(favorite)text.erase(0,2);
            RecvxUiLine line{std::move(text),62,guide_rows_*line_pitch,355,4096,pixels,
                heading?0xff842f2bu:0xff20282cu};
            recvx_ui_menu_style(line,heading?RecvxMenuRole::Label:RecvxMenuRole::Body);
            line.decorated=false;
            if(!heading)recvx_ui_prose_face(line);
            recvx_ui_plate_face(line);
            const auto before=guide_lines_.size();
            if(!recvx_ui_paragraph(line,line.text.size(),density,guide_lines_,0,unsigned(line_pitch)-pixels,
                                   favorite?unsigned(marker):0u))
                return false;
            guide_rows_+=int(guide_lines_.size()-before);
            if(favorite) {
                const int x=language==RecvxUiLanguage::Arabic?line.x+line.width-marker:line.x;
                favorite_icon(guide_lines_,true,x,line.y,marker,int(pixels)+10,pixels,line.color);
            }
            return true;
        };
        const size_t first=guide_offsets[chapter_]+1;
        for(size_t i=first;i<guide_offsets[chapter_+1];i+=2) {
            // Count the blank row in the scroll range, only between sections.
            if(i!=first)++guide_rows_;
            if(!paragraph(manual_text(i),true) || !paragraph(manual_text(i+1),false))return false;
        }
        guide_scroll_=(std::min)(guide_scroll_,scroll_end());
        measured_chapter_=chapter_;measured_density_=density;
        measured_revision_=revision;measured_language_=language;
        return true;
    }
    template<class Box,class Text>
    bool draw_manual(unsigned white,Box &box,Text &label,std::vector<RecvxUiLine> &lines) {
        if(!box(0,0,640,480,0xf0091015u) || !box(24,16,592,392,0xffe8e5dbu) ||
           !box(54,37,531,26,0xff30393bu) || !draw_plate(white))return false;
        if(!measure_guide(renderer_.ui_pixel_density()))return false;
        if(!list_bar(List::Manual).draw(box,0xff873831u,0xffb9b5aau))return false;
        label(manual_text(0),63,37,352,26,15,0xfff9f6eau,false,true);
        label(manual_text(guide_offsets[chapter_]),62,68,365,34,22,0xff282d30u,false,true);
        for(const auto &line:guide_lines_) {
            const int row=line.y/line_pitch-guide_scroll_;
            if(row<0 || row>=visible_lines)continue;
            lines.push_back(line);
            lines.back().y=body_top+row*line_pitch;
        }
        label(guide_number(chapter_+1)+L"  /  "+guide_number(chapters),
              255,373,130,23,14,0xff30393bu,true,true);
        recvx_ui_badge(lines,recvx_ui_prompt(0x8000u),58,425,38,27);
        recvx_ui_badge(lines,recvx_ui_prompt(0x2000u),99,425,38,27);
        label(manual_text(1),120,425,96,27,15,0xffeee9ddu);
        recvx_ui_badge(lines,recvx_ui_prompt(0x1000u),248,425,38,27);
        recvx_ui_badge(lines,recvx_ui_prompt(0x4000u),289,425,38,27);
        label(manual_text(3),310,425,138,27,15,0xffeee9ddu);
        recvx_ui_badge(lines,recvx_ui_prompt(back_mask_),479,425,38,27);
        label(manual_text(2),500,425,110,27,15,0xff87e1d4u);
        return recvx_ui_text_draw(renderer_,slot,text_,lines);
    }
