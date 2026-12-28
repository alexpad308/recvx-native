#include "platform/pc/modern/app/game_text.h"
#include "versions/ps2/content/bgm_adx.h"
#include "host/disc/hash.h"
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include "platform/pc/modern/client_paths.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <tuple>
#include <cstring>
#include <cwchar>

namespace {
// One fixed two-row grid for the inventory description panel. Single-line
// names and descriptions share its first row; reveal never moves the grid.
constexpr unsigned inventory_text_pixels=20;
constexpr unsigned inventory_text_gap=12;
constexpr int inventory_text_left=44;
constexpr int inventory_text_width=360;
constexpr int inventory_text_top=338;
constexpr int inventory_compact_y=inventory_text_top+4;
constexpr unsigned inventory_compact_gap=4;
constexpr int inventory_text_height=96;
constexpr int inventory_text_row_height=int(inventory_text_pixels)+10;
constexpr int inventory_text_first_y=inventory_text_top+
    (inventory_text_height-(2*int(inventory_text_pixels)+int(inventory_text_gap)+10))/2;
// Ordinary scene descriptions share the accepted choice-prompt typography.
// Both one- and two-line pages start at the original message anchor.
constexpr unsigned scene_text_pixels=24;
constexpr unsigned scene_text_gap=10;
struct Key {
    uint32_t archive, index;
    bool names;
    std::vector<uint16_t> words;
    bool operator<(const Key &other) const {
        return std::tie(archive,index,names,words)<std::tie(other.archive,other.index,other.names,other.words);
    }
};
struct Entry { std::wstring text[recvx_ui_columns]; };
enum class SubtitleStyle { Dialogue, Announcement, MonitorLyrics };
struct SubtitleSegment {
    uint32_t start, end;
    std::wstring text;
    SubtitleStyle style=SubtitleStyle::Dialogue;
};
struct SubtitleTrack {
    uint32_t archive, event, pc, voice, message, rate, samples, script_start;
    std::vector<unsigned char> script;
    std::vector<SubtitleSegment> languages[recvx_ui_columns];
};
std::vector<SubtitleTrack> subtitle_tracks;
struct MessageSubtitle {
    uint32_t archive, index, ticks;
    std::vector<uint16_t> words;
    std::vector<SubtitleSegment> languages[recvx_ui_columns];
};
std::vector<MessageSubtitle> message_subtitles;
struct AudioSubtitle {
    // RXASUB01 media kind: 0 voice, 1 movie, 2 BGM2.AFS.
    uint32_t kind, archive, event, pc, number, rate, samples, script_start;
    std::vector<unsigned char> script;
    std::vector<SubtitleSegment> languages[recvx_ui_columns];
};
std::vector<AudioSubtitle> audio_subtitles;
// Pack rows are positional. Index only after all language columns have been
// bound and validated. The sorted bank owns the tracks across reloads.
auto subtitle_key(const SubtitleTrack &track) {
    return std::make_tuple(track.archive, track.event, track.pc, track.voice);
}
auto subtitle_key(const MessageSubtitle &track) {
    return std::make_pair(track.archive, track.index);
}
auto subtitle_key(const AudioSubtitle &track) {
    return std::make_tuple(track.kind, track.archive, track.number);
}
template<class Track>
void publish_subtitles(std::vector<Track> &bank, std::vector<Track> &&staged) {
    std::stable_sort(staged.begin(), staged.end(), [](const Track &left, const Track &right) {
        return subtitle_key(left) < subtitle_key(right);
    });
    bank = std::move(staged);
}
template<class Track, class Key>
const Track *find_subtitle(const std::vector<Track> &bank, const Key &key) {
    const auto it = std::lower_bound(bank.begin(), bank.end(), key,
        [](const Track &track, const Key &wanted) { return subtitle_key(track) < wanted; });
    return it != bank.end() && subtitle_key(*it) == key ? &*it : nullptr;
}
// Multiple script sites can play one recording. Preserve their file order for
// the gallery and require an exact event and PC match during story playback.
template<class Match>
const AudioSubtitle *media_track(uint32_t kind, uint32_t archive, uint32_t number, Match matches) {
    const auto key = std::make_tuple(kind, archive, number);
    auto it = std::lower_bound(audio_subtitles.begin(), audio_subtitles.end(), key,
        [](const AudioSubtitle &track, const auto &wanted) { return subtitle_key(track) < wanted; });
    for (; it != audio_subtitles.end() && subtitle_key(*it) == key; ++it)
        if (matches(*it)) return &*it;
    return nullptr;
}
const AudioSubtitle *audio_track(uint32_t kind, uint32_t archive, uint32_t event,
                                 uint32_t pc, uint32_t number) {
    return media_track(kind, archive, number, [event, pc](const AudioSubtitle &track) {
        return track.event == event && track.pc == pc;
    });
}
const MessageSubtitle *message_by_id(uint32_t archive, uint32_t index) {
    return find_subtitle(message_subtitles, std::make_pair(archive, index));
}

// Measure the complete utterance once at the selected fixed size, then retire
// two-row pages against its existing media clock. Never drop a third row or
// shrink text to fit. Weight page durations by displayed UTF-16 text length.
bool subtitle_page(const std::wstring &text,float density,uint64_t elapsed,
    uint64_t duration,std::vector<RecvxUiLine> &lines,bool audio_aligned=false,
    SubtitleStyle style=SubtitleStyle::Dialogue) {
    if(!duration || elapsed>=duration)return false;
    const bool monitor=style==SubtitleStyle::MonitorLyrics;
    const bool lyric=monitor;
    const unsigned pixels=monitor?18u:24u;
    RecvxUiLine box={text,40,0,560,1048576,pixels,0xffffffffu};
    box.region=RecvxUiRegion::Message;box.centered=true;
    if(lyric) {
        box.italic=true;
        box.x+=14;box.width-=28;
    }
    if(!std::isfinite(density) || density<=0)return false;
    using LayoutKey=std::tuple<std::wstring,float,RecvxUiLanguage,uint64_t,bool,SubtitleStyle>;
    static std::map<LayoutKey,std::vector<RecvxUiLine>> layouts;
    const LayoutKey key{text,density,recvx_ui_language(),recvx_ui_font_revision(),audio_aligned,style};
    auto found=layouts.find(key);
    if(found==layouts.end()) {
        std::vector<RecvxUiLine> measured;
        int first_width=0;
        if(lyric)recvx_ui_plate_face(box);
        if(!recvx_ui_paragraph(box,text.size(),density,measured,audio_aligned?2u:0u,6,0,false,
            RecvxUiParagraphFlow::Subtitle,lyric?&first_width:nullptr))return false;
        if(lyric && !measured.empty()) {
            // Keep the note out of shaping and wrapping, including RTL runs.
            const int pitch=int(pixels)+6;
            const int height=measured.front().height;
            const int center_y=monitor?60:72;
            const int top=center_y-(int(measured.size()-1u)*pitch+height)/2;
            for(size_t i=0;i<measured.size();++i)measured[i].y=top+int(i)*pitch;
            RecvxUiLine note{L"♪",320-first_width/2-28,top,26,height,pixels-2u,box.color,true};
            note.face=L"Tinos";note.italic=true;
            measured.push_back(std::move(note));
        }
        if(layouts.size()>=64u)layouts.clear();
        found=layouts.emplace(key,std::move(measured)).first;
    }
    // Page timing and placement remain owned by the existing media clock.
    if(lyric) {
        lines.insert(lines.end(),found->second.begin(),found->second.end());
        return true;
    }
    auto wrapped=found->second;
    if(audio_aligned) {
        if(wrapped.empty())return true;
        // Each reviewed cue is already one acoustic interval. Never split its
        // timing again according to translation length or language selection.
        const int height=int(wrapped.size()-1u)*30+34;
        const int center_y=style==SubtitleStyle::Announcement?80:400;
        const int top=center_y-height/2;
        for(size_t i=0;i<wrapped.size();++i) {
            wrapped[i].y=top+int(i)*30;lines.push_back(std::move(wrapped[i]));
        }
        return true;
    }
    size_t total=0;
    for(const auto &line:wrapped)total+=(std::max)(size_t(1),line.text.size());
    size_t preceding=0;
    for(size_t first=0;first<wrapped.size();first+=2) {
        const size_t end=(std::min)(first+2,wrapped.size());
        size_t weight=0;
        for(size_t i=first;i<end;++i)weight+=(std::max)(size_t(1),wrapped[i].text.size());
        if(first+2>=wrapped.size() || elapsed*uint64_t(total)<duration*uint64_t(preceding+weight)) {
            const int height=int(end-first-1)*30+34;
            const int top=344+(112-height)/2;
            for(size_t i=first;i<end;++i) {
                wrapped[i].y=top+int(i-first)*30;
                lines.push_back(std::move(wrapped[i]));
            }
            return true;
        }
        preceding+=weight;
    }
    return true;
}
bool paragraph_ink(RecvxUiLine &box) {
    std::wstring text;std::vector<uint32_t> colors;uint32_t color=box.color;
    for(size_t at=0;at<box.text.size();) {
        if(box.text.compare(at,7,L"[COLOR:")==0) {
            if(at+14>box.text.size() || box.text[at+13]!=L']')return false;
            uint32_t rgb=0;
            for(size_t i=at+7;i<at+13;++i) {
                const wchar_t c=box.text[i];
                const unsigned digit=c>=L'0' && c<=L'9'?unsigned(c-L'0'):
                    c>=L'A' && c<=L'F'?unsigned(c-L'A'+10):16u;
                if(digit>=16)return false;
                rgb=(rgb<<4)|digit;
            }
            color=0xff000000u|rgb;at+=14;
        } else {text.push_back(box.text[at++]);colors.push_back(color);}
    }
    box.text=std::move(text);box.ink_colors=std::move(colors);return true;
}
std::map<Key,Entry> catalog;
std::map<unsigned,Entry> names;
std::set<Key> missing;
uint16_t word(const unsigned char *p) {return uint16_t(p[0]|unsigned(p[1])<<8);}
Key key_for(const RecvxMessageTextOrigin &origin) {
    Key key={origin.archive_entry,origin.index,origin.names!=0,{}};
    bool operand=false;
    for(uint32_t i=0;i+1<origin.size;i+=2) {
        const auto code=word(origin.bytes+i);
        if(code==0xffffu && !operand)break;
        key.words.push_back(code);
        operand=!operand && (code==0xff02u || code==0xff03u);
    }
    return key;
}
bool read32(std::istream &stream,uint32_t &value) {
    unsigned char bytes[4];if(!stream.read(reinterpret_cast<char *>(bytes),4))return false;
    value=uint32_t(bytes[0])|uint32_t(bytes[1])<<8|uint32_t(bytes[2])<<16|uint32_t(bytes[3])<<24;return true;
}
bool string(std::istream &stream,std::wstring &value) {
    uint32_t size=0;if(!read32(stream,size) || size>65536u)return false;
    if(!size){value.clear();return true;}
    std::string bytes(size,'\0');if(!stream.read(bytes.data(),size))return false;
    const int count=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),int(size),nullptr,0);
    if(!count || bytes.find('\0')!=std::string::npos)return false;
    value.resize(size_t(count));
    return MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,bytes.data(),int(size),value.data(),count)==count;
}
// Optional local language pack. Binding the exact four input streams prevents
// an older translation from attaching to a revised page, script or voice cue.
struct LanguagePack {
    struct Source {
        std::ifstream stream;
        unsigned first, last;
    };
    std::vector<Source> sources;
    std::array<bool,recvx_ui_columns> available{};
    bool active=false;

    bool add(const std::filesystem::path &path,unsigned first,unsigned last) {
        if(!std::filesystem::exists(path))return true;
        Source src{std::ifstream(path,std::ios::binary),first,last};
        char magic[8]={};
        if(!src.stream.read(magic,8))return false;
        if(first==recvx_ui_base_columns) {
            if(memcmp(magic,"RXLANG01",8))return false;
        } else {
            std::wstring tag;
            if(memcmp(magic,"RXSING01",8) || !string(src.stream,tag))return false;
            const auto code=recvx_ui_language_code(RecvxUiLanguage(first+1));
            std::wstring expected;
            for(const char *p=code;*p;++p)expected.push_back(static_cast<wchar_t>(*p));
            if(tag!=expected)return false;
        }
        for(unsigned i=first;i<last;++i)available[i]=true;
        sources.push_back(std::move(src));
        active=true;
        return true;
    }
    bool open(const std::filesystem::path &path) {
        if(!add(path,recvx_ui_base_columns,recvx_ui_legacy_columns))return false;
        const auto dir=path.parent_path()/path.stem();
        for(unsigned i=recvx_ui_legacy_columns;i<recvx_ui_columns;++i) {
            const auto code=recvx_ui_language_code(RecvxUiLanguage(i+1));
            if(!add(dir/(std::string(code)+".rxt"),i,i+1))return false;
        }
        return true;
    }
    bool bind(std::ifstream &source,uint32_t count) {
        if(!active)return true;
        const auto start=source.tellg();
        source.seekg(0,std::ios::end);
        const auto size=source.tellg()-start;
        if(size<=0 || size>128*1024*1024)return false;
        source.seekg(start);
        std::vector<char> bytes(static_cast<size_t>(size));
        char actual[65]={};
        if(!source.read(bytes.data(),size) || !recvx_sha256_bytes(bytes.data(),bytes.size(),actual))return false;
        for(auto &src:sources) {
            char expected[64]={};uint32_t entries=0;
            if(!src.stream.read(expected,64) || memcmp(expected,actual,64) ||
               !read32(src.stream,entries) || entries!=count)return false;
        }
        source.seekg(start);
        return bool(source);
    }
    bool entry(Entry &entry) {
        for(auto &src:sources)for(unsigned i=src.first;i<src.last;++i) {
            auto &value=entry.text[i];
            const auto &en=entry.text[0];
            if(!string(src.stream,value) || value.empty()!=en.empty() ||
               std::count(value.begin(),value.end(),L'\t')!=std::count(en.begin(),en.end(),L'\t'))return false;
        }
        return true;
    }
    template<class Track> bool cues(Track &track) {
        for(auto &src:sources)for(unsigned i=src.first;i<src.last;++i) {
            auto &output=track.languages[i];
            for(const auto &en:track.languages[0]) {
                SubtitleSegment cue={en.start,en.end,{}};
                if(!string(src.stream,cue.text) || cue.text.empty())return false;
                output.push_back(std::move(cue));
            }
        }
        return true;
    }
    bool finished() {
        for(auto &src:sources)if(src.stream.peek()!=std::char_traits<char>::eof())return false;
        return true;
    }
};
std::array<bool,recvx_ui_columns> extended_text_loaded{};
unsigned game_column() {
    const auto language=recvx_ui_language();
    const unsigned index=unsigned(language)-1u;
    if(recvx_ui_language_extended(language) && !extended_text_loaded[index])return 0;
    return index;
}
bool load_subtitles(const std::filesystem::path &path,LanguagePack &pack) {
    if(!std::filesystem::exists(path)) {
        if(pack.active)return false;
#ifndef RECVX_DISTRIBUTION
        std::fprintf(stderr,"Native subtitle companion absent: path=%ls; regenerate/deploy catalog and subtitles together\n",path.c_str());
#endif
        return true;
    }
    std::ifstream file(path,std::ios::binary);char magic[8]={};uint32_t count=0;
    if(!file.read(magic,8) || memcmp(magic,"RXSUB001",8) ||
       !read32(file,count) || count>4096u)return false;
    std::vector<SubtitleTrack> staged;
    std::set<std::tuple<uint32_t,uint32_t,uint32_t,uint32_t>> identities;
    if(!pack.bind(file,count))return false;
    for(uint32_t i=0;i<count;++i) {
        SubtitleTrack track={};uint32_t bytes=0;
        if(!read32(file,track.archive) || !read32(file,track.event) ||
           !read32(file,track.pc) || !read32(file,track.voice) ||
           !read32(file,track.message) || !read32(file,track.rate) ||
           !read32(file,track.samples) || !read32(file,track.script_start) ||
           !read32(file,bytes) || !track.archive || track.voice>65535u ||
           track.rate<8000u || track.rate>192000u || !track.samples ||
           !bytes || bytes>65536u || track.pc<track.script_start ||
           track.pc-track.script_start>=bytes)return false;
        if(!identities.emplace(track.archive,track.event,track.pc,track.voice).second)return false;
        track.script.resize(bytes);
        if(!file.read(reinterpret_cast<char *>(track.script.data()),bytes))return false;
        for(unsigned column=0;column<recvx_ui_base_columns;++column) {
            auto &segments=track.languages[column];
            uint32_t n=0,previous=0;
            if(!read32(file,n) || !n || n>4096u)return false;
            for(uint32_t j=0;j<n;++j) {
                SubtitleSegment segment={};
                if(!read32(file,segment.start) || !read32(file,segment.end) ||
                   segment.start<previous || segment.end<=segment.start ||
                   segment.end>track.samples || !string(file,segment.text) ||
                   segment.text.empty())return false;
                previous=segment.end;segments.push_back(std::move(segment));
            }
        }
        if(!pack.cues(track))return false;
        staged.push_back(std::move(track));
    }
    if(file.peek()!=std::char_traits<char>::eof())return false;
    publish_subtitles(subtitle_tracks, std::move(staged));
#ifndef RECVX_DISTRIBUTION
    std::fprintf(stderr,"Native subtitle companion: tracks=%zu path=%ls format=RXSUB001\n",
        subtitle_tracks.size(),path.c_str());
#endif
    return true;
}
bool load_message_subtitles(const std::filesystem::path &path,LanguagePack &pack) {
    if(!std::filesystem::exists(path)) {
        if(pack.active)return false;
#ifndef RECVX_DISTRIBUTION
        std::fprintf(stderr,"Native message subtitle companion absent: path=%ls\n",path.c_str());
#endif
        return true;
    }
    std::ifstream file(path,std::ios::binary);char magic[8]={};uint32_t count=0;
    if(!file.read(magic,8) || memcmp(magic,"RXMSUB01",8) ||
       !read32(file,count) || count>4096u)return false;
    std::vector<MessageSubtitle> staged;
    std::set<std::pair<uint32_t,uint32_t>> identities;
    if(!pack.bind(file,count))return false;
    for(uint32_t i=0;i<count;++i) {
        MessageSubtitle track={};uint32_t words=0;
        if(!read32(file,track.archive) || !read32(file,track.index) || !read32(file,words) ||
           !read32(file,track.ticks) || !track.archive || words>32768u ||
           !track.ticks || track.ticks>108000u ||
           !identities.emplace(track.archive,track.index).second)return false;
        track.words.resize(words);
        for(auto &code:track.words) {
            unsigned char bytes[2];if(!file.read(reinterpret_cast<char *>(bytes),2))return false;
            code=word(bytes);
        }
        for(unsigned column=0;column<recvx_ui_base_columns;++column) {
            auto &segments=track.languages[column];
            uint32_t n=0,previous=0;
            if(!read32(file,n) || !n || n>4096u)return false;
            for(uint32_t j=0;j<n;++j) {
                SubtitleSegment segment={};
                if(!read32(file,segment.start) || !read32(file,segment.end) ||
                   segment.start<previous || segment.end<=segment.start ||
                   segment.end>track.ticks || !string(file,segment.text) ||
                   segment.text.empty())return false;
                previous=segment.end;segments.push_back(std::move(segment));
            }
        }
        if(!pack.cues(track))return false;
        staged.push_back(std::move(track));
    }
    if(file.peek()!=std::char_traits<char>::eof())return false;
    publish_subtitles(message_subtitles, std::move(staged));
#ifndef RECVX_DISTRIBUTION
    std::fprintf(stderr,"Native message subtitles: tracks=%zu path=%ls format=RXMSUB01\n",
        message_subtitles.size(),path.c_str());
#endif
        return true;
}
// VOICE1 mixes the island PA and the actors into one mono recording.
// RXASUB01 serializes the turns. Restore their independent display intervals
// after pack expansion, only for the reviewed 48 kHz cut points.
struct MixedVoiceCue {
    uint32_t original_end, start, end;
    SubtitleStyle style;
};
template<size_t N>
void apply_mixed_voice(AudioSubtitle &track,const MixedVoiceCue (&cues)[N]) {
    for(auto &segments:track.languages) {
        if(segments.size()!=N)continue;
        size_t i=0;
        for(;i<N;++i) {
            if(segments[i].start!=(i?cues[i-1].original_end:0u) ||
               segments[i].end!=cues[i].original_end)break;
        }
        if(i!=N)continue; // Keep independently edited timelines intact.
        for(i=0;i<N;++i) {
            segments[i].start=cues[i].start;
            segments[i].end=cues[i].end;
            segments[i].style=cues[i].style;
        }
    }
}
void island_announcement(AudioSubtitle &track) {
    if(track.archive==21u && track.event==17u && track.pc==0x914u &&
       track.number==475u && track.samples==370971u) {
        constexpr MixedVoiceCue palace[]={
            {146400,     0,201600,SubtitleStyle::Announcement},
            {183840, 72960,183840,SubtitleStyle::Dialogue},
            {254400,183840,283200,SubtitleStyle::Dialogue},
            {360960,209280,360960,SubtitleStyle::Announcement}
        };
        apply_mixed_voice(track,palace);
    } else if(track.archive==45u && track.event==6u && track.pc==0x1104u &&
              track.number==474u && track.samples==438316u) {
        constexpr MixedVoiceCue residence[]={
            {141120,     0,201600,SubtitleStyle::Announcement},
            {278880,106560,288000,SubtitleStyle::Dialogue},
            {343200,209280,360960,SubtitleStyle::Announcement},
            {407040,310080,407040,SubtitleStyle::Dialogue},
            {435840,407040,435840,SubtitleStyle::Dialogue}
        };
        apply_mixed_voice(track,residence);
    }
}
bool load_audio_subtitles(const std::filesystem::path &path,LanguagePack &pack) {
    audio_subtitles.clear();
    if(!std::filesystem::exists(path))return !pack.active;
    std::ifstream file(path,std::ios::binary);char magic[8]={};uint32_t count=0;
    if(!file.read(magic,8) || memcmp(magic,"RXASUB01",8) ||
       !read32(file,count) || count>8192u)return false;
    std::vector<AudioSubtitle> staged;
    std::set<std::tuple<uint32_t,uint32_t,uint32_t,uint32_t,uint32_t>> identities;
    if(!pack.bind(file,count))return false;
    for(uint32_t i=0;i<count;++i) {
        AudioSubtitle track={};uint32_t bytes=0;
        if(!read32(file,track.kind) || track.kind>2u || !read32(file,track.archive) ||
           !read32(file,track.event) || !read32(file,track.pc) || !read32(file,track.number) ||
           !read32(file,track.rate) || !read32(file,track.samples) ||
           !read32(file,track.script_start) || !read32(file,bytes) || !track.archive ||
           track.number>(track.kind?255u:65535u) ||
           track.rate<8000u || track.rate>192000u || !track.samples || !bytes ||
           bytes>1048576u || track.pc<track.script_start || track.pc-track.script_start>=bytes ||
           !identities.emplace(track.kind,track.archive,track.event,track.pc,track.number).second)return false;
        track.script.resize(bytes);
        if(!file.read(reinterpret_cast<char *>(track.script.data()),bytes))return false;
        const size_t offset=track.pc-track.script_start;
        const size_t instruction_size=track.kind?4u:8u;
        if(instruction_size>track.script.size()-offset)return false;
        const auto *instruction=track.script.data()+offset;
        if(track.kind) {
            const unsigned opcode=track.kind==1u?0x5eu:0xa6u;
            if(instruction[0]!=opcode || instruction[1]!=track.number)return false;
        } else if((instruction[0]!=0x19u && instruction[0]!=0xc4u) ||
                  word(instruction+2)!=track.number)return false;
        for(unsigned column=0;column<recvx_ui_base_columns;++column) {
            auto &segments=track.languages[column];
            uint32_t n=0,previous=0;
            if(!read32(file,n) || !n || n>4096u)return false;
            for(uint32_t j=0;j<n;++j) {
                SubtitleSegment segment={};
                if(!read32(file,segment.start) || !read32(file,segment.end) ||
                   segment.start<previous || segment.end<=segment.start || segment.end>track.samples ||
                   !string(file,segment.text) || segment.text.empty())return false;
                previous=segment.end;segments.push_back(std::move(segment));
            }
        }
        if(!pack.cues(track))return false;
        // Read all pack records before silencing nonverbal cues. Keep the
        // binding so no language falls back to a room message during a cry.
        if(!track.kind && track.rate==48000u) {
            island_announcement(track);
            const bool claire_cry=track.archive==195u && track.event==3u &&
                track.pc==0x8e6u && track.number==295u && track.samples==384536u;
            const bool wesker_grunt=track.archive==201u && track.event==6u &&
                (track.pc==0x24d6u || track.pc==0x2556u) &&
                track.number==436u && track.samples==29091u;
            const bool chris_grunt=track.archive==203u && track.event==5u &&
                ((track.pc==0x1220u && track.number==479u && track.samples==24018u) ||
                 (track.pc==0x123cu && track.number==480u && track.samples==43240u));
            if(claire_cry || wesker_grunt || chris_grunt)
                for(auto &segments:track.languages)segments.clear();
        }
        staged.push_back(std::move(track));
    }
    if(file.peek()!=std::char_traits<char>::eof())return false;
    publish_subtitles(audio_subtitles, std::move(staged));
#ifndef RECVX_DISTRIBUTION
    std::fprintf(stderr,"Native audio subtitles: tracks=%zu path=%ls format=RXASUB01\n",
        audio_subtitles.size(),path.c_str());
#endif
        return true;
}
const MessageSubtitle *message_track(uint32_t archive,uint32_t index,
    const unsigned char *bytes,size_t size) {
    const auto *track = message_by_id(archive, index);
    if (!track || size < track->words.size() * 2u) return nullptr;
    for (size_t i = 0; i < track->words.size(); ++i)
        if (word(bytes + 2u * i) != track->words[i]) return nullptr;
    const size_t at = track->words.size() * 2u;
    if (size >= at + 2u && word(bytes + at) != 0xffffu) return nullptr;
    return track;
}
wchar_t english(uint16_t code) {
    if((code>=0x21u && code<=0x3au) || (code>=0x41u && code<=0x5au))return wchar_t(code+32u);
    if(code>=0x10u && code<=0x19u)return wchar_t(L'0'+code-0x10u);
    switch(code) {
    case 0: return L' ';case 1:return L'!';case 2:return L'"';case 5:return L'%';
    case 7:return L'\'';case 8:return L'(';case 9:return L')';case 11:return L'+';
    case 12:return L',';case 13:return L'-';case 14:return L'.';case 15:return L'/';
    case 26:return L':';case 27:return L';';case 31:return L'?';
    case 0x3c:return L'×';case 0x3e:return L'·';case 0x3f:return L'_';
    case 0x5b:return L'α';case 0x5c:return L'ε';case 0x5e:return L'~';case 0x5f:return L'®';
    default:return 0;
    }
}
struct AxeLabel { const wchar_t *name,*detail; };
constexpr AxeLabel axe_labels[]={
    {L"Great Axe",L"One hand. Longer reach."},
    {L"巨斧",L"可单手挥动，攻击范围比小刀更远。"},
    {L"大斧",L"片手で振れ、ナイフより遠くまで届く。"},
    {L"巨斧",L"可單手揮動，攻擊範圍比小刀更遠。"},
    {L"Grande hache",L"À une main. Portée accrue."},
    {L"Große Axt",L"Einhändig. Mehr Reichweite."},
    {L"Gran hacha",L"A una mano. Mayor alcance."},
    {L"Секира",L"Дальнобойнее ножа."},
    {L"대형 도끼",L"한 손으로 휘두르며 칼보다 길다."},
    {L"Ascia pesante",L"A una mano. Più portata."},
    {L"Machado grande",L"Uma mão. Maior alcance."},
    {L"Wielki topór",L"Jednoręczny. Duży zasięg."},
    {L"Büyük balta",L"Tek elli. Uzun menzilli."},
    {L"Велика сокира",L"Б'є далі за ніж."},
    {L"Gran hacha",L"A una mano. Mayor alcance."},
    {L"Machado grande",L"Uma mão. Maior alcance."},
    {L"Velká sekera",L"Jednoruční. Delší dosah."},
    {L"فأس كبيرة",L"بيد واحدة ومدى أطول من السكين."}
};
static_assert(std::size(axe_labels)==recvx_ui_columns);
std::wstring expand(std::wstring text,unsigned language,const RecvxMessageDrawList &draw,
    const unsigned char *parent,bool allow_ink=false) {
    size_t at=0;
    while((at=text.find(L"[ITEM:",at))!=std::wstring::npos) {
        if(at+11>text.size() || text[at+10]!=L']')return {};
        const auto hex=text.substr(at+6,4);
        if(hex.find_first_not_of(L"0123456789abcdefABCDEF")!=std::wstring::npos)return {};
        unsigned long id=wcstoul(hex.c_str(),nullptr,16);
        // Use the source argument even before its name has any visible glyphs.
        if(id==0xffffu) {
            if(draw.resolved_item_valid)id=draw.resolved_item_id;
            else for(unsigned i=0;i<draw.count;++i)
                if(draw.origins[i].names && draw.origins[i].parent_bytes==parent){id=draw.origins[i].index;break;}
        }
        if(id==8u && draw.axe_variant) {
            const std::wstring axe=axe_labels[language].name;
            text.replace(at,11,axe);at+=axe.size();continue;
        }
        const auto found=names.find(unsigned(id));if(found==names.end())return {};
        const auto &entry=found->second;
        const auto &name=entry.text[language].empty()?entry.text[0]:entry.text[language];
        text.replace(at,11,name);at+=name.size();
        // Korean object, subject and topic particles depend on the last
        // pronounced syllable of the resolved item, including ITEM:FFFF.
        if(recvx_ui_language()==RecvxUiLanguage::Korean && !name.empty() && at<text.size()) {
            const wchar_t last=name.back();
            const bool final_sound=(last>=0xac00 && last<=0xd7a3) ?
                ((last-0xac00)%28!=0) : wcschr(L"013678FLMNRflmnr",last)!=nullptr;
            if(text[at]==L'을')text[at]=final_sound?L'을':L'를';
            else if(text[at]==L'이')text[at]=final_sound?L'이':L'가';
            else if(text[at]==L'은')text[at]=final_sound?L'은':L'는';
        }
    }
    // Parse paragraph ink after item expansion. Other
    // placeholders/symbols still require their existing source atlas path.
    for(size_t marker=text.find(L'[');marker!=std::wstring::npos;marker=text.find(L'[',marker)) {
        if(!allow_ink || text.compare(marker,7,L"[COLOR:") || marker+14>text.size() ||
           text[marker+13]!=L']')return {};
        marker+=14;
    }
    return text;
}
bool source_text(const Key &key,uint32_t visible_word,const RecvxMessageDrawList &draw,
    unsigned language,const unsigned char *parent,std::wstring &text,size_t &visible) {
    text.clear();visible=0;
    for(size_t i=0;i<key.words.size();++i) {
        const auto code=key.words[i];
        if(code==0xff00u)text+=L'\n';
        else if(code==0xff01u)text+=L' ';
        else if(code==0xff02u){if(++i>=key.words.size())return false;}
        else if(code==0xff03u) {
            if(++i>=key.words.size())return false;
            wchar_t token[12]={};swprintf_s(token,L"[ITEM:%04X]",unsigned(key.words[i]));
            auto name=expand(token,language,draw,parent);
            if(name.empty())return false;
            text+=name;
        } else if(code>=0xfe00u && code<=0xfe0fu)continue;
        else if(english(code))text+=english(code);
        else return false; // Choice anchors and image symbols keep source layout.
        if(i<=visible_word)visible=text.size();
    }
    return true;
}
// A numeric keypad page has no prose: every digit is an original selection
// cell. Catalog prose must not be drawn over those independently owned cells.
bool numeric_choice_page(const Key &key) {
    unsigned choices=0;bool digit=false;
    for(const auto code:key.words) {
        if(code==0xff04u) {
            if(choices && !digit)return false;
            ++choices;digit=false;
        } else if(code>=0x10u && code<=0x19u) {
            if(!choices || digit)return false;
            digit=true;
        } else if(code!=0xff00u && code!=0xff01u &&
                  !(code>=0xfe00u && code<=0xfe0fu))return false;
    }
    return choices>1u && digit;
}
/* RM9180 message 27 and its legacy alias keep their four puzzle glyphs in
 * the original atlas. Use the catalog wording for the following prose run. */
std::wstring symbol_confirmation_suffix(const Key &key,const std::wstring &translation) {
    static const uint16_t words[]={0xff00,0x1e,4,6,10,0xff01,0x49,0x53,0xff01,
        0x45,0x4e,0x54,0x45,0x52,0x45,0x44,0x0e};
    if(key.names || key.index!=27u || (key.archive!=184u && key.archive!=0u) ||
       key.words.size()!=std::size(words) || !std::equal(key.words.begin(),key.words.end(),words))return {};
    constexpr wchar_t symbols[]=L"[AA][CROWN][HEART]";
    const auto start=translation.find(symbols);
    if(start==std::wstring::npos)return {};
    const auto last=start+std::size(symbols)-1u;
    const auto stop=translation.find(L']',last);
    if(stop==std::wstring::npos)return {};
    const auto suit=translation.substr(last,stop-last+1u);
    if(suit!=L"[CLUB]" && suit!=L"[SPADE]")return {};
    return translation.substr(0,start)+translation.substr(stop+1u);
}
bool same_run(const RecvxMessageTextOrigin &previous,const RecvxMessageTextOrigin &next) {
    if(previous.bytes!=next.bytes || previous.parent_bytes!=next.parent_bytes ||
       previous.index!=next.index || previous.archive_entry!=next.archive_entry ||
       previous.names!=next.names)return false;
    if(!previous.bytes)return true;
    // Source choice anchors and embedded names start separate presentation runs.
    // Coordinate gaps alone cannot distinguish a word-space from a new choice.
    if(next.word<=previous.word || next.size!=previous.size || next.word>=next.size/2u)return false;
    for(uint32_t w=previous.word+1;w<next.word;++w) {
        const auto code=word(previous.bytes+2u*w);
        if(code==0xff04u || code==0xff03u)return false;
        if(code==0xff02u)++w;
    }
    return true;
}
bool mixed_body_colors(const Key &key,unsigned initial_color) {
    unsigned color=initial_color;
    for(size_t w=0;w<key.words.size();++w) {
        const auto code=key.words[w];
        if(code==0xff04u)break; // Choices keep their own source colors.
        if(code==0xff02u || code==0xff03u){++w;continue;}
        if(code>=0xfe01u && code<=0xfe05u)color=code-0xfe01u;
        else if(code<1296u && color!=initial_color)return true;
    }
    return false;
}
}

// This recording joins the monitor verses around a different middle passage.
// Its timing is in source frames, independent of movie and story clocks.
static std::wstring gallery_berceuse(unsigned column,unsigned played,int relative)
{
    static constexpr const wchar_t *middle[][4]={
        {L"She had a secret kept from the King",L"who ruled the kingdom As her own",L"The King knew not",L"His bride seemed as good as gold"},
        {L"王后有个秘密，一直瞒着国王",L"她把整个王国当成自己的领地",L"国王却浑然不知",L"在他眼中，新娘善良如天使"},
        {L"王妃には王に隠した秘密があった",L"王国を我が物として治めていたのだ",L"王は知る由もなかった",L"王妃はまるで天使のように見えた"},
        {L"王后有個秘密，一直瞞著國王",L"她把整個王國當成自己的領地",L"國王卻渾然不知",L"在他眼中，新娘善良如天使"},
        {L"Elle cachait un secret au roi",L"Elle régnait comme si tout était à elle",L"Le roi n’en savait rien",L"Sa belle semblait si vertueuse"},
        {L"Sie verbarg ein Geheimnis vor dem König",L"Sie regierte, als wär’s ihr eigenes Reich",L"Der König ahnte nichts",L"Seine Braut schien gut wie Gold"},
        {L"Le ocultaba un secreto al rey",L"Gobernaba como si el reino fuera suyo",L"El rey nada sabía",L"Su esposa parecía un alma de Dios"},
        {L"От короля она скрывала тайну",L"Правила страной как своей",L"Король и не подозревал",L"Его невеста казалась добродетельной"},
        {L"왕비는 왕에게 비밀을 숨겼네",L"제 나라인 양 왕국을 다스렸지",L"왕은 알지 못했네",L"신부는 한없이 착해 보였으니"},
        {L"Al re nascondeva un segreto",L"Regnava come se il regno fosse suo",L"Il re non lo sapeva",L"La sua sposa pareva un angelo"},
        {L"Ela escondia um segredo do rei",L"Governava como se o reino fosse seu",L"O rei de nada sabia",L"Sua noiva parecia um anjo"},
        {L"Skrywała przed królem tajemnicę",L"Rządziła królestwem jak własnym",L"Król o niczym nie wiedział",L"Jego wybranka zdała się aniołem"},
        {L"Kraldan sakladığı bir sır vardı",L"Krallığı kendi malı gibi yönetirdi",L"Kralın haberi yoktu",L"Gelini melek gibi görünürdü"},
        {L"Від короля вона ховала таємницю",L"Правила королівством, наче своїм",L"Король і не здогадувався",L"Його наречена здавалася янголом"},
        {L"Le ocultaba un secreto al rey",L"Gobernaba como si el reino fuera suyo",L"El rey no lo sabía",L"Su esposa parecía un ángel"},
        {L"Ela escondia um segredo do rei",L"Governava como se o reino fosse seu",L"O rei nada sabia",L"A sua noiva parecia um anjo"},
        {L"Před králem skrývala tajemství",L"Vládla království jako vlastnímu",L"Král nic netušil",L"Jeho nevěsta se zdála být andělem"},
        {L"أخفت عن الملك سرا",L"وحكمت المملكة كأنها ملك لها",L"ولم يعلم الملك شيئا",L"فقد بدت عروسه في غاية الطيبة"},
    };
    static_assert(std::size(middle)==recvx_ui_columns);
    struct Cue {unsigned start,end;};
    static constexpr Cue cues[]={
        {0,223680},{223680,391680},{391680,717120},
        {717120,962880},{962880,1144320},{1144320,1205760},{1205760,1540860},
        {1540860,1788540},{1788540,1933500},{1933500,2095740},{2095740,2314000}
    };
    for(size_t i=0;i<std::size(cues);++i) {
        if(played<cues[i].start || played>=cues[i].end)continue;
        const int line=int(i)+relative;
        if(line<0 || line>=int(std::size(cues)))return {};
        if(line>=3 && line<7)return middle[column][line-3];
        const bool opening=line<3;
        const size_t index=size_t(opening?line:line-7);
        const auto *song = media_track(2u, opening ? 128u : 162u, opening ? 85u : 116u,
            [opening, column](const AudioSubtitle &track) {
                return track.rate == 48000u && track.samples == (opening ? 749974u : 805768u) &&
                       track.languages[column].size() == (opening ? 3u : 4u);
            });
        return song ? song->languages[column][index].text : std::wstring{};
    }
    return {};
}

// The gallery reads the existing localized song intervals by media
// identity. It never creates a story cue or advances the movie clock.
std::wstring recvx_music_lyric(bool movie,unsigned number,unsigned frames,unsigned played,int relative)
{
    const unsigned column=game_column();
    if(column>=recvx_ui_columns || (relative!=0 && relative!=1))return {};
    if(!movie && number==113u && frames==2314000u)return gallery_berceuse(column,played,relative);
    if(movie ? number!=15u : (number!=85u && number!=116u))return {};
    const unsigned archive = movie ? 204u : number == 85u ? 128u : 162u;
    std::wstring result;
    media_track(movie ? 1u : 2u, archive, number, [&](const AudioSubtitle &track) {
        if (track.rate != 48000u || track.samples != frames) return false;
        const auto &lines = track.languages[column];
        for (size_t i = 0; i < lines.size(); ++i) {
            if (played < lines[i].start || played >= lines[i].end) continue;
            const size_t index = i + size_t(relative);
            if (index < lines.size()) result = lines[index].text;
            return true;
        }
        return false;
    });
    return result;
}

bool recvx_game_text_load(const std::filesystem::path &path) {
    catalog.clear();names.clear();missing.clear();subtitle_tracks.clear();message_subtitles.clear();
    audio_subtitles.clear();
    extended_text_loaded.fill(false);
    auto selected=path;
    if(selected.empty()) {
        selected=recvx::paths::asset(L"text/catalog.rxt");
        if(selected.empty()) {
            std::fprintf(stderr,"Native text catalog absent: ordinary source-English Unicode active; local translations unavailable\n");
            return true;
        }
    }
    LanguagePack pack;
    // A custom catalog with another filename may coexist with the default
    // catalog. Give it its own companion instead of binding the wrong one.
    const auto companion=selected.parent_path()/
        (!_wcsicmp(selected.filename().c_str(),L"catalog.rxt")?std::wstring(L"languages.rxt"):
         selected.stem().wstring()+L".languages.rxt");
    if(!pack.open(companion)) {
#ifndef RECVX_DISTRIBUTION
        std::fprintf(stderr,"Invalid language pack: %ls\n",companion.c_str());
#else
        std::fputs("Invalid language or subtitle data\n",stderr);
#endif
        return false;
    }
    // Only indexed language packs require the full subtitle timeline.
    // Preserve standalone catalogs and explicit path diagnostics.
    if(path.empty() && pack.active) {
        for(const auto *name:{L"subtitles.rxt",L"audio_subtitles.rxt",L"message_subtitles.rxt"}) {
            std::error_code ec;
            if(!std::filesystem::exists(selected.parent_path()/name,ec) && !ec) {
                std::fputs("Native text companions missing, using English\n",stderr);
                return true;
            }
        }
    }
    for(unsigned i=recvx_ui_base_columns;i<recvx_ui_columns;++i)
        if(!pack.available[i])std::fprintf(stderr,"Missing %s game text, using English\n",
            recvx_ui_language_code(RecvxUiLanguage(i+1)));
    std::ifstream file(selected,std::ios::binary);char magic[8]={};uint32_t count=0;
    if(!file.read(magic,8) || (memcmp(magic,"RXTEXT01",8) && memcmp(magic,"RXTEXT02",8)) ||
       !read32(file,count) || count>32768u) {
#ifndef RECVX_DISTRIBUTION
        std::fprintf(stderr,"Native text catalog invalid: %ls\n",selected.c_str());
#else
        std::fputs("Invalid language or subtitle data\n",stderr);
#endif
        return false;
    }
    std::map<Key,Entry> staged;std::map<unsigned,Entry> staged_names;
    const unsigned columns=memcmp(magic,"RXTEXT02",8)==0?4u:3u;
    if(!pack.bind(file,count))return false;
    for(uint32_t i=0;i<count;++i) {
        Key key={};uint32_t kind=0,size=0;Entry entry;
        if(!read32(file,key.archive) || !read32(file,key.index) || !read32(file,kind) || kind>1u ||
           !read32(file,size) || size>32768u)return false;
        key.names=kind!=0;key.words.resize(size);
        for(auto &code:key.words) {unsigned char bytes[2];if(!file.read(reinterpret_cast<char *>(bytes),2))return false;code=word(bytes);}
        for(unsigned language=0;language<columns;++language)if(!string(file,entry.text[language]))return false;
        if(!pack.entry(entry) || !staged.emplace(key,entry).second)return false;
        if(key.names)staged_names.emplace(key.index,entry);
    }
    if(file.peek()!=std::char_traits<char>::eof())return false;
#ifndef RECVX_DISTRIBUTION
    std::fprintf(stderr,"Native text catalog: entries=%zu names=%zu languages=%u path=%ls\n",staged.size(),staged_names.size(),columns+unsigned(std::count(pack.available.begin(),pack.available.end(),true)),selected.c_str());
#endif
    if(!load_subtitles(selected.parent_path()/L"subtitles.rxt",pack) ||
       !load_message_subtitles(selected.parent_path()/L"message_subtitles.rxt",pack) ||
       !load_audio_subtitles(selected.parent_path()/L"audio_subtitles.rxt",pack) ||
       !pack.finished()) {
        subtitle_tracks.clear();message_subtitles.clear();audio_subtitles.clear();
#ifndef RECVX_DISTRIBUTION
        std::fprintf(stderr,"Native subtitle or language companion invalid: %ls\n",selected.c_str());
#else
        std::fputs("Invalid language or subtitle data\n",stderr);
#endif
        return false;
    }
    catalog=std::move(staged);names=std::move(staged_names);
    extended_text_loaded=pack.available;
    return true;
}

static bool subtitle_dialogue(recvx::QuadRenderer &renderer,
    RecvxGameTextPresenter &presenter,const RecvxEventRuntime *event,bool movie,uint64_t movie_samples,
    std::vector<RecvxUiLine> &lines) {
    // STAFF owns its entire silent subtitle interval, including the song.
    // Never fall through to a previous escape movie or a message cue.
    if (movie && event->movie_number == 15u) return true;
    // A whole-media timeline owns its silent intervals too. Message changes
    // cannot reset its sample origin or reintroduce the Japanese wait fallback.
    const auto &voice_cue = event->voice_cue;
    const auto &movie_cue = event->movie_cue;
    const bool valid = movie ? movie_cue.valid != 0 : voice_cue.valid != 0;
    const uint64_t room = movie ? movie_cue.room_generation : voice_cue.room_generation;
    const uint32_t archive = movie ? movie_cue.archive : voice_cue.archive;
    const uint32_t id = movie ? movie_cue.event_id : voice_cue.event_id;
    const uint32_t pc = movie ? movie_cue.script_pc : voice_cue.script_pc;
    const uint32_t number = movie ? movie_cue.number : voice_cue.voice_number;
    const auto *media = valid && room == event->room->actor_graph_generation &&
        archive == event->text_archive_entry ? audio_track(unsigned(movie), archive, id, pc, number) : nullptr;
    if (media) {
        const auto &track = *media;
        if(!event->data || track.script_start>event->size ||
           track.script.size()>event->size-track.script_start ||
           memcmp(event->data+track.script_start,track.script.data(),track.script.size()))return true;
        uint64_t elapsed=0;
        if(movie) {
            uint32_t cs=0;
            if(event->movie_number!=track.number ||
               !event->movie_check || event->movie_check(event->movie_check_context)<=0 ||
               !event->movie_time || event->movie_time(event->movie_time_context,&cs))return true;
            elapsed=movie_samples!=~uint64_t(0)?movie_samples:uint64_t(cs)*track.rate/100u;
        } else {
            RecvxVoiceRuntimeSnapshot voice={};
            if(!event->voice_snapshot || event->voice_snapshot(event->voice_snapshot_context,&voice) ||
               voice.generation!=voice_cue.voice_generation || voice.voice_number!=number ||
               !voice.started || !voice.active || voice.ended || voice.sample_rate!=track.rate ||
               voice.total_samples!=track.samples)return true;
            elapsed=voice.played_samples;
        }
        const unsigned language=game_column();
        if(language>=recvx_ui_columns)return false;
        for(const auto &segment:track.languages[language]) {
            // Both speakers use this snapshot, even when their intervals overlap.
            if(elapsed<segment.start)break;
            if(elapsed>=segment.end)continue;
            if(!subtitle_page(segment.text,renderer.ui_pixel_density(),elapsed-segment.start,
                             segment.end-segment.start,lines,true,segment.style))return false;
        }
        return true;
    }
    const auto &message=event->message_cue;
    const bool opening=event->voice_cue.valid && event->voice_cue.archive==1u &&
        event->voice_cue.event_id==32u && event->voice_cue.voice_number<=2u && !movie;
    if(!opening && message.valid && event->message && !event->message->system_table &&
       message.room_generation==event->room->actor_graph_generation &&
       event->message->index==message.message_index+1u &&
       event->message->end==message.end && event->room->resource &&
       message.start<=message.end && message.end<=event->room->resource->size &&
       message.movie_clock==unsigned(movie)) {
        const auto *track=message_track(message.archive,message.message_index,
            event->room->resource->data+message.start,message.end-message.start);
        if(track) {
            uint64_t numerator=event->message->presentation_ticks,denominator=1;
            if(movie) {
                uint32_t cs=0;
                if(!event->movie_check || event->movie_check(event->movie_check_context)<=0 ||
                   !event->movie_time || event->movie_time(event->movie_time_context,&cs) ||
                   cs<message.movie_origin_cs)return true;
                numerator=uint64_t(cs-message.movie_origin_cs)*30u;denominator=100;
            } else if(message.voice_clock) {
                RecvxVoiceRuntimeSnapshot voice={};
                if(!event->voice_snapshot || event->voice_snapshot(event->voice_snapshot_context,&voice) ||
                   voice.generation!=message.voice_generation || !voice.started || !voice.active ||
                   voice.ended || !voice.sample_rate || voice.played_samples<message.voice_sample_origin)return true;
                // Message 8 spans a lead-in and a reply. The reviewed voice 60
                // timeline owns the complete line in every language.
                if(message.archive==7u && message.event_id==4u && message.message_index==8u &&
                   message.script_pc==0x6ceu && voice.voice_number==59u &&
                   voice.sample_rate==48000u && voice.total_samples==49528u &&
                   event->voice_cue.valid && event->voice_cue.script_pc==0x6d2u &&
                   event->voice_cue.voice_generation==voice.generation &&
                   audio_track(0u, 7u, 4u, 0x6ecu, 60u))return true;
                numerator=(voice.played_samples-message.voice_sample_origin)*30u;
                denominator=voice.sample_rate;
            } else if(!event->flags[5].words || !event->flags[5].count ||
                      !(event->flags[5].words[0]&0x200u)) {
                return true;
            }
            const unsigned language=game_column();
            if(language>=recvx_ui_columns)return false;
            for(const auto &segment:track->languages[language]) {
                if(numerator<uint64_t(segment.start)*denominator ||
                   numerator>=uint64_t(segment.end)*denominator)continue;
                if(!subtitle_page(segment.text,renderer.ui_pixel_density(),
                    numerator-uint64_t(segment.start)*denominator,
                    uint64_t(segment.end-segment.start)*denominator,lines))return false;
                if(presenter.subtitle_message_serial!=message.serial ||
                   presenter.subtitle_message_segment!=segment.start ||
                   presenter.subtitle_message_room!=message.room_generation) {
                    std::fprintf(stderr,"Native message subtitle draw: archive=%u message=%u event=%u pc=0x%x serial=%llu clock=%s tick=%llu segment=%u\n",
                        message.archive,message.message_index,message.event_id,message.script_pc,
                        static_cast<unsigned long long>(message.serial),movie?"movie":message.voice_clock?"voice":"source-tick",
                        static_cast<unsigned long long>(numerator/denominator),segment.start);
                    presenter.subtitle_message_serial=message.serial;
                    presenter.subtitle_message_segment=segment.start;
                    presenter.subtitle_message_room=message.room_generation;
                }
                return true;
            }
            return true;
        }
    }
    if(movie || !event->voice_cue.valid || subtitle_tracks.empty())return true;
    const auto &cue=event->voice_cue;
    if(cue.room_generation!=event->room->actor_graph_generation ||
       cue.archive!=event->text_archive_entry)return true;
    RecvxVoiceRuntimeSnapshot voice={};
    if(!event->voice_snapshot ||
       event->voice_snapshot(event->voice_snapshot_context,&voice)!=0 ||
       voice.generation!=cue.voice_generation || voice.voice_number!=cue.voice_number ||
       !voice.active || !voice.started || voice.ended)return true;
    const bool report=presenter.subtitle_observed_generation!=voice.generation;
    presenter.subtitle_observed_generation=voice.generation;
    const auto voice_key = std::make_tuple(uint32_t(cue.archive), uint32_t(cue.event_id),
                                           uint32_t(cue.script_pc), uint32_t(cue.voice_number));
    if (const auto *matched = find_subtitle(subtitle_tracks, voice_key)) {
        const auto &track = *matched;
        // Same event bytes and PCM shape as the two locally reviewed discs.
        // No index-only admission and no fallback to a different voice clock.
        if(!event->data || track.script_start>event->size ||
           track.script.size()>event->size-track.script_start ||
           memcmp(event->data+track.script_start,track.script.data(),track.script.size()) ||
           voice.sample_rate!=track.rate || voice.total_samples!=track.samples) {
            if(report)std::fprintf(stderr,"Native subtitle binding rejected: archive=%u event=%u pc=0x%x voice=%u reason=script-or-audio-shape-mismatch\n",
                cue.archive,cue.event_id,cue.script_pc,unsigned(cue.voice_number));
            return true;
        }
        if(report)std::fprintf(stderr,"Native subtitle binding accepted: archive=%u event=%u pc=0x%x voice=%u message=%u generation=%llu\n",
            cue.archive,cue.event_id,cue.script_pc,unsigned(cue.voice_number),track.message,
            static_cast<unsigned long long>(voice.generation));
        const unsigned language=game_column();
        if(language>=recvx_ui_columns)return false;
        const auto &segments=track.languages[language];
        for(unsigned i=0;i<segments.size();++i) {
            const auto &segment=segments[i];
            if(voice.played_samples<segment.start || voice.played_samples>=segment.end)continue;
            if(!subtitle_page(segment.text,renderer.ui_pixel_density(),
                voice.played_samples-segment.start,segment.end-segment.start,lines))return false;
            if(presenter.subtitle_generation!=voice.generation || presenter.subtitle_segment!=i) {
#ifndef RECVX_DISTRIBUTION
                std::fprintf(stderr,"Native subtitle draw: archive=%u event=%u task=%u pc=0x%x message=%u voice=%u generation=%llu language=%ls segment=%u samples=%llu/%llu\n",
                    cue.archive,cue.event_id,unsigned(cue.task),cue.script_pc,track.message,
                    unsigned(cue.voice_number),static_cast<unsigned long long>(voice.generation),
                    recvx_ui_language_name(),i,static_cast<unsigned long long>(voice.played_samples),
                    static_cast<unsigned long long>(voice.total_samples));
#endif
                presenter.subtitle_generation=voice.generation;presenter.subtitle_segment=i;
            }
            return true;
        }
        return true; // Intentional silent intervals remain blank.
    }
    if(report)std::fprintf(stderr,"Native subtitle binding pending: archive=%u event=%u pc=0x%x voice=%u reason=no-reviewed-track\n",
        cue.archive,cue.event_id,cue.script_pc,unsigned(cue.voice_number));
    return true;
}

bool recvx_game_subtitle_draw(recvx::QuadRenderer &renderer,
    RecvxGameTextPresenter &presenter,const RecvxEventRuntime *event,bool movie,
    uint64_t movie_samples,RecvxBgmSubtitleReader bgm_reader) {
    if(!recvx_ui_subtitles_enabled() || !event || !event->room)return true;
    std::vector<RecvxUiLine> lines;
    const auto &cue=event->bgm_cue;
    if(!movie && bgm_reader && cue.valid && event->data &&
       cue.room_generation==event->room->actor_graph_generation && cue.archive==event->text_archive_entry) {
        const auto *song = audio_track(2u, cue.archive, cue.event_id, cue.script_pc, cue.number);
        recvx::BgmSubtitleClock clock{};
        if (song && song->script_start <= event->size &&
            song->script.size() <= event->size - song->script_start &&
            !memcmp(event->data + song->script_start, song->script.data(), song->script.size()) &&
            bgm_reader(cue.number, clock) && clock.entry == song->number &&
            clock.rate == song->rate && clock.samples == song->samples) {
            const auto &track = *song;
            const unsigned language=game_column();
            if(language>=recvx_ui_columns)return false;
            for(const auto &segment:track.languages[language]) {
                if(clock.played<segment.start || clock.played>=segment.end)continue;
                if(!subtitle_page(segment.text,renderer.ui_pixel_density(),clock.played-segment.start,
                                  segment.end-segment.start,lines,true,SubtitleStyle::MonitorLyrics))return false;
                break;
            }
        }
    }
    // Upload all active subtitle lines together, including overlapping voices.
    if(!subtitle_dialogue(renderer,presenter,event,movie,movie_samples,lines))return false;
    return lines.empty() || recvx_ui_text_draw(renderer,recvx::QuadRenderer::subtitle_texture_slot,
                                              presenter.subtitle_texture,lines);
}

std::wstring recvx_game_item_label(unsigned id,bool axe)
{
    const unsigned language=game_column();
    if(language>=recvx_ui_columns)return {};
    if(id==8u && axe)return axe_labels[language].name;
    const auto found=names.find(id);
    if(found==names.end())return {};
    const auto &entry=found->second.text;
    return entry[language].empty()?entry[0]:entry[language];
}

std::wstring recvx_game_result_label(const RecvxMessageTextOrigin &origin)
{
    if(origin.index==269u) {
        if(recvx_ui_language()==RecvxUiLanguage::Chinese)return L"评级";
        if(recvx_ui_language()==RecvxUiLanguage::TraditionalChinese)return L"評級";
    }
    const auto found=catalog.find(key_for(origin));
    const unsigned language=game_column();
    if(found==catalog.end() || language>=recvx_ui_columns)return {};
    const auto &label=found->second.text[language];
    return label.empty()?found->second.text[0]:label;
}

bool recvx_game_computer_caption_draw(recvx::QuadRenderer &renderer,
    RecvxGameTextPresenter &presenter,const RecvxMessageTextOrigin &origin,
    float x,float y,bool &handled) {
    handled=false;
    if(!origin.bytes || origin.names || !origin.size || origin.size>65536u ||
       !std::isfinite(x) || !std::isfinite(y))return false;
    const auto found=catalog.find(key_for(origin));
    const unsigned language=game_column();
    if(language>=recvx_ui_columns)return false;
    if(found==catalog.end() || found->second.text[language].empty())return true;
    // F1/F2 owns visibility and the anchor. Reuse fixed-size scene typography,
    // the existing raster/cache and resource lifetime, without another clock.
    RecvxUiLine box={found->second.text[language],int(std::lround(x)),
        int(std::lround(y)),504,80,scene_text_pixels,0xffffffffu};
    box.region=RecvxUiRegion::Message;
    std::vector<RecvxUiLine> lines;
    if(box.text.find(L"[COLOR:")!=std::wstring::npos && !paragraph_ink(box))return false;
    if(!recvx_ui_paragraph(box,box.text.size(),renderer.ui_pixel_density(),lines,2,
        scene_text_gap))return false;
    if(!recvx_ui_text_draw(renderer,recvx::QuadRenderer::game_text_texture_slot,
        presenter.texture,lines))return false;
    handled=true;return true;
}

// Only exact source pages at an authored FE08 or zero-wait boundary
// belong to the subtitle overlay.
static bool subtitle_page_matches(const MessageSubtitle &track, const RecvxMessageTextOrigin &origin) {
    const auto page = key_for(origin).words;
    for (size_t at = 0; at < track.words.size(); ++at) {
        if (at && track.words[at - 1] != 0xfe08u &&
            !(at >= 2 && track.words[at - 2] == 0xff02u && !track.words[at - 1])) continue;
        if (page.size() <= track.words.size() - at &&
            std::equal(page.begin(), page.end(), track.words.begin() + at)) return true;
    }
    return false;
}

bool recvx_game_text_draw(recvx::QuadRenderer &renderer,RecvxGameTextPresenter &presenter,
    const RecvxMessageDrawList &draw,float offset_x,bool clip_canvas,
    bool (&replaced)[RECVX_MESSAGE_MAX_GLYPHS],RecvxGameTextLayout layout,float document_scroll_x) {
    if(draw.count>RECVX_MESSAGE_MAX_GLYPHS || !std::isfinite(offset_x) ||
       !std::isfinite(document_scroll_x))return false;
    const bool document=layout==RecvxGameTextLayout::Document || layout==RecvxGameTextLayout::DocumentTitle;
    const bool cover=layout==RecvxGameTextLayout::DocumentTitle;
    const bool inventory=layout==RecvxGameTextLayout::InventoryPrompt;
    const bool japanese=recvx_ui_language()==RecvxUiLanguage::Japanese;
    const bool arabic=recvx_ui_language()==RecvxUiLanguage::Arabic;
    // Japanese original descriptions can require three rows. Keep the
    // compact grid inside the same 96-pixel panel.
    const unsigned inventory_gap=japanese?inventory_compact_gap:inventory_text_gap;
    const int inventory_first_y=japanese?inventory_compact_y:inventory_text_first_y;
    const uint32_t colors[]={0xffffffffu,0xff20e0ffu,0xffff2020u,0xff20ff20u,0xff606060u};
    bool staged[RECVX_MESSAGE_MAX_GLYPHS]={};std::vector<RecvxUiLine> lines;
    std::set<const unsigned char *> handled;
    const unsigned language=game_column();
    for(unsigned i=0;i<draw.count;) {
        const auto &g=draw.glyphs[i];
        // A leading item and the following prose share one paragraph. Start
        // at the name's anchor even while the source is still revealing it.
        const auto &glyph_origin=draw.origins[i];
        const bool leading_item=i==0 && layout==RecvxGameTextLayout::Examination &&
            glyph_origin.names && glyph_origin.parent_bytes &&
            glyph_origin.parent_bytes==draw.leading_item_page.bytes;
        const auto &origin=leading_item?draw.leading_item_page:glyph_origin;
        // Only FAQ-aligned event subtitles move to the overlay. Suppress their
        // old source-glyph lane even when subtitles are disabled; ordinary
        // examination, item, document and menu records keep their existing path.
        if(layout==RecvxGameTextLayout::Examination && !origin.names && origin.bytes) {
            const auto *subtitle = message_by_id(origin.archive_entry, origin.index);
            if (subtitle && subtitle_page_matches(*subtitle, origin)) {
                staged[i] = true;
                ++i;
                continue;
            }
        }
        if(g.color>=5u || !std::isfinite(g.x) || !std::isfinite(g.y))return false;
        if(staged[i]){++i;continue;}
        if(origin.bytes && !handled.insert(origin.bytes).second){++i;continue;}
        // An exact byte stream plus admitted resource/index identifies text.
        if(origin.bytes && origin.size && origin.size<=65536u && !origin.names) {
            const Key key=key_for(origin);const auto found=catalog.find(key);
            if(numeric_choice_page(key)){++i;continue;}
#ifndef RECVX_DISTRIBUTION
            if(language && (found==catalog.end() || found->second.text[language].empty()) && missing.insert(key).second) {
                std::fprintf(stderr,"Native text translation pending: archive=%u index=%u names=%u language=%ls\n",
                    key.archive,key.index,unsigned(key.names),recvx_ui_language_name());
            }
#endif
            // Admission must use the complete page, not the currently visible
            // prefix. Later color controls must not switch languages mid-reveal.
            unsigned last=i;uint32_t visible_word=origin.word;
            const bool mixed=mixed_body_colors(key,g.color);
            for(unsigned j=i;j<draw.count;++j) {
                if(draw.origins[j].bytes==origin.bytes) {
                    last=j;visible_word=(std::max)(visible_word,draw.origins[j].word);
                } else if(draw.origins[j].parent_bytes==origin.bytes)last=j;
            }
            const bool annotated=found!=catalog.end() &&
                found->second.text[language].find(L"[COLOR:")!=std::wstring::npos;
            if(layout!=RecvxGameTextLayout::Source && (!mixed || (document && annotated))) {
                std::wstring source;size_t visible=0;
                if(source_text(key,visible_word,draw,language,origin.bytes,source,visible)) {
                    if(leading_item && !visible_word) {
                        // No body glyph yet. Map the actual name cursor (including
                        // spaces) to the expanded prefix before scaling the page.
                        const auto name_words=key_for(glyph_origin).words.size();
                        const auto shown=size_t(draw.origins[last].word)+1u;
                        if(!name_words || shown>name_words)return false;
                        const auto name=recvx_game_item_label(glyph_origin.index,draw.axe_variant!=0);
                        visible=(name.size()*shown+name_words-1u)/name_words;
                    }
                    std::wstring text=source;
                    // English also uses the catalog when the source has no ink.
                    const bool axe_description=inventory && draw.axe_variant && key.archive==0u && key.index==8u;
                    if(axe_description || ((language || annotated) && found!=catalog.end() &&
                       !found->second.text[language].empty())) {
                        text=axe_description ? axe_labels[language].detail :
                            expand(found->second.text[language],language,draw,origin.bytes,document || annotated);
                    }
                    if(!text.empty()) {
                        // Fixed reading bounds must not follow leading source
                        // spaces, nor a later PARTS write during page scrolling.
                        const int x=document?64:inventory?inventory_text_left:int(std::lround(g.x));
                        const int y=cover?206:document?64:inventory?
                            (japanese?inventory_first_y:inventory_text_top):int(std::lround(g.y));
                        // The FILE document EXIT control occupies the source
                        // navigation band beginning at x=560. Reserve a
                        // 24-pixel logical gutter so the final body line and
                        // its outline can never enter that control's area.
                        constexpr int document_text_width=472;
                        // Cover/title pages do not share the EXIT body band;
                        // keep their established centered width unchanged.
                        const int text_width=cover?512:document?document_text_width:
                            inventory?inventory_text_width:(std::max)(8,640-x-24);
                        RecvxUiLine box={text,x,y,text_width,
                            cover?100:document?350:inventory?
                                inventory_text_height-(japanese?4:0):(std::max)(8,460-y),
                            cover?36u:inventory?inventory_text_pixels:document?28u:scene_text_pixels,colors[g.color]};
                        box.centered=cover;
                        box.region=document?RecvxUiRegion::Document:inventory?RecvxUiRegion::Inventory:RecvxUiRegion::Message;
                        // Tags must never count toward the typewriter cursor.
                        if((document || annotated) && !paragraph_ink(box))return false;
                        if(document || source.empty())visible=box.text.size();
                        else visible=(box.text.size()*visible+source.size()-1)/source.size();
                        if(!recvx_ui_paragraph(box,visible,renderer.ui_pixel_density(),lines,
                            inventory ? (japanese?3u:2u) : cover?2u:0u,inventory?inventory_gap:scene_text_gap,
                            document && !cover ? 2u*box.pixels : 0u,(document && !cover) || (inventory && !japanese),
                            inventory?RecvxUiParagraphFlow::Inventory:document && !cover?
                                RecvxUiParagraphFlow::Document:RecvxUiParagraphFlow::Prose))return false;
                        for(unsigned j=i;j<=last;++j)
                            if(draw.origins[j].bytes==origin.bytes || draw.origins[j].parent_bytes==origin.bytes)staged[j]=true;
                        ++i;continue;
                    }
                }
            }
            if(found!=catalog.end() && !found->second.text[language].empty() && (language!=0u || draw.axe_variant || annotated)) {
                // Expand the prose independently: a later atlas-symbol choice
                // must not reject an otherwise translated question.
                const auto &translated=found->second.text[language];
                auto text=expand(translated.substr(0,translated.find(L'\t')),
                                 language,draw,origin.bytes,annotated);
                if(!mixed && !text.empty()) {
                    for(unsigned j=i;j<=last;++j)
                        if(draw.origins[j].bytes==origin.bytes || draw.origins[j].parent_bytes==origin.bytes)staged[j]=true;
                    // Choices retain their source anchors and flash/cursor owner.
                    size_t choice_word=key.words.size();
                    for(size_t w=0;w<key.words.size();++w)if(key.words[w]==0xff04u){choice_word=w;break;}
                    const auto divider=text.find(L'\t');
                    const auto body=text.substr(0,divider);
                    size_t total=0,visible=0;
                    for(size_t w=0;w<choice_word;++w) {
                        const auto code=key.words[w];
                        if(code==0xff02u || code==0xff03u){++w;continue;}
                        if(code<0xfe00u || code==0xff01u){++total;if(w<=visible_word)++visible;}
                    }
                    // FF04 separates the question from the source-anchored choices.
                    // Keep RTL alignment inside the description panel from the first
                    // revealed glyph. Two compact rows fit above the pickup cursor.
                    const bool panel_choice=inventory && (japanese || arabic);
                    const int x=panel_choice?inventory_text_left:int(std::lround(g.x));
                    const int y=panel_choice?inventory_compact_y:int(std::lround(g.y));
                    int bottom=panel_choice?inventory_text_top+inventory_text_height:460;
                    if(choice_word<key.words.size()) {
                        for(unsigned j=i;j<=last;++j)
                            if(draw.origins[j].bytes==origin.bytes && draw.origins[j].word>choice_word)
                                bottom=(std::min)(bottom,int(std::lround(draw.glyphs[j].y))-4);
                    }
                    // A choice may leave less than one complete line above
                    // its source anchor. Preserve the minimum row height, but
                    // never switch font size when a selection cursor appears.
                    const int minimum_height=int(scene_text_pixels)+int(scene_text_gap);
                    RecvxUiLine box={body,x,y,panel_choice?inventory_text_width:(std::max)(8,640-x-24),
                        (std::max)(minimum_height,bottom-y),panel_choice?inventory_text_pixels:scene_text_pixels,colors[g.color]};
                    box.region=panel_choice?RecvxUiRegion::Inventory:RecvxUiRegion::Message;
                    if(annotated && !paragraph_ink(box))return false;
                    const size_t units=total ? (box.text.size()*visible+total-1)/total : box.text.size();
                    if(!box.text.empty() && !recvx_ui_paragraph(box,units,renderer.ui_pixel_density(),lines,
                        panel_choice?2u:0u,panel_choice?inventory_compact_gap:scene_text_gap,
                        0u,false,panel_choice?RecvxUiParagraphFlow::Inventory:RecvxUiParagraphFlow::Prose))return false;
                    if(choice_word<key.words.size()) {
                        for(unsigned j=i;j<=last;++j)if(draw.origins[j].bytes==origin.bytes && draw.origins[j].word>choice_word)
                            staged[j]=false; // Unicode source runs below localize each choice.
                    }
                    ++i;continue;
                }
            }
        }
        ++i;
    }
    // Exact original glyph positions remain the fallback for untranslated text,
    // colored runs, digits and special source layout. No message controls rerun.
    for(unsigned i=0;i<draw.count;) {
        if(staged[i]){++i;continue;}
        const auto &g=draw.glyphs[i];
        if(!english(g.code)){++i;continue;}
        unsigned end=i+1;
        while(end<draw.count && !staged[end] && english(draw.glyphs[end].code) &&
            draw.glyphs[end].y==g.y && draw.glyphs[end].color==g.color &&
            same_run(draw.origins[end-1],draw.origins[end]) &&
            draw.styles[end].valid==draw.styles[i].valid &&
            (!draw.styles[i].valid || (draw.styles[end].submission==draw.styles[i].submission &&
             draw.styles[end].scale_x==draw.styles[i].scale_x)) &&
            draw.glyphs[end].x>=draw.glyphs[end-1].x &&
            draw.glyphs[end].x-draw.glyphs[end-1].x<50.0f)++end;
        std::wstring text;
        size_t name_visible=std::wstring::npos;
        for(unsigned j=i;j<end;++j) {
            if(j>i && draw.glyphs[j].x>draw.glyphs[j-1].x+26.0f)text+=L' ';
            text+=english(draw.glyphs[j].code);staged[j]=true;
        }
        const auto &origin=draw.origins[i];
        bool source_choice=false,resource_choice_label=false;
        bool symbol_confirmation=false;
        int choice_width=0;
        // Standalone inventory/file names have their own row. Never enlarge
        // embedded item substitutions, which belong to the body layout.
        const bool standalone_name=origin.names && !origin.parent_bytes;
        if(language && origin.bytes && !origin.names && !numeric_choice_page(key_for(origin))) {
            const auto key=key_for(origin);const auto found=catalog.find(key);
            size_t choice=0;
            for(size_t w=0;w<origin.word && w<key.words.size();++w) {
                if(key.words[w]==0xff02u || key.words[w]==0xff03u){++w;continue;}
                if(key.words[w]==0xff04u)++choice;
            }
            source_choice=choice!=0;
            if(source_choice) {
                // Use the complete source cell, independent of reveal and the
                // selected color run. FF04 reserves 28 pixels for the next
                // cursor; FF01 advances 14 (message.c::bhControlMessage).
                const float scale=draw.styles[i].valid?draw.styles[i].scale_x:1.0f;
                if(!std::isfinite(scale) || scale<0.25f || scale>4.0f)return false;
                float right=616.0f,at=g.x;
                for(size_t w=origin.word;w<key.words.size();++w) {
                    const auto code=key.words[w];
                    if(code==0xff00u)break;
                    if(code==0xff04u){right=(std::min)(right,at-4.0f);break;}
                    if(code==0xff02u || code==0xff03u){++w;continue;}
                    if(code==0xff01u)at+=14.0f*scale;
                    else if(code<1296u)at+=recvx_message_font_size(code)*scale;
                }
                // The source cell is a logical placement hint, not a clipping
                // rectangle for localized glyphs.  Japanese labels such as
                // "いいえ" need more advance than the USA "No" while the
                // cursor still owns the following source position.  Keep the
                // fixed font size and give the label a bounded canvas-side
                // reserve; the paragraph fitter will wrap only if the text
                // itself cannot fit in that reserve.
                const int source_width=int(std::floor(right-g.x));
                const int canvas_width=(std::max)(8,616-int(std::lround(g.x)));
                choice_width=(std::min)(canvas_width,(std::max)(source_width,224));
            }
            if(!choice && origin.word==6u && found!=catalog.end()) {
                auto suffix=symbol_confirmation_suffix(key,found->second.text[language]);
                if(!suffix.empty()) {
                    size_t total=0,shown=0;
                    for(size_t w=origin.word;w<key.words.size();++w) {
                        if(!english(key.words[w]))continue;
                        ++total;
                        if(w<=draw.origins[end-1].word)++shown;
                    }
                    text=std::move(suffix);
                    name_visible=(text.size()*shown+total-1u)/total;
                    symbol_confirmation=true;
                }
            }
            if(choice && found!=catalog.end()) {
                const auto &translated=found->second.text[language];
                size_t start=0;
                for(size_t n=0;n<choice && start!=std::wstring::npos;++n) {
                    start=translated.find(L'\t',start);
                    if(start!=std::wstring::npos)++start;
                }
                if(start!=std::wstring::npos) {
                    const auto stop=translated.find(L'\t',start);
                    const auto label=expand(translated.substr(start,stop==std::wstring::npos?stop:stop-start),
                                            language,draw,origin.bytes);
                    if(!label.empty()){text=label;resource_choice_label=true;}
                }
            }
        }
        if(origin.names && origin.bytes) {
            const auto found=catalog.find(key_for(origin));
            if(found!=catalog.end() && !found->second.text[language].empty()) {
                const auto &full=found->second.text[language];
                size_t total=0,shown=0;
                for(size_t w=0;w+1<origin.size;w+=2)if(word(origin.bytes+w)<0xfe00u){++total;if(w/2<=draw.origins[end-1].word)++shown;}
                text=full;
                name_visible=total?(full.size()*shown+total-1)/total:full.size();
                // Keep the full Arabic run for shaping even when the parent
                // has not emitted its first glyph yet. Reveal via the clip mask.
                if(!standalone_name && !arabic) {
                    text.resize((std::min)(name_visible,text.size()));name_visible=std::wstring::npos;
                }
            }
        }
        // Japanese scene resources deliberately author Yes/No in English.
        // Keep resource-provided labels; host save dialogs have separate text.
        if(language && language!=unsigned(RecvxUiLanguage::Japanese)-1u &&
           !resource_choice_label && (text==L"Yes" || text==L"No"))
            text=recvx_ui_text(text==L"Yes"?RecvxUiText::Yes:RecvxUiText::No);
        if(origin.names && (origin.axe_variant || (draw.axe_variant && origin.index==8u))) {
            text=axe_labels[language].name;
            name_visible=text.size();
        }
        if(standalone_name) {
            const int x=int(std::lround(g.x)),y=int(std::lround(g.y));
            // SpriteOnOff's selected name is mpos.y=cen_pos[6][1]+10
            // (342 when open). Box list rows end below 299 and retain their
            // source positions. Keep the selected panel's animation offset.
            const int name_y=y>=332 ? y+(inventory_first_y-342) : y;
            // This is the name row's available area, not the width of the
            // English glyphs that happen to have been revealed this frame.
            // fv_SpriteNames places the list at +16 and parts_20b icons at
            // +296 on the same moving panel. Reserve a gutter before the icon
            // and its count, including for Latin model codes in an Arabic list.
            const bool box_column=arabic && layout==RecvxGameTextLayout::ItemBoxNames && y<332;
            constexpr int box_column_width=296-16-10;
            const int width=box_column?box_column_width:inventory_text_width;
            RecvxUiLine line={text,x,name_y,(std::min)(width,(std::max)(8,640-x-24)),
                inventory_text_row_height,inventory_text_pixels,colors[g.color]};
            line.right_aligned=box_column;
            if(draw.styles[i].valid) {
                if(draw.styles[i].scale_y!=1.0f || draw.styles[i].scale_cr!=1.0f ||
                   !std::isfinite(draw.styles[i].scale_x) || draw.styles[i].scale_x<0.25f || draw.styles[i].scale_x>4.0f)return false;
                line.horizontal_scale=draw.styles[i].scale_x;
            }
            line.visible_units=name_visible;
            line.region=RecvxUiRegion::Inventory;
            if(japanese && y>=332) {
                line.height=inventory_text_height-4;
                if(!recvx_ui_paragraph(line,name_visible,renderer.ui_pixel_density(),lines,
                    3u,inventory_gap,0u,false,RecvxUiParagraphFlow::Inventory))return false;
            } else lines.push_back(std::move(line));
        } else if(language==0u || (origin.bytes && !origin.names && numeric_choice_page(key_for(origin)))) {
            // Preserve every original English advance, including deliberate gaps.
            RecvxUiLine line={L"",int(std::lround(g.x)),int(std::lround(g.y)),
                (std::max)(8,int(std::ceil(draw.glyphs[end-1].x-g.x+32))),32,24,colors[g.color]};
            int previous=0;
            for(unsigned j=i;j<end;++j) {
                const int next=j+1<end?int(std::lround(draw.glyphs[j+1].x-g.x)):previous+24;
                line.text+=english(draw.glyphs[j].code);
                line.advances.push_back(next-previous);
                previous=next;
            }
            line.region=origin.names?RecvxUiRegion::Inventory:RecvxUiRegion::Message;
            lines.push_back(std::move(line));
        } else {
            const bool arabic_name=origin.names && arabic;
            const int width=source_choice?choice_width:(symbol_confirmation || arabic_name)?
                (std::max)(8,616-int(std::lround(g.x))):
                (std::max)(8,int(std::ceil(draw.glyphs[end-1].x-g.x+32)));
            RecvxUiLine line={text,int(std::lround(g.x)),int(std::lround(g.y)),width,
                source_choice?int(scene_text_pixels)+10:32,24,colors[g.color]};
            line.visible_units=name_visible;
            line.source_anchor=source_choice || symbol_confirmation || arabic_name;
            line.region=origin.names?RecvxUiRegion::Inventory:RecvxUiRegion::Message;
            lines.push_back(std::move(line));
        }
        i=end;
    }
    if(!lines.empty()) {
        const unsigned slot=recvx::QuadRenderer::game_text_texture_slot;
        if(!recvx_ui_text_prepare(renderer,slot,presenter.texture,lines,640,480))return false;
        const float text_x=offset_x+(document?document_scroll_x:0.0f);
        recvx::Quad q={text_x,0,640+text_x,480,0,0,1,1,{1,1,1,1}};
        if(clip_canvas) {
            if(q.right<=0 || q.left>=640) {
                std::copy(std::begin(staged),std::end(staged),std::begin(replaced));return true;
            }
            if(q.left<0){q.u0=-q.left/640;q.left=0;}
            if(q.right>640){q.u1-=(q.right-640)/640;q.right=640;}
        }
        if(!renderer.select_texture(slot) || !renderer.draw(q,true,true))return false;
    }
    std::copy(std::begin(staged),std::end(staged),std::begin(replaced));return true;
}
