#define NOMINMAX
#include "versions/ps2/runtime/dc_extras.h"
#include "platform/pc/modern/client_paths.h"
#include "host/disc/hash.h"
#include <atomic>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <vector>

namespace {
struct Range {unsigned offset,length;};
struct Span {unsigned dest,offset,length;};
struct Variant {
    int entry;
    unsigned bytes;
    const char *source,*target;
    Span spans[4];
};
#include "dc_variants.inc"
static_assert(sizeof(files)/sizeof(files[0])==RECVX_DC_WESKER_RESULT+1u);
static_assert(files[0].offset==0u && files[0].length<=packBytes);

// Retail only and AI-enhanced packs share a byte-identical model prefix.
constexpr Range retailFiles[]={
    {0u,1189856u},{1189856u,98347u},{1288203u,178265u},
    {1466468u,64927u},{1531395u,1475476u},{3006871u,1401162u}
};
constexpr unsigned retailBytes=4408033u;
constexpr char retailHash[]="63b377408f8324862b811e7a5a8b0d4f248d271b5a9391b5fc14418ae40775d3";
static_assert(retailFiles[0].length==files[0].length && sizeof(retailFiles)==sizeof(files));
std::atomic<unsigned> selection{0};
constexpr unsigned steveBit=1u,weskerBit=2u;

std::vector<unsigned char> read_pack(const wchar_t *name,unsigned bytes,const char *hash,
                                     bool accept_retail=false) noexcept
{
    try {
        const auto path=recvx::paths::asset(name);
        if(path.empty())return {};
        std::ifstream in(path,std::ios::binary|std::ios::ate);
        if(accept_retail && in && in.tellg()==std::streampos(retailBytes)) {
            bytes=retailBytes;
            hash=retailHash;
        }
        if(in && in.tellg()==std::streampos(bytes)) {
            std::vector<unsigned char> data(bytes);
            char digest[65]{};
            in.seekg(0);
            if(in.read(reinterpret_cast<char *>(data.data()),bytes) &&
               recvx_sha256_bytes(data.data(),data.size(),digest) && !std::strcmp(digest,hash))
                return data;
        }
    } catch(...) {}
    std::fputs("Native extras: invalid optional pack, using fallback\n",stderr);
    return {};
}

const std::vector<unsigned char> &pack()
{
    static const auto data=read_pack(L"extras/dreamcast.dcp",packBytes,packHash,true);
    return data;
}

constexpr unsigned duelRoomSize=5929608u;
constexpr char duelBase[]="ae04e8538b92e204719672d7ba36cc0d0d0c34131f0c2f7aa85a33c6951b95e8";
constexpr char duelRoom[]="0f9eb6f7aaf9c4b7e0f044bbc3ffed3c12578fb6e20367080af807da69e79e08";
std::atomic<bool> duelSelected{false};
const std::vector<unsigned char> &duel_pack()
{
    static const auto data=read_pack(L"extras/duel.dcp",10068286u,
        "b132cbaf628e8aa5e6432cef1ecbe04520cd421e6a63c8c671c73172e158b8cd");
    return data;
}

int apply_variant(int entry,unsigned char *data,size_t size)
{
    if(!recvx_dc_steve_enabled())return 1;
    char digest[65]{};
    bool matched=false;
    for(const auto &v:variants) {
        if(v.entry!=entry)continue;
        if(!matched && !recvx_sha256_bytes(data,size,digest))return 0;
        matched=true;
        if(size!=v.bytes || std::strcmp(digest,v.source))continue;
        for(const auto &span:v.spans) {
            if(!span.length)break;
            if(span.dest>size || span.length>size-span.dest ||
               span.offset>files[0].length || span.length>files[0].length-span.offset)return 0;
            std::memcpy(data+span.dest,pack().data()+span.offset,span.length);
        }
        if(!recvx_sha256_bytes(data,size,digest) || std::strcmp(digest,v.target))return 0;
        std::fprintf(stderr,"Native extras: DC Steve %s entry=%d source=%s variant=%s\n",
            entry<0?"SYSTEM":"RDX",entry<0?12:entry,v.source,v.target);
        return 1;
    }
    if(matched)std::fprintf(stderr,"Native extras: unsupported Steve source entry=%d sha256=%s, original retained\n",entry,digest);
    return 1;
}
}

extern "C" int recvx_dc_duel_available(void) {return !duel_pack().empty();}
extern "C" int recvx_dc_duel_enabled(void) {return duelSelected.load();}
extern "C" void recvx_dc_duel_select(int enabled) {duelSelected.store(enabled!=0);}
extern "C" const unsigned char *recvx_dc_duel_room(unsigned entry,const unsigned char *base,
    size_t base_size,size_t *size)
{
    if(!recvx_dc_duel_enabled() || entry!=200u || !base || !size)return nullptr;
    char digest[65]{};
    if(base_size!=7186488u || !recvx_sha256_bytes(base,base_size,digest) ||
       std::strcmp(digest,duelBase)) {
        std::fputs("Native extras: RM9321 requires the US PS2 base, original retained\n",stderr);
        return nullptr;
    }
    const auto &data=duel_pack();
    if(data.empty())return nullptr;
    *size=duelRoomSize;
    return data.data();
}
extern "C" const unsigned char *recvx_dc_duel_adx(int voice,unsigned number,unsigned next_pc,size_t *size)
{
    // Offsets from bhVoiceOn and bhBgmOnEx after consuming 8 and 4 bytes.
    struct Cue {int voice;unsigned id,pc;Range bytes;};
    static constexpr Cue cues[]={
        {1,311,1988,{5929608,91134}}, {1,312,2010,{6020742,46962}},
        {1,217,2036,{6067704,9126}}, {0,110,1970,{6076830,1518174}},
        {0,27,1960,{7595004,2215936}}, {0,27,5200,{7595004,2215936}},
        {0,98,3634,{9810940,257346}}
    };
    if(!size)return nullptr;
    const auto &data=duel_pack();
    for(const auto &cue:cues)
        if(cue.voice==voice && cue.id==number && cue.pc==next_pc &&
           cue.bytes.offset<=data.size() && cue.bytes.length<=data.size()-cue.bytes.offset) {
            *size=cue.bytes.length;
            return data.data()+cue.bytes.offset;
        }
    return nullptr;
}
extern "C" int recvx_dc_available(void) {return !pack().empty();}
extern "C" int recvx_dc_steve_enabled(void) {return (selection.load()&steveBit)!=0u;}
extern "C" const unsigned char *recvx_dc_steve_photo(const unsigned char *base,size_t size,size_t *model_size)
{
    if(!recvx_dc_steve_enabled() || !base || !model_size || size!=132040u)return nullptr;
    char digest[65]{};
    if(!recvx_sha256_bytes(base,size,digest) ||
       std::strcmp(digest,"b0052f6d94f02a47ff0253747bbd677b74aa9ecd6c52881555c872e515db6d15"))
        return nullptr;
    constexpr unsigned mdl=452u;
    static const auto data=read_pack(L"extras/steve-photo.dcp",mdl+256u*256u*4u,
        "124810b22dee539590fdd8cf588531cdaa6a1c207d67473d8ca5b7f5ab430e1c");
    if(data.empty())return nullptr;
    *model_size=mdl;
    return data.data();
}
extern "C" void recvx_dc_select(int steve,int wesker)
{
    const unsigned bits=(steve?steveBit:0u)|(wesker?weskerBit:0u);
    selection.store(bits && recvx_dc_available()?bits:0u);
}
extern "C" int recvx_dc_player(unsigned entry,unsigned char *copy,size_t size)
{
    return entry!=12u || apply_variant(-1,copy,size);
}
extern "C" int recvx_dc_room(unsigned entry,unsigned char *copy,size_t size)
{
    return entry>0x7fffffffu || apply_variant(static_cast<int>(entry),copy,size);
}
extern "C" int recvx_dc_checkpoint_digest(const unsigned char *data,size_t size,char digest[65])
{
    if(!recvx_sha256_bytes(data,size,digest))return 0;
    // The disk checkpoint rebuilds scd0 from durable SAVEFILE fields. It
    // carries no task, PC, room flag, actor, camera or ADX cursor. Both
    // RM9321 initializers reset ev449/450 and ed357 and use the same POS.
    if(size==duelRoomSize && !std::strcmp(digest,duelRoom)) {
        std::memcpy(digest,duelBase,sizeof(duelBase));
        return 1;
    }
    // A full-byte match is mandatory, including events and all unrelated assets.
    // A live toggle does not change the identity of an already installed room.
    for(const auto &v:variants)
        if(v.entry>=0 && size==v.bytes && !std::strcmp(digest,v.target)) {
            std::memcpy(digest,v.source,65);
            break;
        }
    return 1;
}
extern "C" const unsigned char *recvx_dc_image(RecvxDcImage image,unsigned *size)
{
    if(!size || image<RECVX_DC_STATUS || image>RECVX_DC_WESKER_RESULT)return nullptr;
    const bool wesker=image==RECVX_DC_WESKER_CARD || image==RECVX_DC_WESKER_RESULT;
    if(!(selection.load()&(wesker?weskerBit:steveBit)))return nullptr;
    const auto index=static_cast<unsigned>(image);
    const auto &base=pack();
    if(base.size()==retailBytes) {
        static const auto hd=read_pack(L"art/dreamcast/photos.bin",packBytes-files[0].length,
            "16a9300feebae35d9920c595eb44da3a5d677e7ed64c54434d9329d8772fce1b");
        if(!hd.empty()) {
            *size=files[index].length;
            return hd.data()+(files[index].offset-files[0].length);
        }
    }
    const auto &file=base.size()==retailBytes?retailFiles[index]:files[index];
    if(file.offset>base.size() || file.length>base.size()-file.offset)return nullptr;
    *size=file.length;
    return base.data()+file.offset;
}
