#ifndef RECVX_EFFECT_RUNTIME_H
#define RECVX_EFFECT_RUNTIME_H

#include "versions/ps2/runtime/effect_resource.h"

struct RecvxRoomMotionBank; /* Shared room/session bank, never owned by effects. */

#ifdef __cplusplus
extern "C"
{
#endif

    /* These records are host-owned runtime metadata. They deliberately store
     * resource-relative offsets instead of overlaying PS2 pointer-bearing
     * Ninja/TIM2 structs. The source bytes must outlive the manifest only when
     * a later renderer wants to read the recorded offsets. */
    enum
    {
        RECVX_EFFECT_RUNTIME_MAX_BLOCKS = 8,
        RECVX_EFFECT_RUNTIME_MAX_MODELS = 64,
        RECVX_EFFECT_RUNTIME_MAX_OBJECTS = 64,
        RECVX_EFFECT_RUNTIME_MAX_CNK_COMMANDS = 128,
        RECVX_EFFECT_RUNTIME_MAX_CNK_VERTICES = 512,
        RECVX_EFFECT_RUNTIME_MAX_CNK_TRIANGLES = 256,
        RECVX_EFFECT_RUNTIME_MAX_CNK_STRIPS = 64,
        RECVX_EFFECT_RUNTIME_MAX_CNK_STRIP_CORNERS = 512,
        /* Shared parser also consumes model TEXLIST streams (up to256 names),
         * not just the smaller SYSTEM/effect bundles. RM0040 has72 TIM2s.
         * This host metadata bound does not enlarge registry/GPU admission. */
        RECVX_EFFECT_RUNTIME_MAX_TEXTURES = 256,
        RECVX_EFFECT_RUNTIME_MAX_PALETTES = 128,
        RECVX_EFFECT_RUNTIME_MAX_SLOTS = 128,
        RECVX_EFFECT_RUNTIME_PALETTE_WORDS = 4096,
    };

    /* Live SYS texture-registration scalars, never a PS2 TEXLIST overlay.
     * stream identities remain in the room's derived map. efm_obj_num is only
     * the original registration scalar mapping, not a native geometry count. */
    typedef struct RecvxEffectTextureOwner {
        int32_t ef_ct, ef_ctb, ef_extn, nbTexture;
        uint32_t first_slot; /* Source TEXLIST.textures view; nonzero during retirement. */
        int32_t ef_tn[450], efm_obj_num[450];
        uint32_t slot_count[450]; /* Bounds of each actually accepted list. */
        uint8_t ef_pbkb[450];
    } RecvxEffectTextureOwner;

    typedef struct RecvxEffectRuntimeBlock
    {
        uint32_t resource_offset;
        uint32_t size;
        uint16_t object_count;
        uint32_t texture_offset;
        uint32_t object_offset;
        uint16_t first_model;
        uint16_t effect_index;
    } RecvxEffectRuntimeBlock;

    typedef struct RecvxEffectRuntimeModel
    {
        uint16_t block_index;
        uint16_t object_index;
        uint32_t vlist_offset;
        uint32_t plist_offset;
        float center_x;
        float center_y;
        float center_z;
        float radius;
        uint8_t relative_data;
        uint16_t vlist_command_first;
        uint16_t vlist_command_count;
        uint16_t plist_command_first;
        uint16_t plist_command_count;
        uint16_t vertex_first;
        uint16_t vertex_count;
        uint16_t triangle_first;
        uint16_t triangle_count;
        uint16_t strip_first;
        uint16_t strip_count;
        uint16_t strip_corner_first;
        uint16_t strip_corner_count;
    } RecvxEffectRuntimeModel;

    enum RecvxEffectCnkHandler
    {
        RECVX_CNK_TERMINATOR = 0,
        RECVX_CNK_TEXTURE_ID = 1,
        RECVX_CNK_MATERIAL = 2,
        RECVX_CNK_VERTEX = 3,
        RECVX_CNK_DEFAULT_LONG = 4,
        RECVX_CNK_POLYGON = 5,
        RECVX_CNK_STRIP = 6,
        RECVX_CNK_OTHER = 7,
    };

    typedef struct RecvxEffectCnkCommand
    {
        uint32_t resource_offset;
        uint16_t model_index;
        uint16_t size_units;
        uint16_t step_bytes;
        uint16_t value0;
        uint16_t value1;
        uint8_t stream;
        uint8_t opcode;
        uint8_t handler;
        uint8_t head_bits;
        uint32_t diffuse_bgra, ambient_bgra;
    } RecvxEffectCnkCommand;

    typedef struct RecvxEffectCnkVertex
    {
        uint16_t model_index;
        uint16_t source_command;
        uint16_t vertex_index;
        uint8_t format;
        uint8_t reserved;
        float x;
        float y;
        float z;
        float nx;
        float ny;
        float nz;
    } RecvxEffectCnkVertex;

    typedef struct RecvxEffectCnkTriangle
    {
        uint16_t model_index;
        uint16_t source_command;
        uint16_t primitive_index;
        uint16_t stride;
        uint16_t v0;
        uint16_t v1;
        uint16_t v2;
    } RecvxEffectCnkTriangle;

    typedef struct RecvxEffectCnkStrip
    {
        uint16_t model_index;
        uint16_t source_command;
        uint16_t strip_index;
        int16_t corner_count;
        uint16_t corner_first;
        uint16_t reserved;
    } RecvxEffectCnkStrip;

    typedef struct RecvxEffectCnkStripCorner
    {
        uint16_t model_index;
        uint16_t source_command;
        uint16_t strip_index;
        uint16_t corner_index;
        uint16_t vertex_index;
        uint16_t u;
        uint16_t v;
    } RecvxEffectCnkStripCorner;

    typedef struct RecvxEffectRuntimeObject
    {
        uint16_t block_index;
        uint16_t object_index;
        uint32_t eval_flags;
        uint16_t model_index;
        uint16_t child_index;
        uint16_t sibling_index;
        uint16_t reserved;
        uint32_t child_offset;
        uint32_t sibling_offset;
        float position[3];
        int32_t angle[3];
        float scale[3];
    } RecvxEffectRuntimeObject;

    typedef struct RecvxEffectRuntimePalette
    {
        uint32_t descriptor;
        uint32_t value;
        uint32_t runtime_identity;
        uint8_t flag;
        uint8_t bank; /* Authored descriptor; 255 requests dynamic allocation. */
        uint16_t offset;
        uint16_t resolved_bank; /* Accepted source cursor result, including high pages. */
    } RecvxEffectRuntimePalette;

    typedef struct RecvxEffectPaletteBankUpload
    {
        uint32_t global_index;
        uint32_t runtime_identity;
        uint32_t source_offset;
        uint32_t destination_word;
        uint16_t bank;
        uint16_t offset;
        uint16_t word_count;
        uint8_t flag;
        uint8_t image_type;
    } RecvxEffectPaletteBankUpload;

    typedef struct RecvxEffectPaletteBankSnapshot
    {
        uint32_t words[RECVX_EFFECT_RUNTIME_PALETTE_WORDS];
        uint8_t written[RECVX_EFFECT_RUNTIME_PALETTE_WORDS];
        RecvxEffectPaletteBankUpload uploads[RECVX_EFFECT_RUNTIME_MAX_PALETTES];
        uint16_t upload_count;
        uint16_t dynamic_count;
        uint32_t overlap_words;
        uint16_t next_dynamic_bank;
    } RecvxEffectPaletteBankSnapshot;

    typedef struct RecvxEffectRuntimeTexture
    {
        uint32_t chunk_offset;
        uint32_t payload_offset;
        uint32_t global_index;
        uint32_t image_offset;
        uint32_t clut_offset;
        uint32_t image_size;
        uint32_t clut_size;
        uint16_t header_size;
        uint16_t clut_colors;
        uint16_t width;
        uint16_t height;
        uint8_t pict_format;
        uint8_t org_color_type;
        uint8_t clut_type;
        uint8_t image_type;
        uint16_t palette_first;
        uint16_t palette_count;
        uint16_t uploadable_palette_count;
    } RecvxEffectRuntimeTexture;

    /* Ordered njLoadTexture registrations, including the isVQ branch. These
     * are host metadata, not uploaded textures or PS2 NJS_TEXNAME objects. */
    typedef struct RecvxEffectTextureSlot
    {
        uint16_t texture_index;
        uint16_t palette_index; /* UINT16_MAX for the isVQ branch. */
        uint32_t runtime_identity;
        uint32_t load_attributes;
    } RecvxEffectTextureSlot;

    typedef struct RecvxEffectRuntimeManifest
    {
        size_t resource_size;
        size_t texture_stream_offset;
        uint16_t block_count;
        uint16_t model_count;
        uint16_t object_count;
        uint16_t texture_count;
        uint16_t palette_count;
        uint16_t texture_chunk_count;
        uint16_t tim2_count;
        uint16_t pli_count;
        uint16_t texture_unit_count;
        uint16_t texture_slot_count;
        uint16_t dynamic_bank_begin, dynamic_bank_end;
        uint16_t cnk_command_count;
        uint16_t cnk_vertex_count;
        uint16_t cnk_triangle_count;
        uint16_t cnk_strip_count;
        uint16_t cnk_strip_corner_count;
        uint16_t effect_texture_first[20];
        RecvxEffectRuntimeBlock blocks[RECVX_EFFECT_RUNTIME_MAX_BLOCKS];
        RecvxEffectRuntimeModel models[RECVX_EFFECT_RUNTIME_MAX_MODELS];
        RecvxEffectCnkCommand cnk_commands[RECVX_EFFECT_RUNTIME_MAX_CNK_COMMANDS];
        RecvxEffectCnkVertex cnk_vertices[RECVX_EFFECT_RUNTIME_MAX_CNK_VERTICES];
        RecvxEffectCnkTriangle cnk_triangles[RECVX_EFFECT_RUNTIME_MAX_CNK_TRIANGLES];
        RecvxEffectCnkStrip cnk_strips[RECVX_EFFECT_RUNTIME_MAX_CNK_STRIPS];
        RecvxEffectCnkStripCorner cnk_strip_corners[RECVX_EFFECT_RUNTIME_MAX_CNK_STRIP_CORNERS];
        RecvxEffectRuntimeObject objects[RECVX_EFFECT_RUNTIME_MAX_OBJECTS];
        RecvxEffectRuntimeTexture textures[RECVX_EFFECT_RUNTIME_MAX_TEXTURES];
        RecvxEffectRuntimePalette palettes[RECVX_EFFECT_RUNTIME_MAX_PALETTES];
        RecvxEffectTextureSlot slots[RECVX_EFFECT_RUNTIME_MAX_SLOTS];
    } RecvxEffectRuntimeManifest;

    /* O_WORK has no pointers: retain its source 80-byte scalar/matrix layout.
     * bhKeepObjWork clears all fields, including the matrix (not identity). */
    typedef struct RecvxEffectObjectWork
    {
        uint32_t flags;
        int32_t dmy;
        uint32_t dummy[2];
        float matrix[16];
    } RecvxEffectObjectWork;

    typedef struct RecvxEffectObjectNode
    {
        uint32_t eval_flags;
        float position[3];
        int32_t angle[3];
        float scale[3];
        const RecvxEffectRuntimeModel *model;
        struct RecvxEffectObjectNode *child;
        struct RecvxEffectObjectNode *sibling;
        RecvxEffectObjectWork *work;
    } RecvxEffectObjectNode;

    typedef struct RecvxEffectObjectGraph
    {
        RecvxEffectObjectWork work[RECVX_EFFECT_RUNTIME_MAX_OBJECTS]; /* Isolated graph storage only. */
        uint16_t block_count;
        uint16_t object_count;
        RecvxEffectObjectNode *roots[RECVX_EFFECT_RUNTIME_MAX_BLOCKS];
        RecvxEffectObjectNode nodes[RECVX_EFFECT_RUNTIME_MAX_OBJECTS];
    } RecvxEffectObjectGraph;

    enum { RECVX_EFFECT_INSTANCE_CAPACITY = 512 };
    typedef struct RecvxEffect3DDraw
    {
        float position[3], scale[3];
        float local_position[4][3], uv[4][2];
        int32_t angle_z;
        uint32_t color, texture_stream;
        uint16_t texture_slot, id, type;
        uint8_t animation_index;
        uint8_t blend_source, blend_destination, draw_enabled;
        /* Local XYZ uses the world axes for source polygon strips; zero is
         * the existing camera-facing sprite placement. Host draw data only. */
        uint8_t world_space;
        uint8_t line, vertex_colors;
        /* Explicit untextured source triangle, without a fabricated atlas. */
        uint8_t triangle;
        uint8_t particle_polygon; /* njPtclDrawPolygon: untextured, fixed pixel half-size. */
        /* Source opaque queue material: independent submissions retain its
         * per-call filter and PS2 0..128 modulation in the PC consumer. */
        uint8_t bg_opaque, source_filter;
        /* Retained ordinary source ef_trs queue material, independent of BG. */
        uint8_t source_trs;
        uint32_t corner_color[4];
        /* Ordinary BG/TRS consume one draw-local camera/publication snapshot.
         * These derived values are never a second camera or fog owner. */
        uint64_t source_generation;
        /* Identity of the published draw-view context this packet borrowed.
         * Zero is never valid; the consumer refuses a stale same-generation
         * serial instead of mixing projection/fog from two contexts. */
        uint64_t source_view_serial;
        uint64_t source_draw_serial;
        float source_view_projection[16], corner_fog[4];
        /* Raw packet reciprocal, retained at Ps2AddPrim3D before world
         * unprojection. OT keys must consume these original four corners. */
        float source_packet_q[4];
        uint64_t source_primitive;
        /* Actual emitted packet channels, already ceil(byte/2); normalize once.
         * UV and world positions below are derived from STQ/XYZF, not re-read
         * from authoritative work after the primitive producer. */
        uint32_t source_rgba[4][4];
        uint32_t source_fog_color;
        uint8_t source_fog_enabled;
        /* njDrawTexture3DHEx uses ocol as a temporary GS fog color and a
         * fixed per-vertex fog byte; ordinary draws retain their own path. */
        uint8_t fog_override, fog_power;
        uint32_t fog_color;
    } RecvxEffect3DDraw;
    /* Derived source njDrawTextureSub quad; source work remains authoritative.
     * Color retains the original ARGB bytes; the packet consumer verifies the
     * source ceil(byte/2) channels before the renderer normalizes by128. */
    typedef struct RecvxEffect2DDraw {
        /* Published context used by this emitted packet and its clip
         * consumer. Zero identities remain valid only for disabled output. */
        uint64_t source_generation, source_view_serial, source_draw_serial;
        float position[4][3], uv[4][2];
        /* Last raw XYZF.z from njDrawTextureSub, before Ps2AddPrim2D maps
         * depth. The original 2D key is the last sz, never a mean. */
        float source_packet_last_z;
        uint64_t source_primitive;
        uint32_t corner_color[4];
        uint32_t texture_stream, texture_slot;
        uint8_t blend_source, blend_destination, source_filter, draw_enabled;
    } RecvxEffect2DDraw;
    /* Read-only bhDrawPolEffect CNK submission shared by casings and bolts. */
    unsigned recvx_effect_polygon_draws(const RecvxEffectRuntimeManifest *manifest,
        const RecvxEffectRuntimeModel *model,const float matrix[16],int texture_base,
        RecvxEffect3DDraw *draws,unsigned capacity);
    /* Mutable native effect instances, separate from the shared resource
     * graph and PS2 O_WRK. Indices replace lkwkp; arrays replace self-pointers.
     * Creation state only; effect-specific update and draw remain separate. */
    typedef struct RecvxScreenVertex {
        float x,y,z,u,v;
        uint32_t bcol,ocol;
    } RecvxScreenVertex;
    typedef struct RecvxScreenEffects {
        uint64_t generation, request_serial, accepted_serial;
        int small_slot;
        unsigned small_allocated, full_allocated, refresh;
        float aspect_y;
        RecvxScreenVertex grid[256];
    } RecvxScreenEffects;
    typedef struct RecvxMirrorPlane {float position[3],normal[3];} RecvxMirrorPlane;
    typedef struct RecvxEffectInstance
    {
        uint32_t flags;
        uint32_t status_flags; /* O_WRK.stflg; distinct from allocation flags. */
        uint32_t model_flags; /* Independent O_WRK.mdflg, never stflg. */
        uint16_t id, type;
        uint8_t model_version, mode;
        uint8_t mode1;
        uint8_t mode2; /* Original bhEff105 continuous branch, same slot owner. */
        uint8_t mode3; /* Selected O_WRK Player128 reset, same live slot. */
        int32_t motion_add;
        /* SYS.plmthp identity only; room-lifetime borrow, never sampled here.
         * Full native instance copies retain it; slot allocation/reset clears it. */
        const struct RecvxRoomMotionBank *motion_bank;
        int32_t counters[4];
        uint8_t animation_index;
        uint8_t native_owner;
        uint8_t blend_source, blend_destination;
        uint8_t draw_enabled;
        int8_t floor;
        int32_t texture_id;
        int32_t texture_bank; /* Original O_WRK.bank scalar, not registry bank. */
        int32_t texture_animation; /* Source O_WRK.ani_ct; never truncate lkono. */
        uint32_t room_texture_stream;
        uint32_t texture_global_index;
        uint32_t texture_gidx_slot; /* Derived accepted list witness for stored gidx. */
        uint32_t color;
        uint32_t enemy_slot, link_node;
        uint32_t link_kind, link_index;
        /* Room-table enemy parent allocation captured at actor attachment.
         * Shared-slot allocation/reset clears this host-only validity witness. */
        uint64_t link_room_generation, link_slot_generation;
        float link_offset[3];
        float position[3], scale[3], base_scale[3];
        float source_velocity[3]; /* Original O_WRK.xn/yn/zn; source facade owns writes. */
        float source_speed; /* Original O_WRK.spd; same slot/image owner. */
        float source_ground_y; /* Original bhEff119 gpy, not screen state. */
        int32_t angle[3];
        float matrix[16];
        int8_t joints[15];
        uint32_t polygon_count;
        float quad_position[4][3], quad_uv[4][2];
        uint32_t quad_color[4];
        float screen_speed;
        uint32_t screen_phase;
        RecvxScreenVertex screen_vertices[4];
        uint16_t weather_extra; /* Shared effect-pool slot + 1, never a guest pointer. */
        /* bhEff010/119/155/163/176/180 static UV selection; host-only token,
         * never an asset/save pointer. Zeroed by shared-slot allocation/reset. */
        const void *animated_uv;
        const RecvxEffectObjectNode *model_root;
    } RecvxEffectInstance;

    typedef struct RecvxEffectInstancePool
    {
        const RecvxEffectRuntimeManifest *manifest;
        const RecvxEffectObjectGraph *graph;
        RecvxEffectInstance instances[RECVX_EFFECT_INSTANCE_CAPACITY];
        /* SYS_WORK.yk_ct: shared by player reload, weapon emission and casing
         * control. Native scalar owner only; never a PS2/save layout. */
        int32_t casing_cursor;
        /* SYS_WORK.mg_ct survives room effect clear and Event push/pop. */
        unsigned magazine_cursor;
        /* Borrowed room-lifetime source allocator identity. Actor O_WRK stays
         * authoritative; instances reserve the same indices for other owners.
         * Value-copy staging borrows this identity and never owns its lifetime. */
        const void *actor_slot_owner;
        uint64_t actor_slot_generation;
        /* Derived bhControlEffect ef_opq scheduling, never a copied O_WRK.
         * Frozen frames retain order; active control rebuilds before dispatch. */
        uint16_t bg_opaque_slots[RECVX_EFFECT_INSTANCE_CAPACITY];
        unsigned bg_opaque_count;
        uint64_t bg_opaque_generation;
        /* Actual bhEff2D ef_trs2d enqueue order; live work stays in slots.
         * Active control clears it; freeze retains this generation. */
        uint16_t trs2d_slots[RECVX_EFFECT_INSTANCE_CAPACITY];
        unsigned trs2d_count;
        uint64_t trs2d_generation;
        /* Actual ordinary source ef_trs tokens become stable shared512 slots.
         * Active control clears it; freeze retains the same room generation. */
        uint16_t trs3d_slots[RECVX_EFFECT_INSTANCE_CAPACITY];
        unsigned trs3d_count;
        uint64_t trs3d_generation;
    } RecvxEffectInstancePool;

    /* EF_WORK is 0x28 on disk; this host creation request is never overlaid. */
    typedef struct RecvxEffectSpawn {
        uint32_t flags;
        uint16_t id, type, model_version;
        int16_t floor, angle_y, angle_x;
        float position[3], scale[3];
    } RecvxEffectSpawn;

    enum { RECVX_EFFECT_NATIVE_OWNER_NONE = 0, RECVX_EFFECT_NATIVE_OWNER_FOOTSTEP = 1,
        /* Value2 retired with the handwritten explosion state machine. */
        RECVX_EFFECT_NATIVE_OWNER_SOURCE_FIRE = 3,
        RECVX_EFFECT_NATIVE_OWNER_WEAPON_FIRE = 4,
        /* Allocation-only projection: source controllers/draw queues own work. */
        RECVX_EFFECT_NATIVE_OWNER_ACTOR = 5 };

    /* Complete bhSetExtraEffectWork on the shared512 reservation array.
     * Returns slot, -1 exhausted, -2 NULL pool; payload stays caller-owned.
     * No manifest/graph gate: source only consumes allocation flags. */
    int recvx_effect_set_extra_work(RecvxEffectInstancePool *pool);

    /* bhSetEffectTb with NULL off/lkp. Returns slot, -1 exhausted, or -2
     * invalid/unbound. A valid empty efm[id] is distinct from a missing pool. */
    int recvx_effect_set_table(RecvxEffectInstancePool *pool, const RecvxEffectSpawn *spawn);
    /* Same resource/operand admission without allocating. Original source
     * allocators use this before claiming their shared index. */
    int recvx_effect_validate_table(const RecvxEffectInstancePool *pool, const RecvxEffectSpawn *spawn);
    /* bhSetEffectTb for the player-linked lighter flame (effect 9/type 2). */
    int recvx_effect_set_lighter(RecvxEffectInstancePool *pool, const float offset[3]);
    int recvx_effect_room_lighter_frame(RecvxEffectInstance *instance,
        const float node_matrix[16], uint32_t parent_flags, uint32_t special_flags,
        uint32_t effect_flags);
    /* Object indices use link_kind3; no guest pointer is stored. */
    int recvx_effect_set_cinematic_lighter(RecvxEffectInstancePool *pool,
        uint32_t object_index, const float position[3], const float offset[3]);
    int recvx_effect_cinematic_lighter_frame(RecvxEffectInstance *instance,
        const float node_matrix[16], uint32_t parent_flags, uint32_t special_flags,
        uint32_t effect_flags, uint32_t system_status);
    int recvx_effect_lighter_frame(RecvxEffectInstance *instance, const float node_matrix[16],
        uint32_t player_flags, uint32_t player_status, uint32_t player_model_flags,
        uint32_t point_flags);
    /* bhControlEffect dispatch gate: frozen frames retain the previous queue
     * and instance. Active frames use the same atomic linked update. */
    int recvx_effect_lighter_tick(RecvxEffectInstance *instance, const float node_matrix[16],
        uint32_t special_flags, uint32_t effect_flags, uint32_t player_flags,
        uint32_t player_status, uint32_t player_model_flags, uint32_t point_flags);

    /* Call-local borrow of the accepted registry/generation, not a second
     * texture owner. Missing actor txp branches must return refusal. */
    typedef int (*RecvxEffectGidxService)(void *context, int32_t texture_id,
        int32_t animation, uint32_t status, uint32_t *gidx, uint32_t *stream, uint32_t *slot);
    int recvx_effect_source_gas(RecvxEffectInstancePool *pool,unsigned slot,
        uint32_t *random_state,RecvxEffectGidxService service,void *context);
    /* Validate a stored gidx against the accepted live texture list witness.
     * This service runs before the reached source polygon Z writes. */
    typedef int (*RecvxEffectStoredGidxService)(void *context, uint32_t global_index,
        uint32_t stream, uint32_t local_slot);
    /* Complete bhDrawTrsEffect2D/njDrawTextureSub on a retained NONE/id20 slot.
     * Return0 accepted (possibly source-hidden), -2 required; retain source Z
     * writes on a later primitive refusal. No GPU submission or retained borrow. */
    int recvx_effect_source_2d_draw(RecvxEffectInstancePool *pool, unsigned slot,
        uint32_t game_flags, RecvxEffect2DDraw *draw,
        RecvxEffectStoredGidxService service, void *context);
    /* One read-only call-local projection/publication borrow, acquired only
     * when the original draw reads cam.mtx. No table generation or retained
     * owner: fog is sampled at each primitive corner, including disabled fog.
     * Narrow fog values avoid a room_resource.h ownership/include cycle. */
    /* Call-local display transform, derived by the renderer from its actual
     * Hor+/framing and temporal state. No gameplay/camera ownership. */
    typedef struct RecvxEffect3DPresentation {
        float scale[2], shift[2];
    } RecvxEffect3DPresentation;
    struct RecvxEffect3DProjectionBorrow;
    /* Stateless code service; zero means success. It samples only the values
     * in this call-local snapshot, never a mutable camera or regenerated table. */
    typedef int (*RecvxEffectPublishedFogSampleService)(
        const struct RecvxEffect3DProjectionBorrow *snapshot, float view_z, float *power);
    typedef struct RecvxEffect3DProjectionBorrow {
        float view[16], view_projection[16];
        float camera_distance, screen_width, screen_height, aspect[2], offset[2];
        RecvxEffect3DPresentation presentation;
        uint64_t generation;
        /* Serial of the single published draw-view context borrowed for this
         * call; never a renderer frame number or a new camera owner. */
        uint64_t view_serial;
        /* Nonzero only for the same common bounded full512 draw descriptor;
         * never inferred from viewport numbers or renderer cadence. */
        uint64_t full_draw_serial;
        float fog_density, fog_table[128];
        uint32_t fog_color;
        uint8_t fog_valid, fog_enabled;
        RecvxEffectPublishedFogSampleService sample_fog;
        RecvxMirrorPlane mirror_plane;
        uint8_t mirror_plane_valid;
    } RecvxEffect3DProjectionBorrow;
    /* Synchronous source lkwkp reads: scalar admission never demands ML_WORK.
     * matrix_read consumes the actual O_WORK node only at its source read. */
    typedef int (*RecvxEffectParentService)(void *context, uint64_t generation,
        const RecvxEffectInstance *instance, unsigned matrix_read,
        uint32_t *flags, float matrix[16]);
    typedef int (*RecvxEffectDrawProjectionService)(void *context,
        RecvxEffect3DProjectionBorrow *snapshot);
    int recvx_effect_source_trs_draw(RecvxEffectInstancePool *pool, unsigned slot,
        uint32_t game_flags, uint32_t special_flags, RecvxEffect3DDraw *draw,
        RecvxEffectGidxService texture_service, RecvxEffectStoredGidxService stored_service,
        RecvxEffectDrawProjectionService projection_service, RecvxEffectParentService parent_service, void *context);
    /* Complete bhDrawOpqEffect3D on retained NONE/BG slots, sharing the
     * isolated source matrix services. Entry blend8/6 comes from the source;
     * primitive/clip/OT remain bounded host services, as for the TRS caller. */
    int recvx_effect_source_bg_draw(RecvxEffectInstancePool *pool, unsigned slot,
        uint32_t game_flags, uint32_t special_flags, RecvxEffect3DDraw *draw,
        RecvxEffectGidxService texture_service, RecvxEffectStoredGidxService stored_service,
        RecvxEffectDrawProjectionService projection_service, RecvxEffectParentService parent_service, void *context);
    /* Complete bhEffBG for IDs93..99, with only NONE work authoritative.
     * Queue refusal preserves writes and accepted prefix; linked prepass required. */
    int recvx_effect_source_bg(RecvxEffectInstancePool *pool, unsigned slot);
    int recvx_effect_source_2d(RecvxEffectInstancePool *pool, unsigned slot,
        RecvxEffectGidxService service, void *context);
    /* Reached bhEff110 njSetAspect service; zero accepts the source write.
     * Borrowed only for this call. Missing/refused services retain prefixes. */
    typedef int (*RecvxEffectScreenAspectService)(void *context, float aspect_y);
    int recvx_effect_screen_tick(RecvxScreenEffects *state, RecvxEffectInstancePool *pool,
        uint64_t generation, uint32_t *game_flags, uint32_t callback_flags,
        uint32_t effect_flags, uint32_t camera_flags,
        RecvxEffectScreenAspectService aspect_service, void *aspect_context);
    typedef int (*RecvxEffectBackgroundSoundService)(void *context,unsigned slot,int number);
    int recvx_effect_source_thunder(RecvxEffectInstancePool *pool,unsigned slot,
        uint32_t *random_state,uint32_t *thunder,RecvxEffectBackgroundSoundService sound,void *context);
    struct RecvxRoomEquipmentEffectFields;
    typedef int (*RecvxEffectScratchService)(void *context,
        struct RecvxRoomEquipmentEffectFields *fields);
    /* Ascending source room animation and retained BG/2D/3D queue owners. */
    int recvx_effect_tick_room_animated(RecvxEffectInstancePool *pool,
        uint64_t generation, uint32_t special_flags, uint32_t effect_flags, uint32_t *random_state,
        RecvxEffectGidxService service, void *context, const RecvxEffectTextureOwner *textures,
        uint32_t *thunder,RecvxEffectBackgroundSoundService sound,void *sound_context,
        RecvxEffectParentService parent_service,void *parent_context,
        RecvxEffectScratchService scratch_service,void *scratch_context);
    typedef struct RecvxEffectMirrorOwner {
        unsigned stage;
        RecvxMirrorPlane *plane;
        uint32_t *state_flags;
    } RecvxEffectMirrorOwner;
    int recvx_effect_tick_room_animated_owned(RecvxEffectInstancePool *pool,
        uint64_t generation,uint32_t special_flags,uint32_t effect_flags,uint32_t *random_state,
        RecvxEffectGidxService service,void *context,const RecvxEffectTextureOwner *textures,
        uint32_t *thunder,RecvxEffectBackgroundSoundService sound,void *sound_context,
        RecvxEffectParentService parent_service,void *parent_context,
        RecvxEffectScratchService scratch_service,void *scratch_context,const RecvxEffectMirrorOwner *mirror);
    /* Complete bhEff112; call-local borrow of live SYS plane/state. */
    int recvx_effect_source_mirror(RecvxEffectInstance *instance,unsigned stage,
        RecvxMirrorPlane *plane,uint32_t *state_flags);
    int recvx_effect_source_eye(RecvxEffectInstancePool *pool,unsigned slot,
        RecvxEffectParentService parent_service,void *parent_context);
    int recvx_effect_source_flame(RecvxEffectInstancePool *pool, unsigned slot,
        RecvxEffectParentService parent_service,void *parent_context);
    int recvx_effect_source_particle(RecvxEffectInstancePool *pool,unsigned slot,uint32_t *random_state,
        RecvxEffectScratchService scratch_service,void *scratch_context);
    /* Shared source smoke/spark/moon controllers; random_state is borrowed only
     * by reached bhEff154/201/218 RNG calls. No second pool or animation owner. */
    int recvx_effect_source_smoke(RecvxEffectInstancePool *pool, unsigned slot, uint32_t *random_state,
        const RecvxEffectTextureOwner *textures,RecvxEffectParentService parent_service,
        void *parent_context);
    /* Original SYS wind scalars. Session-owned; weather work only borrows them. */
    typedef struct RecvxWindState {
        int32_t angle, previous_angle;
        float strength, previous_strength;
    } RecvxWindState;
    typedef struct RecvxWeatherState RecvxWeatherState;
    struct RecvxRoomCollisionView;
    RecvxWeatherState *recvx_weather_create(void);
    void recvx_weather_destroy(RecvxWeatherState *state);
    size_t recvx_weather_effect_image_size(void);
    int recvx_weather_effect_image(RecvxWeatherState *state,void *image,size_t bytes,int operation);
    int recvx_weather_tick(RecvxWeatherState *state, RecvxEffectInstancePool *pool,
        uint64_t generation, uint32_t special_flags, uint32_t effect_flags,
        RecvxWindState *wind, uint32_t *random_state, const float camera_position[3], const float camera_direction[3],
        const struct RecvxRoomCollisionView *collision);
    unsigned recvx_weather_draws(const RecvxWeatherState *state, RecvxEffect3DDraw *draws, unsigned capacity);
    unsigned recvx_weather_snow_draws(const RecvxWeatherState *state, const RecvxWindState *wind,
        const float view[16], RecvxEffect3DDraw *draws, unsigned capacity);
    /* Advances only the transient footstep effects emitted by bhCPM2_act_run/wlk.
     * Other effect owners remain under their own runtime callers. */
    int recvx_effect_tick_footsteps(RecvxEffectInstancePool *pool);
    /* bhEff009 type3 lifetime; linked object placement remains a separate owner. */
    int recvx_effect_cinematic_lighter_tick(RecvxEffectInstance *instance,
        uint32_t special_flags, uint32_t effect_flags, uint32_t system_status);
    /* bhEff009 type2 only; prepares local quad/UV and source lifecycle.
     * Attachment transform, texture installation and translucent draw are separate. */
    int recvx_effect_update_lighter(RecvxEffectInstance *instance,
        uint32_t player_flags, uint32_t player_status, uint32_t player_model_flags,
        uint32_t point_flags);

    /* Production startup binds geometry without resetting earlier source writes.
     * Requires cold, unborrowed instance storage; standalone bind still resets. */
    int recvx_effect_instance_pool_bind_initialized(RecvxEffectInstancePool *pool,
        const RecvxEffectRuntimeManifest *manifest, const RecvxEffectObjectGraph *graph);
    int recvx_effect_instance_pool_bind(RecvxEffectInstancePool *pool,
                                        const RecvxEffectRuntimeManifest *manifest,
                                        const RecvxEffectObjectGraph *graph);
    /* Materialize bounded host links and cleared work. Graph and manifest must
     * remain at stable addresses until release; graph must be 16-byte aligned.
     * Neither owns GPU resources.
     * Reject cycles rather than allowing recursive Ninja traversal to hang. */
    int recvx_effect_build_object_graph(const RecvxEffectRuntimeManifest *manifest,
                                       RecvxEffectObjectGraph *graph);
    /* Publish one checked production MLD in source order, retaining earlier
     * blocks on failure. Start from a cold zeroed graph. O_WORK remains absent
     * until post-texture bhKeepObjWork publishes actual arena pointers. */
    int recvx_effect_append_object_graph_links(const RecvxEffectRuntimeManifest *manifest,
        RecvxEffectObjectGraph *graph,unsigned block);

    int recvx_effect_build_runtime_manifest(const unsigned char *data, size_t size,
                                            RecvxEffectRuntimeManifest *manifest);
    /* Shared bounded PLI/TIM2 stream above platform uploads. Caller stages a
     * fresh manifest; failure may modify that private staging object. */
    int recvx_effect_append_texture_stream(const unsigned char *data, size_t size,
        size_t offset, RecvxEffectRuntimeManifest *manifest);
    /* One explicit session owner for the admitted original TEXMEMLIST lanes.
     * A list keeps source prefixes independently from its eventual GPU publish. */
    typedef struct RecvxTextureRegistry RecvxTextureRegistry;
    typedef struct RecvxTextureRegistryList RecvxTextureRegistryList;
    RecvxTextureRegistry *recvx_texture_registry_create(void);
    void recvx_texture_registry_destroy(RecvxTextureRegistry *registry);
    /* Checked same-instance equivalent of source njReleaseTextureAll. Caller
     * must retire every host/GPU borrower and source list first; allocator and
     * surface identities remain owned by this registry. */
    int recvx_texture_registry_reset(RecvxTextureRegistry *registry);
    /* Source bhGarbageTexture/njGarbageTexture live-ring compaction boundary.
     * Native surfaces retain stable addresses; only the PS2 admission cursor moves. */
    int recvx_texture_registry_collect(RecvxTextureRegistry *registry);
    RecvxTextureRegistryList *recvx_texture_registry_list_create(
        RecvxTextureRegistry *registry, RecvxTextureRegistryList *previous);
    /* Original model TEXLIST names have their own stable array, independent
     * from450 SYS effect slots; registry entries/surfaces remain shared.
     * Capacity is the checked model TEXNAME extent (0..256). The live stream
     * parser fills this once and retains source prefixes on failure. */
    RecvxTextureRegistryList *recvx_texture_registry_model_list_create(
        RecvxTextureRegistry *registry, unsigned capacity);
    /* Registry-lifetime modal metadata and copied surfaces; partial failures
     * retain the source prefix and refuse suspend/restore replay. */
    typedef struct RecvxTextureRegistrySave RecvxTextureRegistrySave;
    RecvxTextureRegistrySave *recvx_texture_registry_save(RecvxTextureRegistryList *list);
    int recvx_texture_registry_save_ready(const RecvxTextureRegistrySave *saved);
    int recvx_texture_registry_suspend(RecvxTextureRegistrySave *saved);
    int recvx_texture_registry_restore(RecvxTextureRegistrySave *saved);
    /* ADV SetPvrInfo's format0/OrgColorType6 path, one prepared TEXNAME at a
     * time in source njLoadTexture order. Copies its surface into this same
     * registry; failed registration retains the list prefix and rejects replay. */
    int recvx_texture_registry_adv_append(RecvxTextureRegistryList *list,
        const unsigned char *tim2, size_t size);
    int recvx_texture_registry_list_release(RecvxTextureRegistryList *list);
    unsigned recvx_texture_registry_list_count(const RecvxTextureRegistryList *list);
    /* Source njSetTexture selection is consumed by bank writes/reads. A
     * successful list release revokes the selection; failure retains it. */
    int recvx_texture_registry_select(RecvxTextureRegistryList *list);
    int recvx_texture_registry_selected_bank(RecvxTextureRegistry *registry,
        unsigned slot, uint32_t *bank, int set_bank);
    int recvx_texture_registry_bank(RecvxTextureRegistryList *list, unsigned slot,
        uint32_t *bank, int set_bank);
    int recvx_texture_registry_view(const RecvxTextureRegistryList *list, unsigned slot,
        const unsigned char **data, size_t *size,
        const RecvxEffectRuntimeTexture **texture, uint32_t *bank);
    /* Reads the actual live TEXMEMLIST entry, including alias globalIndex.
     * Uses the same publication/surface/lifetime admission as registry_view. */
    int recvx_texture_registry_global_index(const RecvxTextureRegistryList *list,
        unsigned slot, uint32_t *gidx);
    /* Reads source Ps2TexLoad's normalized TIM2 ClampFlag from the published
     * RegistrySurface. No deferred OT or 2D path is implied. */
    int recvx_texture_registry_address_mode(const RecvxTextureRegistryList *list,
        unsigned slot, RecvxTextureAddressMode *mode);
    int recvx_texture_registry_decode(const RecvxTextureRegistryList *list, unsigned slot,
        const uint32_t *palette_words, const uint8_t *palette_known,
        unsigned char *rgba, size_t rgba_size, uint32_t *width, uint32_t *height);

    typedef struct RecvxEffectPaletteOwner {
        int32_t *dynamic_bank;
        uint32_t *words;
        uint8_t *known;
        uint32_t *game_flags;
        RecvxTextureRegistryList *registrations; /* NULL for isolated staging. */
    } RecvxEffectPaletteOwner;
    /* Borrow live source palbuf/SYS words; preserve accepted writes on failure.
     * The optional registration list retains its own prefix until retirement;
     * data, manifest and the palette-owner facade are not retained. */
    int recvx_effect_append_texture_stream_live(const unsigned char *data, size_t size,
        size_t cursor, RecvxEffectRuntimeManifest *manifest, RecvxEffectPaletteOwner *owner);



    /* Populate a bounded command view above the raw CNK streams. It retains
     * source offsets and selected scalar fields only; it never executes VU,
     * GIF, DMA or the 0x22 default-long payload. */
    int recvx_effect_build_cnk_view(const unsigned char *data, size_t size,
                                    RecvxEffectRuntimeManifest *manifest);

    typedef struct RecvxEffectRuntimeTextureView
    {
        const unsigned char *resource;
        size_t resource_size;
        size_t texture_index;
        const RecvxEffectRuntimeTexture *texture;
        const RecvxEffectRuntimePalette *palette;
        uint32_t runtime_identity;
        uint8_t palette_flag;
        uint8_t palette_bank;
        uint16_t palette_offset;
        uint8_t uploadable;
    } RecvxEffectRuntimeTextureView;

    /* Resolve one manifest texture without creating PS2 pointer-bearing
     * objects. The returned view borrows the resource and manifest storage. */
    int recvx_effect_runtime_texture_view(
        const unsigned char *data, size_t size,
        const RecvxEffectRuntimeManifest *manifest, size_t texture_index,
        size_t palette_index, RecvxEffectRuntimeTextureView *view);

    /* Decode only the source-confirmed indexed non-VQ lane. The palette flag
     * is reported through the view; flag=1 remains diagnostic CLUT data and is
     * not silently treated as a renderer upload. */
    int recvx_effect_runtime_decode_indexed(
        const unsigned char *data, size_t size,
        const RecvxEffectRuntimeManifest *manifest, size_t texture_index,
        size_t palette_index, unsigned char *rgba, size_t rgba_size);

    /* Checked direct-model TIM2: source alpha produces ClampFlag from Gindex
     * unless ClutChange takes its existing early return. No pixel mutation. */
    int recvx_effect_model_texture_address_mode(const RecvxTextureChunkView *chunk,
        RecvxTextureAddressMode *mode);

    /* Quantity atlas explicitly consumes a PLI palette even when its flag
     * suppresses TEXNAME upload. Uses the same original alpha on isolated bytes. */
    int recvx_effect_runtime_decode_source_palette(
        const unsigned char *data, size_t size,
        const RecvxEffectRuntimeManifest *manifest, size_t texture_index,
        size_t palette_index, unsigned char *rgba, size_t rgba_size);

    /* Check all PictFormat=5 records and their PLI ownership without allocating
     * pixels or claiming that the result is ready for the renderer. */
    int recvx_effect_runtime_validate_indexed(
        const unsigned char *data, size_t size,
        const RecvxEffectRuntimeManifest *manifest);

    /* Matches ps2_texture.c's gidx/bank packing, but returns a host integer
     * identity rather than storing the result in a pointer-sized texaddr. */
    uint32_t recvx_effect_texture_identity(uint32_t global_index, uint8_t bank);

    /* Stage source-confirmed ClutCopy/ClutCopy256 output in a host-owned
     * logical palette buffer. This models palette-buffer ownership only; it
     * does not emulate GS VRAM or texture upload. */
    int recvx_effect_runtime_stage_palette_banks(
        const unsigned char *data, size_t size,
        const RecvxEffectRuntimeManifest *manifest,
        RecvxEffectPaletteBankSnapshot *snapshot);
    /* Runtime palbuf values after Ps2CheckTextureAlpha, unlike the raw
     * diagnostic staging above. Input remains immutable. */
    int recvx_effect_runtime_stage_source_palettes(
        const unsigned char *data, size_t size,
        const RecvxEffectRuntimeManifest *manifest,
        RecvxEffectPaletteBankSnapshot *snapshot);

#ifdef __cplusplus
}
#endif

#endif
