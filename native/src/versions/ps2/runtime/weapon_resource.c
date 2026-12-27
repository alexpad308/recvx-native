#include "versions/ps2/runtime/weapon_resource.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t word(const unsigned char *data)
{
    return (uint32_t)data[0] | (uint32_t)data[1] << 8 |
        (uint32_t)data[2] << 16 | (uint32_t)data[3] << 24;
}

static int fail(char *error, size_t size, const char *message, int result)
{
    if (error && size) snprintf(error, size, "%s", message);
    return result;
}

void recvx_weapon_resource_destroy(RecvxWeaponResource *resource)
{
    if (!resource) return;
    for (unsigned hand = 0; hand < 2; ++hand)
    {
        RecvxWeaponHand *h = &resource->hands[hand];
        recvx_model_textures_destroy(h->textures, h->texture_count);
        free(h->geometry);
        free(h->material_data);
        free(h->model_data);
        free(h->node_flags.values);
        free(h->work);
        free(h->pose);
    }
    free(resource->scope_atlas.rgba);
    free(resource->shared_motion_data);
    free(resource->data);
    free(resource);
}

static int section(RecvxWeaponResource *r, size_t *cursor, int aligned,
    uint32_t *offset, uint32_t *bytes)
{
    if (*cursor > r->size || r->size - *cursor < 4) return RECVX_ROOM_TRUNCATED;
    uint32_t size = word(r->data + *cursor);
    *cursor += 4;
    if (aligned && (size & 0x80000000u))
    {
        size &= 0x7fffffffu;
        /* Source load base is 64-byte aligned. Offsets are aligned instead
         * of deriving a PS2 address from the host heap pointer. */
        *cursor = (*cursor + 63u) & ~(size_t)63u;
    }
    if (*cursor > r->size || size > r->size - *cursor) return RECVX_ROOM_TRUNCATED;
    *offset = (uint32_t)*cursor;
    *bytes = size;
    *cursor += size;
    return RECVX_ROOM_OK;
}

static int model_create(RecvxWeaponResource *r, RecvxWeaponHand *hand,
    uint32_t size, char *error, size_t error_size)
{
    if (!size) return RECVX_ROOM_OK;
    if (recvx_effect_parse_mld(r->data + hand->model_offset, size, &hand->model) ||
        !hand->model.object_count || hand->model.object_count > 256)
        return fail(error, error_size, "weapon MLD header invalid", RECVX_ROOM_BAD_MODEL);
    hand->model_data = malloc(hand->model.size);
    hand->material_data = malloc(hand->model.size);
    if (!hand->model_data || !hand->material_data)
        return fail(error, error_size, "weapon model/material allocation failed", RECVX_ROOM_REQUIRED);
    memcpy(hand->model_data, hand->model.data, hand->model.size);
    memcpy(hand->material_data, hand->model_data, hand->model.size);
    hand->model.data = hand->model_data;
    const unsigned count = hand->model.object_count;
    hand->pose = calloc(count, sizeof(*hand->pose));
    hand->work = calloc(count, sizeof(*hand->work));
    hand->geometry = calloc(count, sizeof(*hand->geometry));
    hand->node_flags.values = calloc(count, sizeof(*hand->node_flags.values));
    hand->node_flags.count = count;
    if (!hand->pose || !hand->work || !hand->geometry || !hand->node_flags.values)
        return fail(error, error_size, "weapon node allocation failed", RECVX_ROOM_REQUIRED);
    int result = recvx_room_model_pose(&hand->model, hand->pose, count, error, error_size);
    if (result) return result;
    RecvxRoomResourceView view = {0};
    view.data = r->data;
    view.size = r->size;
    view.model = hand->model;
    for (unsigned i = 0; i < count; ++i)
    {
        RecvxMldObjectView object;
        if (recvx_effect_mld_object(&hand->model, i, &object))
            return fail(error, error_size, "weapon model link invalid", RECVX_ROOM_BAD_MODEL);
        hand->node_flags.values[i] = object.eval_flags;
        if (object.model_offset == UINT32_MAX) continue;
        result = recvx_room_decode_geometry(&view, i, &hand->geometry[i], error, error_size);
        if (result) return result;
    }
    return RECVX_ROOM_OK;
}

static int textures_create(RecvxWeaponResource *r, RecvxWeaponHand *hand,
    char *error, size_t error_size)
{
    if (!hand->texture_bytes) return RECVX_ROOM_OK;
    if (!hand->model.data)
        return fail(error, error_size, "weapon texture requires retained previous model", RECVX_ROOM_REQUIRED);
    return recvx_model_textures_create(&hand->model, r->data, r->size,
        hand->texture_offset, hand->texture_bytes, &hand->textures,
        &hand->texture_count, error, error_size);
}

/* Section layout is shared by full equipment and partial donor reads.
 * Model realization is deferred to the owner that actually installs a hand. */
static int weapon_sections(RecvxWeaponResource *resource, uint32_t model_size[2])
{
    size_t cursor = 0;
    for (unsigned i = 0; i < 2u; ++i) {
        RecvxWeaponHand *hand = &resource->hands[i];
        int result = section(resource, &cursor, 0, &hand->model_offset, &model_size[i]);
        if (!result) result = section(resource, &cursor, 1, &hand->texture_offset, &hand->texture_bytes);
        if (result) return result;
    }
    return section(resource, &cursor, 0, &resource->motion_offset, &resource->motion_bytes);
}

int recvx_weapon_resource_create(const unsigned char *data, size_t size,
    RecvxWeaponResource **output, char *error, size_t error_size)
{
    if (error && error_size) *error = 0;
    if (!data || !output || *output || size < 20 || size > 16u * 1024u * 1024u)
        return fail(error, error_size, "invalid weapon resource arguments", RECVX_ROOM_BAD_ARGUMENT);
    RecvxWeaponResource *r = calloc(1, sizeof(*r));
    if (!r) return RECVX_ROOM_REQUIRED;
    r->data = malloc(size);
    if (!r->data) { free(r); return RECVX_ROOM_REQUIRED; }
    memcpy(r->data, data, size);
    r->size = size;
    uint32_t model_size[2];
    int result = weapon_sections(r, model_size);
    if (result) goto failed;
    for (unsigned i = 0; i < 2; ++i)
    {
        RecvxWeaponHand *hand = &r->hands[i];
        result = model_create(r, hand, model_size[i], error, error_size);
        if (!result) result = textures_create(r, hand, error, error_size);
        if (result) goto failed;
    }
    if (r->motion_bytes)
    {
        RecvxRoomResourceView view = {0};
        view.data = r->data;
        view.size = size;
        result = recvx_room_motion_bank(&view, r->motion_offset,
            r->motion_offset + r->motion_bytes, &r->motion, error, error_size);
        if (result) goto failed;
        if (r->motion.slot_count > RECVX_ROOM_MOTION_SLOTS - 100u)
        {
            result = fail(error, error_size, "weapon motion exceeds player slots from 100", RECVX_ROOM_BAD_CHUNK);
            goto failed;
        }
    }
    *output = r;
    return RECVX_ROOM_OK;
failed:
    if (error && error_size && !*error) snprintf(error, error_size, "weapon section truncated or allocation failed");
    recvx_weapon_resource_destroy(r);
    return result;
}

int recvx_weapon_resource_fill_steve(RecvxWeaponResource *resource,
    unsigned char *data, size_t size, unsigned weapon, char *error, size_t error_size)
{
    if (!resource || !data || size < 20u || size > 16u * 1024u * 1024u ||
        (weapon != 6u && weapon != 13u && weapon != 20u))
        return fail(error, error_size, "Steve weapon donor arguments", RECVX_ROOM_BAD_ARGUMENT);
    if (weapon == 20u ? resource->hands[0].model.data || resource->hands[0].texture_bytes :
        resource->shared_motion_data || resource->motion.loaded_count)
        return fail(error, error_size, "Steve weapon donor target occupied", RECVX_ROOM_BAD_ARGUMENT);
    RecvxWeaponResource *donor = calloc(1, sizeof(*donor));
    if (!donor) return RECVX_ROOM_REQUIRED;
    donor->data = data;
    donor->size = size;
    uint32_t model_size[2];
    int result = weapon_sections(donor, model_size);
    if (result) goto done;
    if (weapon == 20u) {
        /* The original male launcher shares this right-hand assembly.
         * Keep its PF3 and ch03 texture slots with the mesh. */
        RecvxWeaponHand *right = &donor->hands[0];
        result = model_create(donor, right, model_size[0], error, error_size);
        if (!result) result = textures_create(donor, right, error, error_size);
        if (result) goto done;
        if (right->model.object_count != 4u || right->texture_count != 2u ||
            right->textures[0].info.global_index != 30110u ||
            right->textures[1].info.global_index != 421u) {
            result = fail(error, error_size, "Steve rocket right-hand donor layout", RECVX_ROOM_BAD_MODEL);
            goto done;
        }
        resource->hands[0] = *right;
        memset(right, 0, sizeof(*right));
        goto done;
    }
    RecvxRoomResourceView view = {0};
    view.data = donor->data;
    view.size = size;
    if (!donor->motion_bytes ||
        (result = recvx_room_motion_bank(&view, donor->motion_offset,
            donor->motion_offset + donor->motion_bytes, &donor->motion, error, error_size)) ||
        donor->motion.slot_count <= 16u || donor->motion.slot_count > RECVX_ROOM_MOTION_SLOTS - 100u) {
        if (!result) result = fail(error, error_size, "Steve weapon donor motion extent", RECVX_ROOM_BAD_CHUNK);
        goto done;
    }
    for (unsigned i = 0; i < donor->motion.slot_count; ++i) {
        const RecvxRoomMotionWork *slot = &donor->motion.slots[i];
        if (slot->data && slot->object_count != 22u) {
            result = fail(error, error_size, "Steve weapon donor joint count", RECVX_ROOM_BAD_MODEL);
            goto done;
        }
    }
    if (!donor->motion.slots[0].data || !donor->motion.slots[4].data ||
        !donor->motion.slots[9].data || !donor->motion.slots[14].data ||
        !donor->motion.slots[16].data || (weapon == 6u && !donor->motion.slots[1].data)) {
        result = fail(error, error_size, "Steve weapon donor required clips missing", RECVX_ROOM_BAD_CHUNK);
        goto done;
    }
    if (weapon == 13u) {
        RecvxWeaponHand *right = &donor->hands[0];
        if (resource->hands[0].texture_count != 2u ||
            recvx_effect_parse_mld(donor->data + right->model_offset, model_size[0], &right->model)) {
            result = fail(error, error_size, "Steve MR7 scope donor model", RECVX_ROOM_BAD_MODEL);
            goto done;
        }
        result = textures_create(donor, right, error, error_size);
        if (result) goto done;
        if (right->texture_count != 3u || right->textures[2].info.width != 128u ||
            right->textures[2].info.height != 128u) {
            result = fail(error, error_size, "Steve MR7 scope donor texture", RECVX_ROOM_BAD_CHUNK);
            goto done;
        }
        resource->scope_atlas = right->textures[2];
        memset(&right->textures[2], 0, sizeof(right->textures[2]));
    }
    resource->motion = donor->motion;
    resource->motion_offset = donor->motion_offset;
    resource->motion_bytes = donor->motion_bytes;
    resource->shared_motion_data = donor->data;
    donor->data = NULL;
done:
    if (result) donor->data = NULL; /* The caller still owns a rejected input. */
    recvx_weapon_resource_destroy(donor);
    return result;
}
