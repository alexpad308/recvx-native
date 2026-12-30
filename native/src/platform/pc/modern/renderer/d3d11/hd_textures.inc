// Optional read-only BC7 color cache. Every original view, including its alpha,
// remains authoritative. No room, script, palette or render-context pointer goes to the worker.
namespace {
class HdTextures {
    using View = ComPtr<ID3D11ShaderResourceView>;
    static constexpr GUID tag = {0xa1a092fd,0x4ec6,0x4e94,{0x8c,0xee,0xb9,0x2b,0x98,0x9b,0x53,0x13}};
    static constexpr size_t budget = 384u*1024u*1024u;
    static constexpr unsigned capacity = 8192u;
    struct Entry {
        std::string key, checksum;
        unsigned width=0,height=0,scale=0,bytes=0;
        uint64_t last=0;
        bool pending=false, failed=false, seen=false;
        View color;
    };
    struct Result {
        unsigned index=0;
        std::vector<uint8_t> bytes;
    };
    std::filesystem::path directory;
    std::vector<Entry> entries;
    std::mutex mutex;
    std::condition_variable signal;
    std::deque<unsigned> requests;
    std::deque<Result> results;
    std::thread reader;
    bool stop=false, enabled=false;
    uint64_t frame=0, draws=0, epoch=0;
    size_t used=0, peak=0;
    unsigned matched=0, rejected=0, uploads=0, evictions=0;

    static unsigned word(const uint8_t *src) noexcept {
        unsigned v;
        std::memcpy(&v,src,sizeof(v));
        return v;
    }
    static bool digest(const uint8_t *p) noexcept {
        for(unsigned i=0;i<64;++i)
            if(!(p[i]>='0' && p[i]<='9') && !(p[i]>='a' && p[i]<='f'))return false;
        return true;
    }
    static unsigned extent(unsigned w,unsigned h,unsigned &mips) noexcept {
        unsigned bytes=148u;
        mips=0;
        for(;;) {
            ++mips;
            bytes+=std::max(4u,w)*std::max(4u,h);
            if(w==1 && h==1)return bytes;
            w=std::max(1u,w/2);h=std::max(1u,h/2);
        }
    }
    bool load(const std::filesystem::path &path) {
        std::ifstream file(path,std::ios::binary);
        uint8_t header[80]={};
        if(!file.read(reinterpret_cast<char *>(header),sizeof(header)) ||
           std::memcmp(header,"HDTXUS01",8) || word(header+12)!=144u)return false;
        const unsigned count=word(header+8);
        if(!count || count>capacity)return false;
        std::vector<uint8_t> records(count*144u);
        char hash[65]={};
        if(!file.read(reinterpret_cast<char *>(records.data()),static_cast<std::streamsize>(records.size())) ||
           file.peek()!=std::char_traits<char>::eof() ||
           !recvx_sha256_bytes(records.data(),records.size(),hash) || std::memcmp(header+16,hash,64))return false;
        std::vector<Entry> staged;
        staged.reserve(count);
        for(unsigned i=0;i<count;++i) {
            const auto *p=records.data()+144u*i;
            if(!digest(p) || !digest(p+64))return false;
            Entry e;
            e.key.assign(reinterpret_cast<const char *>(p),64);
            e.checksum.assign(reinterpret_cast<const char *>(p+64),64);
            e.width=word(p+128);e.height=word(p+132);e.scale=word(p+136);e.bytes=word(p+140);
            const auto valid=[](unsigned n){return n>=16 && n<=512 && !(n&(n-1u));};
            unsigned levels;
            if((i && staged.back().key>=e.key) || !valid(e.width) || !valid(e.height) ||
               (e.scale!=2 && e.scale!=4) || e.width*e.scale>2048 || e.height*e.scale>2048 ||
               e.bytes!=extent(e.width*e.scale,e.height*e.scale,levels))return false;
            staged.push_back(std::move(e));
        }
        directory=path.parent_path();
        entries.swap(staged);
        return true;
    }
    bool read_file(const Entry &e,std::vector<uint8_t> &bytes) const {
        std::ifstream file(directory/(e.key+".dds"),std::ios::binary);
        if(!file)return false;
        bytes.resize(e.bytes);
        char hash[65]={};
        if(!file.read(reinterpret_cast<char *>(bytes.data()),e.bytes) ||
           file.peek()!=std::char_traits<char>::eof() ||
           !recvx_sha256_bytes(bytes.data(),bytes.size(),hash) || e.checksum!=hash)return false;
        const unsigned w=e.width*e.scale,h=e.height*e.scale;
        unsigned levels;
        const uint8_t *p=bytes.data();
        return extent(w,h,levels)==bytes.size() && !std::memcmp(p,"DDS ",4) &&
            word(p+4)==124 && word(p+8)==0xa1007u && word(p+12)==h && word(p+16)==w &&
            word(p+20)==w*h && !word(p+24) && word(p+28)==levels &&
            word(p+76)==32 && word(p+80)==4 && !std::memcmp(p+84,"DX10",4) &&
            word(p+108)==0x401008u && !word(p+112) &&
            word(p+128)==DXGI_FORMAT_BC7_UNORM && word(p+132)==3 &&
            !word(p+136) && word(p+140)==1 && word(p+144)==3;
    }
    void run() noexcept {
        try {
            for(;;) {
                Result result;
                uint64_t generation;
                {
                    std::unique_lock<std::mutex> lock(mutex);
                    signal.wait(lock,[&]{return stop || (!requests.empty() && results.size()<8u);});
                    if(stop)return;
                    generation=epoch;
                    result.index=requests.front();
                    requests.pop_front();
                }
                try {
                    if(!read_file(entries[result.index],result.bytes))result.bytes.clear();
                } catch(...) { result.bytes.clear(); }
                std::lock_guard<std::mutex> lock(mutex);
                if(stop)return;
                if(generation==epoch)results.push_back(std::move(result));
            }
        } catch(...) {
            std::lock_guard<std::mutex> lock(mutex);
            stop=true;
            std::fputs("Native HD textures: worker stopped, retaining original views\n",stderr);
        }
    }
    bool upload(ID3D11Device *device,Entry &e,const std::vector<uint8_t> &data) {
        if(data.size()!=e.bytes)return false;
        D3D11_TEXTURE2D_DESC desc={};
        desc.Width=e.width*e.scale;desc.Height=e.height*e.scale;
        desc.ArraySize=desc.SampleDesc.Count=1;
        desc.Format=DXGI_FORMAT_BC7_UNORM;
        desc.Usage=D3D11_USAGE_IMMUTABLE;
        desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        D3D11_SUBRESOURCE_DATA levels[12]={};
        unsigned offset=148;
        for(unsigned w=desc.Width,h=desc.Height;;w=std::max(1u,w/2),h=std::max(1u,h/2)) {
            const unsigned stride=std::max(4u,w)*4u;
            const unsigned size=stride*std::max(1u,h/4u);
            if(desc.MipLevels>=std::size(levels) || size>e.bytes-offset)return false;
            levels[desc.MipLevels++]={data.data()+offset,stride,size};
            offset+=size;
            if(w==1u && h==1u)break;
        }
        if(offset!=e.bytes)return false;
        while(used+e.bytes>budget) {
            Entry *old=nullptr;
            for(auto &item:entries)
                if(item.color && (!old || item.last<old->last))old=&item;
            if(!old)return false;
            used-=old->bytes;
            old->color.Reset();
            ++evictions;
        }
        ComPtr<ID3D11Texture2D> resource;
        if(FAILED(device->CreateTexture2D(&desc,levels,&resource)) ||
           FAILED(device->CreateShaderResourceView(resource.Get(),nullptr,&e.color)))return false;
        used+=e.bytes;peak=std::max(peak,used);++uploads;
        return true;
    }
public:
    bool available() const noexcept {return !entries.empty();}
    ~HdTextures() {
        if(reader.joinable()) {
            {
                std::lock_guard<std::mutex> lock(mutex);
                stop=true;
            }
            signal.notify_all();
            reader.join();
            std::fprintf(stderr,"Native HD textures: matched=%u draws=%llu uploads=%u rejected=%u evictions=%u peak_bytes=%zu\n",
                matched,static_cast<unsigned long long>(draws),uploads,rejected,evictions,peak);
        }
    }
    template<class Compile>
    void initialize(ID3D11Device *device,Compile compile) noexcept {
        try {
            const auto path=paths::asset(L"art/textures/hd/manifest.bin");
            if(path.empty())return;
            unsigned support=0;
            if(FAILED(device->CheckFormatSupport(DXGI_FORMAT_BC7_UNORM,&support)) ||
               !(support&D3D11_FORMAT_SUPPORT_TEXTURE2D) || !(support&D3D11_FORMAT_SUPPORT_SHADER_SAMPLE) ||
               !load(path)) {
                std::fputs("Native HD textures: unavailable format or invalid manifest, using originals\n",stderr);
                return;
            }
            if(!compile()) {
                entries.clear();
                std::fputs("Native HD textures: color shader unavailable, using originals\n",stderr);
                return;
            }
            reader=std::thread([this]{run();});
            std::fprintf(stderr,"Native HD textures: entries=%zu cache_bytes=%zu\n",entries.size(),budget);
        } catch(...) {
            entries.clear();
            std::fputs("Native HD textures: initialization failed, using originals\n",stderr);
        }
    }
    // The index belongs to the immutable view itself. It cannot alias a reused GPU slot.
    void identify(const TexturePixels &im,ID3D11ShaderResourceView *view) const noexcept {
        if(entries.empty() || (im.width&(im.width-1u)) || (im.height&(im.height-1u)) ||
           im.width>512 || im.height>512 || im.width<16 || im.height<16)return;
        char hash[65]={};
        if(!recvx_sha256_bytes(im.rgba,im.size,hash))return;
        auto it=std::lower_bound(entries.begin(),entries.end(),hash,
            [](const Entry &e,const char *key){return e.key<key;});
        if(it==entries.end() || it->key!=hash || it->width!=im.width || it->height!=im.height)return;
        const unsigned index=static_cast<unsigned>(it-entries.begin());
        if(FAILED(view->SetPrivateData(tag,sizeof(index),&index)))
            std::fputs("Native HD textures: view tag unavailable, using original\n",stderr);
    }
    // Only this boundary changes the cache or switch seen by this frame's draw packets.
    bool begin(ID3D11Device *device,bool active) noexcept {
        if(entries.empty())return false;
        ++frame;
        const bool changed=enabled!=active;
        if(changed || frame==1u)std::fprintf(stderr,"Native HD textures: frame=%llu enabled=%u\n",
            static_cast<unsigned long long>(frame),unsigned(active));
        enabled=active;
        if(!enabled) {
            if(changed) {
                // Cancel only optional reads. An in-flight read may finish but cannot publish into a new epoch.
                {
                    std::lock_guard<std::mutex> lock(mutex);
                    ++epoch;
                    requests.clear();
                    results.clear();
                }
                for(auto &e:entries) {e.color.Reset();e.pending=false;}
                used=0;
            }
            return changed;
        }
        for(unsigned i=0;i<6;++i) {
            Result result;
            {
                std::lock_guard<std::mutex> lock(mutex);
                if(results.empty())break;
                result=std::move(results.front());
                results.pop_front();
            }
            signal.notify_one();
            auto &e=entries[result.index];
            e.pending=false;
            if(frame-e.last>12u)continue;
            if(!upload(device,e,result.bytes)) {
                ++rejected;e.failed=true;
                std::fprintf(stderr,"Native HD textures: fallback key=%s reason=read-hash-format-or-upload\n",e.key.c_str());
            }
        }
        return changed;
    }
    ID3D11ShaderResourceView *color(ID3D11ShaderResourceView *original) noexcept {
        if(!enabled || !original)return original;
        unsigned index=0,size=sizeof(index);
        if(FAILED(original->GetPrivateData(tag,&size,&index)) || size!=sizeof(index) || index>=entries.size())
            return original;
        auto &e=entries[index];
        e.last=frame;
        if(e.color) {
            ++draws;
            if(!e.seen) {
                e.seen=true;++matched;
#ifndef RECVX_DISTRIBUTION
                std::fprintf(stderr,"Native HD match: frame=%llu key=%s\n",static_cast<unsigned long long>(frame),e.key.c_str());
#endif
            }
            return e.color.Get();
        }
        if(!e.failed && !e.pending) {
            try {
                std::lock_guard<std::mutex> lock(mutex);
                if(!stop && requests.size()<192u) {
                    requests.push_back(index);
                    e.pending=true;
                    signal.notify_one();
                }
            } catch(...) { e.failed=true;++rejected; }
        }
        return original;
    }
};
}
