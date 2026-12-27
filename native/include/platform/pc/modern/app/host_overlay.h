#pragma once
#include "platform/pc/modern/app/ui_text.h"
#include <map>
#include <deque>
#include <chrono>

// PC-only ordered rows. -1 is the top default row, 0..31 follow beneath it;
// bottom rows are reserved for the console. No game state or source OT owner.
class RecvxHostOverlay {
public:
    void put(const std::string &id,const std::wstring &text,int row=-1,
        double seconds=0.0,bool bottom=false,bool immediate=false);
    void hide(const std::string &id);
    void clear_prefix(const std::string &prefix);
    bool draw(recvx::QuadRenderer &,unsigned width,unsigned height);
private:
    using Clock=std::chrono::steady_clock;
    struct Row {
        std::wstring text,cached_text;
        int row=-1;bool bottom=false,visible=false;
        double duration=0;Clock::time_point born{},updated{};
        float opacity=0;
        unsigned width=0,pixels=0,language=0,slot=0,texture_width=0,texture_height=0;
    };
    std::map<std::string,Row> rows_;
};

// Uses native pixel-size DirectWrite grayscale glyphs at96 DPI; no scene
// supersampling, logical640x480 scaling or Windows bitmap virtualization.
bool recvx_host_text_raster(const std::wstring &,unsigned pixels,unsigned max_width,
    RecvxUiBitmap &);
const wchar_t *recvx_native_window_title();
const wchar_t *recvx_host_localized(const wchar_t *en,const wchar_t *zh,const wchar_t *ja);
