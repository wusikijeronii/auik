#pragma once

#include <acul/scalars.hpp>
#include <amal/rect.hpp>
#include <amal/vector.hpp>

namespace auik
{
    struct viewport;
    using PFN_sync_viewport = void (*)(viewport *);

    struct viewport
    {
        amal::rect rect{};
        u16 clip_id = 0xFFFFu;
        f32 clip_depth = 0.0f;
        PFN_sync_viewport sync_viewport = nullptr;
        bool fit_content = true;
    };

    struct viewport_group final : viewport
    {
        viewport *left = nullptr;
        viewport *right = nullptr;
        viewport *top = nullptr;
        viewport *bottom = nullptr;
    };
} // namespace auik
