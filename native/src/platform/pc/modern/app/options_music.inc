    MusicGallery &gallery_;
    static constexpr int music_top=260,music_step=26,music_left=246,music_width=309;
    static constexpr int music_tools[]={197,297,391,503,605};
    bool music_tools_=false,music_drag_=false;
    size_t music_tool_=0,music_track_=MusicGallery::none;
    int music_seek_=0,music_transport_=-1;
    enum class MusicText { All, Favorites, Add, Remove, RepeatAll, RepeatOne, RepeatFavorites,
                           Background, Empty, SaveError, BackgroundHelp };
    static const wchar_t *music_text(MusicText key) {
        static constexpr const wchar_t *copy[][recvx_ui_columns]={
            {L"All tracks",L"全部曲目",L"全曲",L"全部曲目",L"Tous les titres",L"Alle Titel",L"Todas",L"Все треки",L"전체 곡",L"Tutti i brani",L"Todas",L"Wszystkie",L"Tüm parçalar",L"Усі треки",L"Todas",L"Todas",L"Všechny",L"كل المقاطع"},
            {L"Favorites",L"收藏列表",L"お気に入り",L"收藏清單",L"Favoris",L"Favoriten",L"Favoritas",L"Избранное",L"즐겨찾기",L"Preferiti",L"Favoritas",L"Ulubione",L"Favoriler",L"Обране",L"Favoritas",L"Favoritas",L"Oblíbené",L"المفضلة"},
            {L"Add favorite",L"收藏此曲",L"追加する",L"收藏此曲",L"Ajouter",L"Merken",L"Añadir",L"В избранное",L"즐겨찾기 추가",L"Aggiungi",L"Adicionar",L"Dodaj",L"Favoriye ekle",L"Додати",L"Agregar",L"Adicionar",L"Přidat",L"إضافة"},
            {L"Remove",L"取消收藏",L"解除する",L"取消收藏",L"Retirer",L"Entfernen",L"Quitar",L"Убрать",L"즐겨찾기 해제",L"Rimuovi",L"Remover",L"Usuń",L"Kaldır",L"Вилучити",L"Quitar",L"Remover",L"Odebrat",L"إزالة"},
            {L"Repeat all",L"全部循环",L"全曲リピート",L"全部循環",L"Répéter tout",L"Alle wiederholen",L"Repetir todo",L"Повтор всех",L"전체 반복",L"Ripeti tutti",L"Repetir tudo",L"Powtórz listę",L"Tümünü tekrarla",L"Повтор усіх",L"Repetir todo",L"Repetir tudo",L"Opakovat vše",L"تكرار الكل"},
            {L"Repeat one",L"单曲循环",L"一曲リピート",L"單曲循環",L"Répéter un titre",L"Titel wiederholen",L"Repetir una",L"Повтор трека",L"한 곡 반복",L"Ripeti brano",L"Repetir uma",L"Powtórz utwór",L"Birini tekrarla",L"Повтор треку",L"Repetir una",L"Repetir uma",L"Opakovat jednu",L"تكرار المقطع"},
            {L"Loop favorites",L"收藏循环",L"お気に入り反復",L"收藏循環",L"Boucle favoris",L"Favoritenschleife",L"Repetir favoritas",L"Повтор избран.",L"즐겨찾기 반복",L"Ripeti preferiti",L"Repetir favoritas",L"Pętla ulubionych",L"Favori döngüsü",L"Цикл обраного",L"Repetir favoritas",L"Repetir favoritas",L"Opak. oblíbené",L"تكرار المفضلة"},
            {L"Background",L"后台播放",L"継続再生",L"背景播放",L"Arrière-plan",L"Hintergrund",L"En el juego",L"В фоне",L"백그라운드",L"In gioco",L"Em jogo",L"W tle",L"Arka plan",L"У фоні",L"En el juego",L"Em jogo",L"Na pozadí",L"الخلفية"},
            {L"No favorites yet. Select a star in All tracks.",L"暂无收藏，请在全部曲目中点亮星标。",L"全曲リストで曲を選んで追加してください。",L"尚無收藏，請在全部曲目中點選星號。",L"Aucun favori. Sélectionnez une étoile dans la liste.",L"Noch leer. Markiere einen Titel mit einem Stern.",L"Marca una canción con una estrella en la lista completa.",L"Здесь пусто. Отметьте звёздочкой трек в общем списке.",L"전체 곡 목록에서 별을 눌러 추가하세요.",L"Seleziona una stella nella lista dei brani.",L"Marque uma estrela na lista de músicas.",L"Wybierz gwiazdkę na liście wszystkich utworów.",L"Tüm parçalar listesinde bir yıldız seç.",L"Позначте трек зірочкою в загальному списку.",L"Marca una canción con una estrella en la lista completa.",L"Seleciona uma estrela na lista de músicas.",L"V seznamu skladeb vyber hvězdičku.",L"اختر نجمة من قائمة كل المقاطع لإضافتها هنا."},
            {L"Could not save favorites. Changes last until exit.",L"无法保存收藏，本次更改仅在退出游戏前有效。",L"保存できません。変更はゲーム終了まで有効です。",L"無法儲存收藏，本次變更僅在結束遊戲前有效。",L"Favoris non enregistrés. Modifications valables pour cette session.",L"Speichern fehlgeschlagen. Änderungen gelten bis zum Beenden.",L"No se pudo guardar. Cambios válidos hasta salir.",L"Не удалось сохранить. Изменения действуют до выхода.",L"저장하지 못했습니다. 게임을 종료하면 변경 사항이 사라집니다.",L"Salvataggio non riuscito. Modifiche valide fino alla chiusura.",L"Falha ao salvar. Mudanças válidas até sair.",L"Nie zapisano. Zmiany obowiązują do wyjścia.",L"Kaydedilemedi. Değişiklikler çıkışa kadar geçerli.",L"Зміни не збережено. Вони діють до виходу.",L"No se pudo guardar. Cambios válidos hasta salir.",L"Erro ao guardar. Alterações válidas até sair.",L"Uložení se nezdařilo. Změny platí do ukončení hry.",L"تعذر الحفظ. تسري التغييرات حتى الخروج."},
            {L"Keep playing in game and mute only the game music.",L"离开设置后继续播放，仅关闭游戏配乐，保留语音和音效。",L"設定を閉じても再生を続け、ゲームの音楽だけを消音します。",L"離開設定後繼續播放，僅關閉遊戲配樂，保留語音和音效。",L"Continuer en jeu en coupant uniquement la musique du jeu.",L"Im Spiel weiterhören. Nur die Spielmusik wird stummgeschaltet.",L"Seguir escuchando en el juego y silenciar solo su música.",L"Продолжать воспроизведение в игре, отключив только музыку игры.",L"게임에서도 계속 재생하고 게임 배경 음악만 끕니다.",L"Continua in gioco disattivando solo la musica del gioco.",L"Continuar no jogo silenciando apenas a música do jogo.",L"Odtwarzaj dalej w grze i wycisz tylko jej muzykę.",L"Oyunda çalmaya devam et ve sadece oyun müziğini kapat.",L"Продовжити відтворення в грі, вимкнувши лише музику гри.",L"Seguir escuchando en el juego y silenciar solo su música.",L"Continuar no jogo silenciando apenas a música do jogo.",L"Pokračovat ve hře a ztlumit pouze herní hudbu.",L"متابعة التشغيل أثناء اللعب وكتم موسيقى اللعبة فقط."},
        };
        static_assert(std::size(copy)==size_t(MusicText::BackgroundHelp)+1);
        return copy[size_t(key)][unsigned(recvx_ui_language())-1];
    }
    size_t music_page() const {return manual_page()+1;}
    bool music_open() const {return page_==music_page() && focus_!=Focus::Prompt;}
    static const wchar_t *music_name() {
        return Label{L"Music gallery",L"音乐鉴赏",L"音樂鑑賞",L"音楽鑑賞"}.get();
    }
    static std::wstring music_time(unsigned seconds) {
        return std::to_wstring(seconds/60u)+L":"+(seconds%60u<10u?L"0":L"")+std::to_wstring(seconds%60u);
    }
    int music_tool_at() const {
        if(pointer_y_>=231 && pointer_y_<257)
            for(int i=0;i<4;++i)
                if(pointer_x_>=music_tools[i] && pointer_x_<music_tools[i+1])return i;
        return -1;
    }
    void music_action(size_t tool) {
        music_tool_=tool;
        music_tools_=true;
        if(!tool)gallery_.filter();
        else if(tool==1)gallery_.star();
        else if(tool==2)gallery_.cycle_repeat();
        else gallery_.toggle_background();
        if(!gallery_.count() && tool==1)music_tool_=0;
    }
    void music_transport(int button) {
        if(button==2)gallery_.toggle(false);
        else if(button==0 || button==4)gallery_.skip(button==4);
        else gallery_.seek(button==1?-10:10);
    }
    int music_input(int action) {
        auto &player=gallery_;
        player.init();
        const int x=pointer_x_,y=pointer_y_;
        if(action==RECVX_OPTIONS_IDLE) {
            focus_=Focus::Rows;
            music_tools_=false;
            music_transport_=-1;
            if(wheel_) {
                if(!player.count())return RECVX_OPTIONS_STAY;
                const int old_cursor=int(player.cursor);
                player.scroll(size_t((std::max)(0,int(player.first)-wheel_)));
                player.select(size_t(std::clamp(old_cursor-wheel_,0,int(player.count())-1)));
                return RECVX_OPTIONS_MOVE;
            }
            const int tool=music_tool_at();
            if(tool>=0)music_action(size_t(tool));
            else if(y>=music_top && y<390 && x<597) {
                const size_t row=player.first+size_t((y-music_top)/music_step);
                if(row>=player.count())return RECVX_OPTIONS_STAY;
                player.select(row);
                if(x<224)player.star();
                else player.toggle(true);
            } else if(y>=165 && y<190 && x>=music_left-3 && x<=music_left+music_width+3 &&
                      (player.playing!=MusicGallery::none || player.count()) && !GetCapture()) {
                player.prepare_seek();
                music_seek_=std::clamp(x-music_left,0,music_width);
                if(state_.key_down[VK_LBUTTON]) {
                    SetCapture(window_);
                    music_drag_=GetCapture()==window_;
                    music_track_=player.playing;
                }
                if(!music_drag_)player.scrub(unsigned(music_seek_),music_width);
            } else if(y>=191 && y<229 && x>=273 && x<528) {
                music_transport((x-273)/51);
            } else return RECVX_OPTIONS_STAY;
            return RECVX_OPTIONS_ACCEPT;
        }
        if(action==RECVX_OPTIONS_CANCEL) {
            music_tools_=false;
            music_transport_=-1;
            focus_=Focus::Pages;
            return RECVX_OPTIONS_BACK;
        }
        if(!player.count() && !music_tools_) {music_tools_=true;music_tool_=0;}
        if(action==RECVX_OPTIONS_CONFIRM) {
            if(music_transport_>=0)music_transport(music_transport_);
            else if(music_tools_)music_action(music_tool_);
            else player.toggle(true);
        } else if(action==RECVX_OPTIONS_PREV || action==RECVX_OPTIONS_NEXT)player.skip(action==RECVX_OPTIONS_NEXT);
        else if(action==RECVX_OPTIONS_LEFT || action==RECVX_OPTIONS_RIGHT) {
            if(music_transport_>=0)music_transport_=int(cycle(size_t(music_transport_),5,action==RECVX_OPTIONS_RIGHT));
            else if(music_tools_)music_tool_=cycle(music_tool_,4,action==RECVX_OPTIONS_RIGHT);
            else player.seek(action==RECVX_OPTIONS_LEFT?-10:10);
        } else if(action==RECVX_OPTIONS_UP || action==RECVX_OPTIONS_DOWN) {
            const bool down=action==RECVX_OPTIONS_DOWN;
            if(music_transport_>=0) {
                music_transport_=-1;
                if(!down && player.count())music_tools_=false;
            } else if(music_tools_) {
                if(!down || !player.count())music_transport_=2;
                else music_tools_=false;
            } else if(down?player.cursor+1==player.count():!player.cursor) {
                music_tools_=true;
                if(down)music_transport_=2;
            } else player.select(down?player.cursor+1:player.cursor-1);
        } else return RECVX_OPTIONS_STAY;
        return RECVX_OPTIONS_MOVE;
    }
    template<class Box,class Text>
    bool music_draw(Box &box,Text &label,std::vector<RecvxUiLine> &lines) {
        using recvx::menu::gold;
        using recvx::menu::teal;
        using recvx::menu::ink;
        using recvx::menu::muted;
        auto &player=gallery_;
        player.init();
        const bool live=player.playing!=MusicGallery::none;
        const size_t index=live?player.playing:player.selected();
        const bool empty=index==MusicGallery::none;
        const auto &song=MusicGallery::songs[empty?0:index];
        const bool preview=live && music_drag_ && music_track_==index;
        const unsigned now=preview?unsigned(uint64_t(music_seek_)*song.frames/music_width):player.position();
        const int fill=preview?music_seek_:int(uint64_t(now)*music_width/song.frames);
        if(!box(197,86,407,143,0xff16292eu) || !box(197,86,3,143,gold) ||
           !box(246,176,309,2,0xff415456u) || (fill>0 && !box(246,176,fill,2,gold)) ||
           !box(244+fill,174,5,6,gold))return false;
        if(!empty) {
            label(song.title,207,88,387,25,19,ink,true);
            const auto meta=song.origin()+L"   /   "+(song.source==3u?L"PCM":song.source==5u?L"BRSTM":L"ADX")+
                L"   /   "+std::to_wstring(song.rate()/1000u)+L" kHz   /   "+std::to_wstring(song.kbps())+L" kbps";
            label(meta,207,112,387,18,14,teal,true);
            const auto lyric=[&](int delta) {
                return live && (song.source==2u || song.source==3u)?
                    recvx_music_lyric(song.source==3u,song.entry,song.frames,now,delta):std::wstring{};
            };
            const auto verse=lyric(0);
            if(!verse.empty()) {
                label(L"♪",202,130,18,20,15,gold,true);
                lines.back().face=L"Tinos";
                label(verse,221,130,372,20,16,gold,true);
                lines.back().italic=true;
                const auto next=lyric(1);
                if(!next.empty()) {
                    label(next,221,149,372,16,13,muted,true);
                    lines.back().italic=true;
                }
            } else if(song.source!=5u) {
                label(L"OST    Takeshi Miura   /   Hijiri Anze   /   Sanae Kasahara",204,134,393,24,14,muted,true);
            } else label(L"The Darkside Chronicles",207,134,387,24,14,muted,true);
            label(music_time(now/song.rate()),202,165,42,24,14,ink,true);
            label(music_time(song.frames/song.rate()),557,165,43,24,14,ink,true);
        } else label(music_text(MusicText::Favorites),207,112,387,28,19,ink,true);
        const auto arrow=[&](int x,int sign,uint32_t color) {
            for(int i=0;i<6;++i)if(!box(x+sign*i,203+i,2,13-2*i,color))return false;
            return true;
        };
        for(int b=0;b<5;++b) {
            const int x=273+51*b;
            const bool hot=pointer_x_>=x && pointer_x_<x+51 && pointer_y_>=191 && pointer_y_<229;
            const bool focused=focus_==Focus::Rows && music_transport_==b;
            if(!box(x+3,193,45,32,hot || focused?0xff546967u:b==2?0xffba9b6cu:0xff243b40u) ||
               (focused && !box(x+3,223,45,2,gold)))return false;
            if(b==1 || b==3)label(b==1?L"-10":L"+10",x,193,51,32,15,ink,true);
            else if(b!=2) {
                const int sign=b==4?1:-1;
                if(!arrow(x+25-4*sign,sign,ink) || !box(x+25+5*sign,203,2,13,ink))return false;
            } else if(live && !player.paused) {
                if(!box(x+20,203,3,13,0xff122028u) || !box(x+27,203,3,13,0xff122028u))return false;
            } else if(!arrow(x+23,1,0xff122028u))return false;
        }
        const MusicText tools[]={
            player.filtered?MusicText::Favorites:MusicText::All,
            player.favorite(player.selected())?MusicText::Remove:MusicText::Add,
            player.repeat==MusicGallery::Repeat::One?MusicText::RepeatOne:
                player.repeat==MusicGallery::Repeat::Favorites?MusicText::RepeatFavorites:MusicText::RepeatAll,
            MusicText::Background
        };
        const int hover=music_tool_at();
        const bool toolbar=focus_==Focus::Rows && music_transport_<0 && (music_tools_ || !player.count());
        const size_t current_tool=music_tools_?music_tool_:0u;
        for(size_t b=0;b<std::size(tools);++b) {
            const int x=music_tools[b],width=music_tools[b+1]-x-3;
            const bool selected=toolbar && current_tool==b;
            const bool enabled=b!=1 || player.count();
            if(!box(x,231,width,25,selected || int(b)==hover?0xff345052u:0xff203538u) ||
               (selected && !box(x,254,width,2,gold)))return false;
            const bool active=(!b && player.filtered) || (b==3 && player.background);
            label(music_text(tools[b]),x+2,231,width-(b==3?24:4),24,14,
                !enabled?muted:selected?gold:active?teal:ink,true);
            if(!b && !box(x+2,233,2,21,player.filtered?gold:teal))return false;
            if(b==3 && (!box(x+width-21,239,17,8,player.background?teal:0xff45575cu) ||
                !box(x+width-(player.background?11:21),238,7,10,ink)))return false;
        }
        if(!list_bar(List::Music).draw(box,gold))return false;
        if(!player.count())label(music_text(MusicText::Empty),206,305,389,30,15,muted,true);
        for(size_t i=0;i<MusicGallery::rows && i+player.first<player.count();++i) {
            const size_t row=i+player.first;
            const size_t id=player.id_at(row);
            const auto &entry=MusicGallery::songs[id];
            const int y=music_top+int(i)*music_step;
            const bool selected=player.cursor==row;
            if(selected && !box(197,y,400,25,focus_==Focus::Rows && !music_tools_?0xff345052u:0xff233439u))
                return false;
            if(player.playing==id && !box(197,y+4,3,17,teal))return false;
            const bool marked=player.favorite(id);
            label(marked?L"★":L"☆",200,y,23,25,17,marked?gold:muted,true);
            lines.back().face=L"Source Han Sans CN";
            label(std::to_wstring(row+1),223,y,28,25,14,muted,true);
            label(entry.title,255,y,242,25,16,selected?gold:player.playing==id?teal:ink);
            label(entry.origin(),500,y,57,25,12,muted,true);
            label(music_time(entry.frames/entry.rate()),557,y,39,25,14,muted,true);
        }
        const wchar_t *help=player.save_failed?music_text(MusicText::SaveError):player.failed?
            Label{L"Audio unavailable",L"音频无法播放",L"音訊無法播放",L"再生できません"}.get():
            (hover==3 || (toolbar && current_tool==3))?music_text(MusicText::BackgroundHelp):
            Label{L"OK  Play / Pause     Left / Right  10 s     Page  Previous / Next",
                L"确认 播放或暂停    左右 快退或快进 10 秒    翻页 上一曲或下一曲",
                L"確認 播放或暫停    左右 快退或快進 10 秒    翻頁 上一首或下一首",
                L"決定 再生・一時停止    左右 10 秒移動    ページ 前の曲・次の曲"}.get();
        label(help,34,397,572,27,14,player.failed || player.save_failed?gold:muted,true);
        return true;
    }
