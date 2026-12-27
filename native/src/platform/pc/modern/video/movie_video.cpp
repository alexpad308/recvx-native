#include "platform/pc/modern/video/movie_video.h"
#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <new>
extern "C"
{
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/mathematics.h>
#include <libavutil/mem.h>
}

namespace recvx
{
struct MovieVideo::State
{
    std::shared_ptr<const std::vector<uint8_t>> bytes;
    size_t cursor = 0;
    AVIOContext *io = nullptr;
    AVFormatContext *format = nullptr;
    AVCodecContext *codec = nullptr;
    AVPacket *packet = nullptr;
    AVFrame *frame = nullptr;
    int stream = -1;
    bool draining = false, ended = false, failed = false, have_pts = false;
    int64_t last_pts = 0;
    int width = 0, height = 0;
    bool replacement = false;
    int64_t origin = 0;
    int64_t decoded_frames = 0;
    int64_t last_normalized_pts = -1;
    ~State()
    {
        av_frame_free(&frame);
        av_packet_free(&packet);
        avcodec_free_context(&codec);
        avformat_close_input(&format);
        if (io)
        {
            // libavformat may replace the original AVIO buffer.
            av_freep(&io->buffer);
            avio_context_free(&io);
        }
    }
    static int read(void *opaque, uint8_t *buffer, int size)
    {
        auto &self = *static_cast<State *>(opaque);
        if (size <= 0) return AVERROR(EINVAL);
        const size_t count = std::min(static_cast<size_t>(size), self.bytes->size()-self.cursor);
        if (!count) return AVERROR_EOF;
        std::memcpy(buffer, self.bytes->data()+self.cursor, count);
        self.cursor += count;
        return static_cast<int>(count);
    }
    static int64_t seek(void *opaque, int64_t offset, int whence)
    {
        auto &self = *static_cast<State *>(opaque);
        const int64_t size = static_cast<int64_t>(self.bytes->size());
        if (whence == AVSEEK_SIZE) return size;
        whence &= ~AVSEEK_FORCE;
        int64_t base;
        if (whence == SEEK_SET) base = 0;
        else if (whence == SEEK_CUR) base = static_cast<int64_t>(self.cursor);
        else if (whence == SEEK_END) base = size;
        else return AVERROR(EINVAL);
        if (offset < -base || offset > size-base) return AVERROR(EINVAL);
        self.cursor = static_cast<size_t>(base+offset);
        return base+offset;
    }
};

MovieVideo::MovieVideo() = default;
MovieVideo::~MovieVideo() = default;
void MovieVideo::swap(MovieVideo &other) noexcept { state.swap(other.state); }
int64_t MovieVideo::frame_count() const {
    return state && state->stream>=0 ? state->format->streams[state->stream]->nb_frames : 0;
}

int64_t MovieVideo::duration_us() const {
    if (!state || state->stream<0) return 0;
    const auto *stream=state->format->streams[state->stream];
    return av_rescale_q(stream->duration,stream->time_base,AVRational{1,1000000});
}
int64_t MovieVideo::frame_duration_us() const {
    if (!state || state->stream<0) return 0;
    const auto fps=state->format->streams[state->stream]->avg_frame_rate;
    return fps.num>0 && fps.den>0 ? av_rescale_q(1,AVRational{fps.den,fps.num},AVRational{1,1000000}) : 0;
}

MovieVideoResult MovieVideo::open(std::shared_ptr<const std::vector<uint8_t>> bytes,
                                  MovieVideoFrame &first, std::string &error,
                                  unsigned packet_budget, bool replacement)
{
    error.clear();
    if (avcodec_version()!=LIBAVCODEC_VERSION_INT ||
        avformat_version()!=LIBAVFORMAT_VERSION_INT || avutil_version()!=LIBAVUTIL_VERSION_INT)
    {
        error = "movie FFmpeg headers/runtime version mismatch";
        return MovieVideoResult::unsupported;
    }
    if (!bytes || bytes->size()<4)
    {
        error = "empty/truncated PSS video";
        return MovieVideoResult::malformed;
    }
    if (bytes->size()>(replacement ? 1536ull : 512ull)*1024u*1024u || !packet_budget || packet_budget>65536)
    {
        error = "video input/packet budget";
        return MovieVideoResult::budget;
    }
    try
    {
        MovieVideo staged;
        staged.state = std::make_unique<State>();
        auto &s = *staged.state;
        s.bytes = std::move(bytes);
        s.replacement = replacement;
        auto *buffer = static_cast<uint8_t *>(av_malloc(32768));
        if (!buffer) throw std::bad_alloc();
        s.io = avio_alloc_context(buffer, 32768, 0, &s, State::read, nullptr, State::seek);
        if (!s.io) { av_free(buffer); throw std::bad_alloc(); }
        s.format = avformat_alloc_context();
        if (!s.format) throw std::bad_alloc();
        s.format->pb = s.io;
        s.format->flags |= AVFMT_FLAG_CUSTOM_IO;
        // Reject external MP4 data references or nested protocol opens as well.
        s.format->io_open=[](AVFormatContext *,AVIOContext **,const char *,int,AVDictionary **) -> int {
            return AVERROR(EACCES);
        };
        s.format->probesize = 1024*1024;
        s.format->max_analyze_duration = AV_TIME_BASE;
        // Fixed local PSS or MP4 demuxer over owned bytes; never resolve a protocol URL.
        const auto *demuxer = av_find_input_format(replacement ? "mov" : "mpeg");
        if (!demuxer)
        {
            error = "movie container demuxer unavailable";
            return MovieVideoResult::unsupported;
        }
        if (avformat_open_input(&s.format, nullptr, demuxer, nullptr)<0)
        {
            error = "cannot open bounded movie container";
            return MovieVideoResult::malformed;
        }
        // Discover only the reached video stream from actual packets.
        // No unbounded avformat_find_stream_info scan or guessed stream index.
        s.packet = av_packet_alloc();
        s.frame = av_frame_alloc();
        if (!s.packet || !s.frame) throw std::bad_alloc();
        for (unsigned i=0; i<packet_budget; ++i)
        {
            if (av_read_frame(s.format, s.packet)<0)
            {
                error = "no video packet in movie container";
                return MovieVideoResult::malformed;
            }
            const auto *params = s.format->streams[s.packet->stream_index]->codecpar;
            if (params->codec_type == AVMEDIA_TYPE_VIDEO)
            {
                if (params->codec_id != (replacement ? AV_CODEC_ID_H264 : AV_CODEC_ID_MPEG2VIDEO))
                {
                    error = "movie video codec disagrees with selected profile";
                    return MovieVideoResult::unsupported;
                }
                s.stream = s.packet->stream_index;
                break;
            }
            av_packet_unref(s.packet);
        }
        if (s.stream<0)
        {
            error = "video stream discovery packet budget";
            return MovieVideoResult::budget;
        }
        if (replacement && (s.format->nb_streams!=1 || s.format->streams[s.stream]->sample_aspect_ratio.num!=1 ||
            s.format->streams[s.stream]->sample_aspect_ratio.den!=1)) {
            error="replacement must be a single silent square-pixel H.264 stream";
            return MovieVideoResult::unsupported;
        }
        if (replacement) {
            const auto *stream=s.format->streams[s.stream];
            const auto fps=stream->avg_frame_rate;
            if (stream->nb_frames<=0 || stream->nb_frames>200000 || stream->duration<=0 ||
                stream->time_base.num<=0 || stream->time_base.den<=0 || fps.num<=0 || fps.den<=0 ||
                int64_t(fps.num)<int64_t(fps.den) || int64_t(fps.num)>int64_t(fps.den)*120) {
                error="HD movie requires bounded frame count/duration and 1..120 fps";
                return MovieVideoResult::unsupported;
            }
        }
        const auto *decoder = avcodec_find_decoder_by_name(replacement ? "h264" : "mpeg2video");
        if (!decoder)
        {
            error = "software movie decoder unavailable";
            return MovieVideoResult::unsupported;
        }
        s.codec = avcodec_alloc_context3(decoder);
        if (!s.codec) throw std::bad_alloc();
        if (avcodec_parameters_to_context(s.codec, s.format->streams[s.stream]->codecpar)<0)
            throw std::bad_alloc();
        s.codec->pkt_timebase = s.format->streams[s.stream]->time_base;
        s.codec->thread_count = replacement ? 4 : 1;
        s.codec->max_pixels = replacement ? 4096ll*4096 : 1024ll*1024;
        // BUFFER/CRC errors remain fatal. AV_EF_BITSTREAM additionally rejects
        // this US stream's tail ("end mismatch left=38"); default software
        // decode produces clean frames matching the CLI. The PS2 decoder's
        // handling of that check has not been independently captured.
        s.codec->err_recognition = AV_EF_CRCCHECK | AV_EF_BUFFER | AV_EF_EXPLODE;
        if (avcodec_open2(s.codec, decoder, nullptr)<0 ||
            avcodec_send_packet(s.codec, s.packet)<0)
        {
            error = "movie decoder open/first packet failed";
            return MovieVideoResult::malformed;
        }
        av_packet_unref(s.packet);
        MovieVideoFrame decoded;
        const auto result = staged.next(decoded, error, packet_budget);
        if (result != MovieVideoResult::frame) return result;
        state.swap(staged.state);
        first = std::move(decoded);
        return MovieVideoResult::frame;
    }
    catch (const std::bad_alloc &)
    {
        error = "video allocation budget";
        return MovieVideoResult::budget;
    }
}

MovieVideoResult MovieVideo::next(MovieVideoFrame &out, std::string &error,
                                  unsigned packet_budget)
{
    error.clear();
    if (!state || state->failed)
    {
        error = "video owner unavailable/failed";
        return MovieVideoResult::malformed;
    }
    auto &s = *state;
    auto fail = [&](MovieVideoResult result, const char *reason)
    {
        s.failed = true;
        error = reason;
        return result;
    };
    if (!packet_budget || packet_budget>65536)
        return fail(MovieVideoResult::budget, "video packet budget");
    if (s.ended) return MovieVideoResult::eof;
    try
    {
        unsigned packets = 0;
        for (;;)
        {
            const int received = avcodec_receive_frame(s.codec, s.frame);
            if (received == 0)
            {
                const auto &f = *s.frame;
                if (f.decode_error_flags || (f.flags & AV_FRAME_FLAG_CORRUPT))
                    return fail(MovieVideoResult::malformed, "corrupt decoded movie frame");
                if (f.format != AV_PIX_FMT_YUV420P || f.width<=0 || f.height<=0 ||
                    f.width>(s.replacement?4096:1024) || f.height>(s.replacement?4096:1024) || (f.width&1) || (f.height&1))
                    return fail(MovieVideoResult::unsupported, "video dimensions/pixel format");
                if (s.have_pts && (s.width!=f.width || s.height!=f.height))
                    return fail(MovieVideoResult::unsupported, "video dimensions changed");
                // Some PSS pictures lack PTS. In single-threaded decoding,
                // AVFrame::pkt_dts is the decoder's presentation time derived
                // from packet DTS (see frame.h). Accept that only when it agrees
                // with the decoder estimate; record its provenance explicitly.
                // Never substitute host time or a nominal frame counter.
                const bool from_dts = f.pts == AV_NOPTS_VALUE;
                const int64_t pts = from_dts ? f.pkt_dts : f.pts;
                if (!s.replacement && s.draining && pts == AV_NOPTS_VALUE)
                {
                    av_frame_unref(s.frame);
                    s.ended = true;
                    return MovieVideoResult::eof;
                }
                if (pts == AV_NOPTS_VALUE || (from_dts && pts!=f.best_effort_timestamp) ||
                    (s.have_pts && pts<s.last_pts))
                {
                    char detail[160];
                    std::snprintf(detail, sizeof(detail),
                                  "missing/nonmonotonic video PTS pts=%lld last=%lld dts=%lld best=%lld",
                                  static_cast<long long>(pts), static_cast<long long>(s.last_pts),
                                  static_cast<long long>(f.pkt_dts),
                                  static_cast<long long>(f.best_effort_timestamp));
                    return fail(MovieVideoResult::unsupported, detail);
                }
                if (s.have_pts && pts==s.last_pts)
                {
                    if (s.replacement) return fail(MovieVideoResult::malformed,"repeated HD presentation timestamp");
                    // MPEG-2 drain can expose a repeated decoder timestamp at
                    // the PSS tail. It is not a new presentation frame and
                    // must not block verified audio/video EOF.
                    av_frame_unref(s.frame);
                    continue;
                }
                const AVRational time = s.format->streams[s.stream]->time_base;
                if (time.num<=0 || time.den<=0)
                    return fail(MovieVideoResult::malformed, "invalid video timescale");
                MovieVideoFrame decoded;
                decoded.width=f.width; decoded.height=f.height; decoded.pts=pts;
                decoded.pts_from_decoder_dts=from_dts;
                decoded.time_num=time.num; decoded.time_den=time.den;
                decoded.replacement=s.replacement;
                if (s.replacement) {
                    if (!s.have_pts) s.origin=pts;
                    // Retain actual source PTS, rescaled independently to microseconds.
                    // 59.94 fps has no integral 90 kHz frame interval; never accumulate it.
                    decoded.pts=av_rescale_q(pts-s.origin,time,AVRational{1,1000000});
                    if (s.decoded_frames>=s.format->streams[s.stream]->nb_frames ||
                        decoded.pts<=s.last_normalized_pts || decoded.pts>=duration_us()) {
                        return fail(MovieVideoResult::malformed,"HD presentation timestamp/count outside declared timeline");
                    }
                    s.last_normalized_pts=decoded.pts;
                    ++s.decoded_frames;
                    decoded.time_num=1; decoded.time_den=1000000;
                }
                decoded.color_space=f.colorspace; decoded.color_range=f.color_range;
                decoded.yuv420.resize(size_t(f.width)*f.height*3/2);
                size_t at = 0;
                for (unsigned plane=0; plane<3; ++plane)
                {
                    const int w = f.width>>(plane?1:0), h = f.height>>(plane?1:0);
                    if (!f.data[plane] || f.linesize[plane]<w)
                        return fail(MovieVideoResult::malformed, "invalid decoded plane stride");
                    for (int row=0; row<h; ++row)
                    {
                        std::memcpy(decoded.yuv420.data()+at,
                                    f.data[plane]+size_t(row)*f.linesize[plane], w);
                        at += w;
                    }
                }
                s.have_pts=true; s.last_pts=pts; s.width=f.width; s.height=f.height;
                av_frame_unref(s.frame);
                out = std::move(decoded);
                return MovieVideoResult::frame;
            }
            if (received == AVERROR_EOF)
            {
                if (s.replacement && s.decoded_frames!=s.format->streams[s.stream]->nb_frames)
                    return fail(MovieVideoResult::malformed,"HD video ended before declared frame count");
                s.ended = true;
                return MovieVideoResult::eof;
            }
            if (received != AVERROR(EAGAIN) || s.draining)
                return fail(MovieVideoResult::malformed, "MPEG-2 receive failed");
            if (++packets>packet_budget)
                return fail(MovieVideoResult::budget, "video decode packet budget");
            const int read = av_read_frame(s.format, s.packet);
            if (read == AVERROR_EOF)
            {
                if (avcodec_send_packet(s.codec, nullptr)<0)
                    return fail(MovieVideoResult::malformed, "MPEG-2 drain failed");
                s.draining = true;
            }
            else if (read<0)
                return fail(MovieVideoResult::malformed, "PSS video read failed");
            else
            {
                const int sent = s.packet->stream_index==s.stream ?
                    avcodec_send_packet(s.codec, s.packet) : 0;
                av_packet_unref(s.packet);
                if (sent<0)
                    return fail(MovieVideoResult::malformed, "MPEG-2 packet rejected");
            }
        }
    }
    catch (const std::bad_alloc &)
    {
        return fail(MovieVideoResult::budget, "video frame allocation budget");
    }
}
}
