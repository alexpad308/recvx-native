#pragma once
#include "versions/ps2/runtime/model_textures.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Source STCAM_WRK semantic layout (PS2 size0xC0). No disk pointer overlay.
 * This replaces the former rotation/delta/origin/zoom fragments. */
typedef struct RecvxItemDisplayCamera {
    float cmat1[16],rotmat[16];
    float pos_0[3],pos_1[3];
    int ax,ay,az,cax,cay,caz;
    float dis,Dummy[3];
} RecvxItemDisplayCamera;
/* Derived DrawSubItem output; rebuilt once per logic tick, never a controller. */
#define RECVX_ITEM_DISPLAY_MAX_DRAWS 536u
typedef struct RecvxItemDisplayDraw {
    unsigned kind,node; /* 0: decoded node model; 1: untextured MakeTag quad. */
    float matrix[16],points[4][3];
    uint32_t colors[4];
} RecvxItemDisplayDraw;
typedef struct RecvxItemDisplayDrawView {
    RecvxItemDisplayDraw draws[RECVX_ITEM_DISPLAY_MAX_DRAWS];
    unsigned count,ready,view_type,object_instances,light_count;
    /* Derived source GS SCISSOR bounds, logical640x480, exclusive right/bottom.
     * Kept per publication because source restores the register after drawing. */
    float screen[5]; /* dist,w,h,cx,cy from this StatusMain publication. */
    float clip_depth[4]; /* derived positive near/far and source Z-buffer a/b. */
    int32_t scissor[4];
    uint64_t source_scissor;
    unsigned scissor_ready;
    float ambient[3],light_point[3],light_color[3],light_near_squared,light_far_squared;
} RecvxItemDisplayDrawView;
/* ItemTaskCheck display owner; independent from room items and weapons. */
typedef struct RecvxItemDisplayResource {
    unsigned char *data;
    size_t size;
    unsigned arena_backed; /* data/work borrowed until source arena retirement. */
    RecvxMldBlockView model;
    RecvxRoomObjectPose *pose;
    RecvxRoomObjectWork *work;
    RecvxRoomGeometry *geometry;
    RecvxModelTexture *textures;
    uint32_t texture_count, texture_offset, texture_bytes;
    uint32_t eval_flags[256]; /* NJS flags, independent from O_WORK flags. */
    float display_scale, display_extent[3], display_position[3];
    /* Original SITEM/STCAM fields; one inspection/resource owner, no disk ABI. */
    uint16_t display_resource_id;
    int display_angles[3];
    RecvxItemDisplayCamera camera;
    /* Original DrawSubItem angle publication/debug work; one resource owner. */
    int inspection_angles[3],source_ang_00[3],source_ang_01[3],source_ang_02[3];
    float source_check[16],source_vector[3];
    RecvxItemDisplayDrawView draw_view;
} RecvxItemDisplayResource;
int recvx_item_display_resource_create(const unsigned char *data, size_t size,
    RecvxItemDisplayResource **output, char *error, size_t error_size);
/* Production source arena: no raw-data copy and no private O_WORK allocation.
 * Caller retains bytes, then binds work at original bhKeepObjWork dispatch. */
int recvx_item_display_resource_borrow(unsigned char *data, size_t size,
    RecvxItemDisplayResource **output, char *error, size_t error_size);
void recvx_item_display_resource_destroy(RecvxItemDisplayResource *resource);
int recvx_item_display_prepare_herb(RecvxItemDisplayResource *resource);
/* Source ItemTaskCheck alias mapping, independent of pickup inventory id. */
int recvx_item_display_resource_id(uint16_t item_id, uint16_t *resource_id);
/* Isolated probe/tool convenience: atomic profile preparation over a bounded
 * model. Production uses generated Model_Read_Set and the services below. */
int recvx_item_display_prepare_pickup(RecvxItemDisplayResource *resource, uint16_t item_id);
/* Model_Read_Set services over this one realized owner. Successful writes
 * precede later failures exactly as the source caller orders them. */
int recvx_item_display_realize(RecvxItemDisplayResource *resource);
int recvx_item_display_camera_init(RecvxItemDisplayResource *resource);
/* Original CameraSet runs once in the shared StatusMain display tail; backends
 * read cmat1 and never advance camera state. */
int recvx_item_display_camera_set(RecvxItemDisplayResource *resource);
int recvx_item_display_clear_flags(RecvxItemDisplayResource *resource);
int recvx_item_display_hide(RecvxItemDisplayResource *resource, unsigned hide);
int recvx_item_display_lighter_open(RecvxItemDisplayResource *resource);
int recvx_item_display_file_pose(RecvxItemDisplayResource *resource);
int recvx_item_display_scale_set(RecvxItemDisplayResource *resource, unsigned normalize);
/* Isolated rotation probe only; production uses generated DrawSubItem. */
int recvx_item_display_rotate(RecvxItemDisplayResource *resource, int ax, int ay);
/* Read the preceding source DrawSubItem SITEM angle publication.
 * No message, inventory or action state is owned by this resource service. */
int recvx_item_display_check_angles(const RecvxItemDisplayResource *resource, int angles[3]);
/* Source MdlEvalflagsSet/ModelScaleSet seam for a transformation using the
 * existing realized model, without loading a second resource or resetting pose. */
int recvx_item_display_reprofile(RecvxItemDisplayResource *resource, uint16_t item_id);
/* StatusMain/njPers screen coordinates converted to the D3D viewport. */
int recvx_item_display_projection(float panel_x, float output[16]);
/* Isolated tool compatibility profile for screen-only callers. */
int recvx_item_display_projection_screen(const float screen[5], float output[16]);
/* Production consumes source negative-Z a/b; the host display uses positive Z. */
int recvx_item_display_projection_state(const float screen[5], const float clip_depth[4], float output[16]);
#ifdef __cplusplus
}
#endif
