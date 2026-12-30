#include "versions/ps2/runtime/room_state_store.h"

#include "versions/ps2/runtime/room_history.h"
#include "versions/ps2/runtime/room_checkpoint.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <limits>
#include <string>
#include <vector>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include "wardrobe_store.h"

namespace {
constexpr uint32_t kVersion = 1;
constexpr size_t kHeaderSize = 320;
constexpr size_t kMaximumPayload = 1024u * 1024u;
constexpr size_t kHeaderCrcOffset = 28;
constexpr size_t kBaselineOffset = 80, kSourceOffset = 145, kBuildOffset = 242;
const uint8_t kMagic[8] = {'R', 'E', 'C', 'V', 'X', 'R', 'Q', 'S'};
const char kBuildIdentity[] = "native-room-state " __DATE__ " " __TIME__;
static_assert(sizeof(kBuildIdentity) <= 65, "room state build identity exceeds its disk field");
std::filesystem::path directory;
std::wstring directory_text;
std::string baseline, source_identity;
uint64_t session_id;
uint64_t temporary_serial;
bool configured;
const char *last_error = "room state store is not configured";

RecvxRoomStateResult fail(RecvxRoomStateResult result, const char *reason)
{
    last_error = reason;
    return result;
}
uint32_t crc32(const uint8_t *data, size_t size)
{
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return crc ^ 0xffffffffu;
}
void put32(uint8_t *out, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) out[i] = static_cast<uint8_t>(value >> (i * 8u));
}
void put64(uint8_t *out, uint64_t value)
{
    for (unsigned i = 0; i < 8; ++i) out[i] = static_cast<uint8_t>(value >> (i * 8u));
}
uint32_t get32(const uint8_t *in)
{
    uint32_t value = 0;
    for (unsigned i = 0; i < 4; ++i) value |= static_cast<uint32_t>(in[i]) << (i * 8u);
    return value;
}
uint64_t get64(const uint8_t *in)
{
    uint64_t value = 0;
    for (unsigned i = 0; i < 8; ++i) value |= static_cast<uint64_t>(in[i]) << (i * 8u);
    return value;
}
uint64_t utc_now()
{
    FILETIME now = {};
    GetSystemTimePreciseAsFileTime(&now);
    return (static_cast<uint64_t>(now.dwHighDateTime) << 32) | now.dwLowDateTime;
}
bool valid_identity(const char *text)
{
    if (!text) return false;
    const size_t length = strnlen_s(text, 65);
    if (length != 40 && length != 64) return false;
    for (size_t i = 0; i < length; ++i)
        if (!((text[i] >= '0' && text[i] <= '9') || (text[i] >= 'a' && text[i] <= 'f')))
            return false;
    return true;
}
std::filesystem::path slot_path(unsigned slot)
{
    return directory / (L"state" + std::to_wstring(slot) + L".rqs");
}
struct FileHandle {
    HANDLE value = INVALID_HANDLE_VALUE;
    ~FileHandle() { if (value != INVALID_HANDLE_VALUE) CloseHandle(value); }
};
bool zero_span(const uint8_t *data, size_t count)
{
    return std::all_of(data, data + count, [](uint8_t byte) { return byte == 0; });
}
bool fixed_text(const uint8_t *data, size_t count)
{
    const auto *end = static_cast<const uint8_t *>(memchr(data, 0, count));
    return end && end != data && zero_span(end, static_cast<size_t>(data + count - end));
}

/* Fully stage the container, including payload CRC, before publishing anything.
 * This also makes catalog/latest independent of a mutable cursor sidecar. */
RecvxRoomStateResult decode_state(unsigned slot,std::vector<uint8_t> &data,
    std::vector<uint8_t> &payload,RecvxRoomStateInfo &info,int outfit)
{
    if(data.size()<kHeaderSize || data.size()>kHeaderSize+kMaximumPayload || slot>=RECVX_ROOM_STATE_SLOTS)
        return fail(RECVX_ROOM_STATE_DAMAGED,"invalid room state extent");
    const uint8_t *h = data.data();
    if (!std::equal(kMagic, kMagic + sizeof(kMagic), h))
        return fail(RECVX_ROOM_STATE_DAMAGED, "room state magic is invalid");
    if (get32(h + 8) != kVersion || get32(h + 12) != kHeaderSize)
        return fail(RECVX_ROOM_STATE_INCOMPATIBLE, "room state container schema is unsupported");
    const uint32_t expected_header_crc = get32(h + kHeaderCrcOffset);
    put32(data.data() + kHeaderCrcOffset, 0);
    if (crc32(h, kHeaderSize) != expected_header_crc)
        return fail(RECVX_ROOM_STATE_DAMAGED, "room state header checksum differs");
    const uint32_t size = get32(h + 16), automatic = get32(h + 20);
    // Legacy v1 autosaves in 7 remain readable by number, outside the new FIFO.
    if (!size || size > kMaximumPayload || data.size() != kHeaderSize + size ||
        automatic > 1u || get32(h + 24) != slot ||
        (automatic && slot != 7u && !recvx_room_state_is_auto(slot)) || !get64(h + 40) ||
        !get64(h + 48) || !get64(h + 56) || !get64(h + 64) || !zero_span(h + 36, 4) ||
        !zero_span(h + 77, 3) || !zero_span(h + 307, 13) ||
        !fixed_text(h + kBaselineOffset, 65) || !fixed_text(h + kSourceOffset, 97) ||
        !fixed_text(h + kBuildOffset, 65))
        return fail(RECVX_ROOM_STATE_DAMAGED, "room state header fields are invalid");
    if (crc32(h + kHeaderSize, size) != get32(h + 32))
        return fail(RECVX_ROOM_STATE_DAMAGED, "room state payload checksum differs");
    if (baseline != reinterpret_cast<const char *>(h + kBaselineOffset))
        return fail(RECVX_ROOM_STATE_INCOMPATIBLE, "room state baseline ELF identity differs");
    RecvxRoomStateInfo staged = {};
    staged.status = RECVX_ROOM_STATE_OK;
    staged.slot = slot;
    staged.automatic = automatic;
    staged.payload_size = size; staged.payload_crc = get32(h + 32);
    staged.sequence = get64(h + 40);
    staged.utc_filetime = get64(h + 48);
    staged.session_id = get64(h + 56);
    staged.metadata.entry_serial = get64(h + 64);
    staged.metadata.stage = h[72]; staged.metadata.room = h[73];
    staged.metadata.room_case = h[74]; staged.metadata.entry = h[75];
    staged.metadata.player = h[76];
    staged.metadata.outfits = outfit>=0 ? uint8_t(outfit) : static_cast<uint8_t>(wardrobe_store::read(
        slot_path(slot),expected_header_crc));
    memcpy(staged.baseline_elf, h + kBaselineOffset, sizeof(staged.baseline_elf));
    memcpy(staged.source_identity, h + kSourceOffset, sizeof(staged.source_identity));
    memcpy(staged.build_identity, h + kBuildOffset, sizeof(staged.build_identity));
    payload.assign(data.begin() + kHeaderSize, data.end());
    info = staged;
    last_error = "";
    return RECVX_ROOM_STATE_OK;
}
RecvxRoomStateResult read_file(unsigned slot, std::vector<uint8_t> &payload,
    RecvxRoomStateInfo &info)
{
    FileHandle file;
    file.value = CreateFileW(slot_path(slot).c_str(), GENERIC_READ, FILE_SHARE_READ,
        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file.value == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND ?
            fail(RECVX_ROOM_STATE_ABSENT, "room state slot is empty") :
            fail(RECVX_ROOM_STATE_IO, "room state slot could not be opened");
    }
    LARGE_INTEGER file_size = {};
    if (!GetFileSizeEx(file.value, &file_size))
        return fail(RECVX_ROOM_STATE_IO, "room state file size could not be read");
    if (file_size.QuadPart < static_cast<LONGLONG>(kHeaderSize) ||
        file_size.QuadPart > static_cast<LONGLONG>(kHeaderSize + kMaximumPayload))
        return fail(RECVX_ROOM_STATE_DAMAGED, "room state container length is invalid");
    std::vector<uint8_t> data(static_cast<size_t>(file_size.QuadPart));
    DWORD read = 0;
    if (!ReadFile(file.value, data.data(), static_cast<DWORD>(data.size()), &read, nullptr) ||
        static_cast<size_t>(read) != data.size())
        return fail(RECVX_ROOM_STATE_IO, "room state file read was incomplete");
    return decode_state(slot,data,payload,info,-1);
}
RecvxRoomStateResult catalog(std::array<RecvxRoomStateInfo, RECVX_ROOM_STATE_SLOTS> &slots)
{
    for (unsigned slot = 0; slot < RECVX_ROOM_STATE_SLOTS; ++slot) {
        RecvxRoomStateInfo info = {};
        info.slot = slot;
        std::vector<uint8_t> payload;
        info.status = read_file(slot, payload, info);
        slots[slot] = info;
    }
    last_error = "";
    return RECVX_ROOM_STATE_OK;
}
// The trailer follows the JPEG end marker. Slot is deliberately excluded:
// rotating the FIFO changes only the slot and the enclosing header checksum.
constexpr size_t photo_footer=40;
bool same_photo(const RecvxRoomStateInfo &a,const RecvxRoomStateInfo &b)
{
    return a.status==RECVX_ROOM_STATE_OK && b.status==RECVX_ROOM_STATE_OK &&
        a.sequence==b.sequence && a.session_id==b.session_id &&
        a.utc_filetime==b.utc_filetime && a.payload_crc==b.payload_crc;
}
std::vector<uint8_t> read_photo(const RecvxRoomStateInfo &info) noexcept
{
    try {
        if(!configured || info.status!=RECVX_ROOM_STATE_OK || info.slot>=RECVX_ROOM_STATE_SLOTS)return {};
        FileHandle file;
        file.value=CreateFileW((slot_path(info.slot).wstring()+L".jpg").c_str(),GENERIC_READ,
            FILE_SHARE_READ|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        LARGE_INTEGER size{};
        if(file.value==INVALID_HANDLE_VALUE || !GetFileSizeEx(file.value,&size) ||
           size.QuadPart<=static_cast<LONGLONG>(photo_footer) ||
           size.QuadPart>static_cast<LONGLONG>(RECVX_STATE_JPEG_LIMIT+photo_footer))return {};
        std::vector<uint8_t> data(static_cast<size_t>(size.QuadPart));
        DWORD count=0;
        if(!ReadFile(file.value,data.data(),DWORD(data.size()),&count,nullptr) || count!=data.size())return {};
        const auto *tag=data.data()+data.size()-photo_footer;
        if(memcmp(tag,"RQSJPG01",8) || get64(tag+8)!=info.sequence || get64(tag+16)!=info.session_id ||
           get64(tag+24)!=info.utc_filetime || get32(tag+32)!=info.payload_crc ||
           get32(tag+36)!=crc32(data.data(),data.size()-4))return {};
        data.resize(data.size()-photo_footer);
        return data;
    } catch(...) {return {};}
}
bool write_photo(const RecvxRoomStateInfo &info,const uint8_t *jpeg,size_t size) noexcept
{
    try {
        std::vector<uint8_t> data(size+photo_footer);
        memcpy(data.data(),jpeg,size);
        auto *tag=data.data()+size;
        memcpy(tag,"RQSJPG01",8);
        put64(tag+8,info.sequence);put64(tag+16,info.session_id);put64(tag+24,info.utc_filetime);
        put32(tag+32,info.payload_crc);put32(tag+36,crc32(data.data(),size+36));
        const auto path=slot_path(info.slot).wstring()+L".jpg";
        const auto temp=path+L".tmp."+std::to_wstring(GetCurrentProcessId())+L"."+std::to_wstring(++temporary_serial);
        FileHandle file;
        file.value=CreateFileW(temp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file.value==INVALID_HANDLE_VALUE)return false;
        DWORD count=0;
        const bool written=WriteFile(file.value,data.data(),DWORD(data.size()),&count,nullptr) && count==data.size();
        const bool closed=CloseHandle(file.value)!=FALSE;
        file.value=INVALID_HANDLE_VALUE;
        if(written && closed && MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))return true;
        DeleteFileW(temp.c_str());
    } catch(...) {}
    return false;
}
std::vector<uint8_t> encode_state(unsigned slot, const std::vector<uint8_t> &payload,
    const RecvxRoomStateInfo &staged)
{
    std::vector<uint8_t> data(kHeaderSize + payload.size(), 0);
    std::copy(kMagic, kMagic + sizeof(kMagic), data.begin());
    auto *h = data.data();
    put32(h + 8, kVersion); put32(h + 12, static_cast<uint32_t>(kHeaderSize));
    put32(h + 16, staged.payload_size); put32(h + 20, staged.automatic); put32(h + 24, slot);
    put32(h + 32, crc32(payload.data(), payload.size()));
    put64(h + 40, staged.sequence); put64(h + 48, staged.utc_filetime);
    put64(h + 56, staged.session_id); put64(h + 64, staged.metadata.entry_serial);
    h[72] = staged.metadata.stage; h[73] = staged.metadata.room; h[74] = staged.metadata.room_case;
    h[75] = staged.metadata.entry; h[76] = staged.metadata.player;
    memcpy(h + kBaselineOffset, staged.baseline_elf, sizeof(staged.baseline_elf));
    memcpy(h + kSourceOffset, staged.source_identity, sizeof(staged.source_identity));
    memcpy(h + kBuildOffset, staged.build_identity, sizeof(staged.build_identity));
    put32(h + kHeaderCrcOffset, crc32(h, kHeaderSize));
    memcpy(h + kHeaderSize, payload.data(), payload.size());
    return data;
}
RecvxRoomStateResult publish_file(unsigned slot, const std::vector<uint8_t> &payload,
    const RecvxRoomStateInfo &staged)
{
    const auto data=encode_state(slot,payload,staged);
    const auto *h=data.data();
    const auto destination = slot_path(slot);
    const auto temporary = destination.wstring() + L".tmp." +
        std::to_wstring(GetCurrentProcessId()) + L"." + std::to_wstring(++temporary_serial);
    FileHandle file;
    file.value = CreateFileW(temporary.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file.value == INVALID_HANDLE_VALUE)
        return fail(RECVX_ROOM_STATE_IO, "room state temporary file could not be created");
    DWORD bytes_written = 0;
    bool accepted = WriteFile(file.value, data.data(), static_cast<DWORD>(data.size()),
        &bytes_written, nullptr) && static_cast<size_t>(bytes_written) == data.size();
    accepted = accepted && FlushFileBuffers(file.value) != FALSE;
    const bool closed = CloseHandle(file.value) != FALSE;
    file.value = INVALID_HANDLE_VALUE;
    accepted = accepted && closed;
    if (accepted) accepted = MoveFileExW(temporary.c_str(), destination.c_str(),
        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
    if (!accepted) {
        DeleteFileW(temporary.c_str());
        return fail(RECVX_ROOM_STATE_IO, "room state atomic replacement failed; previous slot retained");
    }
    // Re-key a carried companion to the newly published header (slot and CRC changed).
    if(!wardrobe_store::write(destination,get32(h+kHeaderCrcOffset),staged.metadata.outfits))
        fprintf(stderr,"Native wardrobe: checkpoint %u saved but outfit companion failed\n",slot);
    return RECVX_ROOM_STATE_OK;
}
#include "room_state_history.inc"
RecvxRoomStateResult write_file(unsigned slot, const void *payload, size_t size,
    int automatic, const RecvxRoomStateMetadata *metadata, RecvxRoomStateInfo *written)
{
    const bool choose_auto = slot == RECVX_ROOM_STATE_SLOTS && automatic == 1;
    if (!configured || (!choose_auto && slot >= RECVX_ROOM_STATE_SLOTS) || !payload || !size ||
        size > kMaximumPayload || !metadata || !metadata->entry_serial || metadata->outfits>7u ||
        (automatic != 0 && automatic != 1) ||
        (automatic && !choose_auto && !recvx_room_state_is_auto(slot)))
        return fail(RECVX_ROOM_STATE_BAD_ARGUMENT, "room state write arguments are invalid");
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error) return fail(RECVX_ROOM_STATE_IO, "room state directory could not be created");
    /* One owner across processes as well as hotkey/console requests. Keep the
     * catalog, queue selection and atomic publication within this nonblocking
     * lock; a second process cannot publish the same sequence concurrently. */
    FileHandle lock;
    lock.value = CreateFileW((directory / L".state-store.lock").c_str(),
        GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
        FILE_ATTRIBUTE_HIDDEN | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (lock.value == INVALID_HANDLE_VALUE)
        return fail(RECVX_ROOM_STATE_IO, "another writer owns the room state directory or its lock is unavailable");
    std::array<RecvxRoomStateInfo, RECVX_ROOM_STATE_SLOTS> slots = {};
    catalog(slots);
    uint64_t sequence = 0;
    for (const auto &info : slots) {
        /* An unreadable slot may contain a higher sequence. Refuse rather than
         * silently rewinding the catalog or replacing uncertain history. */
        if (info.status == RECVX_ROOM_STATE_IO)
            return fail(RECVX_ROOM_STATE_IO, "room state sequence catalog contains an unreadable slot");
        if (info.status == RECVX_ROOM_STATE_OK)
            sequence = (std::max)(sequence, info.sequence);
    }
    if (sequence == (std::numeric_limits<uint64_t>::max)())
        return fail(RECVX_ROOM_STATE_BAD_ARGUMENT, "room state sequence is exhausted");
    constexpr unsigned capacity = RECVX_ROOM_STATE_AUTO_COUNT - 1u;
    std::array<unsigned, capacity> keep = {};
    std::array<std::vector<uint8_t>, capacity> carried, photos;
    unsigned count = 0;
    if (choose_auto) {
        // A hole or an interrupted shift can leave the newest entry in any slot.
        // Keep the two newest distinct sequences, including unprotected manual 8/9.
        // Manual 0 has its own backup path and never enters the queue.
        for (const unsigned candidate : recvx_room_state_auto_slots) {
            const auto &info = slots[candidate];
            if (info.status != RECVX_ROOM_STATE_OK || (candidate == 0u && !info.automatic)) continue;
            unsigned pos = 0;
            while (pos < count && slots[keep[pos]].sequence > info.sequence) ++pos;
            if (pos == capacity || (pos < count && slots[keep[pos]].sequence == info.sequence)) continue;
            if (count < capacity) ++count;
            for (unsigned i = count - 1u; i > pos; --i) keep[i] = keep[i - 1u];
            keep[pos] = candidate;
        }
        slot = recvx_room_state_auto_slots[count];

        // Snapshot both sources before any replacement: a repair can swap 8 and 9.
        for (unsigned i = 0; i < count; ++i) {
            const unsigned source_slot = keep[count - i - 1u];
            if (source_slot == recvx_room_state_auto_slots[i]) continue;
            RecvxRoomStateInfo checked = {};
            const auto result = read_file(source_slot, carried[i], checked);
            if (result != RECVX_ROOM_STATE_OK)
                return fail(result, "room state queue shift source could not be read");
            if (checked.sequence != slots[source_slot].sequence)
                return fail(RECVX_ROOM_STATE_IO, "room state queue changed during shift");
            slots[source_slot] = checked;
            photos[i]=read_photo(checked);
        }
    }
    // Preserve displaced entries before the first destructive FIFO write.
    // Kept sources still have a live slot. Protected copies already exist.
    for(unsigned index=0;index<RECVX_ROOM_STATE_AUTO_COUNT;++index) {
        const unsigned old_slot=recvx_room_state_auto_slots[index];
        const auto &old=slots[old_slot];
        if(old.status!=RECVX_ROOM_STATE_OK || !old.automatic)continue;
        if(choose_auto) {
            if(index>count || std::find(keep.begin(),keep.begin()+count,old_slot)!=keep.begin()+count)continue;
        } else if(slot!=old_slot)continue;
        if(!archive_slot(old))return fail(RECVX_ROOM_STATE_IO,"cannot archive previous autosave; slot retained");
    }
    if (automatic && slot == 0u && slots[0].status == RECVX_ROOM_STATE_OK && !slots[0].automatic) {
        // Retain the original slot number and both checksums in a restorable copy.
        const auto backup = directory / (L"state0.manual-" + std::to_wstring(utc_now()) + L".rqs.bak");
        if (!CopyFileW(slot_path(0).c_str(), backup.c_str(), TRUE))
            return fail(RECVX_ROOM_STATE_IO, "manual room state 0 could not be backed up; original retained");
        try {
            if(!read_photo(slots[0]).empty() &&
               !CopyFileW((slot_path(0).wstring()+L".jpg").c_str(),(backup.wstring()+L".jpg").c_str(),TRUE))
                fputs("Native state photo: manual backup image unavailable\n",stderr);
        } catch(...) {fputs("Native state photo: backup allocation failed\n",stderr);}
        if(slots[0].metadata.outfits) {
            const auto companion=slot_path(0).wstring()+L".outfit";
            const auto saved=backup.wstring()+L".outfit";
            if(!CopyFileW(companion.c_str(),saved.c_str(),TRUE))
                fputs("Native wardrobe: manual room state 0 backed up without its outfit companion\n",stderr);
        }
    }
    if (choose_auto) {
        // If slot 8 holds the newest source, publish its copy in 9 before replacing 8.
        // An interrupted repair must keep that checkpoint readable on disk.
        const bool newest_first = count == 2u && keep[0] == recvx_room_state_auto_slots[0];
        for (unsigned step = 0; step < count; ++step) {
            const unsigned i = newest_first ? count - step - 1u : step;
            if (carried[i].empty()) continue;
            auto info = slots[keep[count - i - 1u]];
            info.slot = recvx_room_state_auto_slots[i];
            const auto result = publish_file(info.slot, carried[i], info);
            if (result != RECVX_ROOM_STATE_OK)
                return fail(result, "room state queue shift publication failed; remaining slots retained");
            if(!photos[i].empty() && !write_photo(info,photos[i].data(),photos[i].size()))
                fprintf(stderr,"Native state photo: shift to %u failed\n",info.slot);
        }
    }
    RecvxRoomStateInfo staged = {};
    staged.status = RECVX_ROOM_STATE_OK; staged.slot = slot;
    staged.automatic = static_cast<unsigned>(automatic); staged.metadata = *metadata;
    staged.payload_size = static_cast<uint32_t>(size); staged.sequence = sequence + 1u;
    staged.payload_crc = crc32(static_cast<const uint8_t *>(payload),size);
    staged.utc_filetime = utc_now(); staged.session_id = session_id;
    memcpy(staged.baseline_elf, baseline.c_str(), baseline.size() + 1u);
    memcpy(staged.source_identity, source_identity.c_str(), source_identity.size() + 1u);
    if(source_identity.size()+history_rules.size()<sizeof(staged.source_identity))
        memcpy(staged.source_identity+source_identity.size(),history_rules.c_str(),history_rules.size()+1);
    memcpy(staged.build_identity, kBuildIdentity, sizeof(kBuildIdentity));
    const auto publish_result = publish_file(slot,
        std::vector<uint8_t>(static_cast<const uint8_t *>(payload),
            static_cast<const uint8_t *>(payload) + size), staged);
    if (publish_result != RECVX_ROOM_STATE_OK) return publish_result;
    // Retention is maintenance after a successful save, never a rollback.
    history_trim_error=false;
    if(history_limit && (automatic || recvx_room_state_is_auto(slot))) {
        try { history_trim_error=!trim_history(); }
        catch(...) { history_trim_error=true; }
        if(history_trim_error)fputs("Native room history: saved, retention incomplete\n",stderr);
    }
    if (written) *written = staged;
    last_error = "";
    return RECVX_ROOM_STATE_OK;
}
} // namespace

extern "C" RecvxRoomStateResult recvx_room_state_store_configure(const wchar_t *path,
    const char *elf, const char *source)
{
    try {
        if (!path || !*path || !valid_identity(elf) || !source || !*source || strnlen_s(source, 97) >= 97)
            return fail(RECVX_ROOM_STATE_BAD_ARGUMENT, "room state configuration is invalid");
        std::error_code error;
        auto candidate = std::filesystem::absolute(path, error).lexically_normal();
        if (error || candidate.empty())
            return fail(RECVX_ROOM_STATE_IO, "room state directory could not be resolved");
        std::wstring candidate_text = candidate.wstring();
        std::string candidate_baseline(elf), candidate_source(source);
        directory.swap(candidate); directory_text.swap(candidate_text);
        baseline.swap(candidate_baseline); source_identity.swap(candidate_source);
        if (!session_id) {
            session_id = utc_now() ^ (static_cast<uint64_t>(GetCurrentProcessId()) << 32);
            if (!session_id) session_id = 1;
        }
        configured = true; last_error = "";
        return RECVX_ROOM_STATE_OK;
    } catch (...) { return fail(RECVX_ROOM_STATE_IO, "room state configuration allocation failed"); }
}
extern "C" RecvxRoomStateResult recvx_room_state_store_write(unsigned slot,
    const void *payload, size_t size, int automatic, const RecvxRoomStateMetadata *metadata,
    RecvxRoomStateInfo *written)
{
    if (slot >= RECVX_ROOM_STATE_SLOTS)
        return fail(RECVX_ROOM_STATE_BAD_ARGUMENT, "room state slot must be between 0 and 9");
    try { return write_file(slot, payload, size, automatic, metadata, written); }
    catch (...) { return fail(RECVX_ROOM_STATE_IO, "room state write allocation or filesystem failure"); }
}
extern "C" RecvxRoomStateResult recvx_room_state_store_write_auto(const void *payload,
    size_t size, const RecvxRoomStateMetadata *metadata, RecvxRoomStateInfo *written)
{
    try {
        return write_file(RECVX_ROOM_STATE_SLOTS, payload, size, 1, metadata, written);
    } catch (...) { return fail(RECVX_ROOM_STATE_IO, "automatic room state write allocation or filesystem failure"); }
}
extern "C" RecvxRoomStateResult recvx_room_state_store_read(unsigned slot, void *payload,
    size_t capacity, size_t *actual_size, RecvxRoomStateInfo *info)
{
    try {
        if (!configured || slot >= RECVX_ROOM_STATE_SLOTS || !payload || !actual_size)
            return fail(RECVX_ROOM_STATE_BAD_ARGUMENT, "room state read arguments are invalid");
        std::vector<uint8_t> staged_payload;
        RecvxRoomStateInfo staged_info = {};
        const auto result = read_file(slot, staged_payload, staged_info);
        if (result != RECVX_ROOM_STATE_OK) return result;
        if (staged_payload.size() > capacity)
            return fail(RECVX_ROOM_STATE_BAD_ARGUMENT, "room state destination buffer is too small");
        memcpy(payload, staged_payload.data(), staged_payload.size());
        *actual_size = staged_payload.size();
        if (info) *info = staged_info;
        last_error = "";
        return RECVX_ROOM_STATE_OK;
    } catch (...) { return fail(RECVX_ROOM_STATE_IO, "room state read allocation or filesystem failure"); }
}
extern "C" RecvxRoomStateResult recvx_room_state_store_catalog(RecvxRoomStateInfo *output, size_t count)
{
    try {
        if (!configured || !output || count != RECVX_ROOM_STATE_SLOTS)
            return fail(RECVX_ROOM_STATE_BAD_ARGUMENT, "room state catalog arguments are invalid");
        std::array<RecvxRoomStateInfo, RECVX_ROOM_STATE_SLOTS> staged = {};
        catalog(staged);
        std::copy(staged.begin(), staged.end(), output);
        return RECVX_ROOM_STATE_OK;
    } catch (...) { return fail(RECVX_ROOM_STATE_IO, "room state catalog allocation or filesystem failure"); }
}
extern "C" RecvxRoomStateResult recvx_room_state_store_latest(int automatic_only, unsigned *slot)
{
    try {
        if (!configured || !slot || (automatic_only != 0 && automatic_only != 1))
            return fail(RECVX_ROOM_STATE_BAD_ARGUMENT, "room state latest arguments are invalid");
        std::array<RecvxRoomStateInfo, RECVX_ROOM_STATE_SLOTS> slots = {};
        catalog(slots);
        uint64_t newest = 0;
        unsigned selected = 0;
        for (const auto &info : slots) {
            if (automatic_only && !recvx_room_state_is_auto(info.slot)) continue;
            if (info.status == RECVX_ROOM_STATE_IO)
                return fail(RECVX_ROOM_STATE_IO, "latest room state catalog contains an unreadable slot");
            if (automatic_only && !info.automatic) continue;
            if (info.status == RECVX_ROOM_STATE_OK && info.sequence > newest) {
                newest = info.sequence; selected = info.slot;
            }
        }
        if (!newest) return fail(RECVX_ROOM_STATE_ABSENT, "no compatible room state is available");
        *slot = selected; last_error = "";
        return RECVX_ROOM_STATE_OK;
    } catch (...) { return fail(RECVX_ROOM_STATE_IO, "latest room state lookup allocation or filesystem failure"); }
}
extern "C" size_t recvx_room_photo_read(const RecvxRoomStateInfo *info,unsigned char *jpeg,size_t capacity)
{
    if(!info || !jpeg)return 0;
    const auto bytes=read_photo(*info);
    if(bytes.empty() || bytes.size()>capacity)return 0;
    memcpy(jpeg,bytes.data(),bytes.size());
    return bytes.size();
}
extern "C" int recvx_room_photo_publish(const RecvxRoomStateInfo *info,const unsigned char *jpeg,size_t size)
{
    if(!configured || !info || !jpeg || !size || size>RECVX_STATE_JPEG_LIMIT ||
       info->slot>=RECVX_ROOM_STATE_SLOTS || !info->sequence)return 0;
    try {
        FileHandle lock;
        lock.value=CreateFileW((directory/L".state-store.lock").c_str(),GENERIC_READ|GENERIC_WRITE,
            0,nullptr,OPEN_ALWAYS,FILE_ATTRIBUTE_HIDDEN|FILE_FLAG_DELETE_ON_CLOSE,nullptr);
        if(lock.value==INVALID_HANDLE_VALUE)return 0;
        const bool archived=update_history_photo(*info,jpeg,size);
        for(unsigned i=0;i<=RECVX_ROOM_STATE_AUTO_COUNT;++i) {
            const unsigned slot=i?recvx_room_state_auto_slots[i-1]:info->slot;
            if(i && (!recvx_room_state_is_auto(info->slot) || slot==info->slot))continue;
            std::vector<uint8_t> payload;
            RecvxRoomStateInfo live{};
            if(read_file(slot,payload,live)==RECVX_ROOM_STATE_OK && same_photo(live,*info))
                return write_photo(live,jpeg,size)?1:0;
        }
        return archived?1:0;
    } catch(...) {}
    return 0;
}
extern "C" const wchar_t *recvx_room_state_store_directory(void) { return directory_text.c_str(); }
extern "C" const char *recvx_room_state_store_last_error(void) { return last_error; }
