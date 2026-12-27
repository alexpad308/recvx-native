#pragma once
#include "host/disc/disc.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef int (*RecvxMovieAudioHandoff)(void);
/* 1 submitted/presented, 0 temporarily unavailable/occluded, -1 failure. */
typedef int (*RecvxMoviePresent)(void *context, const unsigned char *rgba, size_t bytes,
                                 int64_t pts, uint64_t played_samples);
/* Selection changes only the next prepare; active decoder/audio retain ownership. */
void recvx_movie_runtime_set_hd(int enabled);
typedef enum RecvxMovieRegion {
    RECVX_MOVIE_US, RECVX_MOVIE_JP, RECVX_MOVIE_ZH
} RecvxMovieRegion;
void recvx_movie_runtime_set_region(RecvxMovieRegion region);
int recvx_movie_runtime_hd(void);
float recvx_movie_runtime_aspect(void);
void recvx_movie_runtime_bind_present(RecvxMoviePresent present, void *context);
/* 0 ready and audio started, 1 waiting for visible presentation, -1 required. */
int recvx_movie_runtime_start(void);
/* 0 playing, 1 actual audio consumption + video drain complete, -1 required. */
int recvx_movie_runtime_tick(void);
/* Host-only presentation between source task scans. Does not start, retire or
 * advance game tasks; EOF/failure is latched for the source Movie worker. */
void recvx_movie_runtime_service(void);
/* PlayStopMovieEx(0) for verified consumed EOF only. Releases movie device
 * before recreating ADX. Failure retains a logical pending stop, never EOF
 * success. Cancel/reset paths require their own source dispatch. */
int recvx_movie_runtime_finish(void);
/* PlayStopMovie/PlayStopMovieEx cancellation path. This may be called before
 * EOF and must release the temporary movie owner before waking ADX. */
int recvx_movie_runtime_cancel(void);
int recvx_movie_runtime_active(void *context);
int recvx_movie_runtime_time(void *context, uint32_t *centiseconds);
uint64_t recvx_movie_runtime_samples(void);
/* PC confirmation overlay: retain decoder, queued PCM and consumed clock.
 * This is independent of the original prepared-before-start state. */
int recvx_movie_runtime_host_pause(int paused);
void recvx_movie_runtime_reset(void);
/* US exported movies 0..16 and 21 / type 0 / pause 1 are bound. All
 * allocation/decode/device staging precedes destructive audio handoff. */
int recvx_movie_runtime_prepare(RecvxDisc *disc, unsigned number, unsigned type,
                               RecvxMovieAudioHandoff handoff);
int recvx_movie_runtime_paused(void);
/* Current decoded raster size; HD differs from original MovieDef storage.
 * No dimensions are published without an owner. Aspect is separate from raster. */
int recvx_movie_runtime_dimensions(unsigned *width, unsigned *height);
const char *recvx_movie_runtime_error(void);
#ifdef __cplusplus
}
#endif
