#pragma once

#include <acul/scalars.hpp>

namespace auik
{
    constexpr u32 AUIK_INVALID_DRAW_DATA_ID = 0xFFFFFFFFu;

    struct texture_flags
    {
        enum enum_type : u32
        {
            none = 0,
            linear = 0x02,
            mono = 0x04
        };
    };

    struct texture_id
    {
        u64 handle = 0;
        u32 bind_slot = AUIK_INVALID_DRAW_DATA_ID;
        u32 flags = texture_flags::none;
    };

    constexpr texture_id AUIK_INVALID_TEXTURE_ID{};

    struct draw_data_id
    {
        u32 render_id = AUIK_INVALID_DRAW_DATA_ID;
        u32 hit_id = AUIK_INVALID_DRAW_DATA_ID;
    };

    namespace detail
    {
        inline bool has_render_record(const draw_data_id &draw_id)
        { return draw_id.render_id != AUIK_INVALID_DRAW_DATA_ID; }
    } // namespace detail
} // namespace auik
