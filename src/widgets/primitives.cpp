#include <auik/auik.hpp>
#include <auik/pipelines.hpp>
#include <auik/widgets/primitives.hpp>
#include "../core/session_stream_utils.hpp"

namespace auik
{
    line_widget::line_widget(u32 id, amal::axis axis, struct widget_flags flags)
        : widget(id, flags, event_flags::none, {{0.0f, 0.0f}, AUIK_SIZE_INHERIT}, AUIK_TAG_LINE_WIDGET), _axis(axis)
    {
        set_requested_size(_axis == amal::axis::x ? amal::vec2{AUIK_SIZE_X_FILL, AUIK_SIZE_Y_FIT}
                                                  : amal::vec2{AUIK_SIZE_X_FIT, AUIK_SIZE_Y_FILL});
    }

    void line_widget::set_style_tag(u32 tag_id)
    {
        if (_style.tag_id == tag_id) return;
        _style = {theme::STYLE_ID_INVALID, tag_id};
    }

    style_update_flags line_widget::update_style()
    {
        const auto flags = resolve_style_selector(_style, id(), parent() ? parent()->id() : 0u, style_state());
        apply_style_layout(get_theme()->get_style(_style.id));
        return flags;
    }

    void line_widget::update_layout_min_size_force()
    {
        if (_style.id == theme::STYLE_ID_INVALID) update_style();
        const auto &style = get_theme()->get_style(_style.id);
        const auto margin = parent() ? style.margin() : amal::vec4{0.0f};
        const auto padding = style.padding();
        const bool has_fixed_cross = _axis == amal::axis::x ? height_fixed() : width_fixed();
        const f32 style_thickness = _axis == amal::axis::x ? style_size().y : style_size().x;
        const f32 padding_thickness = _axis == amal::axis::x ? padding.y + padding.w : padding.x + padding.z;
        const f32 thickness = has_fixed_cross ? amal::max(style_thickness, 0.0f) : amal::max(padding_thickness, 1.0f);
        const f32 length = _axis == amal::axis::x ? (width_fixed() && !width_fill() ? style_size().x : 0.0f)
                                                  : (height_fixed() && !height_fill() ? style_size().y : 0.0f);
        const amal::vec2 line_size =
            _axis == amal::axis::x ? amal::vec2{length, thickness} : amal::vec2{thickness, length};
        set_required_size({line_size.x + margin.x + margin.z, line_size.y + margin.y + margin.w});
    }

    void line_widget::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();
        if (_style.id == theme::STYLE_ID_INVALID) update_style();
        const auto margin = parent() ? get_theme()->get_style(_style.id).margin() : amal::vec4{0.0f};
        const amal::vec2 min_line_size = {amal::max(required_size().x - margin.x - margin.z, 0.0f),
                                          amal::max(required_size().y - margin.y - margin.w, 0.0f)};
        amal::vec2 line_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                                amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (width_fill() || width_fixed()) line_size.x = amal::max(line_size.x, min_line_size.x);
        else line_size.x = min_line_size.x;
        if (height_fill() || height_fixed()) line_size.y = amal::max(line_size.y, min_line_size.y);
        else line_size.y = min_line_size.y;
        if (parent()) set_position(position() + amal::vec2{margin.x, margin.y});
        set_layout_size(line_size);
        widget::update_layout(true);
        if (parent()) set_clip_id(parent()->content_clip_id());
        else ensure_own_clip_rect({position().x, position().y, size().x, size().y});
    }

    void line_widget::translate(const amal::vec2 &delta) { widget::translate(delta); }

    void line_widget::rebuild_clip_rects()
    {
        if (parent()) set_clip_id(parent()->content_clip_id());
        else ensure_own_clip_rect({position().x, position().y, size().x, size().y});
        invalidate_hit_rect(_draw);
    }

    void line_widget::reset_draw_records() { _draw = {}; }

    void line_widget::draw(draw_ctx &ctx)
    {
        auto *quads_stream =
            (ctx.reason & draw_reason_flags::transient) ? get_overlay_quads_stream() : get_primary_quads_stream();
        quads_instance_data data{};
        data.rect = bounds();
        data.z_order = z_order();
        const bool visible = fill_quads_instance_by_style(get_theme()->get_style(_style.id), clip_id(), data);
        emit_quads_instance(ctx, quads_stream, _draw, data, rect(), visible, false);
    }

    rect_widget::rect_widget(u32 id, const amal::rect &bounds, struct widget_flags flags)
        : widget(id, flags, event_flags::none, bounds, AUIK_TAG_RECT_WIDGET)
    {
    }

    void rect_widget::set_style_tag(u32 tag_id)
    {
        if (_style.tag_id == tag_id) return;
        _style = {theme::STYLE_ID_INVALID, tag_id};
    }

    style_update_flags rect_widget::update_style()
    {
        const auto flags = resolve_style_selector(_style, id(), parent() ? parent()->id() : 0u, style_state());
        apply_style_layout(get_theme()->get_style(_style.id));
        return flags;
    }

    void rect_widget::update_layout_min_size_force()
    {
        if (_style.id == theme::STYLE_ID_INVALID) update_style();
        const auto &style = get_theme()->get_style(_style.id);
        const auto margin = style.margin();
        const auto padding = style.padding();
        const f32 width = width_fixed() ? style_size().x : size().x + padding.x + padding.z;
        const f32 height = height_fixed() ? style_size().y : size().y + padding.y + padding.w;
        set_required_size({width + margin.x + margin.z, height + margin.y + margin.w});
    }

    void rect_widget::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();
        if (_style.id == theme::STYLE_ID_INVALID) update_style();
        const auto &style = get_theme()->get_style(_style.id);
        const auto margin = style.margin();
        const amal::vec2 min_rect_size = {amal::max(required_size().x - margin.x - margin.z, 0.0f),
                                          amal::max(required_size().y - margin.y - margin.w, 0.0f)};
        amal::vec2 rect_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                                amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (width_fill() || width_fixed()) rect_size.x = amal::max(rect_size.x, min_rect_size.x);
        else rect_size.x = min_rect_size.x;
        if (height_fill() || height_fixed()) rect_size.y = amal::max(rect_size.y, min_rect_size.y);
        else rect_size.y = min_rect_size.y;
        if (parent()) set_position(position() + amal::vec2{margin.x, margin.y});
        set_layout_size(rect_size);
        widget::update_layout(true);
        if (parent()) set_clip_id(parent()->content_clip_id());
        else ensure_own_clip_rect({position().x, position().y, size().x, size().y});
    }

    void rect_widget::rebuild_clip_rects()
    {
        if (parent()) set_clip_id(parent()->content_clip_id());
        else ensure_own_clip_rect({position().x, position().y, size().x, size().y});
        invalidate_hit_rect(_draw);
    }

    void rect_widget::reset_draw_records() { _draw = {}; }

    void rect_widget::draw(draw_ctx &ctx)
    {
        auto *quads_stream =
            (ctx.reason & draw_reason_flags::transient) ? get_overlay_quads_stream() : get_primary_quads_stream();
        quads_instance_data data{};
        data.rect = bounds();
        data.z_order = z_order();
        const bool visible = fill_quads_instance_by_style(get_theme()->get_style(_style.id), clip_id(), data);
        emit_quads_instance(ctx, quads_stream, _draw, data, rect(), visible, can_emit_hit(ctx));
    }

    namespace
    {
        void write_line_widget(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<line_widget *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(static_cast<u8>(widget->axis())).write(widget->style_tag());
        }

        umbf::block *read_line_widget(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            u8 axis = static_cast<u8>(amal::axis::x);
            u32 style_tag = AUIK_STYLE_TAG_SEPARATOR;
            stream.read(axis).read(style_tag);

            auto *widget =
                acul::alloc<line_widget>(common.id, static_cast<amal::axis>(axis), widget_flags(common.widget_flags));
            widget->set_style_tag(style_tag);
            detail::apply_widget_common_data(widget, common);
            return widget;
        }

        void write_rect_widget(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<rect_widget *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->style_tag());
        }

        umbf::block *read_rect_widget(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            u32 style_tag = AUIK_STYLE_TAG_SEPARATOR;
            stream.read(style_tag);

            auto *widget = acul::alloc<rect_widget>(common.id, common.bounds, widget_flags(common.widget_flags));
            widget->set_style_tag(style_tag);
            detail::apply_widget_common_data(widget, common);
            return widget;
        }
    } // namespace

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream line_widget{read_line_widget, write_line_widget};
        extern AUIK_EXPORT const umbf::registry::block_stream rect_widget{read_rect_widget, write_rect_widget};
    } // namespace streams
} // namespace auik
