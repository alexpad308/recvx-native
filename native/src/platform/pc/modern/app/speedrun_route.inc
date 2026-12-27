// Ordered targets. Keys in .lss are independent of the current UI language.
namespace ls=LiveSplit;

static std::wstring speed_wide(const std::string &s)
{
    if(s.empty() || s.size()>4096)return {};
    const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),nullptr,0);
    if(count<=0)return {};
    std::wstring result(size_t(count),L'\0');
    MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s.data(),int(s.size()),result.data(),count);
    return result;
}

struct SpeedRoute {
    enum class Kind {Room,Stage,Event,Kill,Actor,Item,Arena,Finish};
    struct Node {
        Kind type;
        unsigned id;
        std::string name;
        int pb=-1,best=-1,at=-1;
        std::wstring label() const {
            if(type==Kind::Room && name.rfind("RM",0)==0 && name.find(" / ")!=std::string::npos)
                return recvx_host_room_label(id>>8,id&255u,0,false);
            if(type==Kind::Finish)return run_label(L"Finish",L"通关",L"通關",L"クリア");
            if(type==Kind::Arena)return run_label(L"Final arena",L"决战场地",L"決戰場地",L"最終戦");
            if(name=="Palace")return run_label(L"Palace",L"公邸",L"公邸",L"公邸");
            if(name=="Airport")return run_label(L"Airport",L"机场",L"機場",L"空港");
            if(name=="Training facility")return run_label(L"Training facility",L"训练所",L"訓練所",L"訓練所");
            if(name=="Ashford residence")return run_label(L"Ashford residence",L"南极后篇",L"南極後篇",L"南極後編");
            if(name=="Palace Tyrant")return run_label(L"Palace Tyrant",L"公邸暴君",L"公邸暴君",L"公邸タイラント");
            if(name=="Transport plane")return run_label(L"Transport plane",L"运输机",L"運輸機",L"輸送機");
            if(name=="Antarctica")return run_label(L"Antarctica",L"南极基地",L"南極基地",L"南極基地");
            if(name=="Chris")return run_label(L"Chris",L"克里斯篇",L"克里斯篇",L"クリス編");
            if(name=="Nosferatu")return run_label(L"Nosferatu",L"诺斯费拉图",L"諾斯費拉圖",L"ノスフェラトゥ");
            if(name=="Plane Tyrant")return run_label(L"Plane Tyrant",L"机舱暴君",L"機艙暴君",L"機内タイラント");
            if(name=="Alexia I")return run_label(L"Alexia I",L"阿莱克西亚 I",L"亞蕾克西亞 I",L"アレクシア I");
            if(name=="Alexia II")return run_label(L"Alexia II",L"阿莱克西亚 II",L"亞蕾克西亞 II",L"アレクシア II");
            if(name=="Alexia III")return run_label(L"Alexia III",L"阿莱克西亚 III",L"亞蕾克西亞 III",L"アレクシア III");
            return speed_wide(name);
        }
    };
    std::vector<Node> nodes;
    std::string route,category,original_xml;
    std::filesystem::path file;
    size_t cursor=0;
    int sum=-1,total=-1,last_input=-1;
    unsigned completions=0;
    bool invalid=false,blocked=false,complete=false,existing=false;
    ls::Timer timer=nullptr;
    SpeedRoute()=default;
    SpeedRoute(const SpeedRoute &)=delete;
    SpeedRoute &operator=(const SpeedRoute &)=delete;
    ~SpeedRoute() {if(timer)ls::Timer_drop(timer);}

    void add_room(unsigned room) {
        char code[32]{};
        sprintf_s(code,"RM%u%02u",room>>8,room&255u);
        nodes.push_back({Kind::Room,room,std::string(code)+" / "+std::to_string(nodes.size()+1)});
    }
    static bool read_file(const std::filesystem::path &path,size_t limit,std::string &data) {
        std::ifstream input(path,std::ios::binary|std::ios::ate);
        const std::streamoff length=input.tellg();
        if(length<=0 || uint64_t(length)>limit)return false;
        input.seekg(0);
        data.resize(size_t(length));
        return bool(input.read(data.data(),std::streamsize(data.size()))) && data.find('\0')==std::string::npos;
    }
    bool custom() {
        std::string data;
        if(!read_file(run_file(L"route.txt"),65536,data))return false;
        if(data.rfind("\xef\xbb\xbf",0)==0)data.erase(0,3);
        std::istringstream input(data);
        std::string line;
        for(;std::getline(input,line);) {
            if(!line.empty() && line.back()=='\r')line.pop_back();
            std::istringstream row(line);
            std::string kind,name;
            unsigned id=0;
            if(!(row>>kind) || kind[0]=='#')continue;
            if(!(row>>id) || (row.peek()!=' ' && row.peek()!='\t') ||
               !std::getline(row>>std::ws,name) || name.size()>120 ||
               speed_wide(name).empty() || nodes.size()>=512)return false;
            for(char ch:name)if(uint8_t(ch)<32)return false;
            Kind type;
            if(kind=="room" && id<2560 && (id&255u)<128u)type=Kind::Room;
            else if(kind=="stage" && id<10)type=Kind::Stage;
            else if(kind=="actor" && id<4)type=Kind::Actor;
            else if(kind=="event" && id<1024)type=Kind::Event;
            else if(kind=="kill" && id<1024)type=Kind::Kill;
            else if(kind=="item" && id>0 && id<156)type=Kind::Item;
            else return false;
            nodes.push_back({type,id,name});
        }
        if(nodes.empty())return false;
        // Different custom route definitions cannot silently share PBs.
        uint64_t identity=14695981039346656037ull;
        for(char ch:data)identity=(identity^uint8_t(ch))*1099511628211ull;
        category+="-"+std::to_string(identity);
        return true;
    }
    bool build(const std::string &which,const std::string &group) {
        route=which;
        category="Native-v2-"+which+"-"+group;
        if(route=="rooms")return false;
        if(route=="custom") {
            if(!custom()) {nodes.clear();invalid=true;return false;}
        } else if(route=="battle") {
            for(unsigned n:{52u,53u,54u,55u,58u,59u,60u,62u,63u,64u,65u,66u,67u,68u,69u,70u,71u})
                add_room(5u*256u+n);
            nodes.push_back({Kind::Arena,0,"Final arena"});
        } else if(route=="chapters") {
            nodes={{Kind::Stage,1,"Palace"},{Kind::Stage,4,"Airport"},{Kind::Stage,3,"Training facility"},
                   {Kind::Room,1281,"Transport plane"},{Kind::Stage,6,"Antarctica"},
                   {Kind::Stage,7,"Chris"},{Kind::Stage,9,"Ashford residence"}};
        } else if(route=="boss") {
            nodes={{Kind::Kill,89,"Palace Tyrant"},{Kind::Kill,185,"Plane Tyrant"},
                   {Kind::Kill,205,"Nosferatu"},{Kind::Kill,357,"Alexia I"},
                   {Kind::Kill,348,"Alexia II"},{Kind::Kill,349,"Alexia III"}};
        } else {
#include "speedrun_doors.inc"
        }
        if(nodes.empty()) {invalid=true;return false;}
        nodes.push_back({Kind::Finish,0,"Finish"});
        file=run_file(speed_wide(category)+L".lss");
        return true;
    }
    static int ticks(ls::TimeSpanRef span) {
        if(!span)return -1;
        const double t=ls::TimeSpan_total_seconds(span);
        return t>=0 && t<=3600000?int(std::lround(t*60.0)):-1;
    }
    bool matches(ls::RunRef run) const {
        if(ls::Run_len(run)!=nodes.size() || category!=ls::Run_category_name(run) ||
           std::strcmp(ls::Run_game_name(run),"Resident Evil Code: Veronica X")!=0 ||
           ls::TimeSpan_total_seconds(ls::Run_offset(run))!=0.0)return false;
        for(size_t i=0;i<nodes.size();++i)
            if(nodes[i].name!=ls::Segment_name(ls::Run_segment(run,i)))return false;
        return true;
    }
    ls::Run load() {
        if(!read_file(file,16*1024*1024,original_xml) || original_xml.find("<Run ")==std::string::npos)
            return nullptr;
        auto parsed=ls::Run_parse(original_xml.data(),original_xml.size(),"");
        if(!ls::ParseRunResult_parsed_successfully(parsed)) {
            ls::ParseRunResult_drop(parsed);
            return nullptr;
        }
        auto run=ls::ParseRunResult_unwrap(parsed);
        if(matches(run))return run;
        ls::Run_drop(run);
        return nullptr;
    }
    ls::Run blank() const {
        auto run=ls::Run_new();
        ls::Run_set_game_name(run,"Resident Evil Code: Veronica X");
        ls::Run_set_category_name(run,category.c_str());
        for(const auto &node:nodes)ls::Run_push_segment(run,ls::Segment_new(node.name.c_str()));
        return run;
    }
    void start(bool export_template) {
        std::error_code ec;
        existing=std::filesystem::exists(file,ec);
        auto run=existing?load():nullptr;
        blocked=bool(ec) || (existing && !run);
        if(!run)run=blank();
        if(export_template && !blocked) {
            const auto path=run_file(L"templates")/file.filename();
            if(!std::filesystem::exists(path,ec) && !ec) {
                auto empty=blank();
                const std::string xml=ls::Run_save_as_lss(empty);
                ls::Run_drop(empty);
                if(!xml.empty())run_write(path,xml,false);
            }
        }
        timer=ls::Timer_new(run); // consumes run
        if(!timer) {blocked=true;return;}
        const auto source=ls::Timer_get_run(timer);
        for(size_t i=0;i<nodes.size();++i) {
            const auto segment=ls::Run_segment(source,i);
            nodes[i].pb=ticks(ls::Time_game_time(ls::Segment_personal_best_split_time(segment)));
            nodes[i].best=ticks(ls::Time_game_time(ls::Segment_best_segment_time(segment)));
        }
        total=nodes.back().pb;
        for(size_t i=0;i<ls::Run_attempt_history_len(source);++i)
            if(ls::Time_game_time(ls::Attempt_time(ls::Run_attempt_history_index(source,i))))++completions;
        if(auto span=ls::Analysis_calculate_sum_of_best(source,false,false,1)) {
            sum=ticks(span);
            ls::TimeSpan_drop(span);
        }
        ls::Timer_set_current_timing_method(timer,1);
        ls::Timer_start(timer);
        ls::Timer_initialize_game_time(timer);
        ls::Timer_pause_game_time(timer);
    }
    static bool flag(const unsigned *flags,unsigned id) {
        return (flags[id>>5]&(0x80000000u>>(id&31u)))!=0;
    }
    bool hit(unsigned room,bool entry,unsigned pickup) const {
        const auto &node=nodes[cursor];
        switch(node.type) {
        case Kind::Room:return entry && room==node.id;
        case Kind::Arena:return entry && room>=1360 && room<=1364;
        case Kind::Stage:return entry && (room>>8)==node.id;
        case Kind::Actor:return unsigned(uint8_t(sys->ply_id))==node.id;
        case Kind::Kill:return flag(sys->edit_flags,node.id);
        case Kind::Event:return flag(sys->event_flags,node.id);
        case Kind::Item:return pickup==node.id;
        case Kind::Finish:return false;
        }
        return false;
    }
    void observe(int igt,unsigned room,bool entry,unsigned pickup,bool goal) {
        if(!timer || complete || cursor>=nodes.size())return;
        if(igt!=last_input) {
            auto time=ls::TimeSpan_from_seconds(double(igt)/60.0);
            ls::Timer_set_game_time(timer,time);
            ls::TimeSpan_drop(time);
            last_input=igt;
        }
        if(hit(room,entry,pickup))advance(igt);
        if(goal && cursor+1==nodes.size()) {
            advance(igt);
            complete=cursor==nodes.size();
        }
    }
    void advance(int igt) {
        ls::Timer_split(timer);
        if(ls::Timer_current_split_index(timer)!=ptrdiff_t(cursor+1)) {blocked=true;return;}
        nodes[cursor++].at=igt;
    }
    bool commit() {
        if(!complete || blocked)return false;
        // A desktop editor may have changed this file since the run started.
        std::string current;
        if(existing && (!read_file(file,16*1024*1024,current) || current!=original_xml)) {
            blocked=true;
            return false;
        }
        ls::Timer_reset(timer,true);
        const std::string data=ls::Timer_save_as_lss(timer);
        return !data.empty() && data.size()<=16*1024*1024 && run_write(file,data,existing);
    }
    static std::wstring value(ls::KeyValueComponentState state) {
        const auto result=speed_wide(ls::KeyValueComponentState_value(state));
        ls::KeyValueComponentState_drop(state);
        return result;
    }
    std::wstring pace,possible,chance;
    void forecast() {
        if(!timer || complete || total<=0 || blocked)return;
        auto prediction=ls::CurrentPaceComponent_new();
        pace=value(ls::CurrentPaceComponent_state(prediction,timer));
        ls::CurrentPaceComponent_drop(prediction);
        auto saving=ls::PossibleTimeSaveComponent_new();
        possible=value(ls::PossibleTimeSaveComponent_state(saving,timer));
        ls::PossibleTimeSaveComponent_drop(saving);
        if(completions>=5) {
            auto probability=ls::PbChanceComponent_new();
            chance=value(ls::PbChanceComponent_state(probability,timer));
            ls::PbChanceComponent_drop(probability);
        }
    }
};
