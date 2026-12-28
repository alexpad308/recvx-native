// Local SBDE08 MENU05. Layout reference: enhanced-port pc/src/import/uc_voice.c
// (MIT, Copyright (c) 2026 aikatore and contributors, see deps/licenses/
// recvx-enhanced-port-LICENSE). This stream has two independent DSP histories.
class MercMusic {
    static constexpr unsigned frames=4491040,loop=587776;
    static constexpr float gain=0.30f;
    std::unique_ptr<recvx::PcmVoice> voice;
    std::vector<int16_t> prepared;
    bool paused=false,muted=false;

public:
    static bool decode(std::vector<int16_t> &pcm) {
        const auto file=recvx::paths::asset(L"extras/darkside/music/menu05.brstm");
        std::ifstream input(file,std::ios::binary);
        if(!input)return false;
        std::vector<uint8_t> data(0x4e5cc0);
        char digest[65]{};
        if(!input.read(reinterpret_cast<char *>(data.data()),std::streamsize(data.size())) ||
           input.peek()!=EOF || !recvx_sha256_bytes(data.data(),data.size(),digest) ||
           std::strcmp(digest,"d48b28293f5977ef3910a6500845d7f6bcfd6bd83996c52e3f168209d7fb7473"))return false;
        // Only the exact checked stream reaches these fixed HEAD/DATA offsets.
        pcm.resize(size_t(frames)*2);
        for(unsigned channel=0;channel<2;++channel) {
            int coef[16]{},older=0,last=0;
            for(unsigned i=0;i<16;++i) {
                const unsigned p=0xc8+channel*0x38+i*2;
                const int word=(int(data[p])<<8)|data[p+1];
                coef[i]=word>=32768?word-65536:word;
            }
            unsigned sample=0;
            for(unsigned block=0;block<314;++block) {
                const unsigned bytes=block==313?2240u:8192u;
                const unsigned count=block==313?3872u:14336u;
                const uint8_t *base=data.data()+0xb40+block*16384+channel*bytes;
                for(unsigned i=0;i<count;++i) {
                    const uint8_t *packet=base+i/14*8;
                    const unsigned k=packet[0]>>4;
                    if(k>=8)return false;
                    const int scale=1<<(packet[0]&15);
                    int nibble=(packet[1+i%14/2]>>((i&1)?0:4))&15;
                    if(nibble>=8)nibble-=16;
                    const int64_t sum=int64_t(nibble)*scale*2048+int64_t(coef[k*2])*last+
                        int64_t(coef[k*2+1])*older+1024;
                    older=last;
                    last=int(std::clamp<int64_t>(sum>>11,-32768,32767));
                    pcm[sample++*2+channel]=int16_t(last);
                }
            }
            if(sample!=frames)return false;
        }
        return true;
    }
    ~MercMusic() { stop(); }
    void stop() {
        if(!voice)return;
        voice.reset();
        if(recvx_bgm_runtime_cover(0))std::fputs("merc.music ADX restore failed\n",stderr);
    }
    // Keep file IO and DSP decode outside the live 30 Hz loop.
    void prepare() {
        std::vector<int16_t> pcm;
        if(!decode(pcm)) {
            std::fputs("merc.music MENU05 absent or invalid, retaining room audio\n",stderr);
            return;
        }
        prepared.swap(pcm);
    }
    bool ready() const { return !prepared.empty(); }
    void start(bool gallery) {
        muted=gallery;
        paused=false;
        std::vector<int16_t> pcm;
        prepared.swap(pcm);
        auto next=std::make_unique<recvx::PcmVoice>();
        std::string error;
        if(!next->open(32000,error,2) || !next->play_loop(pcm,muted?0.0f:gain,loop,frames,error) ||
           recvx_bgm_runtime_cover(1)) {
            std::fprintf(stderr,"merc.music output unavailable %s\n",error.c_str());
            return;
        }
        voice=std::move(next);
        std::fputs("merc.music MENU05 stereo 32000 loop=587776..4491040\n",stderr);
    }
    void gallery_mute(bool value) {
        if(!voice || muted==value)return;
        muted=value;
        fade_out(0.0f);
    }
    void fade_out(float progress) {
        if(!voice)return;
        std::string error;
        if(!voice->set_volume(muted?0.0f:gain*(1.0f-progress),error)) {
            std::fprintf(stderr,"merc.music fade failed %s\n",error.c_str());
            stop();
        }
    }
    void suspend(bool requested) {
        if(!voice)return;
        std::string error;
        if(!voice->healthy() || (paused!=requested && !(requested?voice->pause(error):voice->resume(error)))) {
            std::fprintf(stderr,"merc.music output stopped %s\n",error.c_str());
            stop();
        } else paused=requested;
    }
};
