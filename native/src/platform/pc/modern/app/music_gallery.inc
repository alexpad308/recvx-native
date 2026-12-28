// Sources are retail disc indices, never local soundtrack files. Identical
// AFS entries share one selection. A PSS entry is the complete film mix.
class MusicGallery {
public:
    struct Song {
        unsigned source,entry,frames;
        const wchar_t *title;
        bool shared=false;
        unsigned rate() const {return source>=4u?32000u:48000u;}
        unsigned kbps() const {return source==3u?1536u:source==5u?293u:rate()*9u/1000u;}
        std::wstring origin() const {
            const wchar_t *tag[]={L"ADV",L"BGM 1",L"BGM 2",L"MV",L"DC",L"Wii"};
            return std::wstring(shared?L"BGM 1+2":tag[source])+L" / "+std::to_wstring(entry);
        }
    };
    static constexpr Song songs[]={
    {3,  16,  1078016u, L"The Movie", false},
    {0,   3,   204272u, L"Title", false},
    {1, 114,  2435916u, L"Prologue", false},
    {3,   0, 10100480u, L"Opening · Claire", false},
    {1,  45,  2277448u, L"Thrown Into Despair", false},
    {3,   1,  1967872u, L"Once Again", false},
    {1,  48,  1074124u, L"First Contact", false},
    {1,   0,  3229463u, L"Death Siege", false},
    {1,  52,  1403226u, L"Steve's Chafe", false},
    {1,  49,   692723u, L"Incoming", true},
    {1,   1,  2991763u, L"Putrid Smell", false},
    {1,   2,  3550121u, L"The Palace Of The Insane", false},
    {1,   3,  1514453u, L"A Moment Of Relief", true},
    {3,   2,  2316288u, L"Infants", false},
    {1,  56,   914295u, L"Hot Rescue", true},
    {1,  57,  5915041u, L"Through The Scope", false},
    {1,  58,  2654511u, L"Piano Roll", false},
    {1, 120,  2419293u, L"Greetings", false},
    {1,   8,  3417278u, L"Induction", true},
    {1,  63,  1253394u, L"Other Side Of Glass", false},
    {1, 102,   752326u, L"Getting Out", false},
    {1,  34,   379302u, L"Target Locked", false},
    {1,  65,  1015782u, L"Target Locked", false},
    {1,  90,  1092748u, L"Pulsating Right Arm", true},
    {1,  66,  1537453u, L"Here Comes The Knight", false},
    {1,  70,   621960u, L"Here Comes The Knight", false},
    {1, 107,  1626561u, L"Here Comes The Knight", false},
    {1,   6,  3027071u, L"Entrapment", true},
    {1,  67,  1901175u, L"Curiosity", false},
    {1,  68,  1903158u, L"Father", false},
    {1,  69,  2543248u, L"Lachrymal", false},
    {1,   4,  2849062u, L"The Suspended Doll", false},
    {1,  59,  2541226u, L"One-man Show", false},
    {1,  60,  1073191u, L"Ashford's Music Box", true},
    {1,   5,  2214321u, L"Pandora's Box", false},
    {1,  61,  2696175u, L"The Secret Door", false},
    {1,  62,  1369978u, L"Not Alexia", false},
    {1,  10,  2814677u, L"A State Of Emergency", false},
    {1,  37,  2822284u, L"A State Of Emergency", false},
    {1,  71,   753256u, L"It's Back!", false},
    {1,  23,  3230084u, L"The Theme Of Tyrant 3: Ver. A", false},
    {1,  36,  2414825u, L"The Theme Of Tyrant 3: Ver. A", false},
    {1,  73,  2538072u, L"As You Wish", false},
    {1,  72,  1687921u, L"Revenge!", false},
    {1,  24,  3030073u, L"The Theme Of Tyrant 3: Ver. B", false},
    {1,  74,  3664429u, L"Midnight Sun", false},
    {3,   5,  1521664u, L"Crash!", false},
    {1,  11,  2574439u, L"Blanc", true},
    {2, 118,   615846u, L"The Confined IT", false},
    {2, 115,   674593u, L"You Think You're Safe Now?", false},
    {1,  77,  1629580u, L"Resonance Of Blood", true},
    {1,  26,  3304495u, L"The Theme Of Nosferatu", true},
    {2, 111,  4239256u, L"The Theme Of Nosferatu", false},
    {3,   7,  7465728u, L"The Ending Of The Beginning", false},
    {2,  82,  2292931u, L"The Opening: Chris Version", false},
    {1,  83,  2865249u, L"I Need To Know", true},
    {2,  84,  2054335u, L"R.I.P. Rodrigo", false},
    {1,  17,  3502518u, L"Intrigue", true},
    {2,  85,   749974u, L"Berceuse I", false},
    {2, 116,   805768u, L"Berceuse II", false},
    {2,  86,   727923u, L"Claws Of Doom", false},
    {2,  35,   637211u, L"Here They Come", false},
    {2,  87,   562984u, L"Here They Come", false},
    {2,  96,   945246u, L"Here They Come", false},
    {2,  88,  1938808u, L"Still Alive", false},
    {2,  89,  4132506u, L"To Antarctica", false},
    {1,  12,  2687671u, L"Subzero", false},
    {2,  12,  2699728u, L"Subzero", false},
    {2,  92,   712255u, L"Fortress Of Ants", false},
    {2, 108,  2793756u, L"Bad Way Or BAD Way", false},
    {2, 112,   821353u, L"Bad Way Or BAD Way", false},
    {2,  29,  2569421u, L"Deja Vu", false},
    {2,  93,  1579198u, L"At Last", false},
    {2,  94,  1114557u, L"Sardonic Smile", false},
    {3,   8,   807424u, L"Divided", false},
    {2,  30,  3294444u, L"Rasen", false},
    {2,  25,  1190160u, L"Not Steve", false},
    {2,  95,  3322793u, L"Not Steve", false},
    {3,   9,  7390464u, L"Love?", false},
    {2,  97,  2054376u, L"You Want It", false},
    {3,  10,  1010688u, L"T-Veronica", false},
    {2, 110,  3204668u, L"Murderous Eyes", false},
    {1,  27,  2950246u, L"The Theme Of Alexia Type 1", false},
    {2,  27,  2950246u, L"The Theme Of Alexia Type 1", false},
    {2,  47,   766810u, L"The Resurrection Of Alexia", false},
    {2,  98,   343044u, L"The Resurrection Of Alexia", false},
    {2, 103,  2948005u, L"Silence Of the Air", false},
    {2,  31,  2575207u, L"The Code Is Veronica", false},
    {3,  11,  3663104u, L"Transformation", false},
    {3,  13,  1741056u, L"Final Weapon", false},
    {1,  28,  3427672u, L"The Theme Of Alexia Type 2", true},
    {2, 121,  4455513u, L"For S.T.A.R.S.", false},
    {2, 125,  1501110u, L"Confrontation", false},
    {2, 122,  3299643u, L"Awesome Powers", false},
    {2, 123,  3403209u, L"Invincible!?", false},
    {3,  14,   681728u, L"Velocity", false},
    {3,  15, 15890432u, L"End Credits (COMPLETE Version)", false},
    {1,  32,  1144648u, L"Set Free", true},
    {1,  22,  1367792u, L"Doze", true},
    {1,  38,   811084u, L"New Battle (Character Select BGM)", false},
    {1,  53,  1031095u, L"Albinoids' Battle BGM", false},
    {1, 117,   997182u, L"Albinoids' Battle BGM", false},
    {2,  53,  1031095u, L"Albinoids' Battle BGM", false},
    {1,  33,   673138u, L"Sandworm! (Battle BGM)", false},
    {1,  64,  1232528u, L"Sandworm! (Battle BGM)", false},
    {2,  33,   673138u, L"Sandworm! (Battle BGM)", false},
    {1,  75,   188359u, L"Jingles Collection", true},
    {1,  76,   310806u, L"Jingles Collection", true},
    {1,  91,   160705u, L"Jingles Collection", false},
    {1, 104,   255733u, L"Jingles Collection", true},
    {2, 105,   264541u, L"Jingles Collection", false},
    {2, 109,   394572u, L"Jingles Collection", false},
    {2, 119,   224151u, L"Jingles Collection", false},
    {1,  54,   522445u, L"Music Box: Clock Version", false},
    {1,  55,   522445u, L"Music Box: Clock Version", true},
    {1,  46,  1206435u, L"BGM 1 / 046", false},
    {1,  47,   766810u, L"BGM 1 / 047", false},
    {1,  50,   290931u, L"BGM 1 / 050", true},
    {2, 106,   628902u, L"BGM 2 / 106", false},
    {2, 113,  2314000u, L"Berceuse", false},
    {2, 124,  1023018u, L"BGM 2 / 124", false},
    {3,   4,   712960u, L"Movie 004", false},
    {3,   6,  3011328u, L"Movie 006", false},
    {3,  12,  1231872u, L"Movie 012", false},
    {3,  21,  3613184u, L"Escape", false},
    {4,110,1349438u,L"Murderous Eyes"},
    {4,27,1966861u,L"The Theme Of Alexia Type 1"},
    {4,98,228696u,L"The Resurrection Of Alexia"},
    {5,5,4491040u,L"MENU 05"}
    };
    // Matched against the imported streams, never grouped by title alone.
    // Keep the original keys so favorites resolve to the same recording even
    // when an optional disc is absent. Prefer the 48 kHz master over DC.
    static size_t canonical(unsigned source,unsigned entry) {
        struct Alias {unsigned source,entry,master,number;};
        static constexpr Alias aliases[]={
            {1,37,1,10}, {1,12,2,12}, {2,27,1,27}, {2,33,1,33}, {1,47,2,47},
            {2,53,1,53}, {1,54,1,55}, {4,27,1,27}, {4,98,2,98}
        };
        for(const auto &alias:aliases) {
            if(source!=alias.source || entry!=alias.entry)continue;
            source=alias.master;
            entry=alias.number;
            break;
        }
        for(size_t i=0;i<std::size(songs);++i)
            if(songs[i].entry==entry && (songs[i].source==source || (source==2u && songs[i].shared)))return i;
        return none;
    }
    static constexpr size_t none=size_t(-1);
    static constexpr unsigned rows=5;
    enum class Repeat { All, One, Favorites };
    Repeat repeat=Repeat::All;
    size_t cursor=0,first=0,playing=none;
    bool paused=false,failed=false,save_failed=false,background=false,filtered=false;

private:
    // The reader owns its own file cursors. Only one decode can run at once,
    // and only the main thread can publish its result to an audio voice.
    struct Reader {
        explicit Reader(const std::filesystem::path &path):game(path) {}
        ~Reader() {recvx_disc_close(&disc);}
        std::filesystem::path game;
        RecvxDisc disc{};
        bool opened=false;
        bool open() {
            if(opened)return true;
            char fingerprint[65]{};
            opened=recvx_disc_open(&disc,game.c_str()) && recvx_verify_us_baseline(&disc,fingerprint);
            if(!opened)recvx_disc_close(&disc);
            return opened;
        }
        bool decode(const Song &song,std::vector<int16_t> &pcm,std::string &error) {
            std::vector<uint8_t> data;
            uint32_t rate=0,channels=0;
            if(song.source==5u)return MercMusic::decode(pcm);
            if(song.source==4u) {
                size_t bytes=0;
                const unsigned pc=song.entry==110u?1970u:song.entry==27u?1960u:3634u;
                const auto *source=recvx_dc_duel_adx(0,song.entry,pc,&bytes);
                if(!source || !bytes)return false;
                data.assign(source,source+bytes);
            } else {
                if(!open()) {error=disc.error;return false;}
                RecvxRange file{},entry{};
                RecvxAfs archive{};
                if(song.source==3u) {
                    char name[32]{};
                    std::snprintf(name,sizeof(name),"MOVIE/MV_%03u.PSS",song.entry);
                    if(!recvx_disc_find(&disc,name,&entry) || entry.size>160u*1024u*1024u)return false;
                } else {
                    const char *name=song.source==1u?"BGM1.AFS":song.source==2u?"BGM2.AFS":"ADV.AFS";
                    if(!recvx_disc_find(&disc,name,&file) || !recvx_afs_open(&disc,file,&archive) ||
                        !recvx_afs_entry(&disc,&archive,song.entry,&entry) || entry.size>16u*1024u*1024u)return false;
                }
                if(!entry.size)return false;
                data.resize(size_t(entry.size));
                if(!recvx_disc_read(&disc,entry,0,data.data(),data.size()))return false;
                if(song.source==3u) {
                    recvx::MoviePcm movie;
                    if(recvx::decode_movie_pss_pcm(data.data(),data.size(),movie,error)!=recvx::MoviePssResult::ok ||
                       movie.channels!=2u || movie.rate!=song.rate())return false;
                    pcm.swap(movie.samples);
                    return true;
                }
            }
            return recvx::decode_bgm_adx(data,pcm,rate,channels,error) && rate==song.rate() && channels==2u;
        }
    } reader;
    struct Decoded {
        std::vector<int16_t> samples;
        std::string error;
        bool valid=false;
    };
    std::future<Decoded> job;
    size_t decoding=none;
    std::vector<size_t> all,favorites;
    std::array<bool,std::size(songs)> starred{};
    std::vector<int16_t> pcm;
    std::unique_ptr<recvx::PcmVoice> voice;
    unsigned base=0,sent=0;
    bool started=false,halted=false,covered=false;
    std::string error;

    const std::vector<size_t> &view() const {return filtered?favorites:all;}
    void rebuild(size_t preserve) {
        favorites.clear();
        for(size_t id:all)if(starred[id])favorites.push_back(id);
        const auto &items=view();
        const auto match=std::find(items.begin(),items.end(),preserve);
        if(match!=items.end())cursor=size_t(match-items.begin());
        select(cursor);
    }
    bool cover(bool value) {
        if(covered==value)return true;
        const bool ok=recvx_bgm_runtime_gallery_mute(value?1:0)==0;
        covered=ok && value;
        return ok;
    }
    bool fail() {
        std::fprintf(stderr,"Music gallery stopped: source=%u entry=%u reason=%s\n",
            songs[playing].source,songs[playing].entry,
            error.empty()?"disc entry or audio device unavailable":error.c_str());
        stop();
        failed=true;
        return false;
    }
    bool refill() {
        const auto &song=songs[playing];
        const unsigned now=position();
        while(sent<song.frames && sent<now+song.rate()*4u) {
            const unsigned end=(std::min)(song.frames,sent+song.rate()*2u);
            try {
                const std::vector<int16_t> chunk(pcm.begin()+2u*sent,pcm.begin()+2u*end);
                if(!voice->queue(chunk,error))return false;
            } catch(const std::bad_alloc &) {return false;}
            sent=end;
        }
        return true;
    }
    bool sync() {
        if(!voice || !voice->healthy())return fail();
        if(!paused && !halted && !started) {
            if(!cover(true) || !voice->start_queue(recvx::volume_gain(-25),error))return fail();
            started=true;
        }
        return true;
    }
    void seek_to(unsigned frame) {
        voice.reset();
        started=false;
        const auto &song=songs[playing];
        base=sent=(std::min)(frame,song.frames-1u);
        if(pcm.empty())return; // A seek during decoding applies to this selection only.
        try {
            voice=std::make_unique<recvx::PcmVoice>();
            if(!voice->open(song.rate(),error,2) || !refill()) {fail();return;}
        } catch(const std::bad_alloc &) {fail();return;}
        sync();
    }
    void start(size_t id,bool follow) {
        if(id==none)return;
        if(follow) {
            const auto &items=view();
            const auto found=std::find(items.begin(),items.end(),id);
            if(found!=items.end())select(size_t(found-items.begin()));
        }
        failed=paused=false;
        error.clear();
        if(playing==id && voice) {seek_to(0);return;}
        voice.reset();
        std::vector<int16_t>().swap(pcm);
        started=false;
        base=sent=0;
        playing=id;
        // A superseded decode retires in tick(), never on the room transition.
    }
    void set_paused(bool value) {
        if(playing==none || paused==value)return;
        paused=value;
        if(paused) {
            if(started && !halted && !voice->pause(error)) {fail();return;}
            if(!cover(false))fail();
        } else if(started && !halted && (!cover(true) || !voice->resume(error)))fail();
    }

public:
    explicit MusicGallery(const std::filesystem::path &game):reader(game) {}
    ~MusicGallery() {shutdown();}
    void init() {
        if(!all.empty())return;
        const bool dc=recvx_dc_duel_available()!=0;
        std::error_code ec;
        const bool wii=std::filesystem::is_regular_file(
            recvx::paths::asset(L"extras/darkside/music/menu05.brstm"),ec);
        for(size_t i=0;i<std::size(songs);++i) {
            if((songs[i].source==4u && !dc) || (songs[i].source==5u && !wii))continue;
            if(canonical(songs[i].source,songs[i].entry)==i)all.push_back(i);
        }
        std::ifstream file(run_file(L"music-favorites.txt"));
        file.imbue(std::locale::classic());
        unsigned source=0,entry=0;
        while(file>>source>>entry) {
            const size_t id=canonical(source,entry);
            if(id!=none)starred[id]=true;
        }
        rebuild(none);
    }
    void stop() {
        voice.reset();
        std::vector<int16_t>().swap(pcm);
        if(!cover(false))std::fputs("Music gallery BGM restore failed\n",stderr);
        started=paused=false;
        playing=none;
        base=sent=0;
    }
    void shutdown() {
        stop();
        // Wait only during final teardown, with no outstanding room borrower.
        if(job.valid()) {job.wait();job=std::future<Decoded>{};}
    }
    void leave() {
        if(!background)set_paused(true);
        if(!paused || pcm.empty())return;
        // A paused film mix can be large. Keep the frame for a later resume,
        // without keeping a device borrower or the entire film in memory.
        base=position();
        voice.reset();
        started=false;
        std::vector<int16_t>().swap(pcm);
    }
    bool audible() const {return covered && !paused;}
    size_t count() const {return view().size();}
    size_t selected() const {return count()?view()[cursor]:none;}
    size_t id_at(size_t row) const {return view()[row];}
    bool favorite(size_t id) const {return id!=none && starred[id];}
    void star() {
        const size_t id=selected();
        if(id==none)return;
        starred[id]=!starred[id];
        rebuild(id);
        // Save disc keys, including temporarily unavailable optional tracks.
        std::ostringstream output;
        output.imbue(std::locale::classic());
        for(size_t i=0;i<std::size(songs);++i)
            if(starred[i])output<<songs[i].source<<' '<<songs[i].entry<<'\n';
        save_failed=!run_write(run_file(L"music-favorites.txt"),output.str());
    }
    void filter() {
        const size_t id=selected();
        filtered=!filtered;
        if(repeat!=Repeat::One)repeat=filtered?Repeat::Favorites:Repeat::All;
        rebuild(id==none?playing:id);
    }
    void cycle_repeat() {
        repeat=repeat==Repeat::All?Repeat::One:repeat==Repeat::One?Repeat::Favorites:Repeat::All;
    }
    void toggle_background() {
        background=!background;
        if(!background)set_paused(true);
    }
    unsigned position() const {
        return voice?(std::min)(songs[playing].frames,base+unsigned(voice->played_samples())):base;
    }
    void select(size_t i) {
        if(!count()) {cursor=first=0;return;}
        cursor=(std::min)(i,count()-1);
        if(cursor<first)first=cursor;
        if(cursor>=first+rows)first=cursor+1u-rows;
        first=(std::min)(first,count()>rows?count()-rows:0u);
    }
    void scroll(size_t top) {
        if(count()<=rows)return;
        first=(std::min)(top,count()-rows);
        cursor=std::clamp(cursor,first,first+rows-1);
    }
    void skip(bool next,bool automatic=false) {
        if(automatic && repeat==Repeat::One) {seek_to(0);return;}
        const auto &items=automatic?(repeat==Repeat::Favorites?favorites:all):view();
        if(items.empty()) {if(automatic)stop();return;}
        const size_t current=playing==none?selected():playing;
        const auto it=std::find(items.begin(),items.end(),current);
        const size_t index=it==items.end()?(next?0u:items.size()-1u):
            (size_t(it-items.begin())+(next?1u:items.size()-1u))%items.size();
        start(items[index],!automatic || selected()==current);
    }
    void prepare_seek() {
        if(playing==none && selected()!=none) {
            start(selected(),false);
            set_paused(true);
        }
    }
    void toggle(bool selection) {
        if(playing==none || (selection && selected()!=playing))start(selected(),false);
        else set_paused(!paused);
    }
    void seek(int seconds) {
        if(playing==none)return;
        const auto &song=songs[playing];
        seek_to(unsigned(std::clamp(int(position())+seconds*int(song.rate()),0,int(song.frames)-1)));
    }
    void scrub(unsigned x,unsigned width) {
        if(playing!=none)seek_to(unsigned(uint64_t(x)*songs[playing].frames/width));
    }
    void suspend(bool requested) {
        if(halted==requested)return;
        halted=requested;
        if(started && !paused &&
           !(halted?voice->pause(error):(cover(true) && voice->resume(error))))fail();
    }
    void tick() {
        if(job.valid()) {
            if(job.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
            Decoded result;
            try {result=job.get();}
            catch(const std::exception &ex) {result.error=ex.what();}
            if(decoding==playing) {
                error=std::move(result.error);
                if(!result.valid) {fail();return;}
                if(paused)return;
                pcm.swap(result.samples);
                if(!halted)seek_to(base);
                return;
            }
        }
        if(playing==none || halted)return;
        if(paused) {
            if(voice && !voice->healthy())fail();
            return;
        }
        if(!voice) {
            if(!pcm.empty()) {seek_to(base);return;}
            decoding=playing;
            try {
                job=std::async(std::launch::async,[source=&reader,song=songs[decoding]] {
                    Decoded result;
                    result.valid=source->decode(song,result.samples,result.error) &&
                        result.samples.size()==2u*song.frames;
                    return result;
                });
            } catch(const std::exception &ex) {error=ex.what();fail();}
            return;
        }
        if(!sync())return;
        if(position()>=songs[playing].frames) {skip(true,true);return;}
        if(!refill())fail();
    }
    static bool blocked(HWND window,const WindowState &state,bool gameplay) {
        RecvxExitPrompt prompt;
        return state.suspended || state.console.open() || state.exit_modal || !state.width || !state.height ||
            GetForegroundWindow()!=window ||
            prompt.step(state.keyboard,state.key_pressed,gameplay)==RecvxExitDecision::Open;
    }
    void service(HWND window,const WindowState &state,bool gameplay) {
        if((playing==none || (paused && !voice)) && !job.valid())return;
        suspend(blocked(window,state,gameplay));
        tick();
    }
};
