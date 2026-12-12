#include <acul/assert.hpp>
#include <auik/auik.hpp>
#include <auik/detail/depth.hpp>
#include <auik/detail/pixel_snap.hpp>
#include <auik/pipelines.hpp>
#include <auik/widgets/switch_button.hpp>
#include "../core/session_stream_utils.hpp"

namespace auik
{
    switch_button::switch_button(u32 id, bool value, struct widget_flags widget_flags)
        : widget(id, widget_flags, event_flags::click, {{0.0f, 0.0f}, {0.0f, 0.0f}}, AUIK_TAG_SWITCH_BUTTON),
          _value(value),
          _grab_rect(detail::make_rect_data(AUIK_TAG_SWITCH_BUTTON_GRAB, AUIK_TAG_SWITCH_BUTTON_GRAB))
    {
        sync_track_tag();
    }

    amal::vec2 switch_button::resolve_grab_size(const style &grab_style) const
    {
        const amal::vec4 padding = grab_style.padding();
        return {amal::max(padding.x + padding.z, 1.0f), amal::max(padding.y + padding.w, 1.0f)};
    }

    amal::vec2 switch_button::resolve_track_size(const style &track_style, const style &grab_style) const
    {
        const amal::vec4 padding = track_style.padding();
        const amal::vec2 grab_size = resolve_grab_size(grab_style);
        // snap the track size independently of its position so fractional DPI cannot change its raster size.
        return {amal::max(amal::round(grab_size.x * 2.0f + padding.x + padding.z), 1.0f),
                amal::max(amal::round(grab_size.y + padding.y + padding.w), 1.0f)};
    }

    u32 switch_button::track_rect_tag() const { return value() ? AUIK_TAG_SWITCH_BUTTON_ON : AUIK_TAG_SWITCH_BUTTON; }

    u32 switch_button::track_style_tag() const
    {
        return value() ? AUIK_STYLE_TAG_SWITCH_BUTTON_ON : AUIK_STYLE_TAG_SWITCH_BUTTON;
    }

    void switch_button::sync_track_tag()
    {
        _track_style.tag_id = track_style_tag();
        set_rect_tag_id(track_rect_tag());
    }

    style_update_flags switch_button::update_style()
    {
        sync_track_tag();
        const u32 parent_id = parent() ? parent()->id() : 0u;
        style_update_flags out = style_update_flags::none;
        out |= resolve_style_selector(_track_style, id(), parent_id, style_state());
        out |= resolve_style_selector(_grab_style, _grab_rect.id.tag_id, parent_id, style_state());
        return out;
    }

    void switch_button::update_layout_min_size_force()
    {
        auto *theme = get_theme();
        const auto &track_style = theme->get_style(_track_style.id);
        const auto &grab_style = theme->get_style(_grab_style.id);
        const amal::vec4 margin = track_style.margin();
        const amal::vec2 track_size = resolve_track_size(track_style, grab_style);

        amal::vec2 min_size = {size_concrete(style_size().x) ? style_size().x : 0.0f,
                               size_concrete(style_size().y) ? style_size().y : 0.0f};
        if (!width_fixed()) min_size.x = 0.0f;

        if (min_size.x <= 0.0f) min_size.x = track_size.x;
        else min_size.x = amal::max(min_size.x, track_size.x);
        if (min_size.y <= 0.0f) min_size.y = track_size.y;
        else min_size.y = amal::max(min_size.y, track_size.y);

        set_required_size({min_size.x + margin.x + margin.z, min_size.y + margin.y + margin.w});
    }

    void switch_button::rebuild_grab_layout()
    {
        auto *theme = get_theme();
        const auto &track_style = theme->get_style(_track_style.id);
        const auto &grab_style = theme->get_style(_grab_style.id);
        const amal::vec4 track_padding = track_style.padding();
        const amal::vec2 grab_size = resolve_grab_size(grab_style);
        const amal::vec2 lane_pos = {_track_rect.offset.x + track_padding.x, _track_rect.offset.y + track_padding.y};
        const amal::vec2 lane_size = {amal::max(_track_rect.size.x - track_padding.x - track_padding.z, 0.0f),
                                      amal::max(_track_rect.size.y - track_padding.y - track_padding.w, 0.0f)};
        const f32 grab_x = value() ? lane_pos.x + amal::max(lane_size.x - grab_size.x, 0.0f) : lane_pos.x;
        const f32 grab_y = lane_pos.y + amal::max((lane_size.y - grab_size.y) * 0.5f, 0.0f);

        _grab_rect.bounds = {{grab_x, grab_y}, grab_size};
        _grab_rect.clip_id = clip_id();
        _grab_rect.depth = detail::next_depth(_grab_depth_range);
        _grab_rect.hit_depth = _grab_rect.depth;
    }

    void switch_button::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();

        auto *theme = get_theme();
        const auto &track_style = theme->get_style(_track_style.id);
        const auto &grab_style = theme->get_style(_grab_style.id);
        const amal::vec4 margin = track_style.margin();
        const amal::vec2 layout_origin = position();
        const amal::vec2 min_required = {amal::max(required_size().x - margin.x - margin.z, 0.0f),
                                         amal::max(required_size().y - margin.y - margin.w, 0.0f)};

        amal::vec2 widsize = {amal::max(size().x - margin.x - margin.z, 0.0f),
                              amal::max(size().y - margin.y - margin.w, 0.0f)};
        widsize.x = amal::max(widsize.x, min_required.x);
        widsize.y = amal::max(widsize.y, min_required.y);

        const amal::vec2 pos = {layout_origin.x + margin.x, layout_origin.y + margin.y};
        set_position(pos);
        set_layout_size(widsize);
        widget::update_layout(true);
        ACUL_ENSURE(parent() && "switch_button must have parent");
        set_clip_id(parent()->content_clip_id());

        const amal::vec2 track_size = resolve_track_size(track_style, grab_style);
        const f32 outer_h = widsize.y + margin.y + margin.w;
        _track_rect.offset = {pos.x + amal::max((widsize.x - track_size.x) * 0.5f, 0.0f),
                              layout_origin.y + amal::max((outer_h - track_size.y) * 0.5f, 0.0f)};
        _track_rect.size = track_size;
        rebuild_grab_layout();
    }

    void switch_button::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        _track_rect.offset += delta;
        _grab_rect.bounds.offset += delta;
    }

    void switch_button::rebuild_clip_rects()
    {
        ACUL_ENSURE(parent() && "switch_button must have parent");
        set_clip_id(parent()->content_clip_id());
        draw_data_id *hit_ids[] = {&_track_draw, &_grab_draw};
        invalidate_hit_rect_batch(hit_ids, 2);
        _grab_rect.clip_id = clip_id();
    }

    void switch_button::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        detail::assign_next_depth(this->depth_range(), _track_depth_range);
        detail::assign_next_depth(_track_depth_range, _grab_depth_range);
        _grab_rect.depth = detail::next_depth(_grab_depth_range);
        _grab_rect.hit_depth = _grab_rect.depth;
    }

    void switch_button::back_hit_depth()
    {
        widget::back_hit_depth();
        _grab_rect.hit_depth = rect().hit_depth;
    }

    void switch_button::restore_hit_depth()
    {
        widget::restore_hit_depth();
        _grab_rect.hit_depth = _grab_rect.depth;
    }

    void switch_button::draw(draw_ctx &ctx)
    {
        if (!(widget_flags & widget_flags::visible)) return;

        auto *quads_stream = get_primary_quads_stream();
        auto *theme = get_theme();
        const auto &track_style = theme->get_style(_track_style.id);
        const auto &grab_style = theme->get_style(_grab_style.id);

        quads_instance_data track{};
        track.rect = detail::snap_rect_offset_to_pixel_grid(_track_rect);
        track.z_order = detail::next_depth(_track_depth_range);
        const bool track_visible = fill_quads_instance_by_style(track_style, clip_id(), track);
        auto hit_rect = rect();
        hit_rect.bounds = track.rect;
        emit_quads_instance(ctx, quads_stream, _track_draw, track, hit_rect, track_visible, can_emit_hit(ctx));

        quads_instance_data grab{};
        grab.rect = _grab_rect.bounds;
        grab.rect.offset += track.rect.offset - _track_rect.offset;
        grab.z_order = _grab_rect.depth;
        const bool grab_visible = fill_quads_instance_by_style(grab_style, clip_id(), grab);
        emit_quads_instance(ctx, quads_stream, _grab_draw, grab, _grab_rect, grab_visible, false);
    }

    bool switch_button::has_draw_record() const
    {
        return _track_draw.render_id != AUIK_INVALID_DRAW_DATA_ID && _grab_draw.render_id != AUIK_INVALID_DRAW_DATA_ID;
    }

    switch_button::switch_button(u32 id, struct model_binding *binding, struct widget_flags widget_flags)
        : switch_button(id, false, widget_flags)
    {
        set_model_binding(binding);
    }

    void switch_button::set_model_binding(struct model_binding *binding)
    {
        if (_model_binding) _model_binding->on_field_change = nullptr;
        _model_binding = binding;
        if (!_model_binding) return;
        _model_binding->on_field_change = [this](model_record_id, model_field_id) {
            bool value = false;
            if (read_model_binding_value(*_model_binding, value)) set_value(value);
        };
        attach_model_binding(*_model_binding);
        bool value = false;
        if (read_model_binding_value(*_model_binding, value)) set_value(value);
    }

    void switch_button::set_value(bool new_value)
    {
        if (_value == new_value) return;
        _value = new_value;
        const bool prevented = mark_changed();
        sync_track_tag();
        update_style();
        rebuild_grab_layout();
        if (!prevented) redraw_external(has_draw_record());
    }

    void switch_button::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        (void)click_count;
        if (key != mouse_key::left || state != key_press_state::press) return;
        _value = !_value;
        if (_model_binding) set_model_binding_value<bool>(*_model_binding, _value);
        const bool prevented = mark_changed();
        sync_track_tag();
        update_style();
        rebuild_grab_layout();
        if (!prevented)
            add_render_command<detail::click_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
    }

    namespace
    {
        void write_switch_button(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<switch_button *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->value());
        }

        umbf::block *read_switch_button(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            bool value = false;
            stream.read(value);
            auto *switch_button = acul::alloc<class switch_button>(common.id, value, widget_flags(common.widget_flags));
            detail::apply_widget_common_data(switch_button, common);
            return switch_button;
        }
    } // namespace

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream switch_button{read_switch_button, write_switch_button};
    } // namespace streams

} // namespace auik
