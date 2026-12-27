// Optional local LiveSplit Server mirror. Never reset, undo, or load a file
// into another application. The worker uses bounded nonblocking byte-mode I/O.
struct SpeedLink {
    struct Update {int ticks;size_t index;bool split;};
    std::mutex mutex;
    std::condition_variable changed;
    std::deque<Update> updates;
    std::string category;
    std::vector<std::string> names;
    bool quit=false;
    std::atomic<int> state{0}; // connecting, connected, unavailable
    std::thread worker;

    static bool send_line(HANDLE pipe,const std::string &command) {
        const auto message=command+"\r\n";
        DWORD sent=0;
        return WriteFile(pipe,message.data(),DWORD(message.size()),&sent,nullptr) && sent==message.size();
    }
    bool check(HANDLE pipe,const std::string &command,const std::string &expected) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if(quit)return false;
        }
        if(!send_line(pipe,command))return false;
        std::string reply;
        const auto limit=GetTickCount64()+450;
        while(GetTickCount64()<limit && reply.size()<512) {
            DWORD count=0;
            char bytes[512]{};
            if(ReadFile(pipe,bytes,sizeof(bytes),&count,nullptr)) {
                reply.append(bytes,count);
                if(!reply.empty() && reply.back()=='\n') {
                    reply.pop_back();
                    if(!reply.empty() && reply.back()=='\r')reply.pop_back();
                    return reply==expected;
                }
            } else if(GetLastError()!=ERROR_NO_DATA)return false;
            std::unique_lock<std::mutex> lock(mutex);
            if(changed.wait_for(lock,std::chrono::milliseconds(3),[this]{return quit;}))return false;
        }
        return false;
    }
    bool run(HANDLE pipe) {
        DWORD mode=PIPE_READMODE_BYTE|PIPE_NOWAIT;
        if(!SetNamedPipeHandleState(pipe,&mode,nullptr,nullptr) ||
           !check(pipe,"getgamename","Resident Evil Code: Veronica X") ||
           !check(pipe,"getcategoryname",category) ||
           !check(pipe,"getsplitcount",std::to_string(names.size())) ||
           !check(pipe,"autosplitteractivated","False") ||
           !check(pipe,"getsplitname 0",names.front()) ||
           !check(pipe,"getsplitindex","-1") ||
           !check(pipe,"getcurrenttimerphase","NotRunning"))return false;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if(quit || !send_line(pipe,"starttimer"))return false;
        }
        if(!check(pipe,"getcurrenttimerphase","Running") ||
           !send_line(pipe,"pausegametime"))return false;
        state=1;
        for(;;) {
            Update next{};
            {
                std::unique_lock<std::mutex> lock(mutex);
                changed.wait(lock,[this]{return quit || !updates.empty();});
                if(quit)return true;
                next=updates.front();updates.pop_front();
            }
            if(next.index>=names.size() || !check(pipe,"getsplitindex",std::to_string(next.index)) ||
               !check(pipe,"getcurrenttimerphase","Running") ||
               (next.split && !check(pipe,"getcurrentsplitname",names[next.index])))return false;
            char time_command[64]{};
            const int64_t ms=int64_t(next.ticks)*1000/60;
            sprintf_s(time_command,"setgametime %02lld:%02lld:%02lld.%03lld",ms/3600000,(ms/60000)%60,(ms/1000)%60,ms%1000);
            {
                std::lock_guard<std::mutex> lock(mutex);
                if(quit)return true;
                if(!send_line(pipe,time_command) || (next.split && !send_line(pipe,"split")))return false;
            }
            if(next.split && next.index+1==names.size())return true;
        }
    }
    explicit SpeedLink(const SpeedRoute &course):category(course.category) {
        for(const auto &node:course.nodes)names.push_back(node.name);
        try {
            worker=std::thread([this]{
                HANDLE pipe=CreateFileW(L"\\\\.\\pipe\\LiveSplit",GENERIC_READ|GENERIC_WRITE,0,nullptr,
                    OPEN_EXISTING,SECURITY_SQOS_PRESENT|SECURITY_IDENTIFICATION,nullptr);
                if(pipe==INVALID_HANDLE_VALUE) {state=2;return;}
                if(!run(pipe))state=2;
                CloseHandle(pipe);
            });
        } catch(const std::system_error &) {state=2;}
    }
    void publish(int ticks,size_t index,bool split) {
        if(state==2)return;
        std::lock_guard<std::mutex> lock(mutex);
        if(!updates.empty() && !updates.back().split)updates.pop_back();
        updates.push_back({ticks,index,split});
        changed.notify_one();
    }
    ~SpeedLink() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            quit=true;
        }
        changed.notify_one();
        if(worker.joinable())worker.join();
    }
};
