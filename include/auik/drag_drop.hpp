#pragma once

#include "widgets/widget.hpp"

namespace auik
{
    inline constexpr element_id AUIK_DROP_ID_EXTERNAL = make_element_id(UINT32_MAX);

    inline acul::span<const u64> external_offer()
    {
        const auto &types = detail::get_context().window_ctx->external_offer;
        return {types.data(), types.size()};
    }

    // Payload bytes are borrowed only during synchronous drop dispatch.
    inline detail::transfer_data external_drop() { return detail::get_context().window_ctx->external_drop; }

    inline u64 route_external_drop(detail::transfer_data payload)
    {
        auto &ctx = detail::get_context();
        const auto hit = ctx.hover_id;
        auto it = ctx.id_map.find(hit.widget_id);
        if (it == ctx.id_map.end()) return 0;
        drop_event event{};
        event.drag_id = AUIK_DROP_ID_EXTERNAL;
        event.drop_id = hit;
        const auto pos = ctx.io.mouse_pos;
        u64 type = 0;
        auto *target = resolve_event_target(it->second, event, [&](widget *candidate) {
            const auto &bounds = candidate->bounds();
            if (pos.x < bounds.offset.x || pos.y < bounds.offset.y ||
                pos.x >= bounds.offset.x + bounds.size.x || pos.y >= bounds.offset.y + bounds.size.y) return false;
            type = candidate->preferred_drop_type(external_offer());
            return type != 0;
        });
        if (!target || (payload.type && payload.type != type)) return 0;
        if (payload.type)
        {
            ctx.window_ctx->external_drop = payload;
            target->dispatch_drop(event.drag_id, hit);
            ctx.window_ctx->external_drop = {};
        }
        return type;
    }

    inline widget *resolve_drop_target(widget *hit, element_id source, element_id hit_id)
    {
        drop_event event{};
        event.drag_id = source;
        event.drop_id = hit_id;
        return resolve_event_target(hit, event);
    }
} // namespace auik
