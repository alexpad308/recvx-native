#include "versions/ps2/content/movie_prepare.h"
#include "platform/pc/modern/video/movie_color.h"
#include <algorithm>
#include <new>
#include <filesystem>
#include <fstream>

namespace recvx
{
bool replace_movie_video(PreparedMovie &movie, const wchar_t *path, int64_t expected_frames,
                         std::vector<uint8_t> &rgba, std::string &error, bool require_display)
{
    // Stage before the ADX handoff. A rejected optional asset leaves the original intact.
    try {
        std::ifstream file(std::filesystem::path(path),std::ios::binary|std::ios::ate);
        const auto size=file.tellg();
        if (!file || size<=0 || size>1536ll*1024*1024) { error="HD movie file byte budget/read"; return false; }
        auto bytes=std::make_shared<std::vector<uint8_t>>(static_cast<size_t>(size));
        file.seekg(0);
        if (!file.read(reinterpret_cast<char *>(bytes->data()),static_cast<std::streamsize>(bytes->size()))) {
            error="HD movie file truncated/read"; return false;
        }
        MovieVideo video; MovieVideoFrame first;
        if (video.open(bytes,first,error,4096,true)!=MovieVideoResult::frame) return false;
        // Preserve source running time, allowing interpolation and the real output count.
        // PCM may have a padded tail (MV_016 has 2.4 s extra PCM).
        const int64_t source_us=expected_frames*1001000/30;
        const int64_t duration=video.duration_us(), frame_us=video.frame_duration_us();
        if (expected_frames<=0 || duration<=0 || frame_us<=0 ||
            duration<source_us-33367 || duration>source_us+33367) {
            error="HD movie duration differs from original video timeline"; return false;
        }
        // An optional explicit geometry declaration distinguishes corrected Topaz
        // outputs from legacy H3 rasters. Unknown declarations reject transactionally.
        auto geometry=std::filesystem::path(path); geometry+=L".display";
        std::ifstream metadata(geometry,std::ios::binary);
        bool corrected=false;
        if (metadata) {
            char declaration_bytes[129]={};
            metadata.read(declaration_bytes,128);
            const std::string declaration(declaration_bytes,static_cast<size_t>(metadata.gcount()));
            if (declaration!="recvx-movie-display-v1 square-pixels\n" || !metadata.eof()) {
                error="HD movie display declaration unsupported"; return false;
            }
            corrected=true;
        } else {
            std::error_code ec;
            if (std::filesystem::exists(geometry,ec) || ec) {
                error="HD movie display declaration unreadable"; return false;
            }
        }
        if (require_display && !corrected) {
            error="regional or STAFF movie requires .display"; return false;
        }
        std::vector<uint8_t> color;
        if (!movie_rgba(first,color,error)) return false;
        // HD uses a relative microsecond timeline; audio remains the single clock.
        first.pts=0;
        if (corrected) { movie.display_width=unsigned(first.width); movie.display_height=unsigned(first.height); }
        movie.frame_duration_us=frame_us;
        movie.video.swap(video); movie.first=std::move(first); movie.hd=true; rgba=std::move(color);
        return true;
    } catch (const std::exception &e) { error=e.what(); return false; }
}

MoviePrepareResult prepare_movie(RecvxDisc &disc, const char *path,
                                 std::unique_ptr<PreparedMovie> &out, std::string &error)
{
    error.clear();
    RecvxRange range{};
    if (!path || !recvx_disc_find(&disc, path, &range))
    {
        error = path ? disc.error : "missing movie path";
        return MoviePrepareResult::io;
    }
    if (range.size>512u*1024u*1024u)
    {
        error = "movie input byte budget";
        return MoviePrepareResult::budget;
    }
    try
    {
        auto bytes = std::make_shared<std::vector<uint8_t>>(static_cast<size_t>(range.size));
        if (!recvx_disc_read(&disc, range, 0, bytes->data(), bytes->size()))
        {
            error = disc.error;
            return MoviePrepareResult::io;
        }
        auto staged = std::make_unique<PreparedMovie>();
        const auto pcm = decode_movie_pss_pcm(bytes->data(), bytes->size(), staged->pcm, error);
        if (pcm!=MoviePssResult::ok)
            return pcm==MoviePssResult::budget ? MoviePrepareResult::budget :
                pcm==MoviePssResult::unsupported ? MoviePrepareResult::unsupported :
                MoviePrepareResult::malformed;
        const auto video = staged->video.open(bytes, staged->first, error);
        if (video!=MovieVideoResult::frame)
            return video==MovieVideoResult::budget ? MoviePrepareResult::budget :
                video==MovieVideoResult::unsupported ? MoviePrepareResult::unsupported :
                MoviePrepareResult::malformed;
        // This first reached profile starts audio and video at the same PTS.
        // Reject other offsets until scheduling/leading silence is implemented.
        if (staged->first.time_num!=1 || staged->first.time_den!=90000 ||
            staged->first.pts<0 || uint64_t(staged->first.pts)!=staged->pcm.first_pts)
        {
            error = "movie audio/video initial timestamp offset";
            return MoviePrepareResult::unsupported;
        }
        if (!staged->voice.open(staged->pcm.rate, error, staged->pcm.channels))
            return MoviePrepareResult::device;
        const size_t total = staged->pcm.samples.size()/staged->pcm.channels;
        const size_t frames = std::min(total, size_t(staged->pcm.rate)*2);
        const size_t count = frames*staged->pcm.channels;
        const std::vector<int16_t> chunk(staged->pcm.samples.begin(), staged->pcm.samples.begin()+count);
        if (!staged->voice.queue(chunk, error) || !staged->voice.healthy() ||
            staged->voice.played_samples()!=0 || staged->voice.completed_buffers()!=0)
        {
            if (error.empty()) error = "paused movie device progressed or failed";
            return MoviePrepareResult::device;
        }
        staged->queued_frames=frames;
        out=std::move(staged);
        return MoviePrepareResult::ok;
    }
    catch (const std::bad_alloc &)
    {
        error = "movie staging allocation budget";
        return MoviePrepareResult::budget;
    }
}
}
