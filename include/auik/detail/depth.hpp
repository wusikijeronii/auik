#pragma once

#include "context.hpp"

namespace auik::detail
{
    AUIK_EXPORT void acquire_global_depth(global_depth_allocation &allocation);
    AUIK_EXPORT void release_global_depth(global_depth_allocation &allocation);
    AUIK_EXPORT void raise_global_depth(global_depth_allocation &allocation);
    amal::vec2 depth_slice(const amal::vec2 &base, u32 index, u32 count);
    inline amal::vec2 depth_background_range(const amal::vec2 &r) { return depth_slice(r, 0u, 3u); }
    inline amal::vec2 depth_work_range(const amal::vec2 &r) { return depth_slice(r, 1u, 3u); }
    inline amal::vec2 depth_foreground_range(const amal::vec2 &r) { return depth_slice(r, 2u, 3u); }
    amal::vec2 normalize_depth_range(const amal::vec2 &src);
    amal::vec2 get_root_depth_zone_range(enum depth_zone zone);
    AUIK_EXPORT amal::vec2 global_depth_range(u32 index);
    AUIK_EXPORT void assign_next_depth(const amal::vec2 &parent_range, amal::vec2 &dst_range);

    struct depth_cursor
    {
        amal::vec2 range{0.0f, 1.0f};
        u32 slots = 1u;
        u32 used = 0u;

        depth_cursor() = default;
        depth_cursor(const amal::vec2 &range, u32 slots) : range(range), slots(slots ? slots : 1u) {}

        amal::vec2 next(u32 requirement = 1u)
        {
            requirement = requirement ? requirement : 1u;
            if (used >= slots) return {range.y, range.y};
            const u32 begin = used;
            const u32 end = (used + requirement < slots) ? used + requirement : slots;
            used = end;

            const f32 span = range.y - range.x;
            const f32 step = span / static_cast<f32>(slots);
            return {range.x + step * static_cast<f32>(begin), range.x + step * static_cast<f32>(end)};
        }

        amal::vec2 shared() const { return range; }
    };

    inline f32 next_depth(const amal::vec2 &parent_range)
    {
        amal::vec2 next_range{};
        assign_next_depth(parent_range, next_range);
        return (next_range.x + next_range.y) * 0.5f;
    }
} // namespace auik::detail
