// 只在主线程决策。诊断不保存房间、视图或设备借用，也不触发新的游戏操作。
#if defined(RECVX_DISTRIBUTION) && defined(NDEBUG) && !defined(_DEBUG)
void append_fault_record(const char *line, DWORD bytes) noexcept
{
    // 固定本地目录，不依赖可写的安装目录。其他实例正在写入时放弃这条诊断。
    wchar_t path[MAX_PATH];
    const DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",path,MAX_PATH);
    if(!n || n>=MAX_PATH-32u)return;
    if(wcscat_s(path,L"\\RECVX")!=0)return;
    if(!CreateDirectoryW(path,nullptr) && GetLastError()!=ERROR_ALREADY_EXISTS)return;
    const DWORD attributes=GetFileAttributesW(path);
    if(attributes==INVALID_FILE_ATTRIBUTES || (attributes&FILE_ATTRIBUTE_REPARSE_POINT))return;
    if(wcscat_s(path,L"\\runtime.log")!=0)return;
    const HANDLE file=CreateFileW(path,GENERIC_WRITE,FILE_SHARE_READ,nullptr,OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL|FILE_FLAG_OPEN_REPARSE_POINT,nullptr);
    if(file==INVALID_HANDLE_VALUE)return;
    BY_HANDLE_FILE_INFORMATION info{};
    LARGE_INTEGER zero{};
    if(GetFileInformationByHandle(file,&info) && !(info.dwFileAttributes&FILE_ATTRIBUTE_REPARSE_POINT) &&
       info.nNumberOfLinks==1 && !info.nFileSizeHigh && info.nFileSizeLow<=256u*1024u) {
        const bool rotate=info.nFileSizeLow+bytes>256u*1024u;
        if(SetFilePointerEx(file,zero,nullptr,rotate?FILE_BEGIN:FILE_END) &&
           (!rotate || SetEndOfFile(file))) {
            DWORD written=0;
            WriteFile(file,line,bytes,&written,nullptr);
        }
    }
    CloseHandle(file);
}
#endif

struct RoomFrameFailureContext {
    uint64_t generation, view, draw;
    uint32_t tick, script_pc;
    int task;
    char stage[48]{};
};

// 帧拒绝可能撤下当前视图，保留进入绘制前已复制的数值。
RoomFrameFailureContext stopped_frame{};
struct FaultCounter { uint64_t generation=0; unsigned count=0; };
FaultCounter fault_counts[RECVX_FAULT_COUNT]{};
bool session_stopped=false;

void native_fault_record(RecvxFault id,const char *boundary,RecvxFaultAction level,
                         RecvxFaultAction action,unsigned detail) noexcept
{
    const bool frame_failure=id==RECVX_FAULT_ROOM_FRAME;
    const auto generation=frame_failure?stopped_frame.generation:recvx_monitor_room_generation();
    auto &entry=fault_counts[id];
    if(entry.generation!=generation)entry={generation,0};
    const unsigned count=++entry.count;
    if(frame_failure || id==RECVX_FAULT_TITLE_RESTART)session_stopped=true;
    // 同代同类首次和每次翻倍时记录。致命错误保留每次现场。
    if(action!=RECVX_FAULT_STOP && (count&(count-1u)))return;
    const unsigned stage=sys?unsigned(uint8_t(sys->stg_no)):0u;
    const unsigned room=sys?unsigned(uint8_t(sys->rom_no)):0u;
    const unsigned variant=sys?unsigned(uint8_t(sys->rcase)):0u;
    const int frame=sys?sys->eor_ct:0;
    const auto *view=frame_failure?nullptr:recvx_monitor_draw_view_context();
    const unsigned tick=frame_failure?stopped_frame.tick:(view?view->event_tick:0u);
    const int task=frame_failure?stopped_frame.task:(view?view->task:-1);
    const unsigned pc=frame_failure?stopped_frame.script_pc:(view?view->script_pc:0u);
    const auto gen=static_cast<unsigned long long>(generation);
    static const char *const actions[]={"omit","fallback","cancel","return-title","stop"};
#if defined(RECVX_DISTRIBUTION) && defined(NDEBUG) && !defined(_DEBUG)
    SYSTEMTIME utc{};
    GetSystemTime(&utc);
    char line[512];
    const int length=snprintf(line,sizeof(line),
        "%04u-%02u-%02uT%02u:%02u:%02uZ L%u %s action=%s room=%u/%u/%u gen=%llu frame=%d tick=%u task=%d pc=%x detail=%u count=%u%s%s%s\r\n",
        unsigned(utc.wYear),unsigned(utc.wMonth),unsigned(utc.wDay),unsigned(utc.wHour),
        unsigned(utc.wMinute),unsigned(utc.wSecond),unsigned(level),boundary,actions[action],
        stage,room,variant,gen,frame,tick,task,pc,detail,count,
        frame_failure?" stage=":"",frame_failure?stopped_frame.stage:"",
        id==RECVX_FAULT_REQUIRED?recvx_system_required_context():"");
    if(length>0 && size_t(length)<sizeof(line))append_fault_record(line,DWORD(length));
#else
    fprintf(stderr,"Native runtime fault: level=L%u boundary=%s action=%s room=%u/%u/%u "
        "generation=%llu frame=%d tick=%u task=%d pc=0x%x detail=%u count=%u\n",unsigned(level),boundary,actions[action],
        stage,room,variant,gen,frame,tick,task,pc,detail,count);
    fflush(stderr);
#endif
}
