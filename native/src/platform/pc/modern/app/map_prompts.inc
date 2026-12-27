// MRY index = 5 + map*6 + floor. Revisited areas have different floor
// origins. Only replace a known page when its own name sprite is requested.
static bool map_heading(unsigned entry,std::vector<RecvxUiLine> &lines)
{
    static constexpr const wchar_t *names[][recvx_ui_columns]={
        {L"Prison",L"监狱",L"刑務所",L"監獄",L"Prison",L"Gefängnis",L"Prisión",L"Тюрьма",L"교도소",L"Prigione",L"Prisão",L"Więzienie",L"Hapishane",L"В’язниця",L"Prisión",L"Prisão",L"Věznice",L"السجن"},
        {L"Palace",L"公馆",L"公邸",L"公館",L"Palais",L"Palast",L"Palacio",L"Дворец",L"공저",L"Palazzo",L"Palácio",L"Pałac",L"Saray",L"Палац",L"Palacio",L"Palácio",L"Palác",L"القصر"},
        {L"Private residence",L"私人宅邸",L"私邸",L"私人宅邸",L"Résidence privée",L"Privatresidenz",L"Residencia privada",L"Особняк",L"사저",L"Residenza privata",L"Residência privada",L"Rezydencja",L"Özel konut",L"Маєток",L"Residencia privada",L"Residência privada",L"Soukromé sídlo",L"المسكن الخاص"},
        {L"Military training\nfacility",L"军事训练所",L"軍事訓練所",L"軍事訓練所",L"Centre militaire",L"Militärgelände",L"Centro militar",L"Военный полигон",L"군사 훈련소",L"Centro militare",L"Centro militar",L"Ośrodek wojskowy",L"Askerî eğitim alanı",L"Військовий полігон",L"Centro militar",L"Centro militar",L"Vojenské cvičiště",L"مركز التدريب\nالعسكري"},
        {L"Airport",L"机场",L"空港",L"機場",L"Aéroport",L"Flughafen",L"Aeropuerto",L"Аэропорт",L"공항",L"Aeroporto",L"Aeroporto",L"Lotnisko",L"Havalimanı",L"Аеропорт",L"Aeropuerto",L"Aeroporto",L"Letiště",L"المطار"},
        {L"Transport plane",L"运输机",L"輸送機",L"運輸機",L"Avion de transport",L"Transportflugzeug",L"Avión de transporte",L"Транспортный\nсамолёт",L"수송기",L"Aereo da trasporto",L"Avião de transporte",L"Transportowiec",L"Nakliye uçağı",L"Транспортний\nлітак",L"Avión de transporte",L"Avião de transporte",L"Transportní letoun",L"طائرة النقل"},
        {L"Antarctic transport\nterminal",L"南极运输基地",L"南極輸送基地",L"南極運輸基地",L"Terminal\nantarctique",L"Antarktis-Terminal",L"Terminal antártica",L"Антарктическая\nбаза",L"남극 수송 기지",L"Terminal antartico",L"Terminal antártico",L"Baza antarktyczna",L"Antarktika terminali",L"Антарктична база",L"Terminal antártica",L"Terminal antártico",L"Antarktická\nzákladna",L"محطة النقل\nالقطبية"},
        {L"Iron bridge",L"铁桥",L"鉄橋",L"鐵橋",L"Pont de fer",L"Eisenbrücke",L"Puente de hierro",L"Железный мост",L"철교",L"Ponte di ferro",L"Ponte de ferro",L"Żelazny most",L"Demir köprü",L"Залізний міст",L"Puente de hierro",L"Ponte de ferro",L"Železný most",L"الجسر الحديدي"},
        {L"Passage",L"通道",L"通路",L"通道",L"Passage",L"Durchgang",L"Pasaje",L"Проход",L"통로",L"Passaggio",L"Passagem",L"Przejście",L"Geçit",L"Прохід",L"Pasaje",L"Passagem",L"Chodba",L"الممر"},
        {L"Bridge",L"桥梁",L"橋",L"橋樑",L"Pont",L"Brücke",L"Puente",L"Мост",L"다리",L"Ponte",L"Ponte",L"Most",L"Köprü",L"Міст",L"Puente",L"Ponte",L"Most",L"الجسر"},
    };
    struct Page {unsigned entry,area;const wchar_t *floor;};
    static constexpr Page pages[]={
        {5,0,L"B1F"},{6,0,L"1F"},
        {11,1,L"B1F"},{12,1,L"1F"},{13,1,L"2F"},
        {17,2,L"1F"},{18,2,L"2F"},{19,2,L"3F"},{20,2,L"4F"},
        {23,3,L"B1F"},{24,3,L"1F"},{25,3,L"2F"},
        {29,4,L"1F"},{30,4,L"2F"},{35,5,L""},
        {41,6,L"B2F"},{42,6,L"B1F"},{43,6,L"1F"},
        {47,3,L"B3F"},{48,3,L"B2F"},{49,3,L"B1F"},{50,3,L"1F"},{51,3,L"2F"},
        {53,4,L"1F"},{54,4,L"2F"},
        {59,6,L"B6F"},{60,6,L"B5F"},{61,6,L"B4F"},{62,6,L"B3F"},{63,6,L"B2F"},{64,6,L"B1F"},
        {65,7,L""},{66,8,L""},{67,9,L""}
    };
    for(const auto &page:pages) {
        if(page.entry!=entry)continue;
        const std::wstring name=names[page.area][unsigned(recvx_ui_language())-1u];
        const auto split=name.find(L'\n');
        const bool wrap=split!=std::wstring::npos;
        const int y=wrap?23:37;
        const auto area=[&](const std::wstring &text,int top) {
            lines.push_back({text,20,top,184,27,17,0xffeff4eeu,false,false,500});
            lines.back().region=RecvxUiRegion::Message;
            lines.back().check_coverage=true;
        };
        area(name.substr(0,split),y);
        if(wrap)area(name.substr(split+1),y+21);
        if(*page.floor) {
            lines.push_back({page.floor,20,y+(wrap?48:27),95,26,17,0xffffda93u,false,false,500});
            lines.back().region=RecvxUiRegion::Message;
            lines.back().check_coverage=true;
        }
        return true;
    }
    return false;
}

static void map_prompts(const RecvxMapFrame &frame,std::vector<RecvxUiLine> &lines)
{
    using recvx::art::map_label;
    using recvx::art::MapLabel;
    constexpr uint32_t ink=0xfff4f5eau,gold=0xffffd894u;
    const auto text=[&](const wchar_t *value,int x,int y,int width,unsigned pixels,bool center,uint32_t color) {
        lines.push_back({value,x,y-2,width,26,pixels,color,center,false,500});
        lines.back().region=RecvxUiRegion::Message;
        lines.back().check_coverage=color!=gold;
        if(color==gold)lines.back().face=recvx_ui_sans_face(RecvxUiLanguage::English);
    };
    recvx_ui_badge(lines,recvx_ui_prompt(recvx_game_pad_action_mask(8u)),457,428,34,26);
    text(map_label(MapLabel::Change),477,430,124,15,false,ink);
    if(frame.zoom_controls) {
        recvx_ui_badge(lines,recvx_ui_prompt(recvx_ui_map_out),226,66,36,29);
        text(L"−",245,69,24,17,true,gold);
        text(map_label(MapLabel::Zoom),273,69,94,15,true,ink);
        text(L"+",371,69,24,17,true,gold);
        recvx_ui_badge(lines,recvx_ui_prompt(recvx_ui_map_in),414,66,36,29);
    }
    if(frame.gauge_scale>0) {
        constexpr MapLabel legend[]={MapLabel::Item,MapLabel::Save,MapLabel::Storage};
        for(int row=0;row<3;++row)
            text(map_label(legend[row]),476,358+16*row,128,14,false,ink);
        const float scale=frame.gauge_scale;
        const float top=416.0f-100.0f*scale;
        if(top>=94.0f)text(L"10 m",63,int(top),46,12,false,ink);
        text(L"0 m",16,414,36,12,true,ink);
        const float right=57.0f+117.4f*scale;
        if(right<=615.0f)text(L"10 m",int(right)-23,right>424.0f?413:389,46,12,true,ink);
    }
}
