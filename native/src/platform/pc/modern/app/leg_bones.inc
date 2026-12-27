// LG01 carries the paired knee ends, with UVs in the SR01 skeleton atlas.
struct LegBones {
    std::vector<SteveRemains::Corner> parts[2];

    static LegBones load()
    {
        const auto path=recvx::paths::asset(L"art/models/leg-remains.bin");
        if(!path.empty()) {
            LegBones result;
            if(result.decode(path))return result;
#ifndef RECVX_DISTRIBUTION
            std::fprintf(stderr,"Invalid optional leg remains: %ls\n",path.c_str());
#else
            std::fputs("Invalid optional leg model\n",stderr);
#endif
            return {};
        }
        return {};
    }

    bool decode(const std::filesystem::path &path)
    {
        std::ifstream file(path,std::ios::binary|std::ios::ate);
        if(!file)return false;
        const auto size=static_cast<std::streamoff>(file.tellg());
        if(size<16 || size>16+2*768*20)return false;
        std::vector<uint8_t> data(static_cast<size_t>(size));
        file.seekg(0);
        if(!file.read(reinterpret_cast<char *>(data.data()),static_cast<std::streamsize>(size)) ||
           std::memcmp(data.data(),"LG01",4))return false;
        uint32_t hash=2166136261u,header[3]{};
        std::memcpy(header,data.data()+4,sizeof(header));
        for(size_t i=8;i<data.size();++i)hash=(hash^data[i])*16777619u;
        if(hash!=header[0])return false;
        size_t offset=16;
        for(unsigned side=0;side<2u;++side) {
            const unsigned count=header[1u+side];
            if(!count || count>768u || count%3u || offset+count*20u>data.size())return false;
            parts[side].resize(count);
            std::memcpy(parts[side].data(),data.data()+offset,count*20u);
            offset+=count*20u;
            for(const auto &v:parts[side])
                if(!(v.x>=-1 && v.x<=1 && v.y>=0 && v.y<=1 && v.z>=-1 && v.z<=1 &&
                     v.u>=0 && v.u<=0.5f && v.v>=0 && v.v<=1))return false;
        }
        return offset==data.size();
    }
};

const LegBones &leg_bones()
{
    static const auto bones=LegBones::load();
    return bones;
}
