// Included in the store's anonymous namespace. A self-contained archive
// wraps one unchanged v1 container. JPEG data is read on demand only.
using HistoryEntry=room_history::Entry;
using HistoryBytes=std::vector<uint8_t>;
namespace history_fs=std::filesystem;
constexpr size_t archive_header=32;
constexpr size_t archive_max=archive_header+kHeaderSize+RECVX_ROOM_CHECKPOINT_BYTES+512+RECVX_STATE_JPEG_LIMIT;
unsigned history_limit=10;
bool history_trim_error=false;
std::string history_rules;

history_fs::path history_path(const RecvxRoomStateInfo &info) {
    wchar_t name[96]{};
    swprintf_s(name,L"%016llx-%016llx-%016llx-%08x.rqz",
        static_cast<unsigned long long>(info.utc_filetime),static_cast<unsigned long long>(info.session_id),
        static_cast<unsigned long long>(info.sequence),info.payload_crc);
    return directory/L"history"/name;
}
bool history_missing(const history_fs::path &path) {
    if(GetFileAttributesW(path.c_str())!=INVALID_FILE_ATTRIBUTES)return false;
    const auto error=GetLastError();
    return error==ERROR_FILE_NOT_FOUND || error==ERROR_PATH_NOT_FOUND;
}
bool history_folder() {
    const auto folder=directory/L"history";
    if(!CreateDirectoryW(folder.c_str(),nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS)return false;
    const auto attributes=GetFileAttributesW(folder.c_str());
    return (attributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT))==FILE_ATTRIBUTE_DIRECTORY;
}
bool valid_note(const std::string &note) {
    return note.empty() || (note.size()<=512 &&
        std::none_of(note.begin(),note.end(),[](unsigned char c){return c<32;}) &&
        MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,note.data(),int(note.size()),nullptr,0)>0);
}
bool history_metadata(HistoryEntry &entry,const HistoryBytes &payload) {
    const auto &m=entry.info.metadata;
    if(payload.size()!=RECVX_ROOM_CHECKPOINT_BYTES || memcmp(payload.data()+0x838,"RXROOM01",8) ||
       payload[8]!=m.player || payload[9]!=m.stage || payload[10]!=m.room ||
       payload[11]!=m.room_case || payload[12]!=m.entry)return false;
    entry.ticks=get32(payload.data()+0x824);
    return true;
}
bool pack_history(const HistoryEntry &entry,const HistoryBytes &payload,const HistoryBytes &jpeg,HistoryBytes &bytes) {
    if(!valid_note(entry.note) || jpeg.size()>RECVX_STATE_JPEG_LIMIT ||
       payload.size()!=RECVX_ROOM_CHECKPOINT_BYTES)return false;
    const auto state=encode_state(entry.info.slot,payload,entry.info);
    bytes.assign(archive_header,0);
    bytes.insert(bytes.end(),state.begin(),state.end());
    bytes.insert(bytes.end(),entry.note.begin(),entry.note.end());
    auto *head=bytes.data();
    memcpy(head,"RQSHIST1",8);
    put32(head+8,uint32_t(state.size()));
    put32(head+12,uint32_t(entry.note.size()));
    put32(head+16,uint32_t(jpeg.size()));
    put32(head+20,entry.info.metadata.outfits|(entry.star?8u:0u));
    put32(head+24,crc32(jpeg.data(),jpeg.size()));
    put32(head+28,crc32(bytes.data(),bytes.size()));
    bytes.insert(bytes.end(),jpeg.begin(),jpeg.end());
    return true;
}
bool unpack_history(HistoryBytes &bytes,size_t extent,HistoryEntry &entry,HistoryBytes &payload,HistoryBytes *jpeg) {
    if(bytes.size()<archive_header || extent>archive_max || memcmp(bytes.data(),"RQSHIST1",8))return false;
    auto *head=bytes.data();
    const size_t state=get32(head+8),note=get32(head+12),photo=get32(head+16);
    const unsigned flags=get32(head+20);
    const size_t prefix=archive_header+state+note;
    if(state!=kHeaderSize+RECVX_ROOM_CHECKPOINT_BYTES || note>512 || photo>RECVX_STATE_JPEG_LIMIT ||
       prefix+photo!=extent || prefix>bytes.size() || flags>15)return false;
    const auto expected=get32(head+28);
    put32(head+28,0);
    const auto actual=crc32(head,prefix);
    put32(head+28,expected);
    if(expected!=actual)return false;
    if(jpeg) {
        if(bytes.size()!=extent || get32(head+24)!=crc32(head+prefix,photo))return false;
        jpeg->assign(head+prefix,head+extent);
    }
    HistoryBytes container(head+archive_header,head+archive_header+state);
    if(decode_state(get32(container.data()+24),container,payload,entry.info,int(flags&7u))!=RECVX_ROOM_STATE_OK ||
       !history_metadata(entry,payload))return false;
    entry.archived=true;
    entry.star=(flags&8u)!=0;
    entry.note.assign(reinterpret_cast<const char *>(head+archive_header+state),note);
    return valid_note(entry.note);
}
bool read_archive(const history_fs::path &path,HistoryEntry &entry,HistoryBytes &payload,
                  HistoryBytes *jpeg=nullptr,HistoryBytes *frozen=nullptr) {
    if(GetFileAttributesW(path.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)return false;
    FileHandle file;
    file.value=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL,nullptr);
    LARGE_INTEGER size{};
    if(file.value==INVALID_HANDLE_VALUE || !GetFileSizeEx(file.value,&size) ||
       size.QuadPart<LONGLONG(archive_header) || size.QuadPart>LONGLONG(archive_max))return false;
    const size_t extent=size_t(size.QuadPart);
    HistoryBytes bytes(jpeg?extent:(std::min)(extent,archive_max-RECVX_STATE_JPEG_LIMIT));
    DWORD received=0;
    if(!ReadFile(file.value,bytes.data(),DWORD(bytes.size()),&received,nullptr) || received!=bytes.size() ||
       !unpack_history(bytes,extent,entry,payload,jpeg))return false;
    if(frozen)*frozen=std::move(bytes);
    return true;
}
bool write_archive(const history_fs::path &path,const HistoryBytes &bytes,bool replace) {
    const auto temp=path.wstring()+L".tmp."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(++temporary_serial);
    FileHandle file;
    file.value=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(file.value==INVALID_HANDLE_VALUE)return false;
    DWORD written=0;
    const bool complete=WriteFile(file.value,bytes.data(),DWORD(bytes.size()),&written,nullptr) &&
        written==bytes.size() && FlushFileBuffers(file.value);
    const bool closed=CloseHandle(file.value)!=FALSE;
    file.value=INVALID_HANDLE_VALUE;
    if(complete && closed && MoveFileExW(temp.c_str(),path.c_str(),
       MOVEFILE_WRITE_THROUGH|(replace?MOVEFILE_REPLACE_EXISTING:0u)))return true;
    DeleteFileW(temp.c_str());
    return false;
}
bool archive_slot(const RecvxRoomStateInfo &old) {
    if(!history_folder())return false;
    const auto path=history_path(old);
    HistoryBytes payload,jpeg,bytes;
    HistoryEntry entry;
    if(!history_missing(path)) {
        if(!read_archive(path,entry,payload,&jpeg) || !same_photo(old,entry.info))return false;
        if(!jpeg.empty())return true;
        jpeg=read_photo(old);
        return jpeg.empty() || (pack_history(entry,payload,jpeg,bytes) && write_archive(path,bytes,true));
    }
    if(read_file(old.slot,payload,entry.info)!=RECVX_ROOM_STATE_OK || !same_photo(old,entry.info) ||
       !history_metadata(entry,payload))return false;
    return pack_history(entry,payload,read_photo(old),bytes) && write_archive(path,bytes,false);
}
bool history_rows(room_history::Reply &reply) {
    HistoryBytes payload;
    auto &rows=reply.rows;
    for(unsigned i=0;i<RECVX_ROOM_STATE_SLOTS;++i) {
        HistoryEntry entry;
        const auto result=read_file(i,payload,entry.info);
        if(result==RECVX_ROOM_STATE_ABSENT)continue;
        if(result!=RECVX_ROOM_STATE_OK || !history_metadata(entry,payload)) {reply.skipped=true;continue;}
        if(std::none_of(rows.begin(),rows.end(),[&](const auto &row){return room_history::same(entry,row);}))
            rows.push_back(std::move(entry));
    }
    const size_t live=rows.size();
    const auto folder=directory/L"history";
    if(!history_missing(folder)) {
        if(!history_folder())return false;
        for(const auto &item:history_fs::directory_iterator(folder)) {
            const auto &path=item.path();
            if(path.extension()!=L".rqz")continue;
            HistoryEntry entry;
            if(!read_archive(path,entry,payload) || path.filename()!=history_path(entry.info).filename()) {
                reply.skipped=true;continue;
            }
            size_t i=0;
            while(i<live && !room_history::same(rows[i],entry))++i;
            if(i==live)rows.push_back(std::move(entry));
            else {
                rows[i].star=entry.star;
                rows[i].note=std::move(entry.note);
            }
        }
    }
    std::sort(rows.begin(),rows.end(),[](const auto &x,const auto &y) {
        const auto &a=x.info,&b=y.info;
        if(a.utc_filetime!=b.utc_filetime)return a.utc_filetime>b.utc_filetime;
        if(a.sequence!=b.sequence)return a.sequence>b.sequence;
        return a.session_id>b.session_id;
    });
    return true;
}
bool remove_archive(const HistoryEntry &expected) {
    const auto path=history_path(expected.info);
    HistoryEntry actual;
    HistoryBytes payload,jpeg;
    return read_archive(path,actual,payload,&jpeg) && room_history::same(expected,actual) &&
        !actual.star && DeleteFileW(path.c_str());
}
bool trim_history() {
    room_history::Reply reply;
    if(!history_rows(reply) || reply.skipped)return false;
    unsigned count=0;
    for(const auto &row:reply.rows)
        if(!row.archived && row.info.automatic && !row.star && recvx_room_state_is_auto(row.info.slot))++count;
    for(const auto &row:reply.rows)
        if(row.archived && row.info.automatic && !row.star && ++count>history_limit && !remove_archive(row))
            return false;
    return true;
}

bool resolve_history(const HistoryEntry &expected,HistoryEntry &actual,HistoryBytes &payload,HistoryBytes *jpeg) {
    const auto path=history_path(expected.info);
    const bool archived=!history_missing(path);
    HistoryEntry copy;
    if(archived && (!history_folder() || !read_archive(path,copy,payload,jpeg) || !room_history::same(expected,copy)))return false;
    if(expected.archived) {
        if(!archived)return false;
        actual=std::move(copy);
    } else {
        if(read_file(expected.info.slot,payload,actual.info)!=RECVX_ROOM_STATE_OK ||
           !room_history::same(expected,actual) || !history_metadata(actual,payload))return false;
        actual.star=copy.star;
        actual.note=std::move(copy.note);
        if(jpeg) {
            auto photo=read_photo(actual.info);
            if(!photo.empty())*jpeg=std::move(photo);
        }
    }
    return actual.star==expected.star && actual.note==expected.note;
}
bool update_history_photo(const RecvxRoomStateInfo &info,const uint8_t *data,size_t size) {
    const auto path=history_path(info);
    HistoryEntry entry;
    HistoryBytes payload,jpeg,bytes;
    if(history_missing(path) || !history_folder() || !read_archive(path,entry,payload,&jpeg) ||
       !same_photo(info,entry.info))return false;
    jpeg.assign(data,data+size);
    return pack_history(entry,payload,jpeg,bytes) && write_archive(path,bytes,true);
}
bool history_action(room_history::Request &request,room_history::Reply &reply) {
    using Action=room_history::Action;
    const auto action=request.action;
    if(action==Action::List)return history_rows(reply);
    if(action==Action::Inspect)
        return read_archive(request.path,request.entry,reply.payload,&reply.jpeg,&request.bundle);
    const auto &expected=request.entry;
    HistoryEntry actual;
    HistoryBytes payload,bytes;
    if(action==Action::Preview)return resolve_history(expected,actual,payload,&reply.jpeg);
    history_fs::create_directories(directory);
    FileHandle lock;
    lock.value=CreateFileW((directory/L".state-store.lock").c_str(),GENERIC_READ|GENERIC_WRITE,0,
        nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_HIDDEN|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
    if(lock.value==INVALID_HANDLE_VALUE || !history_folder())return false;
    if(action==Action::Clear) {
        // Only delete entries that were visible and explicitly confirmed.
        for(const auto &target:request.targets) {
            if(!target.archived || !target.info.automatic || target.star ||
               !resolve_history(target,actual,payload,nullptr) || !remove_archive(target))return false;
        }
        return true;
    }
    if(action==Action::Import) {
        if(!unpack_history(request.bundle,request.bundle.size(),actual,payload,&reply.jpeg) ||
           !room_history::same(actual,expected))return false;
        for(unsigned i=0;i<RECVX_ROOM_STATE_SLOTS;++i) {
            RecvxRoomStateInfo live{};
            HistoryBytes other;
            const auto result=read_file(i,other,live);
            if(result==RECVX_ROOM_STATE_IO || (result==RECVX_ROOM_STATE_OK && same_photo(live,actual.info)))return false;
        }
        actual.star=true;
        return pack_history(actual,payload,reply.jpeg,bytes) && write_archive(history_path(actual.info),bytes,false);
    }
    if(!resolve_history(expected,actual,payload,&reply.jpeg))return false;
    auto path=history_path(actual.info);
    const bool exists=!history_missing(path);
    if(action==Action::DeleteOne) {
        if(actual.star)return false;
        if(exists && !remove_archive(actual))return false;
        if(actual.archived)return true;
        // The live slot was revalidated inside the same writer lock.
        const auto file=slot_path(actual.info.slot);
        if(!DeleteFileW(file.c_str()))return false;
        for(const auto suffix:{L".jpg",L".outfit"}) {
            const auto side=file.wstring()+suffix;
            if(!DeleteFileW(side.c_str()) && GetLastError()!=ERROR_FILE_NOT_FOUND)return false;
        }
        return true;
    }
    if(action==Action::Export) {
        const auto folder=directory/L"exports";
        history_fs::create_directories(folder);
        if(GetFileAttributesW(folder.c_str())&FILE_ATTRIBUTE_REPARSE_POINT)return false;
        const auto filename=path.stem().wstring()+L"-"+std::to_wstring(utc_now())+L".rqz";
        // Notes are local and may contain private text.
        actual.note.clear();
        return pack_history(actual,payload,reply.jpeg,bytes) && write_archive(folder/filename,bytes,false);
    }
    if(action==Action::Star)actual.star=!actual.star;
    else if(action==Action::Note)actual.note=request.note;
    else return false;
    if(!actual.archived && !actual.star && actual.note.empty())
        return !exists || DeleteFileW(path.c_str())!=FALSE;
    return pack_history(actual,payload,reply.jpeg,bytes) && write_archive(path,bytes,exists);
}
} // namespace

namespace room_history {
void policy(unsigned limit,unsigned rules,unsigned enemies,unsigned health) {
    history_limit=limit;
    char text[64]{};
    sprintf_s(text,";rules=%x;enemy=%x;hp=%x",rules,enemies,health);
    history_rules=text;
}
bool trim_failed() {return history_trim_error;}
RecvxRoomStateResult manage(Request &request,Reply &reply) {
    try {
        if(configured && history_action(request,reply))return RECVX_ROOM_STATE_OK;
    } catch(...) {}
    return fail(RECVX_ROOM_STATE_IO,"history action failed or selection changed");
}
RecvxRoomStateResult load(const Entry &entry,uint8_t *out,size_t capacity,size_t &size,RecvxRoomStateInfo &info) {
    try {
        Entry actual;
        HistoryBytes payload;
        if(configured && out && resolve_history(entry,actual,payload,nullptr) && payload.size()<=capacity) {
            memcpy(out,payload.data(),payload.size());
            size=payload.size();info=actual.info;
            return RECVX_ROOM_STATE_OK;
        }
    } catch(...) {}
    return fail(RECVX_ROOM_STATE_IO,"history entry unavailable or changed");
}
}
namespace {
