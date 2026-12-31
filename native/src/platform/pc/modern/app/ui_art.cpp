#define NOMINMAX
#include "platform/pc/modern/app/ui_art.h"
#include "host/disc/hash.h"
#include "versions/ps2/runtime/dc_extras.h"
#include "platform/pc/modern/app/ui_text.h"
#include <windows.h>
#include <share.h>
#include "platform/pc/modern/client_paths.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iterator>
#include <map>
#include <memory>
#include <new>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>

namespace recvx::art {
namespace {
using Microsoft::WRL::ComPtr;
using Path = std::filesystem::path;
// Fixed for this process. Native-only screens and embedded prompts have no PS2 counterpart.
bool replacements = true;

Path locate(const Path &relative)
{
    return recvx::paths::asset(Path(L"art") / relative);
}

struct Apartment {
    HRESULT result=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    ~Apartment(){if(SUCCEEDED(result))CoUninitialize();}
};

bool decode(const Path &path,Image &out,unsigned width,unsigned height,unsigned char *data=nullptr,unsigned size=0)
{
    Apartment com;
    if(FAILED(com.result) && com.result!=RPC_E_CHANGED_MODE)return false;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    ComPtr<IWICFormatConverter> rgba;
    UINT w=0,h=0,count=0;
    GUID type{};
    std::error_code ec;
    if(!width || !height || width>4096u || height>4096u ||
       FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))))return false;
    if(data) {
        if(!size || FAILED(factory->CreateStream(&stream)) || FAILED(stream->InitializeFromMemory(data,size)) ||
           FAILED(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnDemand,&decoder)))return false;
    } else if(std::filesystem::file_size(path,ec)>32u*1024u*1024u || ec ||
       FAILED(factory->CreateDecoderFromFilename(path.c_str(),nullptr,GENERIC_READ,WICDecodeMetadataCacheOnDemand,&decoder)))return false;
    if(FAILED(decoder->GetContainerFormat(&type)) || !IsEqualGUID(type,GUID_ContainerFormatPng) ||
       FAILED(decoder->GetFrameCount(&count)) || count!=1u ||
       FAILED(decoder->GetFrame(0,&frame)) || FAILED(frame->GetSize(&w,&h)) || w!=width || h!=height ||
       FAILED(factory->CreateFormatConverter(&rgba)) ||
       FAILED(rgba->Initialize(frame.Get(),GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,
                               nullptr,0,WICBitmapPaletteTypeCustom)))return false;
    out.bytes.resize(size_t(w)*h*4u);
    if(FAILED(rgba->CopyPixels(nullptr,4u*w,static_cast<UINT>(out.bytes.size()),out.bytes.data())))return false;
    out.width=w;out.height=h;
    return true;
}

std::string key(const TexturePixels &image)
{
    char digest[65]{};
    if(!image.rgba || !image.size || uint64_t(image.width)*image.height*4u!=image.size ||
       !recvx_sha256_bytes(image.rgba,image.size,digest))return {};
    return digest;
}

// The digest and WIC decoder borrow the same complete, bounded file image.
struct InventoryPng {
    std::unique_ptr<uint8_t[]> bytes;
    unsigned size = 0;
};

bool load(const char *tree, const char *group, const std::string &id, Image &out, unsigned w, unsigned h,
          const InventoryPng *png = nullptr)
{
    if (id.size() != 64u) return false;
    const auto relative = Path("textures") / tree / group / (id + ".png");
    if (png) {
        if (embedded_png(png->bytes.get(), png->size, out, w, h)) return true;
    }
    const auto path = locate(relative);
    if (path.empty()) return false;
    if (!png && decode(path, out, w, h)) return true;
#ifndef RECVX_DISTRIBUTION
    std::fprintf(stderr,"UI art: rejected %ls (expected PNG %ux%u), retaining source\n",path.c_str(),w,h);
#else
    std::fputs("Invalid replacement texture, retaining source\n",stderr);
#endif
    return false;
}
}

static bool resource_png(unsigned id,Image &out,unsigned width,unsigned height)
{
    HRSRC info=FindResourceW(nullptr,MAKEINTRESOURCEW(id),MAKEINTRESOURCEW(10));
    HGLOBAL blob=info?LoadResource(nullptr,info):nullptr;
    auto *data=blob?static_cast<unsigned char *>(LockResource(blob)):nullptr;
    return data && embedded_png(data,SizeofResource(nullptr,info),out,width,height);
}

bool travel_banners(Image &out)
{
    return resource_png(204,out,810,888);
}

bool travel_view(unsigned stage,unsigned room,unsigned variant,unsigned position,Image &out)
{
    // tools/assets/make_travel_views.py. The full RM identity includes CASE.
    char id[40]{},digest[65]{};
    const int length=std::snprintf(id,sizeof(id),"travel-v1/RM%u%02u%u/%u",
                                  stage,room,variant,position);
    return length>0 && size_t(length)<sizeof(id) && recvx_sha256_bytes(id,size_t(length),digest) &&
           load("ui","travel",digest,out,480,360);
}

bool manual_plate(unsigned page,Image &out)
{
    // RGB digests generated by tools/assets/make_manual_plates.py.
    static constexpr const char *keys[]={
        "9d6b208c0b8f00928b7b9b950ef915611a73873f0bd490810088c7d7a3930339",
        "1e19fc2683cc392c7d51b1855878085b3ac6be70f0c12c7ff2c8ffbd81d17c5d",
        "8d34b4f9b3930573eb4b796697e330e40f3aada70387daa7f4031803dc6ac547",
        "65caa891340849f3f3579d4f0f5d622e12b9fde3b51f77097088b932f2284683",
        "a9a437a2835d863784d443d8e2e440f0aa1ecf6ad1dd6e67c8287b70f7c6f948",
        "256747fd006ad145a06dac17fe5626cb3d34871fa4dcc42c9ced7c36485631d9",
        "d25e33578749186a275785de75d06126ee5b9a4b6e6983ba4c0483071f6eb689",
        "f723cd598517bbfdfa62dbbfce58bb2fe5ce65110bc26ead77ed54d97b0ca6ec",
    };
    if(page>=std::size(keys))return false;
    if(load("ui","manual",keys[page],out,1776,1176))return true;
    return false;
}

// ITEM1/2[145] ItemSet weapon pages. HUD can appear before the first
// inventory publication and outlive it. Do not borrow its GPU slots.
bool weapon_sheet(bool alternate,Image &out)
{
    return load("ui","inventory",alternate?
        "f8a9cee64448823e8962d945f6fc438680b667d9e6392dad4c458d8e45a1c79a":
        "26dbf7866db5fff97f247148003e646693ed10e42531e0d78bbf8d2b3b9a2d8b",out,2048,2048);
}

bool axe_icon(Image &out)
{
    static const Image icon=[] {
        Image candidate;
        if(!decode(locate("models/steve-axe/inventory.png"),candidate,272,192))return Image{};
        // The supplied icon has a baked (27,29,53) matte and uniform PS2
        // alpha 128. Keep its antialiased edge, not the rectangular matte.
        for(size_t i=0;i<candidate.bytes.size();i+=4u) {
            auto *p=candidate.bytes.data()+i;
            const int distance=std::max({std::abs(int(p[0])-27),std::abs(int(p[1])-29),std::abs(int(p[2])-53)});
            const int coverage=std::clamp(distance-8,0,32);
            p[3]=static_cast<uint8_t>((std::min)(255,(p[3]*coverage+8)/16));
        }
        return candidate;
    }();
    if(icon.bytes.empty())return false;
    out=icon;
    return true;
}

const AxeMesh *axe_mesh()
{
    static AxeMesh mesh{};
    static const bool valid=[] {
        std::ifstream in(locate("models/steve-axe/mesh.bin"),std::ios::binary);
        Image icon;
        if(!axe_icon(icon))return false;
        static_assert(sizeof(AxeMesh)==2616);
        if(!in.read(reinterpret_cast<char *>(&mesh),sizeof(mesh)) || in.peek()!=EOF)return false;
        for(const auto &p:mesh.nodes)for(float v:p)if(!std::isfinite(v) || std::abs(v)>22.0f)return false;
        for(const auto &face:mesh.triangles)for(auto v:face)if(v>=110u)return false;
        return true;
    }();
    return valid?&mesh:nullptr;
}

bool battle_cards(Image &out)
{
    return load("ui","battle-view",
        "7f081574b1e64e0fec267a207e725793735898b297e6b57cad5732c952ba37e2",out,3u*184u*4u,204u*4u);
}

bool embedded_png(unsigned char *data,unsigned size,Image &out,unsigned width,unsigned height)
{
    return data && decode({},out,width,height,data,size);
}

#include "ui_plates.inc"

bool initialize_ui_art(bool enabled)
{
    replacements=enabled;
    return enabled && wide_ready();
}

const wchar_t *condition_label(bool poisoned,bool danger)
{
    return word(poisoned?Word::Poison:danger?Word::Danger:Word::Caution);
}

static bool dc_picture(RecvxDcImage id,Image &image,unsigned width,unsigned height)
{
    unsigned size=0;
    const auto *data=recvx_dc_image(id,&size);
    if(!data)return false;
    // WIC's memory stream takes a mutable pointer. Give it a private buffer.
    std::vector<unsigned char> bytes(data,data+size);
    return embedded_png(bytes.data(),size,image,width,height);
}

static constexpr char inventory_status[] =
    "5d049284a38beca91e1a7a67bcdb588bc27315f589ac62a137e2fa287c70cb58";

static bool dc_portraits(const char *group,const std::string &id,Image &target,const TexturePixels *fallback=nullptr)
{
    const bool inventory=!std::strcmp(group,"inventory") && id==inventory_status;
    const bool battle=!std::strcmp(group,"battle");
    const bool wesker=battle && id=="caeb6b4a3d3ca466c6d7201615c3e8f6c04988574fde90d03f1bd869d804f4b3";
    const bool steve=battle && id=="e63f31b929918d7b12a243023d1497606dab73bfcd4dfecd524ff40f9f38c4a3";
    const auto width=fallback?fallback->width*4u:target.width;
    const auto height=fallback?fallback->height*4u:target.height;
    if((!inventory && !wesker && !steve) || width!=2048u ||
       height!=(wesker?1024u:2048u))return false;
    const unsigned x=inventory?704u:wesker?1424u:32u;
    Image photos;
    if(!dc_picture(inventory?RECVX_DC_STATUS:wesker?RECVX_DC_WESKER_CARD:RECVX_DC_STEVE_CARD,
        photos,inventory?352u:steve?288u:144u,inventory?352u:steve?576u:288u))return false;
    // This edition already contains the DC HD pair. A retail-only DCP
    // must not downgrade it. Older atlases still take the optional overlay.
    if(wesker && !fallback && target.kind==ImageKind::BakedHD &&
       key(target.view())=="05c73569ae2764de0fcfea34d9be6bf43eaeb98b344d9c012c7c621db859669a")return true;
    if(fallback) {
        target.width=width;target.height=height;
        target.bytes.resize(size_t(width)*height*4u);
        for(unsigned y=0;y<height;++y)
            for(unsigned i=0;i<width;++i)
                std::memcpy(target.bytes.data()+4u*(y*width+i),
                    fallback->rgba+4u*((y/4u)*fallback->width+i/4u),4u);
    }
    // Keep the original atlas coverage (GS 128 for Battle, UI 255 for status).
    for(unsigned y=0;y<photos.height;++y) {
        const unsigned row=inventory?y:steve?64u+y+(y>=288u?24u:0u):32u+y+(y>=144u?12u:0u);
        for(unsigned i=0;i<photos.width;++i)
            std::memcpy(target.bytes.data()+4u*(row*target.width+x+i),
                photos.bytes.data()+4u*(y*photos.width+i),3u);
    }
    return true;
}

static const PlateKey *find_plate(const char *group, const std::string &id, const TexturePixels &source)
{
    for (const auto &entry : plate_keys)
        if (id == entry.source && !std::strcmp(entry.group, group) &&
            source.width == entry.width / 4u && source.height == entry.height / 4u)
            return &entry;
    return nullptr;
}

// 缓存候选的摘要和解码必须来自同一份压缩字节。可选资源失败仍走原有回退。
static bool atlas_by_key(const char *group, const std::string &id, TexturePixels &source, Image &storage,
                         const InventoryPng *png = nullptr, bool *complete = nullptr)
{
    storage = {};
    if(!replacements)return false;
    const auto *plate = find_plate(group, id, source);
    if (plate) {
        Image candidate;
        if (compose_plate(*plate, candidate, png)) {
            storage = std::move(candidate);
            const bool overlay = dc_portraits(group, id, storage);
            if (complete && id == inventory_status && recvx_dc_steve_enabled() && !overlay)
                *complete = false;
            source = {storage.width, storage.height, storage.bytes.data(), storage.bytes.size(),
                      source.address_mode, source.source_global_index};
            return true;
        }
        if (complete) *complete = false;
        std::fprintf(stderr,"Native plate: using baked text for %s/%s\n",group,id.c_str());
    }
    if(!std::strcmp(group,"options") && source.width==512u && source.height==512u &&
       id=="9ed23b456b55ba0cec89f5479100402b83dd1556b6e426f1b1c72a472650b8e0" &&
       recvx_ui_japanese_brand() && load("ui","options-jp",id,storage,2048,2048)) {
        storage.kind=ImageKind::BakedHD;
        const auto localized=storage.view();
        source={localized.width,localized.height,localized.rgba,localized.size,source.address_mode,source.source_global_index};
        return true;
    }
    if(source.width>1024u || source.height>1024u)return false;
    if (load("ui", group, id, storage, source.width*4u, source.height*4u, plate ? nullptr : png)) {
        storage.kind=ImageKind::BakedHD;
        dc_portraits(group,id,storage);
    } else {
        if (complete) *complete = false;
        // 高清图缺失时仅按原规则扩展带有可选照片的图集，其他像素仍取自原图。
        if(!dc_portraits(group,id,storage,&source))return false;
    }
    const auto image=storage.view();
    source={image.width,image.height,image.rgba,image.size,source.address_mode,source.source_global_index};
    return true;
}

bool atlas(const char *group, TexturePixels &source, Image &storage)
{
    return atlas_by_key(group, key(source), source, storage);
}

struct InventoryCache {
    struct Identity {
        std::string source, png;
        uint32_t width = 0, height = 0, global_index = 0;
        uint8_t address_mode = 0;

        bool operator==(const Identity &other) const {
            return source == other.source && png == other.png &&
                width == other.width && height == other.height &&
                global_index == other.global_index && address_mode == other.address_mode;
        }
    };
    std::array<Identity, QuadRenderer::inventory_texture_capacity> textures;
    QuadRenderer::MenuPublication publication;
    bool steve = false;
    std::shared_ptr<ResidentTextureBatch> resident;
};

static bool read_inventory_png(const TexturePixels &image, const InventoryCache::Identity &identity,
                               InventoryPng &png, size_t remaining)
{
    if (identity.source.empty()) return false;
    const auto folder = find_plate("inventory", identity.source, image) ? "inventory-clean" : "inventory";
    const auto path = locate(Path("textures") / "ui" / folder / (identity.source + ".png"));
    if (path.empty()) return false;
    // MSVC filebuf splits even binary reads into 4095-byte fread calls.
    // Preserve its sharing mode and check the end on the same open file.
    std::unique_ptr<FILE, decltype(&std::fclose)> file(
        _wfsopen(path.c_str(), L"rb", _SH_DENYNO), &std::fclose);
    if (!file || _fseeki64(file.get(), 0, SEEK_END)) return false;
    const auto size = _ftelli64(file.get());
    if (size <= 0 || size > 32 * 1024 * 1024 || static_cast<size_t>(size) > remaining ||
        _fseeki64(file.get(), 0, SEEK_SET)) return false;

    const auto length = static_cast<unsigned>(size);
    std::unique_ptr<uint8_t[]> bytes(new (std::nothrow) uint8_t[length]);
    if (!bytes || std::fread(bytes.get(), 1, length, file.get()) != length ||
        std::fgetc(file.get()) != EOF || std::ferror(file.get()) || !std::feof(file.get())) return false;
    png.bytes = std::move(bytes);
    png.size = length;
    return true;
}

bool publish_inventory(QuadRenderer &renderer, const TexturePixels *images, unsigned count)
{
    constexpr auto first = QuadRenderer::inventory_texture_slot;
    constexpr auto capacity = QuadRenderer::inventory_texture_capacity;
    if (!count) {
        if (!renderer.texture_batch(first, capacity, nullptr, 0)) return false;
        renderer.inventory_art = {};
        return true;
    }
    if (!images || count > capacity) return false;
#ifndef RECVX_DISTRIBUTION
    using Clock = std::chrono::steady_clock;
    const auto begin = Clock::now();
    Clock::duration source_time{}, read_time{}, png_time{};
#endif
    // 只保留一组设备成品，按槽核对原图、调色板结果和外部文件。没有原游戏指针跨越退场。
    auto next = std::make_shared<InventoryCache>();
    auto &record = next->publication;
    record.language = unsigned(recvx_ui_language());
    record.font_revision = recvx_ui_font_revision();
    next->steve = recvx_dc_steve_enabled() != 0;
    std::array<InventoryPng, capacity> png;
    size_t compressed = 32u * 1024u * 1024u;
    size_t budget = 84u * 1024u * 1024u;
    bool complete = replacements && count == capacity;
    for (unsigned i = 0; i < count; ++i) {
        const auto &image = images[i];
        auto &identity = next->textures[i];
#ifndef RECVX_DISTRIBUTION
        const auto start = Clock::now();
#endif
        identity = {key(image), {}, image.width, image.height, image.source_global_index, image.address_mode};
#ifndef RECVX_DISTRIBUTION
        const auto keyed = Clock::now();
        source_time += keyed - start;
#endif
        // 四倍宽高对应十六倍字节数。超出常规背包预算时仍按原路径显示。
        complete = complete && image.size <= budget / 16u && image.width <= 1024u && image.height <= 1024u &&
            read_inventory_png(image, identity, png[i], compressed);
#ifndef RECVX_DISTRIBUTION
        const auto loaded = Clock::now();
        read_time += loaded - keyed;
#endif
        if (!complete) continue;
        char digest[65]{};
        complete = recvx_sha256_bytes(png[i].bytes.get(), png[i].size, digest) != 0;
#ifndef RECVX_DISTRIBUTION
        png_time += Clock::now() - loaded;
#endif
        if (!complete) continue;
        identity.png = digest;
        compressed -= png[i].size;
        budget -= image.size * 16u;
    }
    const auto &previous = renderer.inventory_cache;
    const bool hit = complete && previous && previous->resident &&
        previous->publication.language == record.language &&
        previous->publication.font_revision == record.font_revision &&
        previous->steve == next->steve && previous->textures == next->textures;
#ifndef RECVX_DISTRIBUTION
    const auto checked = Clock::now();
#endif
    std::array<Image, capacity> storage;
    std::array<TexturePixels, capacity> upload{};
    unsigned reuse_mask = 0;
    if (!hit) {
        for (unsigned i = 0; i < count; ++i) {
            const auto &identity = next->textures[i];
            upload[i] = images[i];
            // 仅复用同槽、同原图和同一份高清文件的纯图片。文字底图和带头像的
            // 状态图仍从干净资源合成，不能把旧语言或旧选项带入新批次。
            const unsigned bit = 1u << i;
            if (complete && previous && previous->resident &&
                (previous->publication.baked_hd & bit) && !(previous->publication.localized & bit) &&
                previous->textures[i] == identity && identity.source != inventory_status &&
                !find_plate("inventory", identity.source, images[i])) {
                record.baked_hd |= bit;
                reuse_mask |= bit;
                continue;
            }
            auto *encoded = identity.png.empty() ? nullptr : &png[i];
            if (!atlas_by_key("inventory", identity.source, upload[i], storage[i], encoded, &complete))
                complete = false;
            if (storage[i].kind == ImageKind::Localized) record.localized |= 1u << i;
            if (storage[i].kind == ImageKind::BakedHD) record.baked_hd |= 1u << i;
        }
    }
#ifndef RECVX_DISTRIBUTION
    const auto prepared = Clock::now();
#endif
    // 先完整上传再发布。原图或临时回退只服务本次打开，下次重新检查。
    if (hit) {
        if (!renderer.bind_resident_textures(first, capacity, *previous->resident)) return false;
        renderer.inventory_art = previous->publication;
    } else {
        if (reuse_mask) {
            if (!renderer.refresh_inventory_textures(upload.data(), count, *previous->resident,
                reuse_mask, next->resident)) return false;
        } else if (!renderer.texture_batch_resident(first, capacity, upload.data(), count, next->resident)) {
            return false;
        }
        renderer.inventory_art = record;
        if (complete && next->steve == (recvx_dc_steve_enabled() != 0) &&
            record.language == unsigned(recvx_ui_language()) && record.font_revision == recvx_ui_font_revision())
            renderer.inventory_cache = std::move(next);
        else {
            complete = false;
            renderer.inventory_cache.reset();
        }
    }
#ifndef RECVX_DISTRIBUTION
    using Milliseconds = std::chrono::duration<double, std::milli>;
    std::fprintf(stderr, "Native inventory publication: cache=%s count=%u check_ms=%.3f prepare_ms=%.3f bind_ms=%.3f "
        "reuse_mask=0x%03x check_source_ms=%.3f check_read_ms=%.3f check_png_ms=%.3f\n",
        hit ? "hit" : complete ? "stored" : "uncached", count, Milliseconds(checked-begin).count(),
        Milliseconds(prepared-checked).count(), Milliseconds(Clock::now()-prepared).count(),
        hit ? (1u << capacity) - 1u : reuse_mask,
        Milliseconds(source_time).count(), Milliseconds(read_time).count(), Milliseconds(png_time).count());
#endif
    return true;
}

bool battle_desk(Image &out)
{
    for(const auto &item:wide_keys)
        if(!std::strcmp(item.group,"battle"))
            return load(item.tree,item.group,item.source,out,item.width,item.height);
    return false;
}

bool battle_dossier(unsigned profile,bool racing,Image &out)
{
    // Only display the identity section. The lower slots describe Battle gear.
    static constexpr const char *ids[]={
        "0002f0ff17a2a6185f71d4c037f31886c92e5caf004ba4e99e25baa41ac4df01",
        "1eae99f468bdcfb95e44ecf1c8361347e4945d8637224f98ca054f12eb00f6cc",
        "e63f31b929918d7b12a243023d1497606dab73bfcd4dfecd524ff40f9f38c4a3",
        "6236fdd443f1b238b9c1d559f703ffc0176b422a7a1bac53dd2cecd21a71644f"
    };
    if(profile>3 || (profile && racing))return false;
    if(profile==3) {
        const char *desk="caeb6b4a3d3ca466c6d7201615c3e8f6c04988574fde90d03f1bd869d804f4b3";
        if(!load("ui","battle",desk,out,2048,1024))return false;
        dc_portraits("battle",desk,out);
        return true;
    }
    const char *id=ids[racing?3u:profile];
    if(!load("ui","battle",id,out,2048,2048))return false;
    if(profile==2)dc_portraits("battle",id,out);
    return true;
}

bool battle_result(unsigned profile,bool racing,Image &out)
{
    if(profile>3 || (profile && racing))return false;
    if(profile==3 && dc_picture(RECVX_DC_WESKER_RESULT,out,1920,1080))return true;
    if(profile==2 && dc_picture(RECVX_DC_STEVE_RESULT,out,1920,1080))return true;
    // Ranking archive order: story, Claire, Chris, Steve, Wesker, racing.
    unsigned index=racing?5u:profile+1;
    for(const auto &item:wide_keys)
        if(!std::strcmp(item.group,"ranking") && index--==0)
            return load(item.tree,item.group,item.source,out,item.width,item.height);
    return false;
}

bool battle_background(const TexturePixels &source,Image &storage)
{
    return replacements && source.width==512u && source.height==256u &&
        load("wide","battle",key(source),storage,1920,1080);
}

bool wallpaper(const char *group,const TexturePixels *pair,Image &storage)
{
    if(!replacements)return false;
    // Both source tiles participate. Never match a reused left half by itself.
    const auto left=key(pair[0]),right=key(pair[1]);
    char digest[65]{};
    const bool two_square=std::strcmp(group,"save")==0 || std::strcmp(group,"options")==0;
    if(left.empty() || right.empty() || pair[0].width!=512u || pair[0].height!=512u ||
       pair[1].height!=512u || pair[1].width!=(two_square ? 512u : 256u) ||
       !recvx_sha256_bytes((left+right).data(),128u,digest))return false;
    if(!std::strcmp(group,"ranking")) {
        if(!std::strcmp(digest,"f099e2d9759996ff3ae9ccc52bccb0e79c1b75da27afe6759714f47cd3ea1db4") &&
            dc_picture(RECVX_DC_STEVE_RESULT,storage,1920,1080))return true;
        if(!std::strcmp(digest,"a5f8fa46936816856abf728a647192f0b9b1a6bcb0a2c47ba78d9c393da6f47a") &&
            dc_picture(RECVX_DC_WESKER_RESULT,storage,1920,1080))return true;
    }
    return load("wide",group,digest,storage,1920,1080);
}

bool startup_brand(Image &out)
{
    return decode(locate("textures/wide/startup/alexpad-works.png"),out,1920,1080);
}

bool startup_background(const TexturePixels &source,Image &out)
{
    return replacements && key(source)=="ccb058b56121154d15c1f50bcdb1998f9e10a91be1e0557603f8b5f9a0a3006d" &&
        decode(locate("textures/wide/startup/warning.png"),out,1920,1080);
}

bool startup(const TexturePixels &source,Image &out)
{
    const auto id=key(source);
    return replacements && (load("wide","startup",id,out,1920,1080) ||
           load("wide","adv",id,out,1920,1080));
}

bool title(QuadRenderer &renderer,const TexturePixels &source,std::vector<uint8_t> &voice)
{
    voice.clear();
    if(!replacements)return release_title(renderer);
    const auto id=key(source);
    Image background,west,east;
    if(id!="435d1f626f4656d213c3361826bc7ada860c230fbc615b3c7412bd7fd195d330" ||
       !load("wide","title",id,background,1920,1080) ||
       !load("ui","title-us",id,west,1180,480))return release_title(renderer);
    unsigned count=2;
    if(load("ui","title-jp",id,east,1180,480)) {
        const auto path=locate(L"audio/title/title-jp.adx");
        std::ifstream file(path,std::ios::binary);
        std::vector<uint8_t> data(191322u);
        char digest[65]{};
        if(file && file.read(reinterpret_cast<char *>(data.data()),191322) &&
           file.peek()==std::char_traits<char>::eof() &&
           recvx_sha256_bytes(data.data(),data.size(),digest) &&
           !std::strcmp(digest,"88d6a0c261c0ae9fb2a47be43db92f667b153e675003cbc4234583e14efb1aaa")) {
            voice=std::move(data);
            count=3;
        } else std::fputs("UI art: Japanese Title ADX absent or invalid, keeping US pair\n",stderr);
    }
    const TexturePixels images[]={background.view(),west.view(),east.view()};
    return renderer.texture_batch(QuadRenderer::title_art_slot,3u,images,count);
}

bool release_title(QuadRenderer &renderer)
{
    return renderer.texture_batch(QuadRenderer::title_art_slot,3u,nullptr,0u);
}
} // namespace recvx::art
