#include "versions/ps2/runtime/card_query.h"
#include "versions/ps2/runtime/title_state.h"
#include "versions/ps2/runtime/save_store.h"
#include <windows.h>
#include <array>
#include <string>

static std::array<std::wstring, 2> mounts;
int recvx_card_mount(unsigned port, const wchar_t *directory)
{
    if (port >= mounts.size())
        return 0;
    if (!directory || !*directory)
    {
        mounts[port].clear();
        return 1;
    }
    const DWORD attributes = GetFileAttributesW(directory);
    if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY) ||
        (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
        return 0;
    wchar_t absolute[32768];
    const DWORD length = GetFullPathNameW(directory, 32768, absolute, nullptr);
    if (!length || length >= 32768)
        return 0;
    mounts[port] = absolute;
    return 1;
}
int recvx_card_mount_native_default(void)
{
    if (CheckMcSelectPortInfoType(0) || CheckMcSelectPortInfoType(1)) return 1;
    const wchar_t *directory = recvx_save_store_directory();
    const DWORD attributes = GetFileAttributesW(directory);
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD error = GetLastError();
        return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
    }
    return recvx_card_mount(0, directory);
}
void recvx_card_reset(void)
{
    for (auto &mount : mounts)
        mount.clear();
}
int CheckMcSelectPortInfoType(unsigned port)
{
    if (port >= mounts.size())
        recvx_title_required("Card query invalid port");
    if (mounts[port].empty())
        return 0; // Actual host configuration: no directory-card mounted.
    const DWORD attributes = GetFileAttributesW(mounts[port].c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES)
    {
        const DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
            return 0; // Mounted directory removed = media detached.
        recvx_title_required("Card directory query failed");
    }
    if (!(attributes & FILE_ATTRIBUTE_DIRECTORY) || (attributes & FILE_ATTRIBUTE_REPARSE_POINT))
        recvx_title_required("Card mount changed to unsupported object");
    return 2; // Native directory-backed PS2 logical card, not a PS2 filesystem image.
}
int CheckMcSelectPortInfoState(unsigned port)
{
    // Same condition as original ps2_MemoryCard..c: card type, not save presence.
    return CheckMcSelectPortInfoType(port) == 2 ? 1 : 0;
}
