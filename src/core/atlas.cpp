#include <acul/cstddef.hpp>
#include <acul/utility.hpp>
#include <auik/detail/atlas.hpp>
#include <auik/detail/context.hpp>

namespace auik::detail
{
    namespace
    {
        static void destroy_page(atlas_page &page, gpu_context *gpu_ctx)
        {
            destroy_atlas_texture(gpu_ctx, &page.texture);
            acul::release(page.surface.pixels);
            page.surface.pixels = nullptr;
            page.surface.width = 0;
            page.surface.height = 0;
            page.surface.channels.clear();
            page.texture = {};
        }

        static bool init_surface(umbf::image2d &surface, const amal::ivec2 &size, umbf::image_format format,
                                 u32 channel_count)
        {
            surface.width = static_cast<u32>(size.x);
            surface.height = static_cast<u32>(size.y);
            surface.format = format;
            surface.channels.clear();
            static constexpr const char *channel_names[] = {"r", "g", "b", "a"};
            for (u32 i = 0; i < channel_count && i < 4u; ++i) surface.channels.push_back(channel_names[i]);
            auto clear_pixel = umbf::make_clear_pixel(surface.format, surface.channels.size());
            umbf::fill_color_pixels(clear_pixel.get(), surface);
            return surface.pixels != nullptr;
        }

        static bool is_atlas_compatible_image(const umbf::image2d &image)
        {
            return image.pixels != nullptr && image.width > 0 && image.height > 0 &&
                   image.format.type == umbf::image_type::uint && image.format.bytes_per_channel == 1 &&
                   (image.channels.size() == 1 || image.channels.size() == 4);
        }

        static bool pack_region(atlas_page &page, amal::irect &rect, const amal::ivec2 &max_size)
        {
            if (page.packer.pack_rect(rect)) return true;

            auto &surface = page.surface;
            const amal::ivec2 old_size{static_cast<i32>(surface.width), static_cast<i32>(surface.height)};
            if (old_size == max_size) return false;
            auto packer = page.packer;
            auto size = old_size;
            while (size.x < max_size.x || size.y < max_size.y)
            {
                size.x = amal::min(size.x * 2, max_size.x);
                size.y = amal::min(size.y * 2, max_size.y);
                if (!packer.grow(size)) return false;
                if (!packer.pack_rect(rect)) continue;

                umbf::image2d grown;
                if (!init_surface(grown, size, surface.format, static_cast<u32>(surface.channels.size()))) return false;
                umbf::copy_pixels_to_area(surface, grown, {{0, 0}, old_size});
                acul::release(surface.pixels);
                surface = acul::move(grown);
                page.packer = acul::move(packer);
                return true;
            }
            return false;
        }

        static bool upload_full_page(atlas_page &page, gpu_context *gpu_ctx)
        {
            if (!page.texture.handle || page.texture.width != page.surface.width ||
                page.texture.height != page.surface.height)
                return create_atlas_texture(gpu_ctx, &page.texture, page.surface);
            return upload_atlas_texture(gpu_ctx, &page.texture, page.surface, page.surface.width, page.surface.height,
                                        0, 0);
        }

        static atlas_page *find_page(atlas_state &state, u32 atlas_id)
        {
            for (auto *page : state.pages)
            {
                if (!page || page->atlas_id != atlas_id) continue;
                return page;
            }
            return nullptr;
        }

        static atlas_page *create_page(atlas_state &state, const amal::ivec2 &required_size, gpu_context *gpu_ctx,
                                       umbf::image_format format, u32 channel_count)
        {
            amal::ivec2 page_size = state.initial_size;
            while ((page_size.x < required_size.x || page_size.y < required_size.y) &&
                   (page_size.x < state.max_size.x || page_size.y < state.max_size.y))
            {
                if (page_size.x < required_size.x) page_size.x = amal::min(page_size.x * 2, state.max_size.x);
                if (page_size.y < required_size.y) page_size.y = amal::min(page_size.y * 2, state.max_size.y);
            }

            if (page_size.x < required_size.x || page_size.y < required_size.y) return nullptr;

            auto *page = acul::alloc<atlas_page>();
            page->atlas_id = state.next_atlas_id;
            page->packer.reset(page_size, state.padding);
            if (!init_surface(page->surface, page_size, format, channel_count))
            {
                destroy_page(*page, gpu_ctx);
                acul::release(page);
                return nullptr;
            }

            state.pages.push_back(page);
            ++state.next_atlas_id;
            return page;
        }
    } // namespace

    bool init_atlas_state(atlas_state &state)
    {
        state.pages.clear();
        state.initial_size = {256, 256};
        state.max_size = {2048, 2048};
        state.padding = 1;
        state.next_atlas_id = 0;
        return true;
    }

    void destroy_atlas_state(atlas_state &state)
    {
        if (!g_context || !g_context->gpu_ctx) return;
        for (auto *page : state.pages)
        {
            if (!page) continue;
            destroy_page(*page, g_context->gpu_ctx);
            acul::release(page);
        }
        state.pages.clear();
        state.next_atlas_id = 0;
    }

    bool allocate_atlas_region(const umbf::image2d &image, atlas_allocation &out)
    {
        acul::vector<umbf::image2d> images;
        images.push_back(image);
        acul::vector<atlas_allocation> allocations;
        if (!allocate_atlas_regions(images, allocations) || allocations.empty()) return false;
        out = allocations.front();
        return true;
    }

    static inline void mark_page_touched(atlas_page *page, acul::vector<atlas_page *> &touched_pages)
    {
        for (auto *it : touched_pages)
            if (it == page) return;
        touched_pages.push_back(page);
    }

    bool allocate_atlas_regions(const acul::vector<umbf::image2d> &images, acul::vector<atlas_allocation> &out)
    {
        out.clear();
        if (images.empty()) return true;
        ACUL_ASSERT(g_context && g_context->gpu_ctx);

        auto &state = g_context->atlas_state;
        auto *gpu_ctx = g_context->gpu_ctx;
        // Reject unplaceable batches before any page or skyline is mutated.
        const auto limit = state.max_size - amal::ivec2{2 * state.padding};
        for (const auto &image : images)
            if (!is_atlas_compatible_image(image) || image.width > u32(limit.x) || image.height > u32(limit.y))
                return false;
        out.resize(images.size());
        acul::vector<atlas_page *> touched_pages;

        for (size_t i = 0; i < images.size(); ++i)
        {
            const auto &source = images[i];
            const u32 source_channels = static_cast<u32>(source.channels.size());
            const amal::ivec2 required_size{static_cast<i32>(source.width), static_cast<i32>(source.height)};
            atlas_page *target_page = nullptr;
            amal::irect rect{{0, 0}, required_size};

            for (auto *page : state.pages)
            {
                if (!page) continue;
                if (page->surface.format != source.format) continue;
                if (page->surface.channels.size() != source.channels.size()) continue;

                rect = {{0, 0}, required_size};
                if (!pack_region(*page, rect, state.max_size)) continue;

                target_page = page;
                break;
            }

            if (!target_page)
            {
                const auto padded_size = required_size + amal::ivec2{2 * state.padding};
                target_page = create_page(state, padded_size, gpu_ctx, source.format, source_channels);
                if (!target_page)
                {
                    out.clear();
                    return false;
                }

                rect = {{0, 0}, required_size};
                if (!target_page->packer.pack_rect(rect, umbf::skyline_heuristic::bottom_left))
                {
                    out.clear();
                    return false;
                }
            }

            umbf::copy_pixels_to_area(source, target_page->surface, rect);
            mark_page_touched(target_page, touched_pages);

            out[i].atlas_id = target_page->atlas_id;
            out[i].pixel_rect = rect;
            // Atlas UVs are texels. The backend normalizes them using the current page extent.
            out[i].uv_rect = {amal::vec2{rect.offset}, amal::vec2{rect.size}};
        }

        for (auto *page : touched_pages)
        {
            if (!page || !upload_full_page(*page, gpu_ctx))
            {
                out.clear();
                return false;
            }
        }
        for (auto &region : out) region.texture_id = state.pages[region.atlas_id]->texture.texture_id;
        return true;
    }

    texture_id get_atlas_texture(u32 atlas_id)
    {
        if (!g_context) return AUIK_INVALID_TEXTURE_ID;
        auto *page = find_page(g_context->atlas_state, atlas_id);
        return page ? page->texture.texture_id : AUIK_INVALID_TEXTURE_ID;
    }
} // namespace auik::detail
