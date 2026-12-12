#pragma once

#include <auik/widgets/widget.hpp>

namespace auik::detail
{
    // invalidating recorded commands can precede the first layout after session restore.
    inline amal::vec4 child_culling_rect(const widget &owner, const draw_ctx &ctx)
    {
        return ctx.reason & draw_reason_flags::invalidate ? amal::vec4{} : owner.content_clip_rect();
    }

    inline void draw_child_in_clip(widget *child, draw_ctx &ctx, const amal::vec4 &clip_rect)
    {
        if (!child) return;
        if (!child->visible() && !(ctx.reason & draw_reason_flags::invalidate)) return;
        if (ctx.reason & draw_reason_flags::invalidate)
        {
            draw_ctx child_ctx = ctx;
            child->draw_local(child_ctx);
            return;
        }
        if (ctx.reason & (draw_reason_flags::record | draw_reason_flags::full_redraw))
        {
            child->reset_external_draw_cull_state();
            draw_ctx child_ctx = ctx;
            child->draw_local(child_ctx);
            return;
        }
        if (child->should_skip_external_draw_update(clip_rect)) return;
        if (child->external_draw_culled())
        {
            draw_ctx invalidate_ctx = ctx;
            invalidate_ctx.reason |= draw_reason_flags::invalidate;
            child->draw_local(invalidate_ctx);
            child->mark_external_draw_invalidated();
            return;
        }
        draw_ctx child_ctx = ctx;
        child->draw_local(child_ctx);
    }
} // namespace auik::detail
