#include "versions/ps2/content/movie_runtime.h"
#include "versions/ps2/content/movie_prepare.h"
#include "platform/pc/modern/video/movie_color.h"
#include "versions/ps2/content/adx_lifecycle.h"
#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <windows.h>
#include "platform/pc/modern/client_paths.h"

namespace
{
std::unique_ptr<recvx::PreparedMovie> owner;
std::string error;
RecvxMoviePresent present;
void *present_context;
bool started=false, eof=false, have_next=false;
bool consumed=false, stopping=false;
bool host_paused=false;
bool subtitle_clock_logged=false;
bool hd_enabled=true;
RecvxMovieRegion selected_region=RECVX_MOVIE_US;
unsigned subtitle_movie_number=0;
recvx::MovieVideoFrame next_frame;
std::vector<uint8_t> rgba;
uint64_t first_pts=0, previous_samples=0, displayed=0;
unsigned submitted=0;
int service_result=0;
std::string service_error;
int64_t last_presented_pts=-1;
}
extern "C" void recvx_movie_runtime_set_hd(int enabled) { hd_enabled=enabled!=0; }
extern "C" void recvx_movie_runtime_set_region(RecvxMovieRegion region) { selected_region=region; }
extern "C" int recvx_movie_runtime_hd(void) { return owner && owner->hd ? 1 : 0; }
extern "C" float recvx_movie_runtime_aspect(void) {
    return owner ? float(owner->display_width)/float(owner->display_height) : 2.0f;
}
namespace {
std::filesystem::path replacement_path(unsigned number, RecvxMovieRegion region) {
    const wchar_t *directory=region==RECVX_MOVIE_ZH ? L"zh_cn" :
        (region==RECVX_MOVIE_JP ? L"ps2_jpn" : L"ps2_usa");
    wchar_t name[32]; swprintf_s(name,L"MV_%03u.mp4",number);
    const auto base=std::filesystem::path(L"movies/hd")/directory;
    for (const bool topaz : {true,false}) {
        const auto file=recvx::paths::asset((topaz ? base/L"topaz-1080p5994" : base)/name);
        if(!file.empty())return file;
    }
    return {};
}
}
extern "C" void recvx_movie_runtime_bind_present(RecvxMoviePresent callback, void *context)
{
    present=callback; present_context=context;
}
extern "C" void recvx_movie_runtime_reset(void)
{
    if (owner)
        std::fprintf(stderr,"Movie owner cleanup: played_samples=%llu completed_buffers=%u reason=session-reset wakeup=false\n",
            static_cast<unsigned long long>(owner->voice.played_samples()),owner->voice.completed_buffers());
    owner.reset();
    error.clear();
    started=eof=have_next=false;
    service_result=0; service_error.clear(); last_presented_pts=-1;
    consumed=stopping=false;
    host_paused=false;
    subtitle_clock_logged=false;
    subtitle_movie_number=0;
    next_frame={}; rgba.clear(); first_pts=previous_samples=displayed=0; submitted=0;
}
extern "C" const char *recvx_movie_runtime_error(void) { return error.c_str(); }
extern "C" int recvx_movie_runtime_paused(void)
{
    return owner && !started && owner->voice.healthy() && owner->voice.played_samples()==0 &&
           owner->voice.completed_buffers()==0;
}
extern "C" int recvx_movie_runtime_prepare(RecvxDisc *disc, unsigned number, unsigned type,
                                           RecvxMovieAudioHandoff handoff)
{
    error.clear();
    if (owner || stopping || !disc || !handoff ||
        (number>16 && number!=21) || type!=0)
    {
        error="movie owner/profile unsupported (requires inactive US movie 0..16 or 21/type 0)";
        return -1;
    }
    std::unique_ptr<recvx::PreparedMovie> staged;
    char path[32] = {};
    std::snprintf(path, sizeof(path), "MOVIE/MV_%03u.PSS", number);
    const auto result=recvx::prepare_movie(*disc,path,staged,error);
    if (result!=recvx::MoviePrepareResult::ok)
    {
        std::fprintf(stderr,"Movie prepare failed: result=%d error=%s state_unchanged=true\n",
                     static_cast<int>(result),error.c_str());
        return result==recvx::MoviePrepareResult::malformed ? -2 : -1;
    }
    // sdfunc.c MovieTypeDef: 1..13 select 320x176; 0/14/16/21 select
    // 320x352. Both display at (0,64,640,320); STAFF15 selects 320x240.
    const unsigned height = number==15 ? 240u : (number>=1 && number<=13) ? 176u : 352u;
    if (staged->first.width!=320 || staged->first.height!=int(height))
    {
        error="US movie decoder dimensions disagree with source MovieDef";
        return -1;
    }
    staged->display_height=number==15 ? 480u : 320u;
    std::vector<uint8_t> color;
    if (!recvx::movie_rgba(staged->first,color,error)) return -1;
    // US export manifest frame counts, tied to the required US disc baseline.
    static constexpr int64_t source_frames[22]={6306,1229,1446,532,445,949,1880,4661,
        504,4613,631,2287,769,1087,405,9897,601,0,0,0,0,2257};
    if (hd_enabled) try {
        // Chinese STAFF and the Japanese PV share the BIOHAZARD title.
        // Fall back only on absence. A rejected file still falls back to the disc.
        auto region=number==15 ? selected_region :
            (number==16 && selected_region!=RECVX_MOVIE_US ? RECVX_MOVIE_JP : RECVX_MOVIE_US);
        auto replacement=replacement_path(number,region);
        if (replacement.empty() && region==RECVX_MOVIE_ZH) {
            region=RECVX_MOVIE_JP;
            replacement=replacement_path(number,region);
        }
        if (replacement.empty() && region!=RECVX_MOVIE_US) {
            region=RECVX_MOVIE_US;
            replacement=replacement_path(number,region);
        }
        // Japanese and Chinese STAFF masters are one source frame shorter.
        const int64_t expected=number==15 && region!=RECVX_MOVIE_US ? 9896 : source_frames[number];
        std::string optional_error;
        if (!replacement.empty() && !recvx::replace_movie_video(*staged,replacement.c_str(),expected,
                color,optional_error,number==15 || region!=RECVX_MOVIE_US)) {
#ifndef RECVX_DISTRIBUTION
            std::fprintf(stderr,"Movie HD rejected: number=%u file=%ls reason=%s fallback=disc\n",
                number,replacement.c_str(),optional_error.c_str());
#else
            std::fprintf(stderr,"Movie %u unavailable in HD, using original\n",number);
#endif
        }
#ifndef RECVX_DISTRIBUTION
        std::fprintf(stderr,"Movie video selection: number=%u hd=%u file=%ls fallback=%s audio=original\n",
            number,unsigned(staged->hd),replacement.c_str(),staged->hd?"none":"disc");
#endif
    } catch (const std::exception &optional_error) {
#ifndef RECVX_DISTRIBUTION
        std::fprintf(stderr,"Movie HD selection failed: number=%u reason=%s fallback=disc\n",
            number,optional_error.what());
#else
        (void)optional_error;
        std::fprintf(stderr,"Movie %u selection failed, using original\n",number);
#endif
    }
    // Ordinary H3 rasters already have the intended proportions; only the four
    // legacy tall rasters need MovieDef[2] 2:1 correction. Explicit new outputs
    // have already selected their corrected dimensions during replacement.
    if (staged->hd && number!=0 && number!=14 && number!=16 && number!=21 && number!=15) {
        staged->display_width=unsigned(staged->first.width);
        staged->display_height=unsigned(staged->first.height);
    }
    if (handoff()!=0)
    {
        error="movie ADX stop/sleep handoff unavailable";
        return -1;
    }
    owner=std::move(staged);
    subtitle_movie_number=number;
    subtitle_clock_logged=false;
    rgba=std::move(color);
    first_pts=static_cast<uint64_t>(owner->first.pts);
    submitted=1;
    service_result=0; service_error.clear(); last_presented_pts=-1;
    std::fprintf(stderr,"Movie paused owner accepted: number=%u type=0 decoder=%s "
        "width=%u height=%u pts=%lld timescale=%u audio_frames=%zu queued_frames=%llu "
        "played_samples=0 display=%s cancel=1 fade=0 volume=0 brightness=unbound\n",
        number,owner->hd?"h264":"mpeg2video",unsigned(owner->first.width),unsigned(owner->first.height), static_cast<long long>(owner->first.pts),owner->hd?1000000u:90000u,owner->pcm.samples.size()/owner->pcm.channels,
        static_cast<unsigned long long>(owner->queued_frames),number==15?"0/0/640/448":"0/64/640/320");
    if (owner->hd) {
        const int64_t duration=owner->video.duration_us(), frames=owner->video.frame_count();
        std::fprintf(stderr,"Movie HD timeline: frames=%lld duration_us=%lld average_fps=%.6f "
            "frame_duration_us=%lld pts_timescale=1000000 scheduling=source-pts "
            "audio_clock=original-pcm display=%u/%u\n",
            static_cast<long long>(frames),static_cast<long long>(duration),
            duration>0 ? double(frames)*1000000.0/double(duration) : 0.0,
            static_cast<long long>(owner->frame_duration_us),owner->display_width,owner->display_height);
    }
    std::fprintf(stderr,
        "Subtitle movie context: movie_number=%u audio_clock=owner-samples "
        "sample_rate=%u presentation=accepted-message-overlay\n",
        number, owner->pcm.rate);
    return 0;
}

extern "C" uint64_t recvx_movie_runtime_samples(void)
{
    return owner ? owner->voice.played_samples() : 0;
}
extern "C" int recvx_movie_runtime_dimensions(unsigned *width, unsigned *height)
{
    if (!owner || !width || !height) return -1;
    *width=unsigned(owner->first.width); *height=unsigned(owner->first.height);
    return 0;
}
extern "C" int recvx_movie_runtime_host_pause(int paused)
{
    if ((paused!=0 && paused!=1) || stopping || !owner || !owner->voice.healthy()) return -1;
    if (host_paused==bool(paused)) return 0;
    if (started && !(paused ? owner->voice.pause(error) : owner->voice.resume(error))) return -1;
    host_paused=paused!=0;
    return 0;
}
extern "C" int recvx_movie_runtime_active(void *) { return owner || stopping ? 1 : 0; }
extern "C" int recvx_movie_runtime_time(void *, uint32_t *centiseconds)
{
    if (!centiseconds) return -2;
    if (stopping) return -1;
    if (!owner) { *centiseconds=0; return 0; }
    if (!owner->voice.healthy()) return -1;
    const uint64_t count=owner->voice.played_samples();
    if (count>INT32_MAX) return -1;
    *centiseconds=static_cast<uint32_t>((double(count)/owner->pcm.rate)*100.0);
    return 0;
}
extern "C" int recvx_movie_runtime_start(void)
{
    error.clear();
    if (host_paused) return 1;
    if (!recvx_movie_runtime_paused() || !present)
    { error="movie paused owner/presentation unavailable"; return -1; }
    const int shown=present(present_context,rgba.data(),rgba.size(),owner->first.pts,0);
    if (shown==0) return 1;
    if (shown!=1) { error="movie first presentation failed"; return -1; }
    if (!owner->voice.start_queue(1.0f,error)) return -1; // US MovieVolDef[0]=0 dB.
    started=true; displayed=1; last_presented_pts=owner->first.pts;
    std::fprintf(stderr,"Movie started: first_pts=%llu audio_origin=0 clock=xaudio2-consumed "
        "sample_rate=%u pts_timescale=%u hd=%u display_aspect=%.6f\n",
        static_cast<unsigned long long>(first_pts),owner->pcm.rate,owner->hd?1000000u:90000u,
        unsigned(owner->hd),double(recvx_movie_runtime_aspect()));
    std::fprintf(stderr,
        "Subtitle movie start: movie_number=%u played_samples=0 sample_rate=%u "
        "presentation=accepted-message-overlay\n", subtitle_movie_number, owner->pcm.rate);
    return 0;
}
extern "C" int recvx_movie_runtime_tick(void)
{
    if (service_result) { error=service_error; return service_result; }
    error.clear();
    if (!owner || !started || !present || !owner->voice.healthy())
    { error="movie playback owner/device unavailable"; return -1; }
    if (host_paused) return 0;
    try
    {
        const uint64_t played=owner->voice.played_samples();
        const uint64_t total=owner->pcm.samples.size()/owner->pcm.channels;
        if (played<previous_samples || played>owner->queued_frames || played>total)
        { error="movie audio consumption outside submitted range"; return -1; }
        previous_samples=played;
        if (!subtitle_clock_logged) {
            subtitle_clock_logged=true;
            std::fprintf(stderr,
                "Subtitle movie clock: movie_number=%u played_samples=%llu total_samples=%llu "
                "sample_rate=%u presentation=accepted-message-overlay boundary=movie-tick\n",
                subtitle_movie_number, static_cast<unsigned long long>(played),
                static_cast<unsigned long long>(total), owner->pcm.rate);
        }
        // Refill before rendering, keeping at most four seconds in the device.
        // An underrun never advances time: SamplesPlayed counts consumed PCM.
        while (owner->queued_frames<total && owner->queued_frames-played<owner->pcm.rate*4u)
        {
            if (submitted-owner->voice.completed_buffers()>=16) break;
            const size_t count=static_cast<size_t>(std::min<uint64_t>(owner->pcm.rate,total-owner->queued_frames));
            const size_t at=static_cast<size_t>(owner->queued_frames)*owner->pcm.channels;
            const std::vector<int16_t> block(owner->pcm.samples.begin()+at,
                owner->pcm.samples.begin()+at+count*owner->pcm.channels);
            if (!owner->voice.queue(block,error)) return -1;
            owner->queued_frames+=count; ++submitted;
        }
        const uint64_t ticks_per_second=owner->hd ? 1000000u : 90000u;
        const uint64_t clock_pts=first_pts+played*ticks_per_second/owner->pcm.rate;
        unsigned budget=0;
        for (;;)
        {
            if (!have_next && !eof)
            {
                const auto result=owner->video.next(next_frame,error);
                if (result==recvx::MovieVideoResult::eof) eof=true;
                else if (result!=recvx::MovieVideoResult::frame) return -1;
                else have_next=true;
            }
            if (!have_next) break;
            if (uint64_t(next_frame.pts)>clock_pts) {
                if (played!=total) break;
                // The PCM clock has stopped. Allow one source frame of tail
                // skew on either timeline (MV_021 is 48 ticks late at 90 kHz).
                // Still require the decoded frame, actual EOF and a present.
                const uint64_t tail_ticks=owner->hd ?
                    uint64_t((std::max)(int64_t(33367),owner->frame_duration_us)) : 3003u;
                if (uint64_t(next_frame.pts)-clock_pts>tail_ticks) {
                    error=owner->hd ? "HD video extends beyond original audio clock" :
                        "PSS video extends beyond original audio clock";
                    return -1;
                }
            }
            if (++budget>120) { error="movie video catchup budget exhausted"; return -1; }
            owner->first=std::move(next_frame); have_next=false;
        }
        if (budget && !recvx::movie_rgba(owner->first,rgba,error)) return -1;
        // Avoid uploading/presenting the same HD frame on every host poll.
        if (owner->hd && !budget && last_presented_pts==owner->first.pts &&
            (!eof || played!=total || owner->voice.completed_buffers()!=submitted)) return 0;
        const int shown=present(present_context,rgba.data(),rgba.size(),owner->first.pts,played);
        if (shown<0) { error="movie presentation failed"; return -1; }
        if (shown==1) { ++displayed; last_presented_pts=owner->first.pts; }
        if (eof && !have_next && played==total && owner->queued_frames==total &&
            owner->voice.completed_buffers()==submitted && shown==1)
        {
            consumed=true;
            std::fprintf(stderr,"Movie consumed EOF: audio_frames=%llu buffers=%u last_pts=%lld presents=%llu resource_eof=1\n",
                static_cast<unsigned long long>(played),submitted,static_cast<long long>(owner->first.pts),
                static_cast<unsigned long long>(displayed));
            std::fprintf(stderr,
                "Subtitle movie stop: movie_number=%u played_samples=%llu "
                "presentation=retired reason=movie-eof\n",
                subtitle_movie_number, static_cast<unsigned long long>(played));
            return 1;
        }
        return 0;
    }
    catch (const std::bad_alloc &)
    { error="movie playback allocation budget"; return -1; }
}

extern "C" void recvx_movie_runtime_service(void)
{
    if (!owner || !owner->hd || !started || host_paused || stopping || service_result) return;
    const int result=recvx_movie_runtime_tick();
    if (result) { service_result=result; service_error=error; }
}

extern "C" int recvx_movie_runtime_finish(void)
{
    if (!stopping)
    {
        if (!owner || !consumed || !owner->voice.healthy())
        { error="movie stop requires verified consumed EOF"; return -1; }
        if (!recvx_adx_runtime_sleeping())
        { error="movie stop lost sleeping ADX ownership"; return -1; }
        std::fprintf(stderr,"Movie owner cleanup: played_samples=%llu completed_buffers=%u reason=consumed-eof wakeup=pending\n",
            static_cast<unsigned long long>(owner->voice.played_samples()),owner->voice.completed_buffers());
        // Source StopMw + release movie memory precede WakeupAdxStream. A
        // failed wake remains a terminal required seam with explicit state.
        owner.reset();
        next_frame={}; std::vector<uint8_t>().swap(rgba);
        stopping=true;
    }
    if (recvx_adx_runtime_wakeup()!=0)
    { error="movie ADX wakeup failed after resource release"; return -1; }
    started=eof=have_next=consumed=stopping=host_paused=false;
    subtitle_clock_logged=false;
    subtitle_movie_number=0;
    first_pts=previous_samples=displayed=0; submitted=0;
    service_result=0; service_error.clear(); last_presented_pts=-1;
    error.clear();
    std::fputs("Movie stop complete: mode=0 active=0 resource_released=true adx_awake=true\n",stderr);
    return 0;
}

extern "C" int recvx_movie_runtime_cancel(void)
{
    error.clear();
    if (stopping)
    {
        if (recvx_adx_runtime_wakeup()!=0)
        { error="movie cancel ADX wakeup failed"; return -1; }
        started=eof=have_next=consumed=stopping=host_paused=false;
        first_pts=previous_samples=displayed=0; submitted=0;
        service_result=0; service_error.clear(); last_presented_pts=-1;
        return 0;
    }
    if (!owner || !recvx_adx_runtime_sleeping())
    { error="movie cancel requires owned decoder and sleeping ADX"; return -1; }
    std::fprintf(stderr,"Movie owner cleanup: played_samples=%llu completed_buffers=%u reason=cancel wakeup=pending\n",
        static_cast<unsigned long long>(owner->voice.played_samples()),owner->voice.completed_buffers());
    owner.reset();
    next_frame={}; std::vector<uint8_t>().swap(rgba);
    stopping=true;
    if (recvx_adx_runtime_wakeup()!=0)
    { error="movie ADX wakeup failed after cancel resource release"; return -1; }
    started=eof=have_next=consumed=stopping=host_paused=false;
    subtitle_clock_logged=false;
    subtitle_movie_number=0;
    first_pts=previous_samples=displayed=0; submitted=0;
    service_result=0; service_error.clear(); last_presented_pts=-1;
    std::fputs("Movie cancel complete: mode=0 active=0 resource_released=true adx_awake=true\n",stderr);
    return 0;
}
