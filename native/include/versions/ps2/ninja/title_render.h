#ifndef RECVX_TITLE_RENDER_H
#define RECVX_TITLE_RENDER_H
#include "platform/pc/modern/renderer/d3d11/quad.h"
#include "versions/ps2/ninja/title_draw.h"
#include <array>

namespace recvx
{
struct TitleSubmission
{
    size_t source;
    uint16_t depth, bucket;
};
struct TitlePlan
{
    std::array<TitleSubmission, RECVX_TITLE_MAX_COMMANDS> draws;
    size_t count = 0;
    const char *error = nullptr;
};

// Explicit startup near/far=-2/-20000, ALPHA=0x44, use_pt/ice flags zero.
// Rejects depths whose bucket depends on unresolved EE conversion rounding.
// Requires a complete isolated frame: immediate opaque, then stable OT flush.
bool plan_title(const RecvxTitleFrame &frame, TitlePlan &plan);
bool render_title(QuadRenderer &renderer, const RecvxTitleFrame &frame, TitlePlan &plan);
} // namespace recvx
#endif
