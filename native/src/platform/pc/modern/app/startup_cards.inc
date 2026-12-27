// Keep the translated text separate from the ADV texture. Blend once into
// the 1080p copy so the same crop, fade and texture lifetime apply to both.
static bool startup_warning(recvx::art::Image &background)
{
    static constexpr const wchar_t *copy[][2]={
        {L"This game contains scenes",L"of explicit violence and gore"},
        {L"本游戏含有血腥暴力画面",L"请谨慎游玩"},
        {L"このゲームには暴力的な表現や",L"グロテスクな表現が含まれています"},
        {L"本遊戲含有血腥暴力畫面",L"請斟酌遊玩"},
        {L"Ce jeu contient des scènes",L"de violence explicite et sanglante"},
        {L"Dieses Spiel enthält explizite",L"Gewalt- und Blutdarstellungen"},
        {L"Este juego contiene escenas",L"de violencia explícita y sangrienta"},
        {L"В игре есть сцены жестокого",L"насилия и кровопролития"},
        {L"이 게임에는 잔인하고 폭력적인",L"장면이 포함되어 있습니다"},
        {L"Questo gioco contiene scene",L"di violenza esplicita e sanguinosa"},
        {L"Este jogo contém cenas",L"de violência explícita e sangue"},
        {L"Gra zawiera drastyczne sceny",L"przemocy i rozlewu krwi"},
        {L"Bu oyun açık şiddet ve",L"kanlı sahneler içerir"},
        {L"У грі є відверті сцени",L"насильства й кровопролиття"},
        {L"Este juego contiene escenas",L"de violencia explícita y sangrienta"},
        {L"Este jogo contém cenas",L"de violência explícita e sangue"},
        {L"Tato hra obsahuje názorné scény",L"násilí a krveprolití"},
        {L"تحتوي هذه اللعبة على مشاهد",L"عنف صريح ودماء"}
    };
    static_assert(std::size(copy)==recvx_ui_columns);
    const auto language=recvx_ui_language();
    const unsigned lang=unsigned(language);
    // Resolve both lines together so a missing glyph cannot switch just one row.
    const auto *face=recvx_ui_sans_face(language);
    std::vector<RecvxUiLine> lines(2);
    for(unsigned row=0;row<2;++row) {
        auto &line=lines[row];
        line.text=copy[lang && lang<=recvx_ui_columns?lang-1u:0u][row];
        line.x=30;line.y=10+int(row)*74;line.width=1320;line.height=74;
        line.centered=true;line.pixels=56;line.weight=600;line.menu_fit=true;line.face=face;
    }
    RecvxUiBitmap text;
    if(!recvx_ui_raster(1380,168,lines,text) || text.width!=1380 || text.height!=168 ||
       background.bytes.size()!=1920u*1080u*4u)return false;
    for(unsigned y=0;y<text.height;++y)for(unsigned x=0;x<text.width;++x) {
        const auto *src=&text.rgba[(y*text.width+x)*4u];
        auto *dst=&background.bytes[((456u+y)*1920u+270u+x)*4u];
        for(unsigned c=0;c<3;++c)
            dst[c]=uint8_t((src[c]*src[3]+dst[c]*(255u-src[3])+127u)/255u);
    }
    return true;
}

// Boot only. Replaying the PV after a title handoff does not rerun warnings.
bool startup_cards(HWND window,RecvxDisc &disc,recvx::QuadRenderer &renderer)
{
    RecvxAfs archive{};
    RecvxRange range{};
    if(!recvx_disc_find(&disc,"ADV.AFS",&range) || !recvx_afs_open(&disc,range,&archive))return false;
    constexpr unsigned slot=recvx::QuadRenderer::title_legal_slot;
    using CardClock=std::chrono::steady_clock;
    constexpr float card_ms=3000.0f,fade_ms=750.0f,skip_ms=300.0f;
    const auto fade=[](float progress) {
        const float t=std::clamp(progress,0.0f,1.0f);
        return t*t*(3.0f-2.0f*t);
    };
    StartupMovieInput input;
    for(unsigned page=0;page<4u;++page) {
        RecvxImage image{};
        recvx::art::Image hd;
        bool wide=true;
        if(page==2u) {
            if(!recvx::art::startup_brand(hd))continue;
        } else {
            const unsigned index=page==3u?2u:page;
            if(!recvx_afs_entry(&disc,&archive,index==2u?1u:0u,&range) ||
               !recvx_startup_decode(&disc,range,index,&image))return false;
            const recvx::TexturePixels original{image.info.width,image.info.height,image.rgba,image.size};
            if(page!=0u || !recvx::art::startup_background(original,hd) || !startup_warning(hd))
                wide=recvx::art::startup(original,hd);
        }
        const auto pixels=wide?hd.view():recvx::TexturePixels{image.info.width,image.info.height,image.rgba,image.size};
        const bool uploaded=renderer.texture_slot(slot,pixels.width,pixels.height,pixels.rgba,pixels.size);
        recvx_image_free(&image);
        if(!uploaded)return false;
        const auto begin=CardClock::now();
        bool ok=true,leaving=false;
        float fade_start=0,fade_level=0;
        while(ok) {
            bool skip=false;
            ok=pump() && input.poll(window,nullptr,skip,true);
            if(!ok)break;
            const float elapsed=std::chrono::duration<float,std::milli>(CardClock::now()-begin).count();
            const float remaining=card_ms-elapsed;
            float scale=fade((std::min)(elapsed,remaining)/fade_ms);
            if(skip && !leaving) {
                leaving=true;fade_start=elapsed;fade_level=scale;
            }
            if(leaving) {
                // Never brighten or extend a card already fading out.
                const float skip_remaining=skip_ms-(elapsed-fade_start);
                scale=(std::min)(scale,fade_level*fade(skip_remaining/skip_ms));
            }
            const float black[4]={0,0,0,1};
            auto quad=wide?renderer.artwork_rect():recvx::Quad{0,0,640,480,0,0,640.0f/1024.0f,480.0f/512.0f,{1,1,1,1}};
            quad.color[0]=quad.color[1]=quad.color[2]=scale;
            bool occluded=false;
            ok=renderer.clear(black) && renderer.finish_scene() && renderer.select_texture(slot) &&
                renderer.draw(quad,false,true) && renderer.present(occluded);
            // Present the black endpoint before releasing the slot, even
            // if the frame interval crossed the deadline or the user skipped.
            if(remaining<=0 || (leaving && scale<=0))break;
            if(ok)MsgWaitForMultipleObjectsEx(0,nullptr,occluded?32u:8u,QS_ALLINPUT,MWMO_INPUTAVAILABLE);
        }
        if(!renderer.release_texture(slot) || !ok)return false;
    }
    return true;
}
