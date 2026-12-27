#pragma once
#include "platform/pc/modern/renderer/d3d11/quad.h"
#include <algorithm>

/* Native menu enhancement shared by item inspection and computer Easy previews.
 * Inputs are already in positive-Z camera space. Keep authored key lights and
 * material tint; a neutral floor/fill makes rotating backs readable. Never use
 * this policy for world actors, UI sprites, fog or source gameplay light state. */
inline void recvx_native_model_preview_lighting(recvx::RoomLighting &light)
{
    for (unsigned axis = 0; axis < 3u; ++axis)
        light.ambient[axis] = (std::max)(light.ambient[axis], 0.65f);
    light.has_item_light = true;
    light.item_direction[0] = 0.0f;
    light.item_direction[1] = 0.0f;
    light.item_direction[2] = -1.0f;
    for (unsigned axis = 0; axis < 3u; ++axis)
        light.item_rgb[axis] = 0.30f;
}
