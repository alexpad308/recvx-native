#ifndef RECVX_ROOM_RESOURCE_H
#define RECVX_ROOM_RESOURCE_H

#include "versions/ps2/runtime/effect_resource.h"
#include "versions/ps2/runtime/effect_runtime.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct RecvxRoomLightView RecvxRoomLightView;
typedef struct RecvxRoomRuntimeView RecvxRoomRuntimeView;
typedef struct RecvxRoomEntityView RecvxRoomEntityView;
struct RecvxActorGraphRoomOwner;

/* Opaque source-actor identity copied into the room owner.  The fields match
 * RecvxActorSourceRef but deliberately keep room_resource.h independent from
 * the generated source ABI. */
typedef struct RecvxRoomActorSourceIdentity {
    uint64_t room_generation;
    uint64_t slot_generation;
    uint32_t slot;
} RecvxRoomActorSourceIdentity;

enum RecvxRoomResourceError {
    RECVX_ROOM_OK = 0,
    RECVX_ROOM_BAD_ARGUMENT = 1,
    RECVX_ROOM_TRUNCATED = 2,
    RECVX_ROOM_BAD_VERSION = 3,
    RECVX_ROOM_BAD_OFFSET = 4,
    RECVX_ROOM_BAD_MODEL = 5,
    RECVX_ROOM_BAD_CHUNK = 6,
    RECVX_ROOM_REQUIRED = 7
};

typedef struct RecvxRoomResourceView {
    const unsigned char *data;
    size_t size;
    float version;
    uint32_t root_offset;
    uint32_t data_offset;
    uint32_t event_offset;
    /* RDT_WORK::hed02, kept as a byte offset until bhFinishRoom consumes the
     * source motion table.  It is never a relocated host pointer. */
    uint32_t motion_offset;
    uint32_t event_camera_offset;
    uint32_t event_camera_count;
    uint32_t texture_offset;
    uint32_t model_offset;
    uint32_t model_size;
    uint32_t counts[14];
    RecvxMldBlockView model;
    /* Transient host CUT selection borrow: 0 authored, 1 disabled, 2 enabled.
     * Never serialized; only runtime camera views populate this pointer. */
    const uint8_t *cut_enabled_override;
    size_t cut_override_count;
    /* Optional host resource identity, archive entry + 1; zero is unbound. */
    uint32_t text_archive_entry;
    /* Runtime borrow for the three RM7030 bhItmSetCk writes into EVC0. */
    const uint8_t *event_camera_item_flag_overrides;
} RecvxRoomResourceView;

/* Fixed-width projection of the RDT_WORK header used by bhSetRDT/bhSetRoom.
 * The PS2 source overlays ROM_WORK pointers after copying the root record;
 * native code keeps these fields as checked offsets into immutable bytes. */
typedef struct RecvxRoomRdtHeaderProjection {
    float version;
    uint32_t root_offset;
    uint32_t data_offset;
    uint32_t motion_offset;
    uint32_t event_offset;
    uint32_t texture_offset;
} RecvxRoomRdtHeaderProjection;

/* Validate and project the RDT header before any derived owner is published.
 * Required offsets retain malformed input as an error; motion remains a
 * checked byte offset until the later FinishRoom branch consumes it. */
int recvx_room_project_rdt_header(const unsigned char *data, size_t size,
                                  RecvxRoomRdtHeaderProjection *header,
                                  char *error, size_t error_size);

/* Fixed-width host projection of one CAM_KEYF_WORK. The source record is
 * 0x80 bytes; recp is intentionally omitted because it is a PS2 pointer. */
typedef struct RecvxRoomEventCameraKeyframe {
    uint16_t flags;
    int16_t frame;
    float position[3];
    int16_t angles[3];
    int16_t perspective;
    uint32_t hidden_objects[8];
    uint32_t hidden_lights[4];
    int16_t lock_flags;
    int16_t lock_number;
    int16_t lock_object;
    int16_t next_number;
    float lock_position[3];
    uint32_t fog_color;
    float fog_near, fog_far;
} RecvxRoomEventCameraKeyframe;

typedef struct RecvxRoomEventCameraSelection {
    uint8_t valid;
    uint8_t mode;
    uint16_t camera_number;
    uint16_t keyframe_number;
    uint16_t keyframe_count;
    uint16_t flags;
    uint16_t type;
    int16_t next_number;
    RecvxRoomEventCameraKeyframe keyframe;
} RecvxRoomEventCameraSelection;

/* Host-owned subset of bhControlEventCamera state.  This is deliberately
 * separate from the serialized EVC_WORK/CAM_KEYF_WORK records. */
typedef struct RecvxRoomEventCameraController {
    uint8_t active;
    uint8_t light_visibility_changed;
    uint8_t completed;
    uint8_t mode; /* source mode1 advances; mode2 holds final key; mode3 pauses */
    uint16_t camera_number;
    uint16_t keyframe_number;
    uint16_t keyframe_count;
    uint32_t ct0;
    float frame_fraction;
    uint32_t hidden_lights[4];
    uint32_t hidden_objects[8]; /* Last bhSetEventHideObjLgt publication. */
    uint16_t pose_camera, pose_key;
    uint32_t pose_hidden_objects[8];
} RecvxRoomEventCameraController;

int recvx_room_event_camera_select(const RecvxRoomResourceView *view,
                                   unsigned camera_number, unsigned keyframe_number,
                                   RecvxRoomEventCameraSelection *selection,
                                   char *error, size_t error_size);

typedef struct RecvxRoomRecordSummary {
    uint32_t cut_offset, light_offset, enemy_offset, object_offset, item_offset;
    uint32_t effect_offset, wall_offset, etc_offset, floor_offset, position_offset;
    uint32_t event_offset_record, event_camera_offset, message_offset, event_light_offset;
    uint32_t cut_bytes, light_bytes, enemy_bytes, object_bytes, item_bytes;
    uint32_t effect_bytes, wall_bytes, etc_bytes, floor_bytes, position_bytes;
    uint32_t event_camera_bytes, message_bytes, event_light_bytes;
    uint8_t fixed_records_in_bounds;
    uint8_t event_pointer_in_bounds;
    uint8_t camera_fields_valid;
    float first_camera_x, first_camera_y, first_camera_z;
    float first_camera_w, first_camera_h, first_camera_d;
} RecvxRoomRecordSummary;

typedef struct RecvxRoomModelSummary {
    uint32_t object_count;
    uint32_t linked_objects;
    uint32_t model_count;
    uint32_t vlist_commands;
    uint32_t plist_commands;
    uint32_t vertex_commands;
    uint32_t triangle_commands;
    uint32_t strip_commands;
    uint32_t invalid_links;
} RecvxRoomModelSummary;

int recvx_room_parse(const unsigned char *data, size_t size,
                     RecvxRoomResourceView *view, char *error, size_t error_size);
/* Original bhSetRoom/bhSetDoor model initialization. The caller owns mutable
 * MLD bytes and retains accepted writes on failure; no immutable RDX mutation. */
int recvx_room_model_flat_off(unsigned char *data, size_t size, RecvxMldBlockView *model,
    char *error, size_t error_size);
int recvx_room_summarize_model(const RecvxRoomResourceView *view,
                               RecvxRoomModelSummary *summary,
                               char *error, size_t error_size);
int recvx_room_summarize_records(const RecvxRoomResourceView *view,
                                 RecvxRoomRecordSummary *summary,
                                 char *error, size_t error_size);
const char *recvx_room_error_name(int error);
/* Host decode capacity, not a PS2 disk layout. RM_0110 node26 contains
 * 4680 vertices in one legal CvVnPs2 chunk (indices0..4679). Allow the
 * 8190-vertex maximum of that chunk's uint16 word count without changing
 * the uint16 index representation or the independent triangle limit. */
#define RECVX_ROOM_GEOMETRY_MAX_VERTICES 8192u
/* RM_1130 object6/id133 node0 expands 9,464 source strip corners into
 * 18,720 triangle indices. This host buffer stores expanded corners, not
 * unique vertices; keep a triangle-aligned budget within uint16 draw limits. */
#define RECVX_ROOM_GEOMETRY_MAX_INDICES 32766u
/* Every accepted strip contributes at least one expanded triangle. This
 * decode capacity is independent of source OT acceptance budgets. */
#define RECVX_ROOM_GEOMETRY_MAX_STRIPS (RECVX_ROOM_GEOMETRY_MAX_INDICES / 3u)

typedef struct RecvxRoomGeometryVertex {
    uint16_t source_index;
    uint16_t format;
    float x, y, z;
    float nx, ny, nz;
} RecvxRoomGeometryVertex;

/* Original signed strip identity over the existing expanded corner arrays.
 * Recover corners0/1 by undoing the first triangle winding, then take each
 * successive triangle's third corner; no second position or UV owner. */
typedef struct RecvxRoomStrip {
    uint32_t first_index, index_count;
    int32_t source_count;
    uint32_t batch_index;
} RecvxRoomStrip;

typedef struct RecvxRoomGeometry {
    RecvxRoomGeometryVertex vertices[RECVX_ROOM_GEOMETRY_MAX_VERTICES];
    uint32_t vertex_count;
    uint16_t indices[RECVX_ROOM_GEOMETRY_MAX_INDICES];
    uint32_t index_count;
    /* UV belongs to a triangle corner, not the shared position vertex. */
    float corner_uv[RECVX_ROOM_GEOMETRY_MAX_INDICES][2];
    struct {
        uint32_t first_index, index_count;
        uint16_t texture_word;
        uint8_t strip_flags, material_blend;
        /* NJD_CS (0x40) is untextured; UVN/UVH (0x41/0x42) are textured. */
        uint8_t primitive_opcode;
        uint32_t diffuse_bgra, ambient_bgra;
    } batches[256];
    uint32_t batch_count;
    uint32_t strip_count;
    uint32_t strip_corner_count;
    /* Accepted records, unlike strip_count which retains declared counts
     * even when a later strip fails. A partial record retains its prefix. */
    RecvxRoomStrip strips[RECVX_ROOM_GEOMETRY_MAX_STRIPS];
    uint32_t strip_record_count;
    float min_x, min_y, min_z;
    float max_x, max_y, max_z;
} RecvxRoomGeometry;

/* Shared batch classification after CNK decoding; UV precision is already
 * normalized by the decoder, independently of the draw caller. */
static inline int recvx_room_primitive_textured(unsigned opcode)
{
    return opcode == 0x41u || opcode == 0x42u;
}

typedef struct RecvxRoomTextureInfo {
    uint32_t offset;
    uint32_t total_size;
    uint32_t image_size;
    uint32_t clut_size;
    uint32_t global_index;
    uint16_t header_size;
    uint16_t clut_colors;
    uint16_t width;
    uint16_t height;
    uint8_t pict_format;
    uint8_t org_color_type;
    uint8_t clut_type;
    uint8_t image_type;
} RecvxRoomTextureInfo;

typedef struct RecvxRoomTextureSet {
    uint32_t count;
    RecvxRoomTextureInfo textures[256];
} RecvxRoomTextureSet;

/* RDT texture entry zero is a terminated texture stream for the main MLD.
 * Texture order must match its NJS_TEXLIST; entity streams are separate. */
/* Build the queued bhSetRoom model lists in source order. Duplicate texture
 * owners retain the first model's TEXLIST; effect lists use a separate lane.
 * Output/count are a bounded native projection, not PS2 pointer arrays. */
int recvx_room_model_texture_plan(const RecvxRoomRuntimeView *runtime,
    RecvxMldBlockView *models, unsigned capacity, uint32_t *count,
    char *error, size_t error_size);
/* Case3 operand admission without scanning texture bodies. Offset is source
 * txdp and every queued room txloff is0; names stay a separate model list. */
int recvx_room_model_texture_stream(const RecvxRoomResourceView *view,
    const RecvxMldBlockView *model, uint32_t stream_index, uint32_t *offset,
    size_t *end_offset, uint32_t *name_count, char *error, size_t error_size);
int recvx_room_main_textures(const RecvxRoomResourceView *view, RecvxRoomTextureSet *set,
                             char *error, size_t error_size);
int recvx_room_model_textures(const RecvxRoomResourceView *view, const RecvxMldBlockView *model,
                               uint32_t stream_index, RecvxRoomTextureSet *set,
                               char *error, size_t error_size);
int recvx_room_decode_texture_at(const RecvxRoomResourceView *view, uint32_t offset,
                                 unsigned char *rgba, size_t rgba_size,
                                 char *error, size_t error_size);

/* Host-owned runtime projection of the PS2 RDT/ROM_WORK relationship.  The
 * source room bytes remain disk data; these records contain offsets and copied
 * scalar fields only, so no x64 pointer is ever read from the RDT image. */
#define RECVX_ROOM_RUNTIME_MAX_MODELS 256u
#define RECVX_ROOM_RUNTIME_MAX_ENEMIES 128u
#define RECVX_ROOM_RUNTIME_MAX_OBJECTS 1300u
#define RECVX_ROOM_RUNTIME_MAX_ITEMS 200u
#define RECVX_ROOM_RUNTIME_MAX_LIGHTS 256u
#define RECVX_ROOM_RUNTIME_MAX_POSITIONS 256u
#define RECVX_ROOM_RUNTIME_MAX_TEXTURES 1024u

/* O_WORK has no pointers: PS2 size 0x50; host fields deliberately retain that
 * size. Owned and zeroed by the host, never overlaid on room disk bytes. */
typedef struct RecvxRoomObjectWork {
    uint32_t flags, reserved[3];
    float matrix[16];
} RecvxRoomObjectWork;

typedef struct RecvxRoomObjectPose {
    float position[3];
    int32_t angles[3];
    uint32_t child, sibling; /* Host indices; UINT32_MAX means no link. */
    /* Standalone legacy alpha projection only; production ordered alpha
     * writes entity material bytes consumed directly by the presenter. */
    uint8_t material_alpha, material_alpha_valid, material_reserved[2];
} RecvxRoomObjectPose;

/* Host pose import and bhCalcTree's sequential preorder traversal. Entity
 * matrices ignore disk evalflags/scale, unlike main-room Ninja drawing. */
int recvx_room_model_pose(const RecvxMldBlockView *model, RecvxRoomObjectPose *pose,
                           size_t capacity, char *error, size_t error_size);
/* Call-scoped source O_WORK access. Field borrows avoid aliasing distinct
 * host record types; the traversal owns no storage and retains no pointer. */
typedef struct RecvxRoomTreeWorkBorrow {
    const uint32_t *flags;
    float *matrix; /* Exactly sixteen floats, owned by the admitted caller. */
} RecvxRoomTreeWorkBorrow;
/* Authenticated NULL-root MDL only; node/joint APIs remain nonempty. */
int recvx_room_calc_tree_empty(const RecvxMldBlockView *model, const float base[16],
    char *error, size_t error_size);
int recvx_room_calc_tree_borrowed(const RecvxRoomObjectPose *pose, uint32_t count,
    const RecvxRoomTreeWorkBorrow *work, const float base[16], char *error, size_t error_size);
/* Production FinishRoom: original per-node O_WORK writes survive a later
 * matrix refusal. Existing calc_tree below retains its atomic import contract. */
int recvx_room_calc_tree_ordered(const RecvxRoomObjectPose *pose, uint32_t count,
    RecvxRoomObjectWork *work, const float base[16], char *error, size_t error_size);
int recvx_room_calc_tree(const RecvxRoomObjectPose *pose, uint32_t count,
                          RecvxRoomObjectWork *work, const float base[16],
                          char *error, size_t error_size);

/* HEAD_WORK is 64 disk bytes. This is a host view; all table offsets below
 * are relative to the immutable MASK block, never relocated disk pointers. */
typedef struct RecvxRoomMaskView {
    const unsigned char *data;
    size_t size;
    uint32_t vertex_count, list_count, connection_count, jaw_count, tongue_count, face_count;
    uint32_t references_offset, references_count, connections_offset;
    uint32_t jaw_offset, tongue_offset, parameters_offset;
    uint16_t flags, jaw_vertices[2];
    int8_t face_id, tongue_id, tooth_id, eye_ids[9];
} RecvxRoomMaskView;

/* LIP_WORK (PS2 0x10 bytes): native references/extents, never serialized.
 * One exp2 owner; the exp0 request stream remains independent. */
typedef struct RecvxRoomLipWork {
    uint32_t lip_flags, lip_cursor, lip_count, lip_time;
    const unsigned char *lip_active;
    size_t lip_active_size;
    uint32_t lip_current, lip_next;
} RecvxRoomLipWork;

/* exp0 is 1092 disk/PS2 bytes, including 32-bit pointers. This host work
 * uses typed references; exp1/exp2 are separate allocations retired with the room. */
typedef struct RecvxRoomMaskControl {
    uint32_t flags, mode, mask_number, lip_number, lip_base, requested_frame;
    int32_t frame, last_frame, idle_count;
    uint32_t original_face_count;
    const unsigned char *lists[256];
    const unsigned char *original_face, *lip_face;
    /* MSP request (exp0[266]) and active fm->face are independent. */
    const unsigned char *pending_expression, *active_expression;
    size_t pending_expression_size, active_expression_size;
    uint32_t active_expression_count;
    uint16_t actor_id;
    const unsigned char *lip_data;
    size_t lip_size;
    RecvxRoomLipWork *lip; /* exp2 borrow, allocated after exp1. */
    float parameters[40];
    int16_t parameter_frame, parameter_flag;
    uint8_t initialized;
    uint8_t init_prefix_accepted; /* Host receipt for pre-context source writes. */
} RecvxRoomMaskControl;

typedef struct RecvxRoomFaceHierarchy {
    RecvxRoomMaskView mask;
    /* fmCnkInitContext table views borrow the checked room MASK bytes.
     * nvpt remains disk vertex indices: raw32 address relocation excluded. */
    const unsigned char *mask_vlist, *mask_nvpt, *mask_list;
    const unsigned char *mask_jaw, *mask_tang, *mask_face;
    uint8_t tables_bound; /* No mutable vertex pointers: isolated staging is safe. */
    uint32_t count, inserted_count, body_channels;
    uint32_t source_nodes[256]; /* Original disk node for geometry ownership. */
    uint32_t model_offsets[256], eval_flags[256];
    uint32_t face_node, tooth_node, tongue_node, eye_nodes[9];
    /* Construction/detached storage; production _fmSetObjP publishes exact
     * room-arena arrays at its original two allocation sites. */
    RecvxRoomObjectPose pose[256];
    RecvxRoomObjectWork work[256];
    RecvxRoomObjectPose *owned_pose;
    RecvxRoomObjectWork *owned_work;
    /* _fmCnkSetJaw: local jaw space and inverse, host row-vector matrices. */
    float jaw_to_local[16], jaw_from_local[16];
    int32_t jaw_rotation_y, jaw_rotation_z;
    uint8_t jaw_initialized;
    RecvxRoomMaskControl *control; /* exp0 borrow; not embedded state. */
    float eye_matrices[9][16]; /* _fmCnkSetEyeballObject, before jaw setup. */
    /* Source part construction owns scale and saved transforms here. These
     * native fields never overlay the 52-byte disk NJS_CNK_OBJECT. */
    float scales[256][3];
    float part_positions[11][3]; /* tooth, tongue, eyes0..8 */
    int32_t part_angles[11][3];
    /* Source vertex format and source borrow survive failed allocation prefixes. */
    uint32_t vtype, vtop, ntop, vofs;
    const struct RecvxRoomSkinVertex *face_source;
    const unsigned char *face_model_source; /* Immutable24-byte PS2 record borrow. */
    struct RecvxRoomFaceModel *face_model;
    const unsigned char *tongue_model_source;
    struct RecvxRoomFaceModel *tongue_model;
    struct RecvxRoomFaceModel *node_models[256]; /* Live model identity through clone/remap. */
    struct RecvxRoomFaceBuffers *buffers;
    struct RecvxRoomFaceBuffers *tongue_buffers;
} RecvxRoomFaceHierarchy;

/* Arguments are side-effect-free face pointers. Conditional array decay keeps
 * const qualification for read-only consumers; detached fixtures use storage. */
#define RECVX_ROOM_FACE_POSE(face) ((face)->owned_pose ? (face)->owned_pose : (face)->pose)
#define RECVX_ROOM_FACE_WORK(face) ((face)->owned_work ? (face)->owned_work : (face)->work)

int recvx_room_mask_parse(const unsigned char *data, size_t size, RecvxRoomMaskView *mask,
                           char *error, size_t error_size);
/* Structural part of fmCnkInitContext/_fmSetObjP and bhInitMask node flags.
 * Jaw basis is initialized separately from converted source vertices.
 * Mutable vertex buffers are bound separately; full deformation/lips pending.
 * Output is not a completed MASK_WORK and must not enable face tasks. */
/* FinishRoom supplies its actual skin/jaw service at the source context tail,
 * before _fmSetObjP copies nodes. Nonzero refuses and retains accepted work. */
typedef int (*RecvxRoomFaceContextStep)(void *context, RecvxRoomFaceHierarchy *face,
    char *error, size_t error_size);
/* Resource preparation occurs at the selected face/tongue source node,
 * before subsequent searches or tongue insertion. Node is not yet tangorg. */
typedef enum RecvxRoomFaceResourcePart {
    RECVX_ROOM_FACE_RESOURCE,
    RECVX_ROOM_TONGUE_RESOURCE
} RecvxRoomFaceResourcePart;
typedef int (*RecvxRoomFaceResourceStep)(void *context, RecvxRoomFaceHierarchy *face,
    uint32_t node, RecvxRoomFaceResourcePart part, char *error, size_t error_size);
typedef unsigned char *(*RecvxRoomMaskAllocator)(int size, int alignment);
int recvx_room_face_hierarchy_ordered(const RecvxMldBlockView *model, const RecvxRoomMaskView *mask,
    RecvxRoomFaceHierarchy *hierarchy, RecvxRoomMaskAllocator allocate,
    RecvxRoomFaceResourceStep prepare_part,
    RecvxRoomFaceContextStep before_copy, void *context,
    char *error, size_t error_size);
/* Structural in-place variant retains prefixes and requires explicit later jaw setup. */
int recvx_room_face_hierarchy_in_place(const RecvxMldBlockView *model, const RecvxRoomMaskView *mask,
    RecvxRoomFaceHierarchy *hierarchy, char *error, size_t error_size);
int recvx_room_face_hierarchy(const RecvxMldBlockView *model, const RecvxRoomMaskView *mask,
                               RecvxRoomFaceHierarchy *hierarchy, char *error, size_t error_size);

#define RECVX_ROOM_ENEMY_MAX_MODELS 16u
typedef struct RecvxRoomSkinGroup {
    uint32_t owner_node, vertex_count, first_vertex;
    uint32_t weights_offset, vertex_offset; /* Byte offsets in SKIN / MDL respectively. */
} RecvxRoomSkinGroup;

typedef struct RecvxRoomSkinView {
    const unsigned char *data;
    size_t size;
    uint32_t node_count, bone_count, group_count, vertex_count;
    uint32_t flags[256], group_ids[256], bone_nodes[256];
    float origins[256][3]; /* npSkinConvert's translation-only bind origins. */
    RecvxRoomSkinGroup groups[128];
} RecvxRoomSkinView;

typedef struct RecvxRoomSkinVertex {
    float position[4], normal[4];
    uint32_t packed_weight; /* Preserve the original bone/rotation-blend word. */
} RecvxRoomSkinVertex;

/* PARAM_WORK: 0xA4 disk bytes. Named scalar array keeps all 40 floats in
 * source order: 32 muscles, jaw angle/translation, eye xyz, tongue xyz.
 * Interpolation leaves frame/flag metadata unchanged, as upstream does. */
typedef struct RecvxRoomFaceParameters {
    float values[40];
    int16_t frame, flag;
} RecvxRoomFaceParameters;

typedef struct RecvxRoomFaceBuffers {
    const RecvxRoomSkinVertex *source;
    RecvxRoomSkinVertex *destination;
    uint32_t count;
    uint32_t mode;
} RecvxRoomFaceBuffers;

/* Native CNK model: checked source metadata plus actual mutable vertex owner.
 * PS2 NJS_CNK_MODEL is24 bytes; this structure never overlays disk data. */
typedef struct RecvxRoomFaceModel {
    RecvxCnkModelView metadata;
    const unsigned char *source_record;
    RecvxRoomFaceBuffers vertices;
} RecvxRoomFaceModel;

/* Preparation retains source0x33 mode seed; explicit transition follows context. */
/* Source allocation control on native typed work; raw CNK model rebinding is excluded. */
int recvx_room_face_construct_buffers(const RecvxMldBlockView *block,
    RecvxRoomFaceHierarchy *face, uint32_t node, const RecvxRoomSkinView *skin,
    const RecvxRoomSkinVertex *source,
    uint32_t total_count, uint32_t first_vertex, uint32_t group_count,
    RecvxRoomSkinVertex **destination, RecvxRoomMaskAllocator allocate,
    char *error, size_t error_size);
int recvx_room_face_prepare_buffers(const RecvxRoomMaskView *mask,
    const RecvxRoomSkinVertex *source, RecvxRoomSkinVertex *destination, size_t capacity,
    RecvxRoomFaceBuffers *buffers, char *error, size_t error_size);
int recvx_room_face_set_mode(RecvxRoomFaceBuffers *buffers, char *error, size_t error_size);
int recvx_room_face_bind_buffers(const RecvxRoomMaskView *mask,
                                  const RecvxRoomSkinVertex *source,
                                  RecvxRoomSkinVertex *destination, size_t capacity,
                                  RecvxRoomFaceBuffers *buffers, char *error, size_t error_size);
int recvx_room_face_sample(const RecvxRoomMaskView *mask, float frame,
                            RecvxRoomFaceParameters *parameters, char *error, size_t error_size);
/* _fmCnkCalcMuscle only; preserves normals, weights and untouched vertices.
 * Not fmCnkCalcFace: jaw/tongue/eye stages still required afterward. */
int recvx_room_face_muscles(const RecvxRoomMaskView *mask,
                             const RecvxRoomFaceParameters *parameters,
                             RecvxRoomFaceBuffers *buffers, char *error, size_t error_size);
/* Source mode-1 fmCnkCalcFace: muscle -> jaw -> tongue -> eye. Vertex
 * destinations and active node angles commit together. No frame advancement,
 * lip playback or normal recalculation. Caller binds independent tongue data. */
int recvx_room_face_deform(RecvxRoomFaceHierarchy *face,
                            const RecvxRoomFaceParameters *parameters,
                            char *error, size_t error_size);
/* Immutable tongue CNK source (not SKIN). Null vertices queries count only. */
/* Original tongue resource prefix followed by checked native vertex copy.
 * Raw128-bit source loop is excluded; original node insertion follows caller. */
int recvx_room_face_construct_tongue(const RecvxMldBlockView *model,
    RecvxRoomFaceHierarchy *face, uint32_t node, const RecvxRoomSkinView *skin,
    const RecvxRoomSkinVertex *skin_source, uint32_t skin_count, RecvxRoomMaskAllocator allocate,
    char *error, size_t error_size);
int recvx_room_face_tongue_node_source(const RecvxMldBlockView *model,
    const RecvxRoomFaceHierarchy *face, uint32_t node,
    RecvxRoomSkinVertex *vertices, size_t capacity,
    uint32_t *count, char *error, size_t error_size);
int recvx_room_face_tongue_source(const RecvxMldBlockView *model,
                                   const RecvxRoomFaceHierarchy *face,
                                   RecvxRoomSkinVertex *vertices, size_t capacity,
                                   uint32_t *count, char *error, size_t error_size);

/* Source bhSetEneMdl runs npSkinConvert before bhInitMask. Pass the face
 * group's converted bind vertices, not disk vertices or posed skin output.
 * Atomically installs jaw matrices and tooth/tongue parent angles. */
int recvx_room_face_init_jaw(RecvxRoomFaceHierarchy *face,
                             const RecvxRoomSkinVertex *vertices, size_t count,
                             char *error, size_t error_size);

/* SKIN payload starts after its four-byte magic. Prepare and convert the
 * source npSkinConvert bind positions into caller-owned writable vertices.
 * Original MDL/SKIN bytes stay immutable. Per-frame npCalcSkin is separate. */
int recvx_room_skin_parse(const RecvxMldBlockView *model, const unsigned char *data, size_t size,
                           RecvxRoomSkinView *skin, char *error, size_t error_size);
int recvx_room_skin_convert(const RecvxMldBlockView *model, const RecvxRoomSkinView *skin,
                             RecvxRoomSkinVertex *vertices, size_t capacity,
                             char *error, size_t error_size);
/* npCalcSkin/FM: blend the full node matrix with its inverse local rotation
 * removed in X/Y/Z order. Output positions are relative to entity_position;
 * normals are blended without normalization, as in the source VU code.
 * face_mode uses the source bone>10 -> bone+4 mapping. Distinct buffers required.
 * Dummy-node remapping and face deformation are not implemented here. */
int recvx_room_skin_evaluate(const RecvxRoomSkinView *skin,
                              const RecvxRoomSkinVertex *bind_vertices,
                              const RecvxRoomObjectPose *pose, const RecvxRoomObjectWork *work,
                              uint32_t node_count, int face_mode, const float entity_position[3],
                              RecvxRoomSkinVertex *output, size_t capacity,
                              char *error, size_t error_size);

typedef struct RecvxRoomNodeFlags {
    uint32_t count;
    uint32_t *values;
} RecvxRoomNodeFlags;

typedef struct RecvxRoomEnemyModel {
    uint32_t offset, size;
    uint32_t skin_offset, skin_size;
    uint16_t object_count;
    uint8_t status;
    RecvxRoomObjectWork *object_work;
    RecvxRoomObjectPose *pose;
    uint8_t mask_absent_initialized; /* Host acceptance receipt; not gameplay state. */
    RecvxRoomFaceHierarchy *mask_workspace; /* exp1 allocation, including absent MASK. */
    RecvxRoomFaceHierarchy *face_hierarchy; /* Prepared active view of exp1; absent stays NULL. */
    RecvxRoomSkinView *skin;
    RecvxRoomSkinVertex *skin_vertices;
    RecvxRoomSkinVertex *face_vertices; /* Mutable bind-space copy for MASK. */
    RecvxRoomSkinVertex *skinned_vertices;
    /* Coordinate origin captured with skinned_vertices; Event may move the
     * actor scalar before its next O_WORK/skin evaluation. */
    float skinned_origin[3];
    RecvxRoomNodeFlags node_flags;
    RecvxRoomNodeFlags mask_nodes;
    RecvxRoomMaskControl *mask_control;
} RecvxRoomEnemyModel;

/* The live MASK sampler can already be on a later substep than the face
 * vertices. Retain only the parameters of the last completed deformation.
 * One MASK per RDX container, independent of exp0/exp1 arena layout. */
typedef struct RecvxRoomDisplayedFace {
    RecvxRoomFaceParameters parameters;
    uint8_t valid;
} RecvxRoomDisplayedFace;

typedef struct RecvxRoomEnemyContainer {
    uint32_t offset, end_offset;
    uint32_t model_count, skin_count, mask_count, zero_count;
    uint32_t mask_offset, mask_size;
    uint32_t object_count;
    RecvxRoomEnemyModel models[RECVX_ROOM_ENEMY_MAX_MODELS];
    RecvxRoomDisplayedFace displayed_face;
} RecvxRoomEnemyContainer;

/* bhSetEneMdl stream: size-prefixed SKIN/MDL/MASK blocks and -1 terminator.
 * This parser links blocks; the separate host SKIN/MASK APIs realize their data. */
int recvx_room_enemy_container(const RecvxRoomResourceView *view, uint32_t offset,
                                uint32_t end_offset, RecvxRoomEnemyContainer *container,
                                char *error, size_t error_size);

typedef struct RecvxRoomEntityView {
    uint32_t flags;
    uint16_t id, type;
    int8_t floor;
    uint8_t model_version, work_number, parameter1;
    float x, y, z;
    int16_t ax, az, ay, speed;
    uint8_t hide[4];
    uint32_t model_data_offset;
    /* bhSetObjMdl's optional SKIN prefix; model_data_offset is the realized
     * inner MDL used by every consumer, while container identity stays raw. */
    uint32_t model_container_offset, skin_data_offset, skin_size;
    const RecvxRoomSkinView *skin;
    const RecvxRoomSkinVertex *skin_vertices; /* Monitor material owner borrow. */
    /* Accepted MDL root offset relative to data_top; independent of node count. */
    uint32_t model_object_offset;
    uint16_t model_object_count;
    uint8_t model_status;
    uint8_t model_header_valid;
    uint32_t model_work_bytes;
    RecvxRoomObjectWork *object_work;
    RecvxRoomObjectPose *pose; /* Mutable host copy; never refreshed from disk per frame. */
    uint32_t model_size;
    /* Room-generation writable CNK material authority; shared original MLD
     * offsets alias one Monitor-owned heap copy. The entity only borrows it;
     * accepted GPU retirement precedes release. Disk/resource bytes are immutable. */
    unsigned char *material_data;
    size_t material_size;
    RecvxRoomNodeFlags node_flags;
} RecvxRoomEntityView;

/* Revalidate an accepted object4+/item MDL root and realized count/status.
 * NULL roots and non-NULL/count0 stay distinct; missing bindings are REQUIRED.
 * The immutable block is a synchronous borrow, not a live work admission. */
int recvx_room_entity_model_view(const RecvxRoomRuntimeView *room, int item,
    uint32_t index, RecvxMldBlockView *model, int *root_present,
    char *error, size_t error_size);

typedef struct RecvxRoomModelLinkView {
    uint32_t eval_flags;
    uint32_t model_data_offset;
    uint32_t child_offset;
    uint32_t sibling_offset;
    uint32_t vertex_stream_offset;
    uint32_t primitive_stream_offset;
    float center_x, center_y, center_z, radius;
    uint8_t relative_data;
    uint16_t object_count;
    uint8_t header_status;
    uint8_t header_valid;
    uint32_t object_work_bytes;
} RecvxRoomModelLinkView;

typedef struct RecvxRoomEventView {
    /* EVT_WORK entries are offsets relative to the event block, not RDT. */
    /* evd_offset is zero when the table has only the two scenario entries. */
    uint32_t scd0_offset, scd1_offset, evd_offset;
} RecvxRoomEventView;

int recvx_room_event_view(const RecvxRoomResourceView *view, RecvxRoomEventView *event,
                          char *error, size_t error_size);

#define RECVX_ROOM_MOTION_SLOTS 512u
/* PS2 MN_WORK is 24 bytes, MDATA2_MOD is 8. These host views deliberately
 * retain byte offsets into immutable MTN data instead of relocating disk pointers.
 * The record size is host-defined and is never used as a serialized stride. */
typedef struct RecvxRoomMotionWork {
    const unsigned char *data;
    size_t size;
    uint32_t flags, object_count, frame_count;
    uint32_t tracks_offset, attributes_offset;
} RecvxRoomMotionWork;

typedef struct RecvxRoomMotionBank {
    uint32_t slot_count, loaded_count, end_offset;
    RecvxRoomMotionWork slots[RECVX_ROOM_MOTION_SLOTS];
} RecvxRoomMotionBank;

typedef struct RecvxRoomMotionSample {
    float position[3];
    int32_t angles[3];
    uint16_t attribute;
    uint8_t has_position, has_angles, has_attribute;
} RecvxRoomMotionSample;

/* bhSetRoomMtn/bhSetEneMtn: size-prefixed MTN chunks, zero slots, -1 end.
 * A zero stream offset creates a genuinely empty 512-slot work bank. */
/* Fresh published source bank; failures retain accepted slots and any current
 * work-field prefix; slot/loaded counts advance only after full block acceptance.
 * Callers needing atomic parsing keep recvx_room_motion_bank below. */
int recvx_room_motion_bank_realize(const RecvxRoomResourceView *view, uint32_t offset,
    uint32_t end_offset, RecvxRoomMotionBank *bank, char *error, size_t error_size);

int recvx_room_motion_bank(const RecvxRoomResourceView *view, uint32_t offset,
                            uint32_t end_offset, RecvxRoomMotionBank *bank,
                            char *error, size_t error_size);
/* Source motion.c mode 0, without mirroring or transition blending. Uses
 * fixed 16.16 frames, source flag 0x20 interpolation and signed angle wrapping.
 * Does not advance a task clock, alter object flags or write a model pose. */
int recvx_room_motion_sample(const RecvxRoomMotionWork *motion, uint32_t object,
                              uint32_t frame, RecvxRoomMotionSample *sample,
                              char *error, size_t error_size);
/* Apply mode-0 motion channels to mutable host poses, skipping O_WORK bit 4
 * and retaining angles under bit 2. No task clock, mirror or transition blend. */
int recvx_room_apply_motion(const RecvxRoomMotionWork *motion, uint32_t frame,
                             RecvxRoomObjectPose *pose, uint32_t count,
                             const RecvxRoomObjectWork *work,
                             char *error, size_t error_size);

typedef struct RecvxRoomMotionView {
    uint32_t table_offset;
    uint32_t entry_count;
    uint32_t enemy_offsets[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    uint32_t room_offset;
    uint32_t msp_offset;
    uint32_t lsp_offset;
    /* Production retains validated operands separately until the original
     * FinishRoom branches publish mspp/lspp. Independent imports stay ready. */
    uint32_t source_msp_offset, source_lsp_offset;
    uint8_t streams_pending;
    uint32_t valid_entries;
    uint32_t zero_entries;
    RecvxRoomMotionBank *room_bank;
    RecvxRoomMotionBank *enemy_banks[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    /* Final bhFinishRoom sys->emtp cache. A later explicit stream with the
     * same ID replaces this entry without rebinding earlier actors. */
    RecvxRoomMotionBank *enemy_id_cache[128];
} RecvxRoomMotionView;

struct RecvxRoomLightView {
    uint32_t flags, type;
    int32_t aspect_speed, link_flags, link_number, link_object, source;
    float px, py, pz;
    float lx, ly, lz;
    float vx, vy, vz;
    float spot, diffuse, ambient;
    float r, g, b, near_range, far_range;
    int32_t inner_angle, outer_angle, ax, ay, az;
    uint32_t mode;
    int32_t ct0, ct1, ct2, ct3;
    uint8_t initialized;
    uint8_t weapon_flash; /* Runtime provenance for enhanced character shadows. */
    /* Host projection of LGT_WORK's retained wpx/wvx/wr/wnr families.
     * Runtime-only fields; never overlay or serialize the 0xe0 disk record. */
    float work_position[3], work_direction[3], work_color[3];
    float work_near_range, work_far_range;
    int32_t work_angles[3]; /* LGT_WORK wax/way/waz, retained for types8/9. */
    /* bhSetLightTab retains these authored work scalars on the same owner. */
    float work_spot, work_diffuse, work_ambient;
    int32_t work_inner_angle, work_outer_angle;
};

/* Source ordinary-light reset at FinishRoom; event lights remain authored. */
int recvx_room_initialize_lights(RecvxRoomRuntimeView *room);

/* Pinned bhSetLightTab scalar ranges and lgttab[1], player/node9 only.
 * Preserves fields the source does not write, then enables the light as
 * bhControlPlayer does. Legacy pointer resets remain an explicit gap.
 * Source writes are retained if the borrowed math service refuses. */
int recvx_room_lighter_light_install(RecvxRoomLightView *light);

int recvx_room_light_link_player(RecvxRoomLightView *light, uint32_t player_flags,
    uint32_t special_flags, const float matrix[16]);
/* Reviewed bhControlLight color families; types0..6,8..13,100 and101 execute
 * generated original branches. The SYS variant also consumes original case7.
 * Host math is not PS2 hardware parity proof. Frozen/disabled owners do not advance. */
int recvx_room_light_thunder_source(RecvxRoomLightView *light,const uint32_t *thunder);
int recvx_room_light_flicker_sys(RecvxRoomLightView *light,uint32_t special_flags,
    uint32_t *random_state,const uint32_t *thunder);
int recvx_room_light_flicker(RecvxRoomLightView *light, uint32_t special_flags,
    uint32_t *random_state);
/* Checked scalar projection into native LGT_WORK; no disk/device pointers. */
int recvx_room_light101_source(RecvxRoomLightView *light);
int recvx_room_light_lamp_source(RecvxRoomLightView *light, uint32_t *random_state);

typedef struct RecvxRoomPositionView {
    float x, y, z;
    int32_t angle_y;
} RecvxRoomPositionView;

/* ATR_WORK disk size is 0x24; decoded field by field, never overlaid. Host
 * size is also 36 bytes, but this mutable record is not serialized. */
typedef struct RecvxRoomCollisionRecord {
    uint8_t flags, type, id;
    int8_t floor;
    uint32_t attributes;
    float position[3], extent[3];
    uint8_t parameters[4];
} RecvxRoomCollisionRecord;

typedef struct RecvxRoomCollisionView {
    /* Source order: walls, miscellaneous, floors. Caller owns storage. */
    uint32_t counts[3];
    RecvxRoomCollisionRecord *records[3];
} RecvxRoomCollisionView;

/* Import room ATR records and apply bhResetAtariAttr. Dynamic collision
 * tables are separate and must be reset too once their producers exist.
 * Failure leaves both output and caller storage unchanged. */
int recvx_room_bind_collision(const RecvxRoomResourceView *room,
                               RecvxRoomCollisionRecord *storage, size_t capacity,
                               RecvxRoomCollisionView *out, char *error, size_t error_size);
/* Resolve original ATR pointer arithmetic to existing mutable room work.
 * An index beyond one logical group may exactly address another authored
 * group. No counts/storage change; the returned borrow is call-scoped. */
int recvx_room_collision_resolve(RecvxRoomRuntimeView *room, unsigned group,
    unsigned index, RecvxRoomCollisionRecord **record);
int recvx_room_item_set_collision_flag(RecvxRoomRuntimeView *room, unsigned index,
    int enabled, const unsigned char *instruction);

typedef struct RecvxRoomRouteView {
    /* Enemy route records (rutchk.c bhCheckRouteID/bhCheckRoute). Unlike the
     * collision binder no attribute/extent rewrite applies: routes are pure
     * scan targets. Caller owns record storage; transitions borrow room data. */
    uint32_t count;
    RecvxRoomCollisionRecord *records;
    const unsigned char *transitions;
    uint32_t transition_bytes;
} RecvxRoomRouteView;

/* Import room route records and borrow the count*count transition table.
 * Failure leaves both output and caller storage unchanged. */
int recvx_room_bind_routes(const RecvxRoomResourceView *room,
                           RecvxRoomCollisionRecord *storage, size_t capacity,
                           RecvxRoomRouteView *out, char *error, size_t error_size);

typedef struct RecvxRoomPlayerPlacement {
    float position[3], global_position[3];
    /* EXP_WORK spx/spy/spz and plx/ply/plz retain unsnapped POS values. */
    float start_position[3], exp_player_position[3];
    float body_position[3], previous_body_position[3];
    int32_t angle_y;
    int8_t floor, previous_floor;
    uint8_t valid;
} RecvxRoomPlayerPlacement;

typedef struct RecvxRoomStateView {
    uint32_t flags;
    uint32_t background_color;
    uint32_t fog_color;
    float fog_near, fog_far;
    float width, height, depth;
    float grand[32];
    float fog[128];
    /* ROM_WORK::amb_* host copy. The source has four independently mutable
     * RGB slots; keep them separate from serialized room bytes. */
    float ambient[4][3];
    uint8_t ambient_room, ambient_character, ambient_object, ambient_item;
    uint32_t position_count;
    RecvxRoomPositionView positions[RECVX_ROOM_RUNTIME_MAX_POSITIONS];
} RecvxRoomStateView;

/* bhFinishRoom POS path, including bhSetFloorNum and ground-height snap.
 * Saved-position restoration and room-change player control are separate. */
int recvx_room_place_player(const RecvxRoomStateView *room, uint32_t position,
                             RecvxRoomPlayerPlacement *player, char *error, size_t error_size);

/* Derived receipt of the complete camera producer, never a second CAM_WORK.
 * Ordinary 640x480 baseline, before live aspect/auxiliary presentation changes.
 * XYZ services preserve source order; current_matrix homogeneous W is native.
 * VU clip/register submission is replaced by view_projection/depth. */
typedef struct RecvxRoomCameraDerived {
    float direction[3], eye[3];
    float current_matrix[16], screen_matrix[16];
    float cone_normal[4][3], cone_position[4][3];
} RecvxRoomCameraDerived;

typedef struct RecvxRoomCameraView {
    uint8_t valid;
    uint8_t light_clip_margin;
    uint16_t flags;
    uint32_t cut_index;
    /* Authored CUT area attribute word selected for the current player pose. */
    uint32_t area_attributes;
    /* Authored CUT/CAM_WRK controls, independent of the evaluated pose. */
    int8_t movement_speed, angular_speed;
    int8_t filter_number, filter_rate; /* CAM_WRK fil_no/fil_rt; rendering parity open. */
    float angle_motion_speed;
    float region_x, region_z, region_width, region_depth;
    float px, py, pz;
    float lens, width, height, depth;
    float y0, y1, y2, y3;
    int32_t ax, ay, az;
    int32_t lax, lay;
    uint32_t perspective_raw;
    int32_t perspective;
    uint32_t hidden_objects[16]; /* bhCkFlg: MSB-first within each word. */
    uint32_t hidden_object_words; /* Explicit mirror window; zero is legacy16. */
    uint32_t hidden_lights[8];
    uint32_t fog_color;
    float fog_near, fog_far;
    /* CAM_WRK authored fog source and anchor. Runtime fog_near/fog_far may
     * change when authored flags 0x40/0x80 are active. */
    float authored_fog_near, authored_fog_far;
    float authored_fog_point[3];
    /* Row-vector D3D clip matrix; host math, not a PS2 serialized matrix. */
    float view_projection[16];
    float view_matrix[16], screen_distance;
    RecvxRoomCameraDerived source_view;
    /* Positive host projection distances. Zero pair retains the initial
     * njUserInit 2/20000 contract for existing static-camera producers. */
    float clip_near, clip_far;
    /* PS2 _Make_ClipVolume derived state. The authored volume is either the
     * positive source volume or the normalized 320x240 volume for a negative
     * display-crop pair; display crop remains independently observable. */
    float clip_volume_x, clip_volume_y;
    float clip_display_width, clip_display_height;
    uint8_t clip_volume_valid, clip_ice;
    uint16_t clip_volume_reserved;
} RecvxRoomCameraView;

/* bhControlActiveCamera's non-transition pose step. Target selection and
 * CUT attributes belong to the caller. Pose and draw matrices publish together. */
int recvx_room_camera_active_pose(const RecvxRoomCameraView *current,
                                 const RecvxRoomCameraView *target,
                                 RecvxRoomCameraView *output);
int recvx_room_camera_project_pose(const RecvxRoomCameraView *input,
                                  RecvxRoomCameraView *output);
/* Explicit source offset, applied once without changing the live camera.
 * Failure preserves output; derived pose includes offset, source_view retains
 * the matching producer outputs at the ordinary baseline screen/aspect. */
int recvx_room_camera_project_offset(const RecvxRoomCameraView *input,
                                    const float offset[3], RecvxRoomCameraView *output);
/* Same complete producer on an explicit source screen/aspect. The live camera
 * boundary supplies NaView; parsers/queries keep their isolated640 baseline.
 * Failure preserves output; screen center/offset and resource owners stay with
 * njSetScreen and the caller. Ps2CalcScreenCone retains fixed320x240 corners. */
int recvx_room_camera_project_screen(const RecvxRoomCameraView *input,
    const float offset[3], float width, float height, const float aspect[2],
    RecvxRoomCameraView *output);
/* Ordinary bhControlActiveCamera target branch, before CUT attributes/pose.
 * workspace is EXP_WORK[24..26]; Y comes from room ground, not workspace Y. */
int recvx_room_camera_target_step(const float current[3], const float workspace[3],
                                  float ground, float output[3]);

int recvx_room_camera_reclip(const RecvxRoomCameraView *input, float near_z,
                             float far_z, RecvxRoomCameraView *output);
/* Apply PS2 _Make_ClipVolume atomically to a camera owner. Positive same-sign
 * pairs keep their authored volume and use the full display crop; negative
 * same-sign pairs normalize the volume to 320x240 and retain half-scale
 * display crop. Zero, mixed-sign and non-finite pairs are malformed. The
 * ice path remains REQUIRED until a renderer consumer is attached. */
int recvx_room_camera_apply_clip(const RecvxRoomCameraView *input,
                                 float volume_x, float volume_y, int ice,
                                 RecvxRoomCameraView *output,
                                 char *error, size_t error_size);

/* PS2 njCalcFogPower-compatible scalar. The result is the source 0..255
 * visibility power used by fFog; callers blend the fog colour with this rate. */
typedef struct RecvxRoomFogState {
    float table[128], density, near_z, far_z;
    uint32_t color;
    uint8_t valid;
} RecvxRoomFogState;
/* Presentation only. Disabled CUTs have no distance or colour sample. */
int recvx_room_mean_cut_fog(const RecvxRoomResourceView *room, RecvxRoomFogState *fog,
                            uint32_t *enabled, char *error, size_t error_size);
/* Bounded njGenerateFogTable3/njCalcFogPower adapters. Generation and sampling
 * are separate so EOR publication, rather than mutable camera data, owns fog. */
int recvx_room_fog_generate(float near_z, float far_z, uint32_t color,
                            RecvxRoomFogState *output, char *error, size_t error_size);
int recvx_room_fog_sample(const RecvxRoomFogState *fog, float view_z, int enabled,
                          float *power, char *error, size_t error_size);
int recvx_room_fog_power(float fog_near, float fog_far, float view_z, int enabled,
                         float *power, char *error, size_t error_size);

/* Apply the source bhSetEventCamera keyframe to a host camera projection.
 * The input/output are host views; no event-camera disk record is overlaid. */
int recvx_room_apply_event_camera(const RecvxRoomCameraView *base,
                                  const RecvxRoomEventCameraSelection *selection,
                                  RecvxRoomCameraView *camera,
                                  char *error, size_t error_size);

/* bhSetEventHideObjLgt's light half. hidlgt is MSB-first and controls
 * LGT_WORK.flags bit 1 (0x2). The base flags are host-owned static state. */
int recvx_room_apply_event_light_visibility(const RecvxRoomEventCameraSelection *selection,
                                            const uint32_t *base_flags,
                                            RecvxRoomLightView *lights, uint32_t count,
                                            char *error, size_t error_size);

/* Event-camera lifetime, including source pause and mode-2 hold. Position,
 * angle, perspective and fog use the source four-point Overhauser segment;
 * static POS locks, runtime-owned dynamic locks and source next-camera chains
 * are resolved without mutating disk records. On failure neither output nor
 * controller state is modified. */
int recvx_room_event_camera_step(const RecvxRoomResourceView *view,
                                 const RecvxRoomEventCameraSelection *selection,
                                 const RecvxRoomCameraView *base,
                                 RecvxRoomEventCameraController *controller,
                                 RecvxRoomCameraView *camera,
                                 int paused,
                                 char *error, size_t error_size);

/* Source bhSetRoomMdl texture ownership: main, enemy model owners, then
 * independent object-ID and item-ID owners. Output is unchanged on failure. */
int recvx_room_entity_texture_stream(const RecvxRoomRuntimeView *runtime,
    int item, unsigned index, uint32_t *stream, char *error, size_t error_size);

/* Resolve bhSetEneMdl's texture owner for one enemy model variant. Texture-
 * less variants inherit the preceding texture-bearing variant, while the
 * owner key remains the authored enemy id/model version/texture ordinal.
 * texture_model borrows the first registered owner's model-local texlist;
 * resolving a duplicate never substitutes its independent texlist. */
/* Descriptor binding accepts the source's legal NULL TEXLIST as UINT32_MAX.
 * Drawable requests use the required-owner stream API below. */
int recvx_room_enemy_texture_owner(const RecvxRoomRuntimeView *runtime,
    unsigned enemy_index, unsigned model_variant, uint32_t *stream,
    RecvxMldBlockView *texture_model, char *error, size_t error_size);
int recvx_room_enemy_texture_stream(const RecvxRoomRuntimeView *runtime,
    unsigned enemy_index, unsigned model_variant, uint32_t *stream,
    RecvxMldBlockView *texture_model, char *error, size_t error_size);

/* Runtime-aware variant. Dynamic player/enemy/object/item locks use only
 * host-owned entity/work state. The legacy entry point intentionally keeps
 * those locks REQUIRED when no runtime context is supplied. */
int recvx_room_event_camera_step_runtime(const RecvxRoomResourceView *view,
                                         const RecvxRoomEventCameraSelection *selection,
                                         const RecvxRoomCameraView *base,
                                         const RecvxRoomRuntimeView *runtime,
                                         RecvxRoomEventCameraController *controller,
                                         RecvxRoomCameraView *camera,
                                         int paused,
                                         char *error, size_t error_size);

/* Immediate bhSetEventCamera pose/lock resolution, with no controller tick.
 * Selection retains original disk lock metadata; output commits on success. */
int recvx_room_event_camera_prepare(const RecvxRoomRuntimeView *runtime,
                                    const RecvxRoomEventCameraSelection *selection,
                                    const RecvxRoomCameraView *base,
                                    RecvxRoomCameraView *output,
                                    char *error, size_t error_size);

typedef struct RecvxRoomDrawObject {
    uint32_t object_index;
    float world[16];
} RecvxRoomDrawObject;

typedef struct RecvxRoomDrawList {
    uint32_t count, visited_count, hidden_count;
    RecvxRoomDrawObject objects[RECVX_ROOM_RUNTIME_MAX_MODELS];
} RecvxRoomDrawList;

/* Static main-MLD traversal using njCnkEasyDrawObject transform/skip flags.
 * Does not evaluate room animation or render-result-dependent child culling. */
int recvx_room_build_draw_list(const RecvxRoomResourceView *view,
                               const RecvxRoomCameraView *camera,
                               RecvxRoomDrawList *list, char *error, size_t error_size);

/* Static bhSetCut/bhInitActiveCamera snapshot at an explicit room position.
 * Supports rectangular CUT regions and the shared nearest-edge subset of
 * authored camera attributes; triangular areas and full task scheduling remain
 * separate runtime owners. Does not execute the game camera task. */
/* bhCheckCutArea rectangular selector: -1 is a valid outside-area result.
 * Does not evaluate CAM_WRK or overwrite output on malformed/required input. */
/* Stack-local immutable resource view borrowing this room's mutable CUT flags. */
RecvxRoomResourceView recvx_room_camera_resource(const RecvxRoomRuntimeView *room);
int recvx_room_camera_cut_at(const RecvxRoomResourceView *view, float x, float z,
    int floor, int32_t *cut, char *error, size_t error_size);
int recvx_room_camera_at(const RecvxRoomResourceView *view, float x, float y, float z,
                         int floor, RecvxRoomCameraView *camera,
                         char *error, size_t error_size);
/* bhCheckCut(1): retain initialized cam.ncut when the area scan returns -1. */
int recvx_room_camera_initial_at(const RecvxRoomResourceView *view, float x, float y, float z,
    int floor, int32_t retained_cut, RecvxRoomCameraView *camera, char *error, size_t error_size);

typedef struct RecvxRoomTextureRegistration {
    RecvxRoomTextureInfo info;
} RecvxRoomTextureRegistration;

/* Mutable BH_PWORK/O_WRK subset, separate from immutable ETTY records.
 * This is host state, not either PS2 structure's serialized layout. */
typedef struct RecvxRoomEntityState {
    uint32_t flags, status_flags, model_flags;
    uint32_t linked_enemy_slot, link_node;
    uint8_t link_valid;
    /* Source O_WRK::lkwkp owner kind/index.  Zero preserves the established
     * enemy-parent interpretation for older fixtures and 0x32/0x53 links. */
    uint8_t link_parent_kind;
    uint16_t link_parent_reserved;
    uint32_t link_parent_index;
    /* Captured at the actual enemy lkwkp write; never refreshed by readers. */
    RecvxRoomActorSourceIdentity link_enemy_identity;
    uint32_t aspect_speed;
    /* bhControlObjItm's O_WRK ct0/ct1/ct2 and ayp. Room-lifetime scalar
     * owner; distinct from animation playback counters, never serialized. */
    int32_t item_light_counters[3], item_light_angle;
    uint32_t item_highlight_flags;
    float link_offset[3], position[3];
    int32_t angles[3];
    float matrix[16];
    RecvxRoomNodeFlags *active_nodes;
    /* Host material overrides for bhControlAlphaFadeObject; never serialized.
     * Source pv[0/1] carries the range, target and remaining count. */
    uint16_t alpha_first, alpha_count;
    float alpha_target, alpha_frames;
} RecvxRoomEntityState;

enum {
    RECVX_ROOM_LINK_ENEMY = 0,
    RECVX_ROOM_LINK_OBJECT = 1,
    RECVX_ROOM_LINK_ITEM = 2,
    RECVX_ROOM_LINK_PLAYER = 3
};

/* Resolve source O_WRK::lkwkp identity without aliasing object/item indices
 * into the enemy pool. Returned pointers are borrowed from room state. */
/* Room-table NONE effect parents; object/item O_WORK remains authoritative. */
int recvx_room_effect_parent(const RecvxRoomRuntimeView *room,
    const RecvxEffectInstance *instance,unsigned matrix_read,uint32_t *flags,float matrix[16]);
int recvx_room_linked_parent_scalar(const RecvxRoomRuntimeView *room,
    const RecvxRoomEntityState *state,unsigned status,uint32_t *value);
int recvx_room_linked_parent_work(RecvxRoomRuntimeView *room,
    const RecvxRoomEntityState *state, RecvxRoomObjectWork **work,
    uint32_t *count, const RecvxRoomEntityState **parent_state,
    char *error, size_t error_size);

int recvx_room_set_object_alpha(RecvxRoomRuntimeView *room, unsigned kind,
    unsigned index, unsigned first, unsigned count, unsigned alpha, unsigned frames);
/* One reached object (item=0) or item (item=1) alpha service. Applies the
 * existing active/fade, linked-parent and sleep gates, then commits this work
 * atomically. Caller owns sp/callback scheduling; no other work is visited. */
int recvx_room_tick_entity_alpha(RecvxRoomRuntimeView *room, uint32_t index, int item,
    int sleep_count, char *error, size_t error_size);
/* Production service retains each reached source material-byte write before
 * a later malformed/required read. The legacy public entry above remains
 * byte-identical and atomic for independent pose-only callers; production
 * Monitor uses only this material-byte entry, with no pose alpha override. */
int recvx_room_tick_entity_alpha_ordered(RecvxRoomRuntimeView *room, uint32_t index, int item,
    int sleep_count, char *error, size_t error_size);
/* Entered source alpha operands retain pv[0]'s signed words and pv[1]'s
 * floats. This call applies no active/sleep/parent gate and never narrows the
 * range through RecvxRoomEntityState's independent public alpha fields.
 * Caller publishes flags/remaining back to its actual source work on failure. */
typedef struct RecvxRoomEnteredAlphaOperands {
    uint32_t flags;
    int32_t first, count;
    float target, remaining;
} RecvxRoomEnteredAlphaOperands;
/* Borrowed exact mutable plist span; original npSetOffsetUV with ordered writes. */
int recvx_room_offset_plist_uv(unsigned char *data,size_t size,int16_t u,int16_t v,
    char *error,size_t error_size);
/* Original npSetOffsetUV root model service; reached writes keep their prefix. */
int recvx_room_offset_object_uv2_entered(RecvxRoomRuntimeView *room,unsigned index,
    int16_t u,int16_t v,char *error,size_t error_size);
int recvx_room_offset_object_uv_entered(RecvxRoomRuntimeView *room,unsigned index,
    int16_t u,int16_t v,char *error,size_t error_size);
int recvx_room_control_alpha_entered(RecvxRoomRuntimeView *room, uint32_t index,
    int item, RecvxRoomEnteredAlphaOperands *operands, char *error, size_t error_size);

/* Reached non-room model borrow. Original model bytes remain immutable;
 * mutable_data and node_flags belong to the caller's installed resource.
 * No active/sleep/range preflight; material reads occur at the source point. */
int recvx_room_change_object_alpha_entered(RecvxRoomRuntimeView *room,unsigned index,
    int count,unsigned char alpha,char *error,size_t error_size);
int recvx_room_control_model_alpha_entered(const RecvxMldBlockView *model,
    unsigned char *mutable_data, const RecvxRoomNodeFlags *node_flags,
    RecvxRoomEnteredAlphaOperands *operands, char *error, size_t error_size);

int recvx_room_tick_object_alpha_ordered(RecvxRoomRuntimeView *room, uint32_t game_flags,
    int sleep_count, char *error, size_t error_size);
/* Production object-only subpasses; items use one ordered source loop. */
int recvx_room_tick_objects_alpha_ordered(RecvxRoomRuntimeView *room, uint32_t game_flags,
    int sleep_count, char *error, size_t error_size);
/* Production ordinary object tails run alpha then model before the next index.
 * Controller/link-position/enqueue/wall order remains a separate caller scope.
 * Equipment0..3 retain their existing alpha and dedicated model owners. */
int recvx_room_tick_objects_tail_ordered(RecvxRoomRuntimeView *room, uint32_t callback_flags,
    int sleep_count, char *error, size_t error_size);
/* Called once at actual Game object-loop entry; frozen calls do not reset. */
int recvx_room_object_list_begin(RecvxRoomRuntimeView *room,uint64_t generation);
/* Reached controller suffix: model-hidden/root gates -> pt/id/type grouping. */
int recvx_room_object_list_enqueue(RecvxRoomRuntimeView *room,unsigned index,
    uint32_t part_flags,char *error,size_t error_size);
/* Reached session equipment0..2 suffix, sharing the room's stored32/FIFO.
 * Model is borrowed only after mdflg1, never copied into reserved room slots. */
int recvx_room_equipment_list_enqueue(RecvxRoomRuntimeView *room,unsigned index,
    uint32_t model_flags,const RecvxMldBlockView *model,unsigned id,
    uint32_t part_flags,char *error,size_t error_size);
/* Read-only stored FIFO; count never fills or reevaluates eligibility. */
int recvx_room_object_list_count(const RecvxRoomRuntimeView *room,unsigned group,unsigned *count);
int recvx_room_object_list_index(const RecvxRoomRuntimeView *room,unsigned group,
    unsigned ordinal,unsigned *index);
/* Scalar parent-status -> sleep/active gate before a reached controller.
 * No model/joint borrow, backup, tick or list production. */
int recvx_room_object_entry_gate(RecvxRoomRuntimeView *room,unsigned index,
    int sleep_count,int *entered,char *error,size_t error_size);
/* Standalone one-object compatibility service includes entry admission. */
int recvx_room_tick_object_tail_index(RecvxRoomRuntimeView *room,uint32_t callback_flags,
    int sleep_count,unsigned index,char *error,size_t error_size);
/* Actual controller/enqueue/wall suffix: caller already passed entry once.
 * Do not reread parent status, active or sleep after controller/WAITING. */
int recvx_room_tick_object_tail_entered(RecvxRoomRuntimeView *room,unsigned index,
    char *error,size_t error_size);
int recvx_room_tick_objects_models(RecvxRoomRuntimeView *room, uint32_t callback_flags,
    int sleep_count, char *error, size_t error_size);
int recvx_room_tick_object_alpha(RecvxRoomRuntimeView *room, uint32_t game_flags,
    int sleep_count, char *error, size_t error_size);

int recvx_room_actor_enabled(const RecvxRoomEntityState *state);
/* bhDrawEnemy's render-pass gate, separate from actor update eligibility. */
int recvx_room_actor_render_enabled(const RecvxRoomEntityState *state, uint32_t system_flags);

/* BH_PWORK control subset (original complete structure: 0x580 bytes).
 * Host-owned (x64: 432 bytes), never serialized. Indexed by pool slot, not ETTY record/work_no.
 * Entity transforms/flags remain in enemy_state; flg2 is independent here. */
typedef struct RecvxRoomActorState {
    uint16_t id, type;
    uint8_t model_version, mode[4];
    int8_t floor, previous_floor, clip_nodes[8];
    uint32_t flags2, model_number, pool_slot;
    float previous_position[3], scale[3], previous_scale[3];
    int32_t previous_angles[3], counters[4];
    uint32_t motion_number, motion_mode, motion_attributes, frame_mode;
    int32_t frame, motion_add, interpolation_rate; /* hokan_rate: PS2 signed int at +0x374 */
    uint32_t interpolation_count;
    const RecvxRoomMotionBank *motion_bank, *previous_motion_bank;
    const unsigned char *motion_type;
    RecvxRoomFaceHierarchy *mask_context; /* Actor exp0/exp1 identity, independent of active model. */
    int32_t damage[64], combo_timeout;
    uint32_t combo_flags;
    /* One-way signed 32-bit BH_PWORK.draw_tp projection; source owns writes. */
    int32_t draw_type;
} RecvxRoomActorState;

/* Complete source bank callers allocate/clear/publish on the actual owner.
 * The allocator advances the caller's room arena; bytes remain immutable.
 * Refusal retains earlier owner/current-slot writes, never rolls them back. */
typedef RecvxRoomMotionBank *(*RecvxRoomMotionBankAllocator)(void *context);
int recvx_room_motion_bank_publish(const RecvxRoomResourceView *view, uint32_t offset,
    uint32_t end_offset, RecvxRoomRuntimeView *runtime, RecvxRoomActorState *actor,
    unsigned id, RecvxRoomMotionBankAllocator allocate, void *context,
    char *error, size_t error_size);
/* bhSetMotion mode0, including FastHokan standard-angle transition blend.
 * Slow/Normal Hokan and alternate angle-order nodes remain REQUIRED.
 * Separates service status from the
 * source -1/0/1 loop result. Empty allocated slots are source no-ops.
 * On failure actor, pose and loop_result remain unchanged. No model/link or
 * skin evaluation, and no event instruction is consumed by this operation. */
int recvx_room_set_motion(RecvxRoomActorState *actor, int32_t add, uint32_t mode,
                          RecvxRoomObjectPose *pose, uint32_t count,
                          const RecvxRoomObjectWork *work, int *loop_result,
                          char *error, size_t error_size);
/* bhCalcModel base transform only. Linked work must be the active parent's
 * evaluated hierarchy (including MASK insertions when active). No disk cast.
 * On failure, state is unchanged; bhCalcTree consumes the resulting matrix. */
int recvx_room_entity_matrix(RecvxRoomEntityState *state,
                              const RecvxRoomObjectWork *linked_work, uint32_t linked_count,
                              char *error, size_t error_size);

/* Complete bhCalcModel root then ordered tree for reached model-backed work.
 * Writes authoritative root/O_WORK directly; a failure retains completed writes.
 * Own model binding is required at the tree boundary after root operations.
 * Pose and linked-parent work are synchronous borrows; no lifetime retention. */
int recvx_room_calc_model_ordered(RecvxRoomEntityState *state,
    const RecvxRoomObjectPose *pose, uint32_t count, RecvxRoomObjectWork *work,
    const RecvxRoomObjectWork *parent_work, uint32_t parent_count,
    char *error, size_t error_size);
/* Reached production model entry: the same source root precedes live accepted
 * MDL admission at tree consumption, including a proven zero-node tree. */
int recvx_room_calc_entity_model_ordered(RecvxRoomRuntimeView *room,
    uint32_t index, int item, const RecvxRoomObjectWork *parent_work,
    uint32_t parent_count, char *error, size_t error_size);

typedef struct RecvxRoomDrawVisibility {
    uint64_t generation, view_serial;
    unsigned enemy_count, object_count, item_count;
    uint64_t enemy_epoch[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    uint8_t enemies[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    uint8_t objects[RECVX_ROOM_RUNTIME_MAX_OBJECTS];
    uint8_t items[RECVX_ROOM_RUNTIME_MAX_ITEMS];
    uint8_t player;
} RecvxRoomDrawVisibility;

typedef struct RecvxRoomObjectDrawContext {
    uint32_t part_flags, game_flags, camera_flags, cut;
    int32_t sleep_count;
    int shoulder_main_view;
    const RecvxRoomDrawVisibility *visibility;
} RecvxRoomObjectDrawContext;

static inline uint8_t recvx_room_visibility_bits(uint32_t status, uint32_t model)
{
    return (uint8_t)((status & 8u) | ((status & 0x01000000u) ? 2u : 0u) | (model & 1u));
}

static inline uint32_t recvx_room_draw_status(uint32_t status, uint8_t bits)
{
    return (status & ~0x01000008u) | (bits & 8u) | ((bits & 2u) ? 0x01000000u : 0u);
}

static inline void recvx_room_draw_visibility_apply(RecvxRoomEntityState *state, uint8_t bits)
{
    state->status_flags = recvx_room_draw_status(state->status_flags, bits);
    state->model_flags = (state->model_flags & ~1u) | (bits & 1u);
}

uint32_t recvx_room_draw_parent_status(const RecvxRoomDrawVisibility *visibility,
    unsigned kind, unsigned index, uint64_t epoch, uint32_t status);

/* bhDrawObjItm/bhDrawObject: hide[] is an allow-list for fixed CUTs.
 * Only the main shoulder view replaces that viewpoint. Object state,
 * parent visibility and the source camera itself remain authoritative. */
static inline int recvx_room_object_cut_visible(const RecvxRoomObjectDrawContext *context,
    uint32_t flags, const uint8_t hide[4])
{
    if (context->shoulder_main_view || !(flags & 0x40000000u) ||
        (context->game_flags & 0x40u) || (context->camera_flags & 0x46u)) return 1;
    return context->cut == hide[0] || context->cut == hide[1] ||
           context->cut == hide[2] || context->cut == hide[3];
}
typedef struct RecvxRoomLinkedObjectDraw {
    RecvxRoomEntityState state;
    uint32_t visible;
} RecvxRoomLinkedObjectDraw;
/* Read-only bhControlObjItm/bhDrawObject gates for linked half-light objects.
 * Resolves the active parent hierarchy, including MASK. Unsupported material
 * controls remain REQUIRED. Failed preparation preserves output and room. */
int recvx_room_prepare_linked_object_draw(const RecvxRoomRuntimeView *room,
    uint32_t index, const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output, char *error, size_t error_size);
/* Ordinary bhDrawObjItm item gates; item stflg is independent of its parent.
 * Borrowed matrix preparation never advances motion or changes source flags. */
int recvx_room_prepare_item_draw(const RecvxRoomRuntimeView *room,
    uint32_t index, const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output, char *error, size_t error_size);
int recvx_room_prepare_object_draw(const RecvxRoomRuntimeView *room,
    uint32_t index, const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output, char *error, size_t error_size);

/* Production presentation gates only. The returned matrix is the existing
 * authoritative room root; no model evaluation or initialization runs here.
 * Independent preparation APIs above retain their call-scoped calculation. */
int recvx_room_object_draw_gate(const RecvxRoomRuntimeView *room,
    uint32_t index, int item, const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output, char *error, size_t error_size);

/* Stored normal/half FIFO consumer uses source draw gates, not enqueue gates. */
int recvx_room_stored_object_draw_gate(const RecvxRoomRuntimeView *room,
    unsigned index,unsigned group,const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output,char *error,size_t error_size);

/* Reached bhDrawSpObject room light, selected by live signed O_WRK.aspd.
 * Ordinary room table only; never substitutes event lights or slot0. */
int recvx_room_object_special_light(const RecvxRoomRuntimeView *room,unsigned index,
    RecvxRoomLightView *light);

/* bhDrawSpObject reached from stored group2; no ordinary parent/sleep gate.
 * Special light setup and later ordinal0 water drawing remain separate. */
int recvx_room_stored_special_draw_gate(const RecvxRoomRuntimeView *room,
    unsigned index,const RecvxRoomObjectDrawContext *context,
    RecvxRoomLinkedObjectDraw *output,char *error,size_t error_size);

typedef struct RecvxRoomEffectRecord {
    RecvxEffectSpawn spawn;
    int32_t link_kind, link_index, link_node, parameter;
    float link_offset[3];
    int32_t slot;
    /* Source room.c texture registration identity. UINT32_MAX means that the
     * effect has no room-owned PLI stream or has not been resolved yet. */
    uint32_t texture_stream;
} RecvxRoomEffectRecord;

struct RecvxRoomRuntimeView {
    const RecvxRoomResourceView *resource;
    uint32_t root_offset, data_offset, event_offset, texture_offset;
    uint32_t model_count, enemy_count, object_count, item_count;
    uint32_t light_count, event_light_count;
    uint32_t event_pointer_valid;
    RecvxRoomEventCameraSelection event_camera;
    RecvxRoomEventView event;
    RecvxRoomMotionView motion;
    RecvxRoomStateView state;
    RecvxRoomFogState published_fog;
    RecvxRoomCollisionView collision;
    RecvxRoomPlayerPlacement player_placement;
    RecvxRoomEffectRecord effects[256]; /* EF_WRK disk size 0x44. */
    uint32_t effect_count;
    uint8_t effects_bound;
    uint8_t effects_attempted; /* Published prefix requires retirement before replay. */
    uint8_t cut_enabled_override[256]; /* bhCamInfoSet, byte-indexed CUT records. */
    uint8_t event_camera_item_flag_overrides[3]; /* 0 authored, 1 clear, 2 set. */
    uint8_t event_camera_unused_prm2_low; /* Room-local ETC write to an inactive physical key. */
    RecvxRoomCameraView camera;
    /* Host-owned source snapshot used by bhCamSet mode 1 to release an
     * event camera. It is never an alias of the mutable camera above. */
    RecvxRoomCameraView static_camera;
    uint8_t event_camera_active;
    RecvxRoomEventCameraController event_camera_controller;
    RecvxRoomLightView lights[RECVX_ROOM_RUNTIME_MAX_LIGHTS];
    RecvxRoomLightView event_lights[RECVX_ROOM_RUNTIME_MAX_LIGHTS];
    RecvxRoomModelLinkView models[RECVX_ROOM_RUNTIME_MAX_MODELS];
    RecvxRoomEntityView enemies[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    RecvxRoomEnemyContainer enemy_models[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    RecvxRoomEntityView objects[RECVX_ROOM_RUNTIME_MAX_OBJECTS];
    RecvxRoomEntityView items[RECVX_ROOM_RUNTIME_MAX_ITEMS];
    RecvxRoomEntityState enemy_state[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    RecvxRoomActorState actor_state[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    /* Source BH_PWORK::exp1 owner for linked zombie body records.  This is
     * an explicit host sidecar, never a second actor scheduler or disk ABI. */
    RecvxRoomActorState exp1_state[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    uint8_t exp1_valid[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    RecvxRoomEntityState player_state;
    /* Derived borrow of the accepted player model; Monitor revokes before replacement. */
    RecvxRoomObjectWork *player_model_work;
    uint32_t player_model_work_count;
    /* Session equipment parents are borrowed at each source read. A retained
     * binding with revoked callbacks must fail, never use room slots0..2. */
    uint8_t equipment_parent_bound;
    uint64_t equipment_parent_generation;
    int (*equipment_parent_scalar)(const RecvxRoomRuntimeView *room,
        uint64_t generation,unsigned index,unsigned status,uint32_t *value);
    int (*equipment_parent_work)(const RecvxRoomRuntimeView *room,
        uint64_t generation,unsigned index,RecvxRoomObjectWork **work,uint32_t *count);
    /* Borrowed SYS effect pool used by source lkflg==5 camera locks.  The
     * pool remains authoritative in Monitor and is revoked at room retirement. */
    RecvxEffectInstancePool *effect_pool;
    /* Reached ordinary4+ enqueue provenance, not a frame-end field scan.
     * Equipment keeps its dedicated session owners. Freeze retains lists. */
    uint64_t object_draw_list_generation;
    uint32_t object_draw_list_count[3];
    uint32_t object_draw_list[3][32];
    RecvxRoomEntityState object_state[RECVX_ROOM_RUNTIME_MAX_OBJECTS];
    RecvxRoomEntityState item_state[RECVX_ROOM_RUNTIME_MAX_ITEMS];
    /* Source itwp O_WRK motion prefix, independently owned from enemy pool. */
    RecvxRoomActorState item_motion_state[RECVX_ROOM_RUNTIME_MAX_ITEMS];
    /* Caller-owned room-lifetime object motion sidecar; never a disk ABI.
     * Allocated separately to keep large room views off thread stacks. */
    RecvxRoomActorState *object_motion_state;
    size_t object_motion_capacity;
    /* Host mapping for source ATR_WORK etc records. UINT16_MAX means the
     * room's disk record has not been converted to an item work target. */
    uint16_t etc_item_index[256];
    uint32_t enemy_pool_count;
    uint32_t enemy_pool_slot[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    RecvxRoomTextureRegistration textures[RECVX_ROOM_RUNTIME_MAX_TEXTURES];
    uint32_t texture_count;
    uint32_t registered_texture_count;
    /* Source bhSetRoom owner map.  These are derived stream identities, not
     * host texture pointers or a replacement scheduler.  Every production
     * consumer of a room's model/entity texture list reads this one map after
     * build_runtime has accepted the complete source order. UINT32_MAX records
     * a legal source NULL TEXLIST; drawable requests still require an owner. */
    /* First TEXLIST model per stream; borrows the same room resource bytes.
     * No CPU pixels/GPU resources or disk ABI live in this derived view. */
    RecvxMldBlockView model_texture_owner[RECVX_ROOM_RUNTIME_MAX_TEXTURES];
    uint32_t enemy_texture_stream[RECVX_ROOM_RUNTIME_MAX_ENEMIES][RECVX_ROOM_ENEMY_MAX_MODELS];
    uint32_t object_texture_stream[RECVX_ROOM_RUNTIME_MAX_OBJECTS];
    uint32_t item_texture_stream[RECVX_ROOM_RUNTIME_MAX_ITEMS];
    uint32_t effect_texture_stream[450];
    RecvxEffectTextureOwner *effect_textures; /* Borrows live SYS, never copied on room import. */
    uint32_t texture_owner_stream_count, effect_texture_first, effect_texture_total;
    uint8_t model_texture_owner_map_valid, effect_texture_owner_map_valid;
    /* Attempted registration IDs and accepted CPU/GPU prefix are distinct.
     * A failed attempt cannot be replayed before checked room retirement. */
    uint32_t effect_texture_accepted;
    uint8_t effect_texture_attempted;
    uint32_t object_link_count;
    uint32_t item_link_count;
    uint32_t model_work_bytes;
    uint32_t enemy_model_work_bytes;
    uint32_t object_model_work_bytes;
    uint32_t item_model_work_bytes;
    uint32_t total_model_work_bytes;
    uint32_t mld_valid_count;
    uint32_t mld_invalid_count;
    uint32_t object_work_count;
    RecvxRoomObjectWork *object_work;
    /* Aggregate pointer exists only for independent contiguous caller storage.
     * Production publishes per-model arena slices; attempts survive refusal. */
    uint8_t object_work_attempted, object_work_bound;
    /* Production actor graph is an attached owner, never a second scheduler.
     * The pointer is NULL for validation-only and pre-graph rooms. */
    struct RecvxActorGraphRoomOwner *actor_graph_owner;
    uint64_t actor_graph_generation;
    RecvxRoomActorSourceIdentity actor_source_identity[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
    uint8_t actor_source_valid[RECVX_ROOM_RUNTIME_MAX_ENEMIES];
};

typedef struct RecvxRoomLightSelection {
    const RecvxRoomLightView *directional;
    const RecvxRoomLightView *points[3];
    uint32_t point_count;
} RecvxRoomLightSelection;
/* One source-ordered slot candidate. eligible is the entry/link gate, not
 * the post-evaluation flags: type100 still submits its disable frame. */
int recvx_room_select_light(const RecvxRoomLightView *light, int eligible,
    int point_visible, RecvxRoomLightSelection *selection);
/* bhControlLight slot order only, after evaluation/linking. Ordinary CUT
 * point clipping is supplied per room record (0/1); event mode ignores it.
 * Failure preserves output. Does not evaluate light types or draw. */
int recvx_room_select_lights(const RecvxRoomRuntimeView *room, int event_camera,
    const uint8_t *room_point_visible, RecvxRoomLightSelection *selection);
/* bhControlLight screen-space point gate; original projection supplied by caller.
 * Inclusive bounds, unsigned-byte CUT frame margin; no invented depth gate. */
int recvx_room_light_screen_visible(uint32_t cut_flags, int32_t cut_frame,
    float screen_x, float screen_y, float offset_x, float offset_y, int *visible);
/* njProjectScreen scalar tail; caller supplies source camera-space point.
 * Aspect, projection distance and GS offsets retain independent owners. */
int recvx_room_light_project(const float point[3], const float aspect[2],
    float distance, const float offset[2], float screen[2]);
/* bhControlLight lkflg2: record-to-pool mapping, active model node transform.
 * Disabled parent clears flags before requiring a model. Failure is atomic. */
int recvx_room_light_link_enemy(RecvxRoomLightView *light, uint32_t special_flags,
    const RecvxRoomRuntimeView *room);
int recvx_room_light_link_object(RecvxRoomLightView *light,uint32_t special_flags,
    const RecvxRoomRuntimeView *room);

/* bhFinishRoom mnwP/mnwPb binding after the source ID-cache selection.
 * Rejects duplicate/invalid binding without changing actor or room state. */
int recvx_room_bind_actor_motion(RecvxRoomRuntimeView *room, uint32_t record,
                                  RecvxRoomMotionBank *bank);

/* Import object/item poses once into caller-owned room-lifetime storage.
 * On failure neither storage nor bindings change. Equipment slots 0..3 use
 * their own model owner and are not imported from the room object table. */
int recvx_room_bind_entity_poses(RecvxRoomRuntimeView *room,
    RecvxRoomObjectPose *storage, size_t capacity, char *error, size_t error_size);

/* Player Common24/25/34 counterpart of the shared atomic model transaction.
 * Borrows the player's authoritative body pose/work; updates only direct linked
 * room object/item models and effect matrices, in source scan order. Enemy and
 * equipment model owners remain required; no control tick or persistent borrow.
 * Malformed reached parent/node/model remains an error. */
int recvx_room_player_motion_model_links(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *actor, RecvxRoomEntityState *entity,
    const RecvxRoomActorState *proposed, RecvxRoomObjectPose *pose,
    RecvxRoomObjectWork *work, uint32_t count, RecvxEffectInstancePool *effects,
    char *error, size_t error_size);

/* Atomic bhSetMotion(add=0,mode=0), bhCalcModel, bhCalcLinkModel for an enemy
 * work target. proposed is an uncommitted actor state prepared by the caller.
 * Direct linked enemies, objects, items and effects use source scan order.
 * No control tick, skin evaluation or event consumption. */
int recvx_room_motion_model_links(RecvxRoomRuntimeView *room, uint32_t slot,
    const RecvxRoomActorState *proposed, RecvxEffectInstancePool *effects,
    char *error, size_t error_size);
int recvx_room_item_motion_model_links(RecvxRoomRuntimeView *room, uint32_t index,
    const RecvxRoomActorState *proposed, RecvxEffectInstancePool *effects,
    char *error, size_t error_size);
int recvx_room_bind_object_motion(RecvxRoomRuntimeView *room,
    RecvxRoomActorState *storage, size_t capacity);
int recvx_room_object_motion_model_links(RecvxRoomRuntimeView *room, uint32_t index,
    const RecvxRoomActorState *proposed, RecvxEffectInstancePool *effects,
    char *error, size_t error_size);
/* bhSetObjMotion advances and calculates only the selected object. */
int recvx_room_step_object_motion_model(RecvxRoomRuntimeView *room, uint32_t index,
    const RecvxRoomActorState *proposed, RecvxEffectInstancePool *effects,
    char *error, size_t error_size);
/* CommonCtr service5 samples add0/mode0; bhSetItmMotion advances using
 * the item's mtn_add/mtn_md. Both retain motion if CalcModel fails. */
int recvx_room_item_motion_model(RecvxRoomRuntimeView *room, uint32_t index,
    int advance, char *error, size_t error_size);
/* bhCalcModel alone for an enemy work target. Does not sample/advance motion,
 * update direct children, run skin, or change actor state. Atomic on failure. */
int recvx_room_calc_enemy_model(RecvxRoomRuntimeView *room, uint32_t slot,
    char *error, size_t error_size);
/* bhCalcModel alone for a room object (item=0) or item (item=1).
 * Borrows existing room pose/work and the active linked enemy hierarchy.
 * Equipment slots0..3 keep their independent owner. Atomic on failure;
 * no motion, child-link, effect, resource or task advancement. */
int recvx_room_calc_entity_model(RecvxRoomRuntimeView *room, uint32_t index, int item,
    char *error, size_t error_size);
/* One generic object4+ (item=0) or item (item=1) model-publication service.
 * Linked-object status writes precede active/sleep gates and remain on failure;
 * reached model evaluation retains completed root and ordered node writes.
 * Equipment remains required. Caller owns sp/callback scheduling. */
int recvx_room_tick_entity_model(RecvxRoomRuntimeView *room, uint32_t index, int item,
    int sleep_count, char *error, size_t error_size);
/* bhControlObjItm's per-frame bhCalcModel tail, after existing control/effects
 * and before Camera/Light. Publishes active object/item matrices independently
 * of draw visibility; no controller or motion advancement. Earlier works
 * remain published if a later work fails. Call only under sp_flg & 0x4. */
int recvx_room_tick_entity_models(RecvxRoomRuntimeView *room, uint32_t callback_flags,
    int sleep_count, char *error, size_t error_size);
/* bhCalcModel for the source-initialized zero-node procedural efm100..399.
 * Requires manifest/graph provenance; model-backed and room-textured effects
 * remain required. Only the base matrix commits, with no effect tick/draw. */
int recvx_room_calc_procedural_effect_model(RecvxRoomRuntimeView *room,
    RecvxEffectInstancePool *pool, uint32_t slot, char *error, size_t error_size);

/* Initialize the present-MASK bhInitMask control state after hierarchy/jaw/buffers.
 * Selects bounded lip 0 and publishes the expanded active node namespace.
 * Does not execute bhControlMask, evaluate work or publish room task flags.
 * Failure leaves model/state unchanged. */
/* Partial bhInitMask absent-data branch: disable face bit, reserve nodes6..10.
 * Does not create exp0/exp1/exp2 or enable face/Event control. */

/* Actual exp0/exp1/exp2 allocation prefix. allocate supplies zeroed work,
 * as bhGetFreeMemory does. Refusal retains prior allocations;
 * callers must not replay until checked room/session retirement. */
int recvx_room_allocate_mask_work(RecvxRoomRuntimeView *room, uint32_t record,
    RecvxRoomMaskAllocator allocate, char *error, size_t error_size);
int recvx_room_begin_mask_context(RecvxRoomRuntimeView *room, uint32_t record,
    char *error, size_t error_size);
int recvx_room_initialize_mask_absent(RecvxRoomRuntimeView *room, uint32_t record,
    char *error, size_t error_size);
int recvx_room_initialize_mask(RecvxRoomRuntimeView *room, uint32_t enemy_index,
                                char *error, size_t error_size);
/* bhSetMask queues a bounded MSP chunk; absent section/end marker preserve
 * the source partial pointer updates. Returns 0 done, 1 required, 2 malformed.
 * Invalid input leaves control state unchanged. No frame evaluation occurs. */
int recvx_room_set_mask(RecvxRoomRuntimeView *room, uint32_t slot,
                         uint8_t number, uint32_t frame, char *error, size_t error_size);
/* bhLipSet selects a bounded LSP/lip stream for an active MASK actor. */
int recvx_room_set_lip(RecvxRoomRuntimeView *room, uint32_t enemy_index,
                       uint8_t number, uint8_t base, char *error, size_t error_size);
/* bhControlMask original/MSP expression branch. Returns 0 done, 1 required
 * (lip playback), 2 malformed. Source last-loop gate is passed
 * explicitly; no invented loop counter. Failure does not commit state. */
int recvx_room_control_mask(RecvxRoomEnemyModel *model, uint32_t *entity_flags2,
                             uint32_t game_flags, int last_loop,
                             char *error, size_t error_size);

int recvx_room_control_mask_display(RecvxRoomEnemyModel *model, uint32_t *entity_flags2,
    uint32_t game_flags, int last_loop, RecvxRoomDisplayedFace *displayed,
    char *error, size_t error_size);

/* Source-order bhControlEnemy host seam. `special_flags` is sys->sp_flg and
 * `game_flags` is sys->gm_flg; the caller supplies the real frame loop gate
 * for MASK's final face commit. Unknown enemy jump handlers and later motion
 * states remain explicit required boundaries. No room/event completion flags
 * are changed here. */
int recvx_room_control_enemies(RecvxRoomRuntimeView *room, uint32_t special_flags,
                               uint32_t game_flags, int last_loop,
                               char *error, size_t error_size);

/* Production bhSetRoom: first-ID source registration, checked decode/GPU
 * publication, then one valid map. A callback returns RECVX_ROOM_OK only after
 * actual acceptance. Failure retains the source ID write and accepted prefix. */
typedef struct RecvxRoomEffectTextureAccepted {
    uint32_t slot_count;
    uint8_t first_bank;
} RecvxRoomEffectTextureAccepted;
typedef int (*RecvxRoomEffectTextureStep)(void *context, uint32_t id,
    uint32_t stream, uint32_t offset, RecvxRoomEffectTextureAccepted *accepted,
    char *error, size_t error_size);
int recvx_room_publish_effect_texture_map(RecvxRoomRuntimeView *room, uint32_t first,
    RecvxEffectTextureOwner *owner, RecvxRoomEffectTextureStep step, void *context, char *error, size_t error_size);
/* Read a production map only after every registered stream is accepted. */
uint32_t recvx_room_effect_texture_stream(const RecvxRoomRuntimeView *room, uint32_t id);
/* Resolve a source global selector at the packet boundary to stream-local slot. */
int recvx_room_effect_texture_selector(const RecvxRoomRuntimeView *room, uint32_t id,
    uint32_t animation, uint32_t *stream, uint32_t *slot);
/* Metadata-only plan for independent imports, or a copy of the accepted
 * production map. first/total exclude unused trailing table streams. */
int recvx_room_effect_texture_owners(const RecvxRoomRuntimeView *room,
    uint32_t effect_stream_by_id[450], uint32_t *first, uint32_t *total,
    char *error, size_t error_size);
/* Source-order room creation and initial link, atomic independent import.
 * Unimplemented player/effect targets fail explicitly. */
int recvx_room_bind_effects(RecvxRoomRuntimeView *room, RecvxEffectInstancePool *pool,
                            char *error, size_t error_size);
/* Production FinishRoom: publish each efid before link; failures retain prefixes
 * and forbid replay until room/pool retirement. No frame is published early. */
int recvx_room_bind_effects_published(RecvxRoomRuntimeView *room, RecvxEffectInstancePool *pool,
    char *error, size_t error_size);

int recvx_room_initialize_entity_flags(RecvxRoomRuntimeView *runtime);
/* Caller storage has object_work_count uint32 elements. Each instance owns
 * distinct flags even when model bytes are shared. Cannot bind twice. */
int recvx_room_bind_node_flags(RecvxRoomRuntimeView *runtime, uint32_t *flags,
                                size_t capacity, char *error, size_t error_size);

/* bhFinishRoom/bhKeepObjWork zeroed entity work allocation, separate from
 * model evaluation. Caller owns a 16-byte-aligned array for the room lifetime. */
/* Source-ordered callbacks: after each model publication, then after each id>90
 * enemy. Return nonzero from callbacks on acceptance; failure retains prefixes.
 * Both callbacks must be supplied together; existing independent API omits both. */
typedef int (*RecvxRoomModelWorkStep)(void *context, uint32_t enemy_index,
    uint32_t model_index, char *error, size_t error_size);
typedef int (*RecvxRoomMaskWorkStep)(void *context, uint32_t enemy_index,
    char *error, size_t error_size);
int recvx_room_bind_object_work_ordered(RecvxRoomRuntimeView *runtime,
    RecvxRoomObjectWork *work, size_t capacity, RecvxRoomModelWorkStep model_step,
    RecvxRoomMaskWorkStep mask_step, void *context, char *error, size_t error_size);

/* Production source-order allocation: each keep reads/writes this live arena
 * cursor, so model/MASK native allocations remain before the next keep.
 * Arena storage is borrowed through room retirement; failures forbid replay. */
int recvx_room_bind_object_work_published(RecvxRoomRuntimeView *runtime,
    unsigned char **arena_cursor, size_t available, RecvxRoomModelWorkStep model_step,
    RecvxRoomMaskWorkStep mask_step, void *context, char *error, size_t error_size);

int recvx_room_bind_object_work(RecvxRoomRuntimeView *runtime,
                                RecvxRoomObjectWork *work, size_t capacity,
                                char *error, size_t error_size);

int recvx_room_texture_info(const RecvxRoomResourceView *view, uint32_t texture_index,
                            RecvxRoomTextureInfo *info, char *error, size_t error_size);
int recvx_room_decode_texture_rgba(const RecvxRoomResourceView *view, uint32_t texture_index,
                                   uint32_t palette_index, unsigned char *rgba,
                                   size_t rgba_size, char *error, size_t error_size);

int recvx_room_decode_geometry(const RecvxRoomResourceView *view, uint32_t object_index,
                               RecvxRoomGeometry *geometry, char *error, size_t error_size);
/* Refresh a previous normalized node-0 decode using its exact previous MDL
 * bytes. Returns 1 on refresh and 0 when a full decode is needed. The
 * geometry remains untouched on fallback. */
int recvx_room_refresh_water_geometry(const RecvxRoomResourceView *view,
    const unsigned char *previous, size_t previous_size, RecvxRoomGeometry *geometry);
/* Same bounded topology/parser, with corner_uv holding exact unsigned UVN/UVH
 * words as floats (0..65535). The version caller owns sign/scale translation.
 * No extra persistent raw array or change to the existing PS2 preview API. */
int recvx_room_decode_geometry_raw_uvh(const RecvxRoomResourceView *view,
    uint32_t object_index, RecvxRoomGeometry *geometry, char *error, size_t error_size);
/* Decode an independently bound room object/item MDL using the same CNK
 * geometry rules as the main room MLD. The entity remains source-owned; this
 * helper only exposes immutable geometry for a host draw seam. */
int recvx_room_decode_entity_geometry(const RecvxRoomResourceView *room,
                                      const RecvxRoomEntityView *entity,
                                      RecvxRoomGeometry *geometry,
                                      char *error, size_t error_size);
/* Decode authored state only; production FinishRoom initializes ordinary lights
 * separately after texture/model acceptance and before effect instances. */
int recvx_room_build_runtime(const RecvxRoomResourceView *view,
                             RecvxRoomRuntimeView *runtime,
                             char *error, size_t error_size);
/* Production import: MSP/LSP remain unpublished until original FinishRoom.
 * The independent import above retains its historical ready-view contract. */
int recvx_room_build_runtime_pending(const RecvxRoomResourceView *view,
    RecvxRoomRuntimeView *runtime, char *error, size_t error_size);


#ifdef __cplusplus
}
#endif

#endif
