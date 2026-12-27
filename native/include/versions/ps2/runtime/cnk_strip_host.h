#ifndef RECVX_CNK_STRIP_HOST_H
#define RECVX_CNK_STRIP_HOST_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Textured CsUvh/CsUvn partition at60 and reuse2; untextured njCnkCs
 * calls its CPU producer once with the original200-slot strip backing. */
#define RECVX_CNK_TEXTURED_STRIP_MAX_CORNERS 60u
#define RECVX_CNK_UNTEXTURED_STRIP_MAX_CORNERS 200u
#define RECVX_CNK_PACKET_MAX_CORNERS 200u
#define RECVX_CNK_CLIP_MAX_CORNERS 16u
typedef struct RecvxCnkStripCorner {
    float view[3], uv[2];
    /* Caller-derived, post-color VU float half-byte domain. Not raw lighting. */
    float rgba[4], fog;
    float normal_z; /* Unnormalized view-space normal Z, read only by Single. */
} RecvxCnkStripCorner;
typedef struct RecvxCnkStripParameters {
    float clip_matrix[16], projection, aspect[2], offset[2];
    float depth_coefficients[2]; /* Ps2_zbuff_a, Ps2_zbuff_b. */
    uint64_t primitive;
    uint32_t single_sided; /* Exact Ninja selector; 0 Double, 1 Single. */
    uint32_t ice_texture; /* Ps2AddOT selected texture uses the wider depth shift. */
} RecvxCnkStripParameters;
typedef struct RecvxCnkPacketVertex {
    float stq[3], rgba[4], xyzf[4], view[3];
    uint32_t integer_rgba[4], packed_xyzf[4], kick;
    /* Original segment-local corners and the same clip interpolation weights.
     * These derived witnesses do not replace the interpolated source view Z. */
    uint32_t source_corner[3];
    float source_weight[3];
} RecvxCnkPacketVertex;
typedef struct RecvxCnkStripPacket {
    RecvxCnkPacketVertex vertices[RECVX_CNK_PACKET_MAX_CORNERS];
    uint64_t primitive;
    uint32_t count, topology, key, source_bytes;
    uint32_t parent_triangle; /* UINT32_MAX for the original strip. */
    uint8_t deferred;
} RecvxCnkStripPacket;
/* Callback returns zero on acceptance. Refusal preserves prior emissions. */
typedef int (*RecvxCnkStripEmit)(void *, const RecvxCnkStripPacket *);
typedef struct RecvxCnkStripResult {
    uint32_t packets_emitted, fans_emitted, original_emitted, common_plane_drop;
} RecvxCnkStripResult;
int recvx_cnk_strip_source(const RecvxCnkStripParameters *,
    const RecvxCnkStripCorner *, unsigned count, RecvxCnkStripEmit, void *,
    RecvxCnkStripResult *, const char **reason);
/* Same scalar key service for existing integer-color Ps2AddPrim3D packets.
 * The 3D key includes every original packet corner, including kicked corners.
 * EE cvt.w.s is a declared nearest-even adapter; actual FCR/VU parity is open. */
/* VU1 translucent Double1P orders the strip by mean view Z. */
int recvx_cnk_packet_key_view_z(float mean_z, int ice_texture, uint32_t *key, const char **reason);
int recvx_cnk_packet_key_3d(const float depth_coefficients[2],
    const RecvxCnkPacketVertex *, unsigned count, int ice_texture, uint32_t *key, const char **reason);
/* 2D consumes the last raw Ps2AddPrim packet XYZF.z (njDrawTextureSub
 * supplies -1/polygon.z), before GS depth conversion; not work position Z. */
int recvx_cnk_packet_key_2d(const float depth_coefficients[2],
    float last_raw_packet_z, int ice_texture, uint32_t *key, const char **reason);
#ifdef __cplusplus
}
#endif
#endif
