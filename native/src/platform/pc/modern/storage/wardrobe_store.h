#pragma once
// Optional PC companion. No bytes in the original save, checkpoint or
// container are repurposed. A companion for a different payload is stale.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <windows.h>

namespace wardrobe_store {
inline unsigned read(const std::filesystem::path &save,uint32_t identity) noexcept
{
    try {
        const auto path=save.wstring()+L".outfit";
        HANDLE file=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_DELETE,
            nullptr,OPEN_EXISTING,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE) {
            const DWORD error=GetLastError();
            if(error!=ERROR_FILE_NOT_FOUND && error!=ERROR_PATH_NOT_FOUND)
                fprintf(stderr,"Native wardrobe: companion unavailable error=%lu\n",error);
            return 0;
        }
        uint32_t data[4]{};DWORD bytes=0;
        const bool ok=ReadFile(file,data,sizeof(data),&bytes,nullptr)!=FALSE;
        CloseHandle(file);
        if(ok && bytes==12 && data[0]==0x31544f43u && data[1]==identity &&
           (data[2]&~7u)==0u)return data[2];
        fputs("Native wardrobe: stale or malformed companion, using original outfits\n",stderr);
    } catch(...) {fputs("Native wardrobe: companion read failed\n",stderr);}
    return 0;
}

inline bool write(const std::filesystem::path &save,uint32_t identity,unsigned choice) noexcept
{
    try {
        const auto path=save.wstring()+L".outfit";
        if(!choice && GetFileAttributesW(path.c_str())==INVALID_FILE_ATTRIBUTES &&
            GetLastError()==ERROR_FILE_NOT_FOUND)return true;
        const auto tmp=path+L".tmp."+std::to_wstring(GetCurrentProcessId())+L"."+
            std::to_wstring(GetTickCount64());
        HANDLE file=CreateFileW(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(file==INVALID_HANDLE_VALUE)return false;
        const uint32_t data[]={0x31544f43u,identity,choice};
        DWORD bytes=0;
        bool ok=WriteFile(file,data,sizeof(data),&bytes,nullptr) && bytes==sizeof(data) && FlushFileBuffers(file);
        ok=(CloseHandle(file)!=FALSE) && ok;
        if(ok && MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
            return true;
        DeleteFileW(tmp.c_str());
    } catch(...) {}
    return false;
}
}
