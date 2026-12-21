#pragma once

#include <umbf/ext/image/utils.hpp>
#include "fwd.hpp"
#include "gpu_context.hpp"

namespace auik::detail
{
    struct atlas_allocation
    {
        u32 atlas_id = AUIK_INVALID_DRAW_DATA_ID;
        struct texture_id texture_id = AUIK_INVALID_TEXTURE_ID;
        amal::irect pixel_rect{};
        amal::rect uv_rect{};

        bool valid() const
        {
            return atlas_id != AUIK_INVALID_DRAW_DATA_ID && texture_id.handle != 0 && !amal::is_rect_empty(pixel_rect);
        }
    };

    struct atlas_page
    {
        u32 atlas_id = AUIK_INVALID_DRAW_DATA_ID;
        atlas_texture_resource texture{};
        umbf::image2d surface{};
        umbf::skyline_packer packer{};
        acul::vector<amal::irect> rects;
    };

    struct atlas_state
    {
        acul::vector<atlas_page *> pages;
        amal::ivec2 initial_size{256, 256};
        amal::ivec2 max_size{2048, 2048};
        i32 padding = 1;
        u32 next_atlas_id = 0;
    };

    bool init_atlas_state(atlas_state &state);
    void destroy_atlas_state(atlas_state &state);
    bool allocate_atlas_region(const umbf::image2d &image, atlas_allocation &out);
    bool allocate_atlas_regions(const acul::vector<umbf::image2d> &images, acul::vector<atlas_allocation> &out);
    texture_id get_atlas_texture(u32 atlas_id);
} // namespace auik::detail
