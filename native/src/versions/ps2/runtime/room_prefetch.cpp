#include "versions/ps2/runtime/room_prefetch.h"
#include "versions/ps2/runtime/dc_extras.h"
#include "versions/ps2/cri/adxf.h"
#include "versions/ps2/runtime/room_catalog.h"
#include "versions/ps2/runtime/expand.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <future>
#include <list>
#include <memory>
#include <new>
#include <set>
#include <vector>

namespace {
constexpr size_t cache_limit=32u*1024u*1024u,read_budget=64u*1024u;
constexpr size_t speculative_limit=16u*1024u*1024u;
struct Job { unsigned entry,depth,room_case; uint64_t epoch; };
struct Prepared {
    Job job{};unsigned compressed=0;std::vector<unsigned char> bytes;
    std::vector<unsigned> neighbors;
    std::vector<RecvxRoomPrefetchLight> lights;
};
static uint32_t read_u32(const unsigned char *p)
{
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
static float read_f32(const unsigned char *p)
{
    uint32_t bits = read_u32(p); float value = 0; std::memcpy(&value, &bits, sizeof(value)); return value;
}
void summarize_lights(const RecvxRoomResourceView &view, std::vector<RecvxRoomPrefetchLight> &out)
{
    if (view.root_offset >= view.size || view.root_offset + 0x40u > view.size) return;
    const unsigned ordinary = (std::min)(view.counts[1], 256u);
    const unsigned events = (std::min)(view.counts[13], 256u - ordinary);
    out.reserve(ordinary + events);
    for (unsigned i = 0; i < ordinary + events; ++i) {
        const unsigned table_offset = i < ordinary ? 4u : 0x3cu;
        const unsigned index = i < ordinary ? i : i - ordinary;
        const unsigned offset = read_u32(view.data + view.root_offset + table_offset);
        if (!offset || size_t(offset) + size_t(index + 1u) * 0xe0u > view.size) continue;
        const unsigned char *raw = view.data + offset + size_t(index) * 0xe0u;
        RecvxRoomPrefetchLight light{};
        light.flags = read_u32(raw + 0x00u); light.source = read_u32(raw + 0x18u);
        light.position[0] = read_f32(raw + 0x1cu); light.position[1] = read_f32(raw + 0x20u); light.position[2] = read_f32(raw + 0x24u);
        light.rgb[0] = read_f32(raw + 0x4cu); light.rgb[1] = read_f32(raw + 0x50u); light.rgb[2] = read_f32(raw + 0x54u);
        light.near_range = read_f32(raw + 0x58u); light.far_range = read_f32(raw + 0x5cu);
        if (std::isfinite(light.position[0]) && std::isfinite(light.position[1]) && std::isfinite(light.position[2]) &&
            std::isfinite(light.rgb[0]) && std::isfinite(light.rgb[1]) && std::isfinite(light.rgb[2]) &&
            std::isfinite(light.near_range) && std::isfinite(light.far_range)) out.push_back(light);
    }
}
std::vector<unsigned> neighbors(const RecvxRoomResourceView &view,unsigned room_case)
{
    const size_t count=size_t(view.counts[6])+view.counts[7]+view.counts[8];
    if(count>8192)return {};
    std::vector<RecvxRoomCollisionRecord> storage(count);
    RecvxRoomCollisionView collision{};char error[192]{};
    if(recvx_room_bind_collision(&view,storage.data(),count,&collision,error,sizeof(error)))return {};
    std::vector<unsigned> result;
    for(unsigned i=0;i<collision.counts[1];++i) {
        const auto &r=collision.records[1][i];unsigned entry=0;const char *name=nullptr;
        if(r.type || !recvx_room_catalog_find(r.parameters[0],r.parameters[1],room_case,&entry,&name))continue;
        if(std::find(result.begin(),result.end(),entry)==result.end())result.push_back(entry);
    }
    return result;
}
bool entry_range(RecvxDisc *disc,unsigned index,RecvxRange &entry)
{
    RecvxRange range{};RecvxAfs archive{};
    return disc && recvx_disc_find(disc,"RDX_LNK.AFS",&range) && recvx_afs_open(disc,range,&archive) &&
        recvx_afs_entry(disc,&archive,index,&entry) && entry.size && entry.size<=64u*1024u*1024u;
}
Prepared expand_job(Job job,std::vector<unsigned char> compressed)
{
    Prepared out;out.job=job;out.compressed=unsigned(compressed.size());
    unsigned char *bytes=nullptr;size_t size=0,consumed=0;char error[192]{};
    if(!recvx_expand(compressed.data(),compressed.size(),speculative_limit,&bytes,&size,&consumed,error,sizeof(error)))return out;
    std::unique_ptr<unsigned char,decltype(&recvx_expand_free)> owner(bytes,recvx_expand_free);
    RecvxRoomResourceView view{};
    if(consumed!=compressed.size() || recvx_room_parse(bytes,size,&view,error,sizeof(error)))return out;
    out.neighbors=neighbors(view,job.room_case);summarize_lights(view,out.lights);out.bytes.assign(bytes,bytes+size);
    return out;
}
}
struct RecvxRoomPrefetch {
    RecvxDisc *disc=nullptr;bool enabled=true;uint64_t epoch=0;
    std::deque<Job> queue;std::set<unsigned> visited;
    std::list<Prepared> cache;std::future<Prepared> worker;
    Job reading{};RecvxRange range{};std::vector<unsigned char> compressed;size_t offset=0;
    RecvxRoomPrefetchStats stats{};
};
struct RecvxRoomDemand {
    RecvxRoomPrefetch *prefetch=nullptr;
    unsigned entry=0,compressed_size=0;
    std::vector<unsigned char> compressed;
    unsigned char *expanded=nullptr;size_t size=0;
    ADXF read_handle=nullptr;
    bool variant_ready=false,duel=false;
    const char *read_failure=nullptr;
    ~RecvxRoomDemand(){
        if(read_handle){ADXF_Stop(read_handle);ADXF_Close(read_handle);}
        recvx_expand_free(expanded);
    }
};
namespace {
void retain(RecvxRoomPrefetch &s,Prepared value)
{
    if(value.bytes.empty() || value.bytes.capacity()>cache_limit)return;
    auto prior=std::find_if(s.cache.begin(),s.cache.end(),[&](const Prepared &p){return p.job.entry==value.job.entry;});
    // Allocate the list node before changing existing cache accounting.
    s.cache.push_back(std::move(value));
    s.stats.retained_bytes+=s.cache.back().bytes.capacity();
    if(prior!=s.cache.end()) {
        s.cache.back().job.depth=std::min(s.cache.back().job.depth,prior->job.depth);
        s.stats.retained_bytes-=prior->bytes.capacity();s.cache.erase(prior);
    }
    while(s.cache.size()>4 || s.stats.retained_bytes>cache_limit) {
        // Preserve current/demand and direct neighbors before second-hop data.
        // The list order breaks equal-distance ties by least-recent use.
        auto victim=std::max_element(s.cache.begin(),s.cache.end(),
            [](const Prepared &a,const Prepared &b){return a.job.depth<b.job.depth;});
        s.stats.retained_bytes-=victim->bytes.capacity();s.cache.erase(victim);
    }
}
void enqueue(RecvxRoomPrefetch &s,const std::vector<unsigned> &entries,unsigned depth,unsigned room_case)
{
    if(depth>2)return;
    for(unsigned entry:entries) {
        if(s.visited.size()>=5)break; // Current room plus four candidates.
        if(s.visited.insert(entry).second) {
            for(auto &p:s.cache)if(p.job.entry==entry)p.job.depth=std::min(p.job.depth,depth);
            s.queue.push_back({entry,depth,room_case,s.epoch});
        }
    }
}
void collect(RecvxRoomPrefetch &s) noexcept
{
    try {
    if(!s.worker.valid() || s.worker.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return;
    Prepared out=s.worker.get();
    if(out.job.epoch!=s.epoch || out.bytes.empty()){++s.stats.discarded;return;}
    enqueue(s,out.neighbors,out.job.depth+1,out.job.room_case);++s.stats.prepared;
    std::fprintf(stderr,"Room prefetch prepared: entry=%u depth=%u bytes=%zu epoch=%llu owner=immutable-RDX\n",
        out.job.entry,out.job.depth,out.bytes.size(),static_cast<unsigned long long>(s.epoch));
    retain(s,std::move(out));
    } catch(...) { ++s.stats.discarded; }
}
}
extern "C" RecvxRoomPrefetch *recvx_room_prefetch_create(RecvxDisc *disc)
{
    if(!disc)return nullptr;
    try {
        auto s=std::make_unique<RecvxRoomPrefetch>();s->disc=disc;
        char *value=nullptr;size_t length=0;
        if(!_dupenv_s(&value,&length,"RECVX_ROOM_PREFETCH") && value)
            s->enabled=std::strcmp(value,"0")!=0;
        std::free(value);return s.release();
    } catch(...) { return nullptr; }
}
extern "C" void recvx_room_prefetch_destroy(RecvxRoomPrefetch *s)
{
    // future joins before its compressed bytes are destroyed; it never borrows disc/game state.
    delete s;
}
extern "C" int recvx_room_prefetch_entry_size(RecvxRoomPrefetch *s,unsigned index,unsigned *size,
    char *error,size_t error_size)
{
    RecvxRange entry{};
    if (!s || !size || !entry_range(s->disc,index,entry)) {
        if(error && error_size)std::snprintf(error,error_size,"room demand entry extent unavailable");
        return 0;
    }
    *size=static_cast<unsigned>(entry.size); // entry_range limits to64MiB.
    return 1;
}
extern "C" unsigned recvx_room_demand_source_size(const RecvxRoomDemand *d)
{
    return d ? d->compressed_size : 0u;
}
static RecvxRoomDemand *demand_request(RecvxRoomPrefetch *s,unsigned index,bool asynchronous,
    int checkpoint,char *error,size_t error_size)
{
    if(!s)return nullptr;
    try {
        unsigned canonical_size=0;
        if(!recvx_room_prefetch_entry_size(s,index,&canonical_size,error,error_size))return nullptr;
        collect(*s);
        auto demand=std::make_unique<RecvxRoomDemand>();
        demand->prefetch=s;demand->entry=index;
        auto hit=std::find_if(s->cache.begin(),s->cache.end(),[&](const Prepared &p){return p.job.entry==index;});
        if(hit!=s->cache.end() && hit->compressed==canonical_size) {
            demand->expanded=static_cast<unsigned char *>(std::malloc(hit->bytes.size()));
            if(!demand->expanded)throw std::bad_alloc();
            std::memcpy(demand->expanded,hit->bytes.data(),hit->bytes.size());
            demand->size=hit->bytes.size();demand->compressed_size=hit->compressed;
            ++s->stats.hits;hit->job.depth=0;s->cache.splice(s->cache.end(),s->cache,hit);
        } else {
            ++s->stats.misses;RecvxRange entry{};
            if(!entry_range(s->disc,index,entry)) {
                if(error && error_size)std::snprintf(error,error_size,"room demand entry unavailable");
                return nullptr;
            }
            demand->compressed_size=canonical_size;
            if(asynchronous) {
                // Own the submitted buffer/handle even if admission later rejects.
                const size_t capacity=(size_t(canonical_size)+2047u)&~size_t(2047u);
                demand->compressed.resize(capacity);
                demand->read_handle=ADXF_OpenRange(entry);
                if(!demand->read_handle) demand->read_failure="room demand ADXF open required";
                else {
                    const int sectors=ADXF_GetFsizeSct(demand->read_handle);
                    if(sectors<=0 || size_t(sectors)*2048u!=capacity ||
                        recvx_adxf_read_asset(demand->read_handle,sectors,
                            demand->compressed.data(),capacity,checkpoint)!=sectors)
                        demand->read_failure="room demand ADXF submit required";
                }
            } else {
                demand->compressed.resize(size_t(entry.size));
                if(!recvx_disc_read(s->disc,entry,0,demand->compressed.data(),demand->compressed.size())) {
                    if(error && error_size)std::snprintf(error,error_size,"room demand read failed");
                    return nullptr;
                }
            }
        }
        return demand.release();
    } catch(...) {
        if(error && error_size)std::snprintf(error,error_size,"room demand allocation failed");
        return nullptr;
    }
}
extern "C" RecvxRoomDemand *recvx_room_demand_request(RecvxRoomPrefetch *s,unsigned index,
    char *error,size_t error_size)
{ return demand_request(s,index,false,0,error,error_size); }
extern "C" RecvxRoomDemand *recvx_room_demand_request_async(RecvxRoomPrefetch *s,unsigned index,
    char *error,size_t error_size)
{ return demand_request(s,index,true,0,error,error_size); }
extern "C" RecvxRoomDemand *recvx_room_demand_request_checkpoint(RecvxRoomPrefetch *s,unsigned index,
    char *error,size_t error_size)
{ return demand_request(s,index,true,1,error,error_size); }
extern "C" int recvx_room_demand_waiting(const RecvxRoomDemand *d)
{
    // Reading status must not retire the handle or resize the demand buffer.
    return d && d->read_handle && ADXF_GetStat(d->read_handle)==ADXF_STAT_READING;
}
extern "C" int recvx_room_demand_read_status(RecvxRoomDemand *d,char *error,size_t error_size)
{
    if(!d)return -1;
    if(!d->read_failure && d->read_handle) {
        const int status=ADXF_GetStat(d->read_handle);
        if(status==ADXF_STAT_READING)return 1;
        if(status!=ADXF_STAT_READEND)d->read_failure="room demand ADXF completion required";
        else {
            ADXF_Close(d->read_handle);d->read_handle=nullptr;
            // Sector padding never becomes compressed input.
            d->compressed.resize(d->compressed_size);
        }
    }
    if(d->read_failure) {
        if(error && error_size)std::snprintf(error,error_size,"%s",d->read_failure);
        return -1;
    }
    return 0;
}
extern "C" int recvx_room_demand_expand(RecvxRoomDemand *d,unsigned char **expanded,
    size_t *size,unsigned *compressed_size,char *error,size_t error_size)
{
    if(!d || !expanded || *expanded || !size || !compressed_size)return 0;
    if(recvx_room_demand_read_status(d,error,error_size)!=0)return 0;
    if(!d->expanded) {
        size_t consumed=0;
        if(!recvx_expand(d->compressed.data(),d->compressed.size(),64u*1024u*1024u,
            &d->expanded,&d->size,&consumed,error,error_size))return 0;
        if(consumed!=d->compressed.size()) {
            recvx_expand_free(d->expanded);d->expanded=nullptr;d->size=0;
            if(error && error_size)std::snprintf(error,error_size,"room demand compressed suffix rejected");
            return 0;
        }
        RecvxRoomResourceView view{};char cache_error[192]{};
        // Optional retention never rejects accepted demand bytes.
        try {if(d->prefetch->enabled && d->size<=cache_limit &&
            !recvx_room_parse(d->expanded,d->size,&view,cache_error,sizeof(cache_error))) {
            Prepared ready;ready.job.entry=d->entry;ready.compressed=d->compressed_size;
            ready.bytes.assign(d->expanded,d->expanded+d->size);summarize_lights(view,ready.lights);retain(*d->prefetch,std::move(ready));
        }} catch(...) {++d->prefetch->stats.discarded;}
        std::vector<unsigned char>().swap(d->compressed);
    }
    // Keep the speculative cache canonical. The first successful expansion
    // fixes this demand's appearance until take/destroy, including door waits.
    if(!d->variant_ready) {
        if(!recvx_dc_room(d->entry,d->expanded,d->size)) {
            d->read_failure="DC room appearance identity rejected";
            if(error && error_size)std::snprintf(error,error_size,"%s",d->read_failure);
            return 0;
        }
        size_t alternate_size=0;
        if(const auto *alternate=recvx_dc_duel_room(d->entry,d->expanded,d->size,&alternate_size)) {
            // The cache remains PS2. Commit only a complete private copy,
            // before preflight, door staging or an event can borrow it.
            auto *copy=static_cast<unsigned char *>(std::malloc(alternate_size));
            if(copy) {
                std::memcpy(copy,alternate,alternate_size);
                recvx_expand_free(d->expanded);
                d->expanded=copy;d->size=alternate_size;d->duel=true;
            } else std::fputs("Native extras: RM9321 allocation failed, original retained\n",stderr);
        }
        d->variant_ready=true;
    }
    *expanded=d->expanded;*size=d->size;*compressed_size=d->compressed_size;
    return 1;
}
extern "C" int recvx_room_demand_is_duel(const RecvxRoomDemand *d)
{
    return d && d->expanded && d->variant_ready && d->duel;
}
extern "C" unsigned char *recvx_room_demand_take(RecvxRoomDemand *d)
{
    if(!d)return nullptr;
    auto bytes=d->expanded;d->expanded=nullptr;d->size=0;return bytes;
}
extern "C" void recvx_room_demand_destroy(RecvxRoomDemand *d){delete d;}
extern "C" int recvx_room_prefetch_read(RecvxRoomPrefetch *s,unsigned index,
    unsigned char **expanded,size_t *size,unsigned *compressed_size,char *error,size_t error_size)
{
    if(!s || !expanded || *expanded || !size || !compressed_size)return 0;
    const auto start=std::chrono::steady_clock::now();
    std::unique_ptr<RecvxRoomDemand> d(recvx_room_demand_request(s,index,error,error_size));
    if(!d || !recvx_room_demand_expand(d.get(),expanded,size,compressed_size,error,error_size))return 0;
    *expanded=recvx_room_demand_take(d.get());
    std::fprintf(stderr,"Room resource read: entry=%u bytes=%zu ms=%.3f owner=immutable-demand\n",index,*size,
        std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
    return 1;
}
extern "C" void recvx_room_prefetch_seed(RecvxRoomPrefetch *s,const RecvxRoomResourceView *room,
    unsigned stage,unsigned number,unsigned room_case)
{
    if(!s || !s->enabled || !room)return;
    try {
    ++s->epoch;s->queue.clear();s->visited.clear();s->compressed.clear();s->offset=0;
    for(auto &p:s->cache)p.job.depth=3;
    unsigned current=0;const char *name=nullptr;
    if(recvx_room_catalog_find(stage,number,room_case,&current,&name)) {
        s->visited.insert(current);
        for(auto &p:s->cache)if(p.job.entry==current)p.job.depth=0;
    }
    enqueue(*s,neighbors(*room,room_case),1,room_case);
    std::fprintf(stderr,"Room prefetch seeded: room=%u/%u/%u candidates=%zu depth=2 cache_limit=%zu read_budget=%zu\n",
        stage,number,room_case,s->queue.size(),cache_limit,read_budget);
    } catch(...) { s->queue.clear();s->compressed.clear();s->offset=0;++s->stats.discarded; }
}
extern "C" void recvx_room_prefetch_pump(RecvxRoomPrefetch *s)
{
    if(!s || !s->enabled)return;
    try {
    collect(*s);if(s->worker.valid())return;
    if(s->compressed.empty()) {
        if(s->queue.empty())return;
        s->reading=s->queue.front();s->queue.pop_front();
        auto cached=std::find_if(s->cache.begin(),s->cache.end(),[&](const Prepared &p){return p.job.entry==s->reading.entry;});
        if(cached!=s->cache.end()) {
            RecvxRoomResourceView view{};char error[128]{};
            if(!recvx_room_parse(cached->bytes.data(),cached->bytes.size(),&view,error,sizeof(error)))
                enqueue(*s,neighbors(view,s->reading.room_case),s->reading.depth+1,s->reading.room_case);
            return;
        }
        // Never alter the production reader's error on speculative failure.
        char saved[sizeof(s->disc->error)];std::memcpy(saved,s->disc->error,sizeof(saved));
        const bool found=entry_range(s->disc,s->reading.entry,s->range);
        std::memcpy(s->disc->error,saved,sizeof(saved));
        if(!found || s->range.size>8u*1024u*1024u){++s->stats.discarded;return;}
        s->compressed.resize(size_t(s->range.size));s->offset=0;
    }
    const size_t bytes=std::min(read_budget,s->compressed.size()-s->offset);
    char saved[sizeof(s->disc->error)];std::memcpy(saved,s->disc->error,sizeof(saved));
    const int read=recvx_disc_read(s->disc,s->range,s->offset,s->compressed.data()+s->offset,bytes);
    std::memcpy(s->disc->error,saved,sizeof(saved));
    if(!read){s->compressed.clear();s->offset=0;++s->stats.discarded;return;}
    s->offset+=bytes;s->stats.pump_bytes+=bytes;
    if(s->offset==s->compressed.size()) {
        s->worker=std::async(std::launch::async,expand_job,s->reading,std::move(s->compressed));
        s->compressed.clear();s->offset=0;
    }
    } catch(...) { s->compressed.clear();s->offset=0;++s->stats.discarded; }
}
extern "C" int recvx_room_prefetch_light_summary(RecvxRoomPrefetch *s, unsigned entry,
    const RecvxRoomPrefetchLight **lights, unsigned *count)
{
    if (!s || !lights || !count) return 0;
    collect(*s);
    auto found = std::find_if(s->cache.begin(), s->cache.end(),
        [&](const Prepared &p) { return p.job.entry == entry; });
    if (found == s->cache.end() || found->lights.empty()) { *lights = nullptr; *count = 0; return 0; }
    *lights = found->lights.data(); *count = static_cast<unsigned>(found->lights.size());
    found->job.depth = 0; s->cache.splice(s->cache.end(), s->cache, found);
    return 1;
}
extern "C" void recvx_room_prefetch_stats(RecvxRoomPrefetch *s,RecvxRoomPrefetchStats *stats)
{
    if(!s || !stats)return;collect(*s);*stats=s->stats;
    stats->entries=unsigned(s->cache.size());stats->working=unsigned(s->worker.valid());
    stats->pending=unsigned(s->queue.size())+stats->working+unsigned(!s->compressed.empty());
}
