#pragma once
#include "platform/pc/modern/app/room_object_present.h"
#include "platform/pc/modern/input/keyboard.h"
#include <array>
#include <iterator>
#include <cstdio>
#include <memory>
#include <new>

namespace recvx::story_cast {

// Donors contain immutable bind data only. Animation, placement and MASK
// deformation remain draw-local, including when two actors share one look.
struct Look {
    RecvxPlayerAppearance choice;
    std::unique_ptr<RecvxPlayerResource, decltype(&recvx_player_resource_destroy)>
        resource{nullptr, recvx_player_resource_destroy};
    RecvxPlayerHairObject part{};
    std::vector<TextureLease> body, head;
    RecvxNativeRoomGeometryCache geometry;

    explicit Look(RecvxPlayerAppearance selected) : choice(selected) {}

    template<class Model>
    static bool upload(QuadRenderer &renderer, const Model &model,
                       std::vector<TextureLease> &out)
    {
        if (!model.textures || !model.texture_count ||
            model.texture_count > QuadRenderer::movie_texture_slot - QuadRenderer::actor_texture_slot)
            return false;
        out.resize(model.texture_count);
        for (unsigned i = 0; i < model.texture_count; ++i) {
            const auto &t = model.textures[i];
            if (!renderer.texture_lease_create({t.info.width, t.info.height, t.rgba,
                    t.rgba_size, t.address_mode, t.info.global_index}, out[i])) return false;
        }
        return true;
    }

    // ID 12 has palms in the skin and no separate scripted hand objects.
    // Keep optional unarmed meshes independent of the live weapon owner.
    std::unique_ptr<RecvxWeaponResource, decltype(&recvx_weapon_resource_destroy)>
        unarmed{nullptr, recvx_weapon_resource_destroy};
    std::vector<TextureLease> palms[2];

    bool supports(bool need_palms) const {
        return !need_palms || (resource->appearance_skinned_hands & 3u) == 3u || unarmed != nullptr;
    }

    bool prepare(QuadRenderer &renderer, bool need_palms)
    {
        char error[192]{};
        RecvxPlayerResource *loaded = nullptr;
        const int status = recvx_monitor_create_npc_appearance(choice, &loaded, error, sizeof(error));
        resource.reset(loaded);
        if (status || !resource || !resource->model_count) {
            std::fprintf(stderr, "Native boundary failure: boundary=npc.appearance.asset look=%s status=%d reason=%s\n",
                recvx_player_appearance_name(choice), status, error);
            return false;
        }
        if (!supports(need_palms)) {
            RecvxWeaponResource *hands = nullptr;
            const unsigned profile = recvx_player_appearance_profile(choice, 0u);
            const int result = recvx_monitor_create_unarmed(profile, &hands, error, sizeof(error));
            unarmed.reset(hands);
            if (result || !unarmed) {
                std::fprintf(stderr, "Native boundary failure: boundary=npc.appearance.hands profile=%u status=%d reason=%s\n",
                    profile, result, error);
                return false;
            }
            for (unsigned side = 0; side < 2u; ++side) {
                if (resource->appearance_skinned_hands & (1u << side)) continue;
                const auto &hand = unarmed->hands[side];
                if (hand.model.object_count != 1u || !hand.pose || !hand.geometry ||
                    !hand.geometry->batch_count || !hand.node_flags.values || (hand.node_flags.values[0] & 8u) ||
                    !upload(renderer, hand, palms[side])) {
                    std::fprintf(stderr, "Native boundary failure: boundary=npc.appearance.palm profile=%u side=%u nodes=%u textures=%u\n",
                        profile, side, static_cast<unsigned>(hand.model.object_count), hand.texture_count);
                    return false;
                }
            }
        }
        const auto &model = resource->appearance_data || resource->cinematic_data ?
            resource->appearance : resource->models[0];
        if (!upload(renderer, model, body)) {
            std::fprintf(stderr, "Native boundary failure: boundary=npc.appearance.body textures=%u\n", model.texture_count);
            return false;
        }
        if (choice == RECVX_PLAYER_APPEARANCE_CLAIRE || choice == RECVX_PLAYER_APPEARANCE_CLAIRE_RACING ||
            choice == RECVX_PLAYER_APPEARANCE_WESKER) {
            const unsigned profile = recvx_player_appearance_profile(choice, 0u);
            const int installed = recvx_player_hair_install(resource.get(), profile, &part);
            if (installed || !upload(renderer, resource->models[4], head)) {
                std::fprintf(stderr, "Native boundary failure: boundary=npc.appearance.head status=%d\n", installed);
                return false;
            }
        }
        return true;
    }

    // Same scratch range and per-command SRV retention as room actors.
    static bool bind(QuadRenderer &renderer, const std::vector<TextureLease> &textures)
    {
        for (unsigned i = 0; i < textures.size(); ++i)
            if (!renderer.texture_lease_bind(textures[i], QuadRenderer::actor_texture_slot + i)) return false;
        return !textures.empty();
    }
};

// Per source actor, never per shared model. No borrowed matrices survive the draw.
struct Ponytail {
    RecvxRoomActorSourceIdentity owner{};
    RecvxStoryNpc role = RECVX_NPC_COUNT;
    RecvxPlayerHairMotion motion{};
    RecvxPlayerHairChain chain{};
    float root[16]{};
    uint32_t frame = 0;
    bool initialized = false, reset = false;
};

// One session spans room changes but ends on return to title or load.
// No room, player, script, or model-work pointer survives a synchronous draw.
class Session {
    inline static Session *active = nullptr;
    // The actor's own look keeps authored variants and scripted accessories.
    inline static constexpr RecvxPlayerAppearance original[] = {
        RECVX_PLAYER_APPEARANCE_STEVE, RECVX_PLAYER_APPEARANCE_CLAIRE,
        RECVX_PLAYER_APPEARANCE_ALFRED, RECVX_PLAYER_APPEARANCE_ALEXIA_DRESS,
        RECVX_PLAYER_APPEARANCE_RODRIGO, RECVX_PLAYER_APPEARANCE_WESKER,
        RECVX_PLAYER_APPEARANCE_CHRIS, RECVX_PLAYER_APPEARANCE_ALEXIA_FIRST_FORM
    };
    static_assert(std::size(original) == RECVX_NPC_COUNT);
    std::array<std::unique_ptr<Ponytail>, RECVX_ROOM_RUNTIME_MAX_ENEMIES> tails{};
    RecvxStoryCast choices{};
    std::array<std::shared_ptr<Look>, RECVX_NPC_COUNT> looks{};
public:
    Session() { active = this; }
    Session(const Session &) = delete;
    Session &operator=(const Session &) = delete;
    ~Session() { active = nullptr; }

    const RecvxStoryCast &installed() const { return choices; }

    bool apply(QuadRenderer &renderer, const RecvxStoryCast &requested)
    try {
        if (requested == choices) return true;
        decltype(looks) next{};
        for (unsigned i = 0; i < requested.size(); ++i) {
            const auto choice = requested[i];
            if (choice == RECVX_PLAYER_APPEARANCE_ORIGINAL || choice == original[i]) continue;
            // Plan the extra pair once even when another slot loads this look first.
            const bool need_palms = requested[RECVX_NPC_ALEXIA_FIRST_FORM] == choice &&
                choice != original[RECVX_NPC_ALEXIA_FIRST_FORM];
            for (const auto &old : looks)
                if (old && old->choice == choice && old->supports(need_palms)) { next[i] = old; break; }
            for (unsigned j = 0; !next[i] && j < i; ++j)
                if (next[j] && next[j]->choice == choice) next[i] = next[j];
            if (!next[i]) {
                next[i] = std::make_shared<Look>(choice);
                if (!next[i]->prepare(renderer, need_palms)) {
                    std::fprintf(stderr, "Native boundary failure: boundary=npc.appearance.prepare key=%s look=%s\n",
                        recvx_npc_keys[i], recvx_player_appearance_name(choice));
                    return false;
                }
            }
        }
        for (auto &tail : tails) {
            if (!tail) continue;
            if (next[tail->role] != looks[tail->role]) tail.reset();
        }
        looks.swap(next);
        choices = requested;
        return true;
    } catch (const std::bad_alloc &) {
        std::fprintf(stderr, "Native boundary failure: boundary=npc.appearance.prepare reason=allocation\n");
        return false;
    }

    static Ponytail *ponytail(const RecvxCinematicHeadView &head, const RecvxRoomRuntimeView &room)
    {
        if (!active || head.record >= room.enemy_count || head.record >= RECVX_ROOM_RUNTIME_MAX_ENEMIES ||
            !room.actor_source_valid[head.record]) return nullptr;
        const auto identity = room.actor_source_identity[head.record];
        if (!recvx_room_actor_graph_link_parent_valid(&room, identity, head.slot)) return nullptr;
        const auto role = recvx_monitor_story_npc(head.id);
        if (role == RECVX_NPC_COUNT || !head.npc || active->looks[role].get() != head.npc) return nullptr;
        auto &tail = active->tails[head.slot];
        if (!tail || tail->owner.room_generation != identity.room_generation ||
            tail->owner.slot_generation != identity.slot_generation || tail->role != role) {
            tail.reset(new (std::nothrow) Ponytail{});
            if (!tail) return nullptr;
            tail->owner = identity;
            tail->role = role;
        }
        return tail.get();
    }

    static Look *find(unsigned id)
    {
        if (!active) return nullptr;
        const auto role = recvx_monitor_story_npc(id);
        if (role == RECVX_NPC_COUNT) return nullptr;
        return active->looks[role].get();
    }
};

} // namespace recvx::story_cast
