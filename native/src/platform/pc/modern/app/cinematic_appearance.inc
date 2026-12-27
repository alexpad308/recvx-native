/* Draw-local projection of an authored actor. The room retains its original
 * control, motion, MASK, attachments, collision, timing and retirement. */
struct RecvxCinematicDraw {
    std::unique_ptr<RecvxRoomFaceHierarchy> face;
    RecvxRoomFaceBuffers mouth{}, tongue{};
    std::vector<RecvxRoomSkinVertex> bind, tongue_source, tongue_result;
    std::array<uint32_t, RECVX_PLAYER_APPEARANCE_JOINTS> flags{};

    float scale = 1.0f;
    unsigned wrists[2]{UINT32_MAX, UINT32_MAX};

    struct MorphPose {
        RecvxRoomObjectWork work[RECVX_PLAYER_BODY_JOINTS];
        RecvxRoomObjectPose pose[RECVX_PLAYER_BODY_JOINTS];
        uint32_t visibility[RECVX_PLAYER_BODY_JOINTS];
    };
    std::unique_ptr<MorphPose> morph;

    bool sample_morph(const RecvxRoomActorMorphView &view, RecvxRoomEnemyModel &active,
        const RecvxRoomObjectWork *&work)
    {
        if (view.node_count != RECVX_PLAYER_BODY_JOINTS || !view.nodes || !work || !active.pose) return false;
        morph = std::make_unique<MorphPose>();
        for (unsigned i = 0; i < view.node_count; ++i) {
            const auto &node = view.nodes[i];
            if (!node.matrix) return false;
            morph->work[i] = work[i];
            std::copy_n(node.matrix, 16, morph->work[i].matrix);
            morph->pose[i] = active.pose[i];
            std::copy_n(node.angles, 3, morph->pose[i].angles);
            morph->visibility[i] = node.eval_flags;
        }
        active.node_flags = {view.node_count, morph->visibility};
        active.pose = morph->pose;
        work = morph->work;
        return true;
    }

    // SKIN stores vertices relative to one joint and blends rotations only.
    // Even a solved wrist cannot move a sleeve weighted entirely to the
    // forearm. Carry the residual along each segment, zero at its pivot.
    struct Segment {
        float axis[3]{}, residual[3]{};
        bool prepare(const float base[16], const float end[16],
                     const float start_bind[3], const float end_bind[3])
        {
            float length2 = 0.0f;
            for (unsigned k = 0; k < 3u; ++k) {
                axis[k] = end_bind[k] - start_bind[k];
                length2 += axis[k] * axis[k];
            }
            if (!std::isfinite(length2) || length2 <= 0.0f) return false;
            for (unsigned k = 0; k < 3u; ++k) {
                residual[k] = end[12u+k] - base[12u+k];
                for (unsigned j = 0; j < 3u; ++j) residual[k] -= base[4u*j+k] * axis[j];
            }
            for (float &v : axis) v /= length2;
            return true;
        }
    };

    bool fit_sleeves(const RecvxPlayerResource &player, const RecvxPlayerModel &target,
        const unsigned *active_node, const RecvxRoomObjectWork *matrices,
        const RecvxRoomSkinVertex *input, std::vector<RecvxRoomSkinVertex> &vertices) const
    {
        const bool rdx = player.appearance_data || player.cinematic_data;
        const auto &skin = *target.skin;
        Segment segments[RECVX_PLAYER_APPEARANCE_JOINTS]{};
        for (unsigned role : {7u, 8u, 11u, 12u}) {
            const unsigned start = rdx ? static_cast<unsigned>(player.appearance_target_nodes[role]) : role;
            const unsigned end = rdx ? static_cast<unsigned>(player.appearance_target_nodes[role+1u]) : role+1u;
            if (start >= skin.node_count || end >= skin.node_count ||
                !segments[start].prepare(matrices[active_node[start]].matrix,
                    matrices[active_node[end]].matrix, skin.origins[start], skin.origins[end])) return false;
        }
        for (size_t i = 0; i < vertices.size(); ++i) {
            const auto &v = input[i];
            const auto &segment = segments[v.packed_weight >> 24]; // validated by skin_evaluate
            const float t = std::clamp(v.position[0]*segment.axis[0] +
                v.position[1]*segment.axis[1] + v.position[2]*segment.axis[2], 0.0f, 1.0f);
            if (t == 0.0f) continue;
            for (unsigned k = 0; k < 3u; ++k) {
                vertices[i].position[k] += t * segment.residual[k];
                if (!std::isfinite(vertices[i].position[k])) return false;
            }
        }
        return true;
    }

    bool deform(const RecvxPlayerModel &target, const RecvxRoomDisplayedFace &displayed,
                char *error, size_t error_size)
    {
        if (!face->face_source || face->owned_work || face->owned_pose ||
            face->tooth_node >= face->count || face->tongue_node >= face->count ||
            face->eye_nodes[0] >= face->count || face->eye_nodes[1] >= face->count) return false;
        const auto offset = face->face_source - target.bind_vertices;
        if (offset < 0 || static_cast<size_t>(offset) >= target.skin->vertex_count) return false;
        bind.assign(target.bind_vertices, target.bind_vertices + target.skin->vertex_count);
        if (recvx_room_face_bind_buffers(&face->mask, face->face_source, bind.data() + offset,
                bind.size() - static_cast<size_t>(offset), &mouth, error, error_size)) return false;
        face->buffers = &mouth;
        uint32_t vertices = 0;
        if (recvx_room_face_tongue_source(&target.model, face.get(), nullptr, 0,
                &vertices, error, error_size) || !vertices) return false;
        tongue_source.resize(vertices);
        if (recvx_room_face_tongue_source(&target.model, face.get(), tongue_source.data(),
                tongue_source.size(), &vertices, error, error_size)) return false;
        tongue_result = tongue_source;
        tongue = {tongue_source.data(), tongue_result.data(), vertices, 1u};
        face->tongue_buffers = &tongue;
        if (!displayed.valid) return true;
        if (recvx_room_face_deform(face.get(), &displayed.parameters, error, error_size)) return false;
        // bhControlMask's four pivot writes use the target's own jaw and eyes.
        face->pose[7].angles[0] = face->pose[face->tooth_node].angles[0];
        face->pose[11].angles[0] = face->pose[face->tongue_node].angles[0];
        for (unsigned eye = 0; eye < 2u; ++eye)
            for (unsigned axis = 0; axis < 2u; ++axis) {
                const int32_t angle = face->pose[face->eye_nodes[eye]].angles[axis];
                if (angle == INT32_MIN) return false;
                face->pose[9u + 4u * eye].angles[axis] = -angle;
            }
        return true;
    }

    bool project(const RecvxPlayerResource &player, unsigned actor_id,
        const RecvxRoomDisplayedFace &displayed, RecvxRoomEnemyModel &active,
        bool &use_mask, const RecvxRoomObjectWork *&work, unsigned &count,
        RecvxRoomResourceView &view,
        std::vector<RecvxRoomObjectPose> &pose, std::vector<RecvxRoomObjectWork> &matrices,
        std::vector<RecvxRoomSkinVertex> &vertices, char *error, size_t error_size)
    {
        const bool rdx = player.appearance_data || player.cinematic_data;
        const auto &target = rdx ? player.appearance : player.models[0];
        const unsigned disk_count = target.model.object_count;
        if (!target.skin || !target.pose || !target.bind_vertices || !disk_count ||
            disk_count > flags.size() || !active.node_flags.values ||
            active.node_flags.count < active.object_count || !work) return false;
        const auto *source_face = use_mask ? active.face_hierarchy : nullptr;
        const auto *source_pose = source_face ? RECVX_ROOM_FACE_POSE(source_face) : active.pose;
        if (!source_pose || (source_face ? count != 31u :
            (count != 27u && count != 22u && !(count == 20u && actor_id == 47u)))) return false;
        const uint32_t *source_flags = source_face ? source_face->eval_flags : active.node_flags.values;
        const unsigned source_count = count;
        if (!active.skin || active.skin->node_count != active.object_count ||
            active.object_count != (source_face ? 27u : source_count) ||
            target.skin->node_count != disk_count || target.skin->bone_count != disk_count ||
            (!rdx && disk_count != RECVX_PLAYER_BODY_JOINTS) ||
            !recvx::cinematic_rig::scale_for(*active.skin, active.skin_vertices, target, scale))
            return false;
        for (unsigned disk = 0; disk < disk_count; ++disk) {
            RecvxMldObjectView object{};
            if (recvx_effect_mld_object(&target.model, disk, &object)) return false;
            flags[disk] = object.eval_flags;
        }
        if (player.cinematic_face) {
            if (disk_count != 27u || player.cinematic_face->count != 31u) return false;
            face = std::make_unique<RecvxRoomFaceHierarchy>(*player.cinematic_face);
            if (!deform(target, displayed, error, error_size)) return false;
        }
        const unsigned nodes = face ? face->count : disk_count;
        const auto *rest = face ? face->pose : target.pose;
        pose.assign(rest, rest + nodes);
        matrices.resize(nodes);

        // Map active nodes to disk bind origins on both sides of MASK.
        // A short rig can skip clavicles or have extra thigh weight pivots.
        constexpr unsigned body_parent[RECVX_PLAYER_BODY_JOINTS] = {
            0,0,1,2,3,4, 3,6,7,8, 3,10,11,12, 1,14,15,16, 1,18,19,20
        };
        unsigned active_node[RECVX_PLAYER_APPEARANCE_JOINTS]{};
        unsigned sampled[RECVX_PLAYER_APPEARANCE_JOINTS]{};
        float offsets[RECVX_PLAYER_APPEARANCE_JOINTS][3]{};
        for (unsigned node = 0; node < nodes; ++node) {
            const unsigned disk = face ? face->source_nodes[node] : node;
            if (disk >= disk_count) return false;
            const int mapped = rdx ? player.appearance_source_nodes[disk] : static_cast<int>(disk);
            if (mapped < 0) {
                if (!face || node < 6u || node > 14u) return false;
                if (source_face) face->eval_flags[node] |= source_flags[node] & 8u;
                else face->eval_flags[node] |= source_flags[1] & 8u;
                continue;
            }
            const unsigned role = static_cast<unsigned>(mapped);
            if (role >= RECVX_PLAYER_BODY_JOINTS) return false;
            // ID47 lacks toes. bhCalcTree will evaluate them from the fitted ankles.
            if (source_count == 20u && (role == 17u || role == 21u)) continue;
            unsigned from = role;
            if (role >= 6u && source_count > 22u) from += source_count - 22u;
            if (role >= 18u && source_count == 20u) --from;
            if (from >= source_count) return false;
            active_node[disk] = node;
            sampled[disk] = from;
            matrices[node] = work[from];
            matrices[node].flags |= 1u;
            std::copy_n(source_pose[from].angles, 3, pose[node].angles);
            if (node) {
                const unsigned parent = rdx ? player.appearance_parents[disk] : body_parent[role];
                if (parent >= disk || active_node[parent] >= node) return false;
                const unsigned base = sampled[parent];
                const unsigned src = source_face ? source_face->source_nodes[from] : from;
                const unsigned src_parent = source_face ? source_face->source_nodes[base] : base;
                if (src >= active.object_count || src_parent >= active.object_count) return false;
                auto *delta = offsets[disk];
                recvx::cinematic_rig::shift(delta, offsets[parent], work[base].matrix,
                    *active.skin, src, src_parent, *target.skin, disk, parent, scale);

                // Keep ankle contact relative to the new sole height. Let the
                // toe follow the fitted ankle and distribute travel at the knee.
                if (role == 16u || role == 20u) {
                    const float sole = scale * target.skin->origins[disk][1] - active.skin->origins[src][1];
                    auto *middle = matrices[active_node[parent]].matrix;
                    for (unsigned axis = 0; axis < 3u; ++axis) {
                        const float contact = work[from].matrix[4u+axis] * sole;
                        middle[12u+axis] += 0.5f * (contact - delta[axis]);
                        delta[axis] = contact;
                    }
                }
                for (unsigned axis = 0; axis < 3u; ++axis)
                    matrices[node].matrix[12u+axis] += delta[axis];
                // A separate hand or prop still uses the source wrist. Solve
                // both segments together and update SKIN's inverse rotations.
                if (role == 9u || role == 13u) {
                    wrists[(role - 9u) / 4u] = node;
                    const unsigned upper = rdx ? player.appearance_parents[parent] : role - 2u;
                    if (upper >= parent) return false;
                    const unsigned pivot = rdx ? player.appearance_parents[upper] : body_parent[upper];
                    if (pivot >= upper) return false;
                    const unsigned shoulder = active_node[upper], elbow = active_node[parent];
                    auto *arm = matrices[shoulder].matrix;
                    auto *forearm = matrices[elbow].matrix;
                    auto *hand = matrices[node].matrix;
                    if (recvx_player_arm_follow(arm, forearm, hand, work[from].matrix + 12) ||
                        recvx_player_local_angles(matrices[active_node[pivot]].matrix, arm, pose[shoulder].angles) ||
                        recvx_player_local_angles(arm, forearm, pose[elbow].angles) ||
                        recvx_player_local_angles(forearm, hand, pose[node].angles)) return false;
                } else if (rdx && player.appearance_source_nodes[parent] != static_cast<int>(body_parent[role]) &&
                    recvx_player_local_angles(matrices[active_node[parent]].matrix,
                        matrices[node].matrix, pose[node].angles)) return false;
            }
            if (role == 1u) {
                if (face) face->eval_flags[node] |= source_flags[from] & 8u;
                else flags[disk] |= source_flags[from] & 8u;
            }
        }
        // Solve with unit bases first. Scale locked world bases once, then
        // let bhCalcTree propagate the scale to facial parts and missing toes.
        for (auto &joint : matrices)
            if (joint.flags & 1u) recvx::cinematic_rig::scale_basis(joint.matrix, scale);
        const auto *input = face ? bind.data() : target.bind_vertices;
        vertices.resize(target.skin->vertex_count);
        if (recvx_room_calc_tree_ordered(pose.data(), nodes, matrices.data(), nullptr, error, error_size) ||
            recvx_room_skin_evaluate(target.skin, input,
                pose.data(), matrices.data(), nodes, face ? 1 : 0, active.skinned_origin,
                vertices.data(), vertices.size(), error, error_size) ||
            !fit_sleeves(player, target, active_node, matrices.data(), input, vertices)) return false;

        view.model = target.model;
        view.data = target.model.data;
        view.size = target.model.size;
        active.object_count = target.model.object_count;
        active.status = target.model.status;
        active.skin = target.skin;
        active.face_hierarchy = face.get();
        active.node_flags = {disk_count, flags.data()};
        work = matrices.data();
        count = nodes;
        use_mask = face != nullptr;
        return true;
    }
};
