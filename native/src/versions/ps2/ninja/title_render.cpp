#include "versions/ps2/ninja/title_render.h"
#include <algorithm>
#include <cmath>

namespace recvx
{
bool plan_title(const RecvxTitleFrame &frame, TitlePlan &plan)
{
    plan = {};
    auto fail = [&](const char *error)
    {
        plan.count = 0;
        plan.error = error;
        return false;
    };
    if (frame.error || !frame.count || frame.count > RECVX_TITLE_MAX_COMMANDS)
        return fail("Invalid Title frame");
    std::array<TitleSubmission, RECVX_TITLE_MAX_COMMANDS> pending;
    size_t transparent_count = 0;
    // CalcPs2ZbuffAB from original startup njClipZ(-2,-20000). Keep the
    // operation sequence in float32 (/fp:strict); no algebraic simplification.
    const float near_z = -2, far_z = -20000;
    const float a = (-65536.0f * near_z) / (far_z - near_z);
    const float b = (65536.0f * near_z * far_z) / (far_z - near_z);
    for (size_t i = 0; i < frame.count; ++i)
    {
        const auto &c = frame.commands[i];
        if (!std::isfinite(c.z) || c.z < 0 || c.z > (c.solid ? 2 : 1) || c.texture > 1 ||
            (c.solid != 0 && c.solid != 1) || (c.solid && c.transparent != 1) ||
            (c.transparent != 0 && c.transparent != 1) ||
            (c.requested_filter != 0 && c.requested_filter != 1))
            return fail("Unsupported Title state");
        const float lowest_z = c.solid ? -65534.0f : -65535.0f;
        float z = c.z ? -1.0f / c.z : lowest_z;
        z = std::max(z, lowest_z);
        const float depth = std::clamp(a + b / z, 0.0f, 65534.0f);
        const unsigned lower = static_cast<unsigned>(std::floor(depth)) >> 4;
        const unsigned upper = static_cast<unsigned>(std::ceil(depth)) >> 4;
        if (c.transparent && lower != upper)
            return fail("OT bucket depends on unverified EE float rounding");
        // VU FTOI4 truncation followed by packed XYZF2 dropping the low 4 bits.
        const uint16_t gs_z = static_cast<uint16_t>(static_cast<unsigned>(depth * 16) >> 4);
        TitleSubmission draw = {i, gs_z, static_cast<uint16_t>(lower)};
        if (c.transparent)
            pending[transparent_count++] = draw;
        else
            plan.draws[plan.count++] = draw;
    }
    std::stable_sort(pending.begin(), pending.begin() + transparent_count,
                     [](const TitleSubmission &a, const TitleSubmission &b)
                     { return a.bucket < b.bucket; });
    for (size_t i = 0; i < transparent_count; ++i)
        plan.draws[plan.count++] = pending[i];
    return true;
}

bool render_title(QuadRenderer &renderer, const RecvxTitleFrame &frame, TitlePlan &plan)
{
    if (!plan_title(frame, plan))
        return false;
    const float black[4] = {0, 0, 0, 0};
    if (!renderer.clear(black) || !renderer.finish_scene())
        return false;
    for (size_t i = 0; i < plan.count; ++i)
    {
        const auto &draw = plan.draws[i];
        const auto &c = frame.commands[draw.source];
        const auto &q = c.quad;
        const Quad quad = {q.x1, q.y1, q.x2, q.y2, q.u1, q.v1, q.u2, q.v2, {1, 1, 1, 1}};
        if (c.solid)
        {
            if (!renderer.draw_solid(quad, c.color, draw.depth))
                return false;
        }
        else if (!renderer.select_texture(c.texture) ||
                 !renderer.draw_title(quad, c.color, draw.depth, c.transparent != 0))
            return false;
    }
    return true;
}
} // namespace recvx
