#pragma once

#include "../pipelines.hpp"
#include "../theme.hpp"
#include "image.hpp"
#include "widget.hpp"

#define AUIK_TAG_IMAGE_BUTTON        0xF669C205u
#define AUIK_TAG_VERTEX_IMAGE_BUTTON 0x2CB46445u

namespace auik
{
    class AUIK_CLASS_EXPORT image_button : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT image_button(u32 id, texture_id texture_id, amal::vec2 image_size, amal::vec2 size,
                                 amal::rect uv_rect, struct widget_flags widget_flags, u32 style_tag);
        AUIK_EXPORT image_button(u32 id, image *image, amal::vec2 image_size, amal::vec2 size,
                                 struct widget_flags widget_flags, u32 style_tag);

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;

        const struct texture_id &texture_id() const { return _texture_id; }
        void set_texture_id(auik::texture_id texture_id) { _texture_id = texture_id; }

        class image *image() const { return _image; }
        void set_image(auik::image *image) { _image = image; }

        bool is_selected() const { return _selected; }
        AUIK_EXPORT void set_selected(bool selected);

        const amal::vec2 &image_size() const { return _image_size; }
        void set_image_size(const amal::vec2 &size) { _image_size = size; }

        const amal::vec2 &uv_size() const { return _uv_rect.size; }
        void set_uv_size(const amal::vec2 &uv_size) { _uv_rect.size = uv_size; }

        const amal::vec2 &uv_offset() const { return _uv_rect.offset; }
        void set_uv_offset(const amal::vec2 &uv_offset) { _uv_rect.offset = uv_offset; }

        bool coverage_mode() const { return _coverage_mode; }
        void set_coverage_mode(bool value) { _coverage_mode = value; }
        u32 style_tag() const { return _style.tag_id; }
        void set_style_tag(u32 tag_id)
        {
            if (_style.tag_id == tag_id) return;
            _style = {theme::STYLE_ID_INVALID, tag_id};
            set_rect_tag_id(tag_id);
        }

        virtual u32 signature() const noexcept override { return AUIK_TAG_IMAGE_BUTTON; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    protected:
        draw_data_id _bg{};
        draw_data_id _image_draw{};
        style_selector _style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_IMAGE_BUTTON};
        auik::texture_id _texture_id{};
        auik::image *_image = nullptr;
        amal::rect _uv_rect{};
        detail::rect_data _image_rect{};
        amal::vec2 _image_size{0.0f, 0.0f};
        amal::vec2 _content_depth_range{0.0f, 1.0f};
        bool _coverage_mode = false;
        bool _selected = false;

        AUIK_NO_EXPORT amal::vec2 resolve_image_size() const;
        AUIK_NO_EXPORT auik::texture_id resolve_texture_id() const;
        AUIK_NO_EXPORT amal::rect resolve_uv_rect() const;
        AUIK_NO_EXPORT bool resolve_coverage_mode() const;
        AUIK_NO_EXPORT bool has_draw_record() const;
    };

    // Use vertex streams for both surfaces so geometric post effects also transform the icon.
    class AUIK_CLASS_EXPORT vertex_image_button final : public image_button
    {
    public:
        using image_button::image_button;
        u32 signature() const noexcept override { return AUIK_TAG_VERTEX_IMAGE_BUTTON; }
        AUIK_EXPORT void draw(draw_ctx &ctx) override;

    private:
        acul::vector<vertex_stream_vertex> _vertices;
        acul::vector<u32> _indices;
    };

    inline vertex_image_button *make_vertex_image_button(u32 id, image *image, amal::vec2 image_size = {0.f},
                                                         amal::vec2 size = AUIK_SIZE_INHERIT)
    {
        constexpr widget_flags flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<vertex_image_button>(id, image, image_size, size, flags, AUIK_STYLE_TAG_IMAGE_BUTTON);
    }

    inline image_button *make_image_button(u32 id, texture_id texture_id, amal::vec2 image_size = {0.0f, 0.0f},
                                           amal::vec2 size = {0.0f, 0.0f},
                                           amal::rect uv_rect = {{0.0f, 0.0f}, {1.0f, 1.0f}})
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<image_button>(id, texture_id, image_size, size, uv_rect, widget_flags,
                                         AUIK_STYLE_TAG_IMAGE_BUTTON);
    }

    inline image_button *make_image_button(u32 id, image *image, amal::vec2 image_size = {0.0f, 0.0f},
                                           amal::vec2 size = AUIK_SIZE_INHERIT)
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<image_button>(id, image, image_size, size, widget_flags, AUIK_STYLE_TAG_IMAGE_BUTTON);
    }

    inline image_button *make_styled_image(u32 id, image *image, u32 style_tag, amal::vec2 image_size = {0.0f, 0.0f},
                                           amal::vec2 size = AUIK_SIZE_INHERIT)
    {
        constexpr widget_flags widget_flags = widget_flags::visible | widget_flags::cache_snapshot;
        return acul::alloc<image_button>(id, image, image_size, size, widget_flags, style_tag);
    }

    AUIK_EXPORT image_button *make_close_button(u32 id, u32 style_tag = AUIK_STYLE_TAG_CLOSE_BUTTON);

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream image_button;
        extern AUIK_EXPORT const umbf::registry::block_stream vertex_image_button;
    } // namespace streams
} // namespace auik
