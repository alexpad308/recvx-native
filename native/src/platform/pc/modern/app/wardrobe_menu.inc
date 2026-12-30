// The game loop pauses between scans. Only the swap-chain overlay changes
// while the player chooses a costume, preserving the last composed room.
static RecvxExitDecision host_wardrobe_prompt(HWND window,WindowState &state,
    recvx::QuadRenderer &renderer,unsigned target)
{
    // RecvxUiLanguage order. Widths include the cursor, slash and ink margins.
    struct Labels {
        const wchar_t *title,*question,*original,*jacket,*cancel,*separator;
        int name_width,original_width,jacket_width;
    };
    static constexpr Labels translations[]={
        {L"Change clothes?",L"Should Claire and Steve put on their Antarctic jackets?",L"Original",L"Jacket",L"Cancel",L":",88,82,68},
        {L"是否更换服装？",L"是否让克莱尔和史蒂夫换上南极专用外套？",L"原装",L"外套",L"取消",L"：",106,50,50},
        {L"着替えますか？",L"クレアとスティーブは南極用の防寒着に着替えますか？",L"元の服",L"防寒着",L"キャンセル",L"：",138,70,70},
        {L"是否更換服裝？",L"是否讓克蕾兒和史提夫換上南極專用外套？",L"原裝",L"外套",L"取消",L"：",106,50,50},
        {L"Changer de tenue ?",L"Claire et Steve doivent-ils enfiler leurs vestes pour l’Antarctique ?",L"D’origine",L"Veste",L"Annuler",L" :",114,90,60},
        {L"Kleidung wechseln?",L"Sollen Claire und Steve ihre Antarktisjacken anziehen?",L"Original",L"Jacke",L"Abbrechen",L":",88,82,64},
        {L"¿Cambiar de ropa?",L"¿Quieres que Claire y Steve se pongan los abrigos para la Antártida?",L"Original",L"Chaqueta",L"Cancelar",L":",92,82,92},
        {L"Сменить одежду?",L"Клэр и Стиву надеть куртки для Антарктиды?",L"Обычная",L"Куртка",L"Отмена",L":",84,96,78},
        {L"옷을 갈아입을까요?",L"클레어와 스티브가 남극용 방한복을 입을까요?",L"원래 옷",L"외투",L"취소",L":",94,74,54},
        {L"Cambiare abito?",L"Far indossare a Claire e Steve le giacche per l’Antartide?",L"Originale",L"Giacca",L"Annulla",L":",114,90,70},
        {L"Trocar de roupa?",L"Claire e Steve devem vestir os casacos para a Antártida?",L"Original",L"Casaco",L"Cancelar",L":",92,82,72},
        {L"Zmienić strój?",L"Czy Claire i Steve mają założyć kurtki na Antarktydę?",L"Oryginalny",L"Kurtka",L"Anuluj",L":",88,106,74},
        {L"Kıyafet değiştirilsin mi?",L"Claire ve Steve Antarktika montlarını giysin mi?",L"Orijinal",L"Mont",L"İptal",L":",100,86,68},
        {L"Змінити одяг?",L"Клер і Стіву надягти куртки для Антарктиди?",L"Звичний",L"Куртка",L"Скасувати",L":",84,94,78},
        {L"¿Cambiar de ropa?",L"¿Quieres que Claire y Steve se pongan los abrigos para la Antártida?",L"Original",L"Chaqueta",L"Cancelar",L":",92,82,92},
        {L"Mudar de roupa?",L"Queres que a Claire e o Steve vistam os casacos para a Antártida?",L"Original",L"Casaco",L"Cancelar",L":",92,82,72},
        {L"Změnit oblečení?",L"Mají si Claire a Steve obléct bundy do Antarktidy?",L"Původní",L"Bunda",L"Zrušit",L":",88,82,68},
        {L"هل تريد تغيير الملابس؟",L"هل تريد أن ترتدي كلير وستيف معطفيهما المخصصين للقطب الجنوبي؟",L"الزي الأصلي",L"المعطف",L"إلغاء",L":",88,104,82},
    };
    static_assert(std::size(translations)==recvx_ui_columns);
    const auto language=recvx_ui_language(); // Resolves Automatic before indexing.
    const auto &text=translations[unsigned(language)-1u];
    const unsigned old=recvx_monitor_outfits();
    const bool locker=target==wardrobe::Locker;
    const unsigned mask=wardrobe::available(target);
    if(!mask)return RecvxExitDecision::Cancel;
    const bool flight=target==wardrobe::Midpoint;
    const bool midpoint=flight && mask==5u;
    unsigned profiles[wardrobe::none]{},cancel_row=0;
    for(unsigned i=0;i<wardrobe::none;++i)if(mask&(1u<<i))profiles[cancel_row++]=i;
    const unsigned rows=cancel_row+1u;
    // Room prompts change one profile. Only the flight prompt can change both.
    const auto offer_jacket=[&](unsigned row) {
        return !midpoint && row<cancel_row && !(old&(1u<<profiles[row]));
    };
    constexpr unsigned slot=recvx::QuadRenderer::exit_prompt_texture_slot;
    constexpr int step=36;
    const bool rtl=language==RecvxUiLanguage::Arabic;
    const int name_end=text.name_width;
    const int split=name_end+text.original_width;
    constexpr int answer_width=136,answer_y=108;
    const int menu_width=midpoint?560:split+text.jacket_width;
    const int answers_left=menu_width/2-answer_width;
    // Logical x increases in reading order. Keep Uniscribe runs intact.
    const auto physical_x=[&](int x,int span) {return rtl?menu_width-x-span:x;};
    const int menu_height=midpoint?answer_y+step:int(rows+1u)*step;
    bool published=false,ok=true,quit=false;
    unsigned selected=0,shown=UINT32_MAX,previous=0,next=old;
    bool jacket=offer_jacket(selected);
    float density=0;
    const auto mask_for=[](unsigned action,unsigned fallback) {
        const unsigned m=recvx_game_pad_action_mask(action);
        return m?m&(~m+1u):fallback;
    };
    const unsigned confirm=mask_for(11u,0x40u),cancel=mask_for(12u,0x20u);
    const float saved_blackout=state.state_blackout;
    if(flight)state.state_blackout=1.0f;
    recvx_input_release_triggers();
    recvx_title_vibration_stop();
    clear_console_input(state);
    while(ok) {
        if(!pump()) {quit=true;break;}
        if(state.console.open())break;
        if(state.suspended || GetForegroundWindow()!=window || !state.width || !state.height) {
            if(!flight)break;
            clear_console_input(state);
            MsgWaitForMultipleObjectsEx(0,nullptr,50,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
            continue;
        }

        // A host overlay lives in physical client pixels. Use its very same
        // bounds to hit-test button edges, including after a window resize.
        const float w=float(state.width),h=float(state.height);
        const float scale=(std::min)(w/640.0f,h/480.0f);
        if(scale<=0)break;
        const float side=std::clamp((w/scale-640.0f)*0.5f,0.0f,107.0f);
        // Anchor the text over the bedroom carpet or the office wall.
        const float anchor=58.0f+0.48f*side;
        const float margin=w*0.5f/scale-float(menu_width)-18.0f;
        const float left=std::round(w*0.5f+(flight?-float(menu_width)*0.5f:(std::min)(anchor,margin))*scale);
        const float top=std::round(h*0.5f+(midpoint?recvx_message_positions[0][3]-240.0f-answer_y:
            flight?-float(menu_height)*0.5f:locker?-121.0f:22.0f)*scale);
        const float right=left+float(menu_width)*scale,bottom=top+float(menu_height)*scale;
        const auto pointer=state.menu_mouse.take(true);
        // Reserve pointer buttons and wheel for direct selection. Remapped
        // keyboard and gamepad menu actions still use the common sampler.
        state.controls.wheel=0;
        if(pointer.click)state.wheel_remainder=0;
        state.wheel_remainder+=pointer.wheel;
        const int wheel=state.wheel_remainder/WHEEL_DELTA;
        state.wheel_remainder%=WHEEL_DELTA;
        uint8_t packet[32]{};int connected=0;bool keys[256]{};
        for(unsigned i=0;i<256;++i)keys[i]=state.key_pressed[i] || state.key_down[i];
        keys[VK_LBUTTON]=keys[VK_RBUTTON]=false;
        if(!sample_window_input(state,true,keys,packet,connected)) {ok=false;break;}
        memset(state.key_pressed,0,sizeof(state.key_pressed));
        unsigned now=(unsigned(uint8_t(~packet[2]))<<8)|uint8_t(~packet[3]);
        if(packet[7]<64u)now|=0x1000u;
        if(packet[7]>192u)now|=0x4000u;
        if(packet[6]<64u)now|=0x8000u;
        if(packet[6]>192u)now|=0x2000u;
        const unsigned pressed=now&~previous;
        previous=now;
        if((pressed&cancel) || pointer.click==2)break;
        const float px=float(pointer.x)+0.5f,py=float(pointer.y)+0.5f;
        if(midpoint) {
            const float x=(rtl?right-px:px-left)/scale-float(answers_left);
            const bool over=pointer.moved && py>=top+float(answer_y)*scale && py<bottom &&
                x>=0 && x<float(answer_width*2);
            if(over)selected=x<float(answer_width)?0u:1u;
            const bool clicked=pointer.click==1 && over;
            if(!clicked) {
                if(pressed&0xa000u)selected=(pressed&(rtl?0x8000u:0x2000u))?1u:0u;
                else if((pressed&0x5000u) || wheel)selected^=1u;
            }
            if(published && (clicked || (pressed&confirm))) {
                // Explicit No removes both jackets. Cancel leaves the saved choice intact.
                next=selected==0u?(old|mask):(old&~mask);
                break;
            }
        } else {
            const float first_row=top+float(step)*scale;
            const bool over=pointer.moved && px>=left && px<right && py>=first_row && py<bottom;
            const unsigned row=over?unsigned((py-first_row)/(scale*float(step))):rows;
            const bool clicked=pointer.click==1 && row<rows;
            if(row<rows) {
                if(selected!=row)jacket=offer_jacket(row);
                selected=row;
                const float x=(rtl?right-px:px-left)/scale;
                if(selected!=cancel_row && x>=float(name_end))jacket=x>=float(split);
            }
            if(!clicked) {
                if((pressed&0x5000u) || wheel) {
                    selected=(selected+(((pressed&0x1000u) || wheel>0)?rows-1u:1u))%rows;
                    jacket=offer_jacket(selected);
                } else if(selected!=cancel_row && (pressed&0xa000u)) {
                    jacket=(pressed&(rtl?0x8000u:0x2000u))!=0;
                }
            }
            if(published && (clicked || (pressed&confirm))) {
                if(selected!=cancel_row) {
                    const unsigned bits=1u<<profiles[selected];
                    next=jacket?(old|bits):(old&~bits);
                }
                break;
            }
        }
        const unsigned key=selected*2u+unsigned(jacket);
        const float requested=(std::max)(1.0f,scale);
        if(key!=shown || density!=requested) {
            constexpr uint32_t gold=0xffffdc92u,ink=0xfff6f1e8u,muted=0xffb6b2acu;
            std::vector<RecvxUiLine> lines;
            if(midpoint) {
                // Keep the question and answer hit boxes at their original message anchors.
                RecvxUiLine question{text.question,28,step,menu_width-56,answer_y-step,24u,0xffffffffu};
                question.region=RecvxUiRegion::Message;
                if(!recvx_ui_paragraph(question,question.text.size(),requested,lines,
                    2u,12u,0u,true,RecvxUiParagraphFlow::Caption)) {
                    ok=false;break;
                }
                for(auto &line:lines)line.height=step;
                for(unsigned i=0;i<2u;++i) {
                    const int x=answers_left+int(i)*answer_width;
                    const auto id=i?RecvxUiText::No:RecvxUiText::Yes;
                    lines.push_back({recvx_ui_text(id),physical_x(x,answer_width),answer_y,
                        answer_width,step,24u,0xffffffffu,true});
                    lines.back().region=RecvxUiRegion::Message;
                    if(i==selected) {
                        lines.push_back({rtl?L"<":L">",physical_x(x,32),answer_y,32,step,20u,
                            0xff20e0ffu,true});
                        lines.back().region=RecvxUiRegion::Message;
                    }
                }
            } else {
                const auto label=[&](const wchar_t *str,int x,int y,int width,uint32_t color,bool name=false) {
                    lines.push_back({str,physical_x(x,width),y,width,step,18u,color,!name});
                    auto &line=lines.back();
                    line.right_aligned=name && !rtl;
                    line.source_anchor=name && rtl; // Align the name against the option columns.
                    recvx_ui_menu_style(line,RecvxMenuRole::Button);
                    line.region=RecvxUiRegion::ExitPrompt;
                };
                // A single automatic jacket also uses this list at the midpoint.
                if(!flight) {
                    lines.push_back({text.title,0,0,menu_width,step,20u,ink,true});
                    recvx_ui_menu_style(lines.back(),RecvxMenuRole::Title);
                }
                for(unsigned i=0;i<rows;++i) {
                    const bool focus=i==selected;
                    const int y=int(i+1u)*step;
                    if(focus)label(rtl?L"<":L">",0,y,22,gold);
                    if(i==cancel_row) {
                        label(text.cancel,22,y,menu_width-44,focus?gold:ink);
                        continue;
                    }
                    const unsigned profile=profiles[i];
                    const bool worn=(old&(1u<<profile))!=0;
                    const std::wstring name=std::wstring(recvx_ui_player(profile))+text.separator;
                    label(name.c_str(),22,y,name_end-22,focus?gold:ink,true);
                    label(text.original,name_end,y,text.original_width-8,
                        focus?(!jacket?gold:muted):(!worn?ink:muted));
                    label(L"/",split-8,y,16,muted);
                    label(text.jacket,split+8,y,text.jacket_width-8,
                        focus?(jacket?gold:muted):(worn?ink:muted));
                }
            }
            RecvxUiBitmap bitmap;
            ok=recvx_ui_raster(unsigned(menu_width),unsigned(menu_height),lines,bitmap,requested) &&
               renderer.texture_slot(slot,bitmap.width,bitmap.height,bitmap.rgba.data(),bitmap.rgba.size());
            if(!ok)break;
            shown=key;density=requested;published=true;
        }
        state.wardrobe_prompt={left,top,right,bottom,0,0,1,1,{1,1,1,1}};
        bool occluded=false;
        ok=renderer.present(occluded) && !renderer.debug_errors();
        if(ok)MsgWaitForMultipleObjectsEx(0,nullptr,16,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
    }
    state.wardrobe_prompt={};
    if(flight)state.state_blackout=saved_blackout;
    const bool released=recvx_exit_prompt_release(renderer,published);
    clear_console_input(state);
    if(!ok || !released)recvx_title_required("wardrobe prompt presentation");
    if(quit)return RecvxExitDecision::Quit;
    recvx_monitor_set_outfits(next);
    fprintf(stderr,"Native wardrobe: point=%u before=%u after=%u generation=%llu\n",
        target,old,next,static_cast<unsigned long long>(recvx_monitor_room_generation()));
    return RecvxExitDecision::Cancel;
}
