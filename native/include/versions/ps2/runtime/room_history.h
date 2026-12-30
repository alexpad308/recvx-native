#pragma once
#include "room_state_store.h"
#include <string>
#include <vector>

// Values cross the serial IO boundary. A row index never names a save.
namespace room_history {
struct Entry {
    RecvxRoomStateInfo info{};
    uint32_t ticks=0;
    bool archived=false,star=false;
    std::string note;
};
enum class Action { None, List, Preview, Star, Note, DeleteOne, Clear, Export, Inspect, Import };
struct Request {
    Action action=Action::None;
    Entry entry;
    std::string note;
    std::wstring path;
    std::vector<uint8_t> bundle;
    std::vector<Entry> targets;
};
struct Reply {
    std::vector<Entry> rows;
    std::vector<uint8_t> jpeg,payload;
    bool skipped=false;
};
inline bool same(const Entry &a,const Entry &b) {
    const auto &x=a.info,&y=b.info;
    return x.sequence==y.sequence && x.session_id==y.session_id &&
        x.utc_filetime==y.utc_filetime && x.payload_crc==y.payload_crc;
}
// All calls below use the configured store on its existing single worker.
RecvxRoomStateResult manage(Request &request,Reply &reply);
RecvxRoomStateResult load(const Entry &entry,uint8_t *out,size_t capacity,size_t &size,RecvxRoomStateInfo &info);
void policy(unsigned limit,unsigned rules,unsigned enemies,unsigned health);
bool trim_failed();
}
