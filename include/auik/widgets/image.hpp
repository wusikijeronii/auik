#pragma once

#include <acul/assert.hpp>
#include "widget.hpp"

#define AUIK_TAG_IMAGE         0x8F9A3C21u
#define AUIK_TAG_CHECKER_IMAGE 0x3F7C2B91u

namespace auik
{
    class AUIK_CLASS_EXPORT image : public widget, public umbf::block
    {
    public:
        image(u32 id, texture_id texture_id, amal::vec2 size, amal::rect uv_rect, struct widget_flags flags)
            : widget(id, flags, event_flags::none, {{0.0f}, size}, AUIK_TAG_IMAGE),
              _texture_id(texture_id),
              _uv_rect(uv_rect)
        {
        }

        style_update_flags update_style() override { return style_update_flags::none; }
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_detach() override;

        const struct texture_id &texture_id() const { return _texture_id; }
        void set_texture_id(auik::texture_id texture_id) { _texture_id = texture_id; }

        const amal::vec2 &uv_size() const { return _uv_rect.size; }
        void set_uv_size(const amal::vec2 &uv_size) { _uv_rect.size = uv_size; }

        const amal::vec2 &uv_offset() const { return _uv_rect.offset; }
        void set_uv_offset(const amal::vec2 &uv_offset) { _uv_rect.offset = uv_offset; }

        bool coverage_mode() const { return _coverage_mode; }
        void set_coverage_mode(bool value) { _coverage_mode = value; }

        virtual u32 signature() const noexcept override { return AUIK_TAG_IMAGE; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        friend class checker_image;

        draw_data_id _image{};
        auik::texture_id _texture_id;
        amal::rect _uv_rect;
        bool _coverage_mode = false;
    };

    class checker_image : public widget, public umbf::block
    {
    public:
        checker_image(u32 id, amal::vec2 size, u32 style_tag, struct widget_flags flags)
            : widget(id, flags, event_flags::none, {{0.0f}, size}, AUIK_TAG_CHECKER_IMAGE),
              _style({theme::STYLE_ID_INVALID, style_tag})
        {
        }

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;

        u32 style_tag() const { return _style.tag_id; }
        void set_style_tag(u32 tag_id)
        {
            _style = {theme::STYLE_ID_INVALID, tag_id};
            set_rect_tag_id(tag_id);
        }

        virtual u32 signature() const noexcept override { return AUIK_TAG_CHECKER_IMAGE; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        draw_data_id _checker{};
        style_selector _style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_GRADIENT_SLIDER};
    };

    inline image *make_image(u32 id, texture_id texture_id, amal::vec2 size,
                             amal::rect uv_rect = {{0.0f, 0.0f}, {1.0f, 1.0f}})
    {
        return acul::alloc<image>(id, texture_id, size, uv_rect,
                                  widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot);
    }

    inline void cache_image(u32 id, image *image)
    {
        ACUL_ENSURE(image && "image is null");
        detail::get_context().image_cache[id] = image;
    }

    inline void cache_image(image *image)
    {
        ACUL_ENSURE(image && "image is null");
        cache_image(image->id(), image);
    }

    inline image *get_cached_image(u32 id)
    {
        ACUL_ENSURE(id > 0 && "invalid id", nullptr);
        auto &cache = detail::get_context().image_cache;
        auto it = cache.find(id);
        return it == cache.end() ? nullptr : it->second;
    }

    inline bool erase_cached_image(u32 id)
    {
        if (!id) return false;
        auto &cache = detail::get_context().image_cache;
        auto it = cache.find(id);
        if (it == cache.end()) return false;
        cache.erase(it);
        return true;
    }

    inline void clear_image_cache() { detail::get_context().image_cache.clear(); }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream image;
        extern AUIK_EXPORT const umbf::registry::block_stream checker_image;
    } // namespace streams
} // namespace auik
