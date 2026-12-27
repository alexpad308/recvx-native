#pragma once
#include "versions/ps2/runtime/room_resource.h"
struct RecvxPlayerActionWork;
#ifdef __cplusplus
extern "C" {
#endif
    /* Same CUT, zero area attributes and ordinary angular follow only.
     * Uses the current eye for look angles; failure preserves output. */
    int recvx_camera_follow_target(const RecvxRoomResourceView *view,
        const RecvxRoomCameraView *current, float x, float ground, float z,
        int floor, RecvxRoomCameraView *output, char *error, size_t error_size);
    /* Production Monitor boundary: runs the generated source-derived
     * bhInitCamera against native-owned camera storage and validates its
     * observable result. */
    int recvx_camera_initialize_production(void);
    /* Original fixed-camera examine sequence; consumes the existing Pad backup.
     * ground_result (0/-1/-2) propagates only at a reached active CUT release. */
    struct RecvxMessageModalInput;
    int recvx_camera_examine_tick(RecvxRoomRuntimeView *room, int floor, int ground_result, const float ground_position[3],
        struct RecvxPlayerActionWork *work, struct RecvxMessageModalInput *pad,
        uint32_t *background, char *error, size_t error_size);
    int recvx_camera_set_monitor_cut(RecvxRoomRuntimeView *room,unsigned cut,
        uint32_t *background,char *error,size_t error_size);
    /* Isolated auxiliary CUT view; never writes live CAM_WORK/hide/light state. */
    int recvx_camera_render_cut(const RecvxRoomRuntimeView *room,unsigned cut,
        RecvxRoomCameraView *output);
    /* Complete PS2 center-point clipping query on the accepted draw camera.
     * 0 done, -2 malformed; clipped is 0/1 and preserved on rejection. */
    int recvx_camera_clip_point(const RecvxRoomCameraView *view, const float position[3], int *clipped);
    void recvx_camera_reset_production(void);
    /* Isolated destructive contract probe; never call during an active game. */
    int recvx_camera_init_contracts(void);
    int recvx_camera_event_contracts(void);
    /* EOR event fog control: 0 done, 1 required, 2 malformed. */
    int recvx_camera_eor_fog(RecvxRoomRuntimeView *room, int *enabled);
    int recvx_camera_entry_fog(RecvxRoomCameraView *view);
    int recvx_camera_pause_event(RecvxRoomRuntimeView *room, unsigned operand);
    /* CamSet2 source owns flags/fixcno; this is the existing CUT setup only. */
    int recvx_camera_apply_fixed_cut(RecvxRoomRuntimeView *room, unsigned cut,
        uint32_t *background, char *error, size_t error_size);
    /* Source cam.ofx/ofy/ofz, with atomic view-projection admission.
     * Logical camera/controller pose is retained; output is never accumulated. */
    int recvx_camera_set_offset(RecvxRoomRuntimeView *room, const float offset[3]);
    /* Final derived draw view consumes current NaView aspect and camera offset;
     * pose/depth/clip owners remain unchanged, failure preserves output. */
    int recvx_camera_project_output(const RecvxRoomCameraView *input,
        RecvxRoomCameraView *output);
    /* Bounded full-main projection of an already produced ordinary draw view.
     * Same C/depth/clip and raw aspect; D-prime uses fresh signed-half
     * perspective at the admitted640 source width. No camera producer/live
     * NaView mutation; source_view remains the ordinary producer receipt.
     * Failure preserves output, including when input and output alias. */
    /* Matrix-only reflection of an already frozen source view. The explicit
     * plane is live SYS data copied by Game; CAM_WORK pose/eye stay unchanged.
     * post_full uses the original post-H640 screen with full's retained D. */
    int recvx_camera_mirror_hide(const RecvxRoomRuntimeView *room,uint32_t state_flags,
        uint32_t camera_flags,RecvxRoomCameraView *output);
    int recvx_camera_project_mirror(const RecvxRoomCameraView *input,
        const float position[3],const float normal[3],const float aspect[2],
        int post_full,RecvxRoomCameraView *output);
    int recvx_camera_project_full_draw(const RecvxRoomCameraView *input,
        const float aspect[2], RecvxRoomCameraView *output);
    /* Game Camera phase: project the current CAM_WORK pose through the complete
     * source producer, publish the no-offset room view and return an independent
     * offset/aspect draw view on the live NaView screen (including a pending
     * inventory preview). CAM_WORK remains the sole live camera owner; screen
     * dimensions/center/aspect are retained until their original writer runs. */
    int recvx_camera_control_view(RecvxRoomRuntimeView *room,
        RecvxRoomCameraView *draw_view, char *error, size_t error_size);
    int recvx_camera_control_view_pose(RecvxRoomRuntimeView *room,
        const RecvxRoomCameraView *pose, RecvxRoomCameraView *draw_view,
        char *error, size_t error_size);
    /* Reset with the room camera. */
    void recvx_camera_set_persistent_eye(int enabled);
    int recvx_camera_persistent_eye(void);
    /* Live bhCheckCut(1) branch, after the caller restores player scheduling. */
    int recvx_camera_battle_eye_release(void);
    /* Original player-eye camera initialization and per-Game pose update. */
    int recvx_camera_scope_initialize(RecvxRoomRuntimeView *room, const float joint[16],
        int yaw, uint32_t player_flags, uint8_t weapon);
    int recvx_camera_scope_update(unsigned mode0, unsigned mode1, int pitch, int yaw,
        const float joint[16]);
    /* Source world-eye/direction math on an explicit accepted pose and offset.
     * Does not publish/mutate live CAM_WORK or its current matrix. Direction
     * may be NULL; output arrays must be distinct, failure preserves outputs.
     * Callers own room/generation admission and existing publication timing. */
    int recvx_camera_world_snapshot(const RecvxRoomCameraView *input,const float offset[3],
        float eye[3],float direction[3]);
    /* Ordinary rectangular CUT switch with source four-neighbor hysteresis.
     * 0 done/gated, -1 required, -2 malformed; admission is atomic.
     * Source writes survive a later projection failure. */
    int recvx_camera_check_player_cut(RecvxRoomRuntimeView *room,
        const float position[3], int floor, unsigned player_mode, uint32_t player_status,
        unsigned *changed, char *error, size_t error_size);
    /* Animated root supplies the source hysteresis probes during stairs.
     * Source calls borrow actual SYS.plexwp (native EXP_WORK, 124 bytes).
     * player_work receives derived x/z after original initialization writes;
     * omitting that view does not provide a scratch-owner fallback. */
    int recvx_camera_check_player_cut_model(RecvxRoomRuntimeView *room,
        const float position[3], const float model_position[3], int floor,
        unsigned player_mode, uint32_t player_status, struct RecvxPlayerActionWork *player_work,
        unsigned *changed,
        char *error, size_t error_size);
    /* Initial bhSetPlayer caller: source bhCheckCut(1) forced CUT selection.
     * This has no event-camera release side effects and keeps the current CUT
     * when the source area selector returns -1. */
    int recvx_camera_check_player_cut_forced(RecvxRoomRuntimeView *room,
        const float position[3], int floor, struct RecvxPlayerActionWork *player_work,
        char *error, size_t error_size);
    int recvx_camera_start_active(RecvxRoomRuntimeView *room,const float position[3],int floor,
        struct RecvxPlayerActionWork *player_work,char *error,size_t error_size);
    /* Accepted source writes survive a later malformed projection. target's
     * native action x/z publish to the live EXP0 subset before source reads;
     * original ply and every unrelated field remain owned by the source. */
    int recvx_camera_step_active(RecvxRoomRuntimeView *room,const float position[3],
        const float model_position[3],int floor,unsigned mode0,unsigned mode1,unsigned mode2,
        uint32_t player_flags,uint32_t status,const float target[3],char *error,size_t error_size);
    /* 0 accepted, -1 required, -2 malformed; admission precedes source writes; later projection errors retain them.
     * Ordinary mode1/sp40 consumes source gpx/gpy/gpz for CUT selection.
     * Battle eye release uses player work and joint 5 instead of ground_position. */
    int recvx_camera_set_event(RecvxRoomRuntimeView *room, unsigned mode, int player_floor, const float ground_position[3],
                               struct RecvxPlayerActionWork *player_work,const RecvxRoomEventCameraSelection *selection,
                               uint32_t *background, char *error, size_t error_size);
#ifdef __cplusplus
}
#endif
