#pragma once
#include <cmath>
#include "versions/ps2/runtime/player_resource.h"

namespace recvx::cinematic_rig {

// Only the immutable, converted body mesh enters the stature measurement.
// Exclude the moving face, props, separate hair and temporary pose matrices.
inline bool stature(const RecvxRoomSkinView &skin, const RecvxRoomSkinVertex *vertices,
    float &height)
{
    if (!vertices || !skin.vertex_count || !skin.bone_count || skin.bone_count > 256u) return false;
    float low = 0.0f, high = 0.0f;
    for (unsigned i = 0; i < skin.vertex_count; ++i) {
        const auto &v = vertices[i];
        const unsigned bone = v.packed_weight >> 24;
        if (bone >= skin.bone_count || skin.bone_nodes[bone] >= 256u) return false;
        const float y = skin.origins[skin.bone_nodes[bone]][1] + v.position[1];
        if (!std::isfinite(y)) return false;
        if (!i || y < low) low = y;
        if (!i || y > high) high = y;
    }
    height = high - low;
    return std::isfinite(height) && height > 0.0f;
}

inline bool scale_for(const RecvxRoomSkinView &source, const RecvxRoomSkinVertex *vertices,
    const RecvxPlayerModel &target, float &scale)
{
    float original, replacement;
    if (!target.skin || !stature(source, vertices, original) ||
        !stature(*target.skin, target.bind_vertices, replacement)) return false;
    scale = original / replacement;
    return std::isfinite(scale) && scale > 0.0f;
}

inline void scale_basis(float matrix[16], float scale)
{
    for (unsigned column = 0; column < 3u; ++column)
        for (unsigned axis = 0; axis < 3u; ++axis)
            matrix[4u*column+axis] *= scale;
}

// World-space displacement from the sampled actor to the displayed rig.
// Skin origins are absolute in bind space. Use only the difference between
// parent-relative offsets, so authored translation and root travel survive.
inline void shift(float out[3], const float inherited[3], const float basis[16],
    const RecvxRoomSkinView &source, unsigned from, unsigned from_parent,
    const RecvxRoomSkinView &target, unsigned disk, unsigned parent, float scale)
{
    for (unsigned axis = 0; axis < 3u; ++axis) {
        out[axis] = inherited[axis];
        for (unsigned k = 0; k < 3u; ++k) {
            const float local = target.origins[disk][k] - target.origins[parent][k];
            const float original = source.origins[from][k] - source.origins[from_parent][k];
            out[axis] += basis[4u*k + axis] * (scale * local - original);
        }
    }
}

// Script-driven model 4 may be submitted before the actor. The four
// principals and racing Claire share the first six joints, even with MASK.
// Scale the prepared tree around its attachment, retaining ponytail dynamics.
inline bool place_head_part(const RecvxPlayerResource &player, const RecvxPlayerHairObject &part,
    RecvxPlayerModel &body, RecvxRoomObjectWork (&local)[RECVX_PLAYER_APPEARANCE_JOINTS], float &scale)
{
    RecvxPlayerHairParent parent{};
    const auto &target = player.cinematic_data ? player.appearance : player.models[0];
    if (!part.model_ready || body.model.object_count != (part.id == 1212u ? 1u : 4u) ||
        !target.skin || target.skin->node_count < 6u || recvx_player_hair_parent(&player, &part, &parent) ||
        !parent.skin || parent.skin->node_count < 6u || parent.count < 6u ||
        !scale_for(*parent.skin, parent.bind_vertices, target, scale)) return false;

    float offsets[6][3]{};
    for (unsigned j = 1; j < 6u; ++j)
        shift(offsets[j], offsets[j-1], parent.work[j-1].matrix,
            *parent.skin, j, j-1, *target.skin, j, j-1, scale);
    for (unsigned j = 0; j < body.model.object_count; ++j) {
        local[j] = body.work[j];
        scale_basis(local[j].matrix, scale);
        for (unsigned axis = 0; axis < 3u; ++axis) {
            const float origin = parent.work[5].matrix[12u+axis];
            float &point = local[j].matrix[12u+axis];
            point = origin + offsets[5][axis] + scale * (point - origin);
        }
    }
    body.work = local;
    return true;
}

} // namespace recvx::cinematic_rig
