#include <auik/auik.hpp>
#include <acul/assert.hpp>
#include <auik/detail/rect.hpp>
#include <auik/pipelines.hpp>
#include <auik/widgets/image.hpp>
#include "../core/session_stream_utils.hpp"

namespace auik
{
    void image::update_layout_min_size_force()
    {
        set_required_size({size_concrete(style_size().x) ? style_size().x : 0.0f,
                           size_concrete(style_size().y) ? style_size().y : 0.0f});
    }

    void image::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();
        const amal::vec2 layout_origin = position();
        set_position(layout_origin);
        set_layout_size(required_size());
        widget::update_layout(true);
        ACUL_ENSURE(parent() && "image must have parent");
        set_clip_id(parent()->content_clip_id());
    }

    void image::rebuild_clip_rects()
    {
        ACUL_ENSURE(parent() && "image must have parent");
        set_clip_id(parent()->content_clip_id());
    }

    void image::reset_draw_records() { _image = {}; }

    void image::draw(draw_ctx &ctx)
    {
        auto *textured_quads_stream = get_primary_textured_quads_stream();
        if (!textured_quads_stream || _texture_id.handle == 0) return;

        if ((detail::get_context().dirty_flags & dirty_flags::textures) ||
            _texture_id.bind_slot == AUIK_INVALID_DRAW_DATA_ID)
            _texture_id.bind_slot = get_texture_bind_slot(_texture_id.handle);

        if (_texture_id.bind_slot == AUIK_INVALID_DRAW_DATA_ID) return;
        ACUL_ENSURE(_texture_id.bind_slot <= 0xFFFFu && "AUIK image texture slot overflow");

        textures_instance_data image_data{};
        image_data.rect = bounds();
        image_data.tint_color = detail::pack_rgba8(255, 255, 255, 255);
        image_data.uv_rect = _uv_rect;
        image_data.z_order = z_order();
        image_data.texture_id = static_cast<u16>(_texture_id.bind_slot);
        image_data.clip_id = clip_id();
        image_data.flags = _texture_id.flags | (_coverage_mode ? AUIK_TEXTURE_INSTANCE_TINT_BIT : 0u);
        emit_context_draw(ctx, textured_quads_stream, _image, &image_data, rect(), false);
    }

    void image::on_detach()
    {
        auto &cache = detail::get_context().image_cache;
        auto it = cache.find(id());
        if (it != cache.end() && it->second == this) cache.erase(it);
        widget::on_detach();
    }

    style_update_flags checker_image::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;
        const auto flags = resolve_style_selector(_style, id(), parent_id, style_state());
        apply_style_layout(get_theme()->get_style(_style.id));
        return flags;
    }

    void checker_image::update_layout_min_size_force()
    {
        if (_style.id == theme::STYLE_ID_INVALID) update_style();
        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();
        const amal::vec2 image_size = {size_concrete(style_size().x) ? style_size().x : 0.0f,
                                       size_concrete(style_size().y) ? style_size().y : 0.0f};
        set_required_size({image_size.x + margin.x + margin.z + padding.x + padding.z,
                           image_size.y + margin.y + margin.w + padding.y + padding.w});
    }

    void checker_image::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();
        const amal::vec2 layout_origin = position();
        if (_style.id == theme::STYLE_ID_INVALID) update_style();
        const amal::vec4 margin = get_theme()->get_style(_style.id).margin();
        const amal::vec2 min_size = {amal::max(required_size().x - margin.x - margin.z, 0.0f),
                                     amal::max(required_size().y - margin.y - margin.w, 0.0f)};
        amal::vec2 layout_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                                  amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (width_fill() || width_fixed()) layout_size.x = amal::max(layout_size.x, min_size.x);
        else layout_size.x = min_size.x;
        if (height_fill() || height_fixed()) layout_size.y = amal::max(layout_size.y, min_size.y);
        else layout_size.y = min_size.y;
        set_position({layout_origin.x + margin.x, layout_origin.y + margin.y});
        set_layout_size(layout_size);
        widget::update_layout(true);
        ACUL_ENSURE(parent() && "checker_image must have parent");
        set_clip_id(parent()->content_clip_id());
    }

    void checker_image::rebuild_clip_rects()
    {
        ACUL_ENSURE(parent() && "checker_image must have parent");
        set_clip_id(parent()->content_clip_id());
    }

    void checker_image::reset_draw_records() { _checker = {}; }

    void checker_image::draw(draw_ctx &ctx)
    {
        auto *quads_stream = get_primary_quads_stream();
        if (!quads_stream) return;

        const auto &style = get_theme()->get_style(_style.id);
        quads_instance_data data{};
        data.rect = bounds();
        data.background_color = 0u;
        data.border_radius = detail::clamp_corner_rounding(data.rect, style.border_radius(), style.corner_mask());
        data.z_order = z_order();
        u32 flags = AUIK_HAS_CHECKER_BIT;
        if (data.border_radius > 0.0f && style.corner_mask() != 0u) flags |= AUIK_HAS_RADIUS_BIT;
        data.mask = static_cast<u32>(clip_id()) | ((style.corner_mask() & 0xFu) << 16u) | (flags << 20u);
        emit_context_draw(ctx, quads_stream, _checker, &data, rect(), false);
    }

    namespace
    {
        void write_image(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<image *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->coverage_mode());
        }

        umbf::block *read_image(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            bool coverage_mode = false;
            stream.read(coverage_mode);

            auto *widget = acul::alloc<image>(common.id, AUIK_INVALID_TEXTURE_ID, common.inline_size,
                                              amal::rect{{0.0f, 0.0f}, {1.0f, 1.0f}}, widget_flags(common.widget_flags));
            widget->set_coverage_mode(coverage_mode);
            detail::apply_widget_common_data(widget, common);
            return widget;
        }

        void write_checker_image(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<checker_image *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->style_tag());
        }

        umbf::block *read_checker_image(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            u32 style_tag = AUIK_STYLE_TAG_GRADIENT_SLIDER;
            stream.read(style_tag);

            auto *widget =
                acul::alloc<checker_image>(common.id, common.inline_size, style_tag, widget_flags(common.widget_flags));
            detail::apply_widget_common_data(widget, common);
            return widget;
        }
    } // namespace

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream image{read_image, write_image};
        extern AUIK_EXPORT const umbf::registry::block_stream checker_image{read_checker_image, write_checker_image};
    } // namespace streams
} // namespace auik
