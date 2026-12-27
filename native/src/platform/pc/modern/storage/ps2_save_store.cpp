#include "versions/ps2/runtime/save_store.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <sstream>
#include <cstdio>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "platform/pc/modern/client_paths.h"
#include "wardrobe_store.h"

namespace {
constexpr size_t kConfigSize = RECVX_PS2_CONFIG_PAYLOAD_SIZE;
constexpr size_t kSaveSize = RECVX_PS2_SAVE_PAYLOAD_SIZE;
constexpr uint32_t kVersion = 1;
constexpr uint32_t kKindSystem = 1;
constexpr uint32_t kKindSlot = 2;
constexpr size_t kHeaderSize = 32;
const uint8_t kMagic[8] = {'R', 'E', 'C', 'V', 'X', 'S', 'V', 0};

struct MirrorProcess {
    HANDLE process = nullptr;
    ULONGLONG started = 0;
    ~MirrorProcess() { cancel(); }
    void cancel() {
        if (!process) return;
        if (WaitForSingleObject(process, 0) == WAIT_TIMEOUT) {
            // End the owned converter before releasing its input lifetime.
            TerminateProcess(process, 1);
            WaitForSingleObject(process, 1000);
        }
        CloseHandle(process);
        process = nullptr;
    }
} mirror_process;

uint32_t crc32(const uint8_t *data, size_t size) {
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return crc ^ 0xffffffffu;
}

void put32(uint8_t *out, uint32_t value) {
    out[0] = static_cast<uint8_t>(value);
    out[1] = static_cast<uint8_t>(value >> 8);
    out[2] = static_cast<uint8_t>(value >> 16);
    out[3] = static_cast<uint8_t>(value >> 24);
}

uint32_t get32(const uint8_t *in) {
    return static_cast<uint32_t>(in[0]) |
           (static_cast<uint32_t>(in[1]) << 8) |
           (static_cast<uint32_t>(in[2]) << 16) |
           (static_cast<uint32_t>(in[3]) << 24);
}

std::filesystem::path project_reference_root();

std::filesystem::path save_dir() {
#ifdef RECVX_DISTRIBUTION
    return recvx::paths::executable_dir() / L"saves";
#else
    wchar_t *configured = nullptr;
    size_t configured_size = 0;
    if (_wdupenv_s(&configured, &configured_size, L"RECVX_SAVE_DIR") == 0 && configured && *configured) {
        const std::filesystem::path result(configured);
        free(configured);
        return result;
    }
    free(configured);
    // CLion may start in bin/title; keep default saves in the local user-state area.
    // Explicit RECVX_SAVE_DIR retains precedence, including isolated probes.
    return project_reference_root() / L"source/runtime/saves";
#endif
}

std::wstring env_path(const wchar_t *name) {
    wchar_t *value = nullptr;
    size_t value_size = 0;
    std::wstring result;
    if (_wdupenv_s(&value, &value_size, name) == 0 && value && *value)
        result = value;
    free(value);
    return result;
}

std::filesystem::path project_reference_root() {
#ifdef RECVX_DISTRIBUTION
    return recvx::paths::executable_dir();
#else
    /* CLion can launch from bin/title. Reference tools and card templates
     * belong to the project, independently of the selected native save dir. */
    auto directory = std::filesystem::current_path();
    for (;;) {
        if (std::filesystem::is_regular_file(directory / L"CMakePresets.json") &&
            std::filesystem::is_regular_file(directory /
                L"tools/assets/convert_ps2_native_saves.py")) return directory;
        const auto parent = directory.parent_path();
        if (parent == directory || parent.empty()) return std::filesystem::current_path();
        directory = parent;
    }
#endif
}

/* Quote one CreateProcess argument, without invoking a command shell. */
std::wstring process_quote(const std::filesystem::path &path) {
    const std::wstring value = path.wstring();
    std::wstring quoted = L"\"";
    unsigned slashes = 0;
    for (const wchar_t ch : value) {
        if (ch == L'\\') { ++slashes; continue; }
        quoted.append(slashes * (ch == L'"' ? 2u : 1u), L'\\');
        if (ch == L'"') quoted += L'\\';
        slashes = 0;
        quoted += ch;
    }
    quoted.append(slashes * 2u, L'\\');
    quoted += L'"';
    return quoted;
}

std::filesystem::path file_path(unsigned kind, unsigned slot) {
    if (kind == kKindSystem)
        return save_dir() / L"system.bin";
    const std::wstring name = std::wstring(L"slot") + (slot < 10 ? L"0" : L"") +
                              std::to_wstring(slot) + L".bin";
    return save_dir() / name;
}

bool valid_slot(unsigned slot) { return slot < RECVX_TYPEWRITER_SLOTS; }

bool write_file(const std::filesystem::path &path, unsigned kind, unsigned slot,
                const uint8_t *payload, size_t size) {
    const size_t expected = kind == kKindSystem ? kConfigSize : kSaveSize;
    if (!payload || size != expected || (kind == kKindSlot && !valid_slot(slot))) return false;
    const int valid = kind == kKindSystem ?
        recvx_ps2_config_payload_valid(payload, size) :
        recvx_ps2_save_payload_valid(payload, size);
    if (!valid)
        return false;
    const uint32_t source_sum = recvx_ps2_payload_checksum(payload, size);
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    std::vector<uint8_t> data(kHeaderSize + size, 0);
    std::copy(kMagic, kMagic + sizeof(kMagic), data.begin());
    put32(data.data() + 8, kVersion);
    put32(data.data() + 12, kind);
    put32(data.data() + 16, slot);
    put32(data.data() + 20, static_cast<uint32_t>(size));
    put32(data.data() + 24, source_sum);
    put32(data.data() + 28, crc32(payload, size));
    std::copy(payload, payload + size, data.begin() + kHeaderSize);
    const auto temp = path.wstring() + L".tmp." + std::to_wstring(GetCurrentProcessId());
    HANDLE file = CreateFileW(temp.c_str(), GENERIC_WRITE, 0, nullptr,
        CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    bool committed = WriteFile(file, data.data(), static_cast<DWORD>(data.size()),
        &written, nullptr) && written == data.size() && FlushFileBuffers(file);
    committed = (CloseHandle(file) != 0) && committed;
    /* Same-volume replacement never removes the accepted destination first.
     * Cleanup has its own result and cannot turn a failed commit into success. */
    if (committed)
        committed = MoveFileExW(temp.c_str(), path.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!committed) DeleteFileW(temp.c_str());
    return committed;
}

bool read_file(const std::filesystem::path &path, unsigned kind, unsigned slot,
               uint8_t *payload, size_t size) {
    const size_t expected = kind == kKindSystem ? kConfigSize : kSaveSize;
    if (!payload || size != expected || (kind == kKindSlot && !valid_slot(slot))) return false;
    std::ifstream input(path, std::ios::binary | std::ios::ate);
    if (!input || input.tellg() != static_cast<std::streamoff>(kHeaderSize + size)) return false;
    input.seekg(0);
    std::vector<uint8_t> data(kHeaderSize + size);
    input.read(reinterpret_cast<char *>(data.data()), static_cast<std::streamsize>(data.size()));
    if (!input || !std::equal(kMagic, kMagic + sizeof(kMagic), data.begin()) ||
        get32(data.data() + 8) != kVersion || get32(data.data() + 12) != kind ||
        (kind == kKindSlot && !valid_slot(get32(data.data() + 16))) ||
        get32(data.data() + 20) != size ||
        get32(data.data() + 24) != recvx_ps2_payload_checksum(data.data() + kHeaderSize, size) ||
        get32(data.data() + 28) != crc32(data.data() + kHeaderSize, size)) return false;
    const auto *staged = data.data() + kHeaderSize;
    const int valid = kind == kKindSystem ?
        recvx_ps2_config_payload_valid(staged, size) :
        recvx_ps2_save_payload_valid(staged, size);
    if (!valid) return false;
    std::copy(data.begin() + kHeaderSize, data.end(), payload);
    return true;
}
}

extern "C" int recvx_save_store_write_slot(unsigned slot, const uint8_t *payload, size_t size) {
    try { return write_file(file_path(kKindSlot, slot), kKindSlot, slot, payload, size) ? 0 : 1; }
    catch (...) { return 1; }
}
extern "C" int recvx_save_store_read_slot(unsigned slot, uint8_t *payload, size_t size) {
    try { return read_file(file_path(kKindSlot, slot), kKindSlot, slot, payload, size) ? 0 : 1; }
    catch (...) { return 1; }
}
extern "C" unsigned recvx_save_store_read_outfits(unsigned slot,const uint8_t *payload,size_t size) {
    if(!valid_slot(slot) || !payload || size!=kSaveSize)return 0;
    try {return wardrobe_store::read(file_path(kKindSlot,slot),crc32(payload,size));}
    catch(...) {fputs("Native wardrobe: slot path unavailable\n",stderr);return 0;}
}
extern "C" void recvx_save_store_write_outfits(unsigned slot,const uint8_t *payload,size_t size,unsigned choices) {
    if(!valid_slot(slot) || !payload || size!=kSaveSize || choices>7u)return;
    try {if(wardrobe_store::write(file_path(kKindSlot,slot),crc32(payload,size),choices))return;}
    catch(...) {}
    fprintf(stderr,"Native wardrobe: slot %u saved but outfit companion failed\n",slot);
}
extern "C" int recvx_save_store_write_system(const uint8_t *payload, size_t size) {
    try { return write_file(file_path(kKindSystem, 0), kKindSystem, 0, payload, size) ? 0 : 1; }
    catch (...) { return 1; }
}
extern "C" int recvx_save_store_read_system(uint8_t *payload, size_t size) {
    try { return read_file(file_path(kKindSystem, 0), kKindSystem, 0, payload, size) ? 0 : 1; }
    catch (...) { return 1; }
}
extern "C" int recvx_save_store_read_system_optional(uint8_t *payload, size_t size) {
    try {
        if(!payload || size!=kConfigSize)return 1;
        const auto path=file_path(kKindSystem,0);
        std::error_code error;
        const bool exists=std::filesystem::exists(path,error);
        if(error)return 1;
        if(!exists)return 2;
        return read_file(path,kKindSystem,0,payload,size) ? 0 : 1;
    } catch (...) { return 1; }
}
extern "C" int recvx_save_store_catalog(RecvxSaveSlotInfo *slots, size_t count) try {
    if (!slots || count != RECVX_TYPEWRITER_SLOTS) return 1;
    std::array<RecvxSaveSlotInfo, RECVX_TYPEWRITER_SLOTS> staged = {};
    for (unsigned slot = 0; slot < staged.size(); ++slot) {
        const auto path = file_path(kKindSlot, slot);
        std::error_code error;
        const auto status = std::filesystem::status(path, error);
        if (status.type() == std::filesystem::file_type::not_found &&
            (!error || error == std::errc::no_such_file_or_directory)) continue;
        auto &info = staged[slot];
        if (error || !std::filesystem::is_regular_file(status)) {
            info.status = RECVX_SAVE_SLOT_UNAVAILABLE;
            continue;
        }
        std::array<uint8_t, kSaveSize> payload = {};
        if (!read_file(path, kKindSlot, slot, payload.data(), payload.size())) {
            info.status = RECVX_SAVE_SLOT_DAMAGED;
            continue;
        }
        if (std::all_of(payload.begin(), payload.end(), [](uint8_t value) { return value == 0; })) continue;
        info.save_count = get32(payload.data() + 4);
        const uint32_t mode_word = get32(payload.data() + 0x10);
        info.game_mode = recvx_save_mode(mode_word);
        info.player = payload[8]; info.stage = payload[9]; info.room = payload[10];
        info.save_room = static_cast<uint8_t>(recvx_typewriter_save_room(info.stage, info.room));
        info.status = recvx_typewriter_slot_fields_valid(payload.data(), payload.size()) ?
            RECVX_SAVE_SLOT_READY : RECVX_SAVE_SLOT_DAMAGED;
    }
    std::copy(staged.begin(), staged.end(), slots);
    return 0;
} catch (...) { return 1; }
extern "C" int recvx_save_store_mirror_begin(unsigned slot, const uint8_t *payload, size_t size) try {
    if (mirror_process.process) return 2;
    if (!valid_slot(slot) || !recvx_ps2_save_payload_valid(payload, size))
        return 2;
#ifdef RECVX_DISTRIBUTION
    const std::filesystem::path card_folder = L"saves/cards";
#else
    const std::filesystem::path card_folder = L"source/runtime/saves/cards";
#endif
    const std::filesystem::path template_card = [&] {
        const std::wstring configured = env_path(slot < RECVX_PS2_CARD_SLOTS ? L"RECVX_PS2_CARD_TEMPLATE" : L"RECVX_PS2_CARD2_TEMPLATE");
        return configured.empty() ? project_reference_root() /
            (card_folder / L"Mcd001.ps2") :
            std::filesystem::path(configured);
    }();
    const std::filesystem::path output_card = [&] {
        const std::wstring configured = env_path(slot < RECVX_PS2_CARD_SLOTS ? L"RECVX_PS2_CARD_MIRROR" : L"RECVX_PS2_CARD2_MIRROR");
        return configured.empty() ? project_reference_root() /
            (slot < RECVX_PS2_CARD_SLOTS ? (card_folder / L"Mcd001-native.ps2") :
             (card_folder / L"Mcd002-native.ps2")) :
            std::filesystem::path(configured);
    }();
    if (!std::filesystem::is_regular_file(template_card))
        return 1;
    const std::wstring converter = [&] {
        const std::wstring configured = env_path(L"RECVX_SAVE_CONVERTER");
        return configured.empty() ? project_reference_root() /
            L"tools/assets/convert_ps2_native_saves.py" :
            std::filesystem::path(configured);
    }().wstring();
    if (!std::filesystem::is_regular_file(converter))
        return 1;
    const std::wstring python_env = env_path(L"RECVX_SAVE_PYTHON");
    const std::wstring python = python_env.empty() ? L"python" : python_env;
    std::wostringstream command;
    command << process_quote(python) << L" " << process_quote(converter)
            << L" native-to-ps2 " << process_quote(save_dir()) << L" "
            << process_quote(template_card) << L" " << process_quote(output_card)
            << L" --slot " << (slot % RECVX_PS2_CARD_SLOTS)
            << L" --card " << (slot / RECVX_PS2_CARD_SLOTS + 1u) << L" --system --update-existing";
    std::wstring line = command.str();
    STARTUPINFOW startup = {};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process = {};
    if (!CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE,
            CREATE_NO_WINDOW, nullptr, nullptr, &startup, &process)) return 2;
    CloseHandle(process.hThread);
    mirror_process.process = process.hProcess;
    mirror_process.started = GetTickCount64();
    return 3;
} catch (...) { return 2; }
extern "C" int recvx_save_store_mirror_poll(void) {
    if (!mirror_process.process) return 1;
    const DWORD waited = WaitForSingleObject(mirror_process.process, 0);
    if (waited == WAIT_TIMEOUT && GetTickCount64() - mirror_process.started < 10000) return 3;
    if (waited == WAIT_TIMEOUT)
        std::fprintf(stderr, "Save mirror timeout: boundary=save/mirror-process deadline_ms=10000 native_commit=retained\n");
    DWORD result = 1;
    const bool finished = waited == WAIT_OBJECT_0 && GetExitCodeProcess(mirror_process.process, &result);
    mirror_process.cancel();
    return finished && result == 0 ? 0 : 2;
}
extern "C" void recvx_save_store_mirror_cancel(void) { mirror_process.cancel(); }
extern "C" int recvx_save_store_mirror_slot(unsigned slot, const uint8_t *payload, size_t size) {
    int result = recvx_save_store_mirror_begin(slot, payload, size);
    // Synchronous tooling contract; production uses begin/poll instead.
    while (result == 3) { Sleep(1); result = recvx_save_store_mirror_poll(); }
    return result;
}
extern "C" unsigned recvx_save_store_selected_slot(void) {
    const std::wstring configured = env_path(L"RECVX_SAVE_SLOT");
    if (configured.empty())
        return 0;
    try {
        size_t consumed = 0;
        const unsigned long value = std::stoul(configured, &consumed);
        return value < RECVX_TYPEWRITER_SLOTS && consumed == configured.size() ? static_cast<unsigned>(value) : 0u;
    } catch (...) {
        return 0;
    }
}
extern "C" const wchar_t *recvx_save_store_directory(void) {
    static std::wstring path;
    path = save_dir().wstring();
    return path.c_str();
}
