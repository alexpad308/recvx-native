#pragma once
#include <stdint.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* bhControlPlayerPad field owners only; caller supplies source-remapped pad bits.
 * This does not execute action, motion, collision or model updates. */
typedef struct RecvxPlayerPadState {
    uint32_t flags, status_flags, system_flags;
    uint8_t mode1, mode2, mode3;
} RecvxPlayerPadState;
/* Single immutable original PlyFlip owner, including the signed -1 sentinel.
 * Only this exact identity is admitted; no content-based arbitrary pointers. */
const unsigned char *recvx_player_motion_remap_table(void);
int recvx_player_motion_remap(const void *table, const char **bytes, size_t *size);
/* Original PlyInfo[4][2], selected by SYS ply_id at the production boundary.
 * Invalid identity/output is rejected before writes; these are derived views. */
int recvx_player_dimensions(unsigned player_id, float *radius, float *height);
/* bhControlPlayer entry gate: source checks SYS sp_flg bit0 and player stflg. */
int recvx_player_control_gate(uint32_t system_flags, uint32_t status_flags);
/* Pinned player.c WpnTab[23].flg; independent of BH_PWORK flags. */
int recvx_player_weapon_flags(unsigned weapon, uint32_t *flags);
int recvx_player_pad_state(RecvxPlayerPadState *state, uint32_t pad_on, uint32_t pad_old);
/* Complete generated bhCheckSubPack on live game flags: MSB-first event
 * bits6/7/8 for player0/1/2; player3 unchanged. Bounds reject before writes. */
int recvx_player_subpack(unsigned player_id, const uint32_t *event_flags,
    unsigned word_count, uint32_t *game_flags);
/* Derived PP_WORK diagnostics. Production control owns complete native
 * PP_WORK in the room source graph; never cast this view to source work. */
typedef struct RecvxPlayerPouchState {
    int32_t mode, arm_dl, arm_dr, arm_al, arm_ar;
} RecvxPlayerPouchState;
/* Inactive-only fallback for isolated callers without a source room owner.
 * Production executes original PlyPchMain, including active aim. */
int recvx_player_pouch_inactive(uint32_t weapon_flags, uint8_t mode0, uint8_t mode1,
    RecvxPlayerPouchState *pouch, uint32_t node_flags[4]); /* nodes4,5,7,11 */
/* Source njSinCos table indices/signs with host libm table generation.
 * This is not a proof of PS2 libm bit equivalence. */
int recvx_player_sincos(int32_t angle, float *sine, float *cosine);
/* ps2_NaMatrix::njInvertMatrix: transpose basis, negate transformed translation.
 * Preserves translation w; requires zero basis w. Not a general inverse.
 * Supports in-place publication. */
int recvx_player_matrix_inverse(const float matrix[16], float output[16]);
/* ps2_NaMatrix::njMultiMatrix VU xyz/translation/w sequence, not general 4x4.
 * All pointers must reference 16 floats; caller owns admission/failure policy.
 * Output may alias either input. Arithmetic writes are not rolled back. */
void recvx_player_matrix_multiply(const float destination[16], const float source[16],
    float output[16]);
/* bhArmIkMdk angle evaluator. Target is world-space; joint is base-local.
 * Finite unreachable targets saturate at joint limits; vertical targets use
 * a base-local X pole. Invalid input preserves upper_xyz and elbow_y. */
int recvx_player_arm_ik(const float base[16], const float target[3],
    const float joint[3], float upper_length, float forearm_length, int32_t roll,
    int32_t upper_xyz[3], int32_t *elbow_y);
/* Fit the sampled arm to a moving wrist position while retaining wrist orientation. */
int recvx_player_arm_follow(float shoulder[16], float elbow[16], float wrist[16], const float target[3]);
int recvx_player_arm_follow_pole(float shoulder[16], float elbow[16], float wrist[16], const float target[3],
    const float *pole);
int recvx_player_local_angles(const float parent[16], const float matrix[16],
    int32_t angles[3]);
int recvx_player_angle_order(const int32_t input[3], int to_yzx, int32_t output[3]);
/* bhAddSpeed intent only. Caller owns collision before publishing position. */
int recvx_player_speed_position(const float position[3], int32_t angle_y,
    int32_t relative_angle, float speed, float output[3]);
/* bhCPM1_act_bas dispatch before action callback. Modes requiring other actions
 * are explicit REQUIRED; the callback still owns action-specific resets. */
int recvx_player_basic_turn(uint8_t mode2, int32_t angle_y, uint8_t damage_level,
    uint32_t game_flags, uint32_t status_flags, uint32_t pad_on,
    int32_t pad_dx, int32_t pad_ax, int32_t *output_angle,
    float *output_rate, int32_t *motion_add);
/* Source bhGetFrameNum including its mixed-unit final clamp; no inferred fix. */
int recvx_player_frame_remap(uint32_t old_count, uint32_t new_count,
    int32_t frame, int32_t *output);
#ifdef __cplusplus
}
#endif
