#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace recvx
{
enum class MovieVideoResult { frame, eof, malformed, unsupported, budget };
struct MovieVideoFrame
{
    int width = 0, height = 0;
    int64_t pts = 0;
    bool pts_from_decoder_dts = false;
    int time_num = 0, time_den = 0;
    int color_space = 0, color_range = 0;
    bool replacement = false;
    // Packed planar Y/U/V, with no decoder stride/padding or borrowed pointers.
    std::vector<uint8_t> yuv420;
};

// Software MPEG-2/PSS or opt-in H.264/MP4 over bounded owned bytes. No protocol access,
// playback clock or presentation side effects. Single calling thread.
class MovieVideo
{
  public:
    MovieVideo();
    ~MovieVideo();
    MovieVideo(const MovieVideo &) = delete;
    MovieVideo &operator=(const MovieVideo &) = delete;
    // Transactional replacement: first actual decoded frame must be available.
    MovieVideoResult open(std::shared_ptr<const std::vector<uint8_t>> bytes,
                          MovieVideoFrame &first, std::string &error,
                          unsigned packet_budget = 4096, bool replacement = false);
    void swap(MovieVideo &other) noexcept;
    int64_t frame_count() const;
    int64_t duration_us() const;
    int64_t frame_duration_us() const;
    // Failure/EOF preserves caller frame. A decode error is terminal for this owner.
    MovieVideoResult next(MovieVideoFrame &out, std::string &error,
                          unsigned packet_budget = 4096);

  private:
    struct State;
    std::unique_ptr<State> state;
};
}
