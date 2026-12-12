#include <acul/assert.hpp>
#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/detail/depth.hpp>
#include <auik/widgets/slider.hpp>
#include "../core/session_stream_utils.hpp"

#define SLIDER_TRACK_HIT_PAD 4.0f

namespace auik
{
    namespace detail
    {
        static inline void fill_border_only_instance(const class style &style, const amal::rect &rect, f32 z_order,
                                                     u16 clip_id, quads_instance_data &data)
        {
            data.rect = rect;
            data.background_color = pack_rgba8(0, 0, 0, 0);
            data.border_color = style.border_color();
            data.border_radius = style.border_radius();
            data.border_thickness = style.has_visible_border() ? style.border_thickness() : 0.0f;
            data.z_order = z_order;
            u32 flags = 0u;
            if (data.border_thickness > 0.0f) flags |= AUIK_HAS_BORDER_BIT;
            if (data.border_radius > 0.0f) flags |= AUIK_HAS_RADIUS_BIT;
            data.mask = static_cast<u32>(clip_id) | ((style.corner_mask() & 0xFu) << 16u) | (flags << 20u);
        }

        static inline amal::rect resolve_slider_track_rect(const amal::rect &bounds, const style &track_style,
                                                           amal::axis axis)
        {
            const amal::vec4 track_padding = track_style.padding();
            const f32 min_track_size =
                amal::max(6.0f, track_style.border_radius() > 0.0f ? track_style.border_radius() * 2.0f : 0.0f);
            amal::rect out = bounds;
            if (axis == amal::axis::y)
            {
                const f32 padded_w = track_padding.x + track_padding.z;
                const f32 desired_track_w = padded_w > 0.0f ? padded_w : min_track_size;
                const f32 track_w = amal::min(bounds.size.x, desired_track_w);
                out.offset.x += (bounds.size.x - track_w) * 0.5f;
                out.size.x = track_w;
            }
            else
            {
                const f32 padded_h = track_padding.y + track_padding.w;
                const f32 desired_track_h = padded_h > 0.0f ? padded_h : min_track_size;
                const f32 track_h = amal::min(bounds.size.y, desired_track_h);
                out.offset.y += (bounds.size.y - track_h) * 0.5f;
                out.size.y = track_h;
            }
            return out;
        }

        static inline void fill_gradient_grab_instance(const class style &style, const amal::rect &rect, f32 z_order,
                                                       u16 clip_id, u32 background_color, f32 border_thickness,
                                                       quads_instance_data &data)
        {
            data.rect = rect;
            data.z_order = z_order;
            fill_quads_instance_by_style(style, clip_id, data);
            data.background_color = background_color;
            data.border_color = style.border_color();
            data.border_thickness = border_thickness;
            data.border_radius = amal::max(0.0f, amal::min(rect.size.x, rect.size.y) * 0.5f);
            data.mask |= (static_cast<u32>(AUIK_HAS_BORDER_BIT) << 20u);
        }

        static inline f32 apply_edge_grab_bias(f32 center_x, f32 factor)
        {
            constexpr f32 edge_bias = 2.0f;
            constexpr f32 edge_epsilon = 1e-4f;
            if (factor <= edge_epsilon) return center_x - edge_bias;
            if (factor >= 1.0f - edge_epsilon) return center_x + edge_bias;
            return center_x;
        }

        static inline style_state resolve_grab_visual_state(enum style_state state)
        {
            return state == style_state::active ? style_state::active : style_state::normal;
        }

        static inline style_update_flags resolve_style_and_mark_redraw(style_selector &selector, u32 self_id,
                                                                       u32 parent_id, enum style_state state,
                                                                       bool &redraw_changed)
        {
            const auto flags = resolve_style_selector(selector, self_id, parent_id, state);
            if (flags & style_update_flags::redraw) redraw_changed = true;
            return flags;
        }

        static inline style_update_flags resolve_selector_style_and_mark_redraw(style_selector &selector, u32 self_id,
                                                                                u32 parent_id, enum style_state state,
                                                                                bool &redraw_changed)
        {
            const auto flags = resolve_style_selector(selector, self_id, parent_id, state);
            if (flags == style_update_flags::none) return style_update_flags::none;
            redraw_changed = true;
            return style_update_flags::redraw;
        }

        static inline bool is_slider_grab_hit(const element_id &id, u32 widget_id, u32 tag_id)
        {
            return id.widget_id == widget_id && id.tag_id == tag_id;
        }

        static inline f32 resolve_drag_mouse_offset(const amal::rect &grab_rect, amal::axis axis)
        {
            const auto mouse_pos = get_mouse_pos();
            if (axis == amal::axis::y) return mouse_pos.y - (grab_rect.offset.y + grab_rect.size.y * 0.5f);
            return mouse_pos.x - (grab_rect.offset.x + grab_rect.size.x * 0.5f);
        }

        static inline amal::rect resolve_slider_grab_rect(const class style &style, f32 center_x, f32 center_y,
                                                          const amal::vec2 &visual_size)
        {
            const amal::vec4 margin = style.margin();
            const amal::vec2 outer_size = {visual_size.x + margin.x + margin.z, visual_size.y + margin.y + margin.w};
            return {{center_x - outer_size.x * 0.5f + margin.x, amal::round(center_y - outer_size.y * 0.5f + margin.y)},
                    visual_size};
        }

        static inline f32 resolve_slider_grab_outer_half_width(const class style &style, f32 visual_width)
        {
            const amal::vec4 margin = style.margin();
            return (visual_width + margin.x + margin.z) * 0.5f;
        }

        static inline f32 resolve_slider_grab_outer_half_height(const class style &style, f32 visual_height)
        {
            const amal::vec4 margin = style.margin();
            return (visual_height + margin.y + margin.w) * 0.5f;
        }

        static inline f32 resolve_slider_factor_from_mouse(const amal::rect &track_rect, f32 drag_grab_offset,
                                                           amal::axis axis)
        {
            const auto mouse_pos = get_mouse_pos();
            if (axis == amal::axis::y)
            {
                const f32 height = amal::max(track_rect.size.y, 1e-5f);
                const f32 mouse_y = mouse_pos.y - drag_grab_offset;
                return 1.0f - amal::clamp((mouse_y - track_rect.offset.y) / height, 0.0f, 1.0f);
            }

            const f32 width = amal::max(track_rect.size.x, 1e-5f);
            const f32 mouse_x = mouse_pos.x - drag_grab_offset;
            return amal::clamp((mouse_x - track_rect.offset.x) / width, 0.0f, 1.0f);
        }

        static inline amal::rect resolve_slider_grab_rect(const amal::rect &track_rect, const style &grab_style,
                                                          f32 factor, const amal::vec2 &visual_size, amal::axis axis)
        {
            if (axis == amal::axis::y)
            {
                const f32 outer_half_h = resolve_slider_grab_outer_half_height(grab_style, visual_size.y);
                const f32 min_center_y = track_rect.offset.y + outer_half_h;
                const f32 max_center_y = track_rect.offset.y + track_rect.size.y - outer_half_h;
                f32 center_y = track_rect.offset.y + track_rect.size.y * (1.0f - factor);
                if (max_center_y > min_center_y)
                    center_y = min_center_y + (max_center_y - min_center_y) * (1.0f - factor);
                else center_y = track_rect.offset.y + track_rect.size.y * 0.5f;
                const f32 center_x = track_rect.offset.x + track_rect.size.x * 0.5f;
                return resolve_slider_grab_rect(grab_style, center_x, center_y, visual_size);
            }

            const f32 outer_half_w = resolve_slider_grab_outer_half_width(grab_style, visual_size.x);
            const f32 min_center_x = track_rect.offset.x + outer_half_w;
            const f32 max_center_x = track_rect.offset.x + track_rect.size.x - outer_half_w;
            f32 center_x = track_rect.offset.x + track_rect.size.x * factor;
            if (max_center_x > min_center_x) center_x = min_center_x + (max_center_x - min_center_x) * factor;
            else center_x = track_rect.offset.x + track_rect.size.x * 0.5f;
            center_x = apply_edge_grab_bias(center_x, factor);
            const f32 center_y = track_rect.offset.y + track_rect.size.y * 0.5f;
            return resolve_slider_grab_rect(grab_style, center_x, center_y, visual_size);
        }

        static inline f32 resolve_slider_track_hit_depth(const amal::vec2 &widdepth_range)
        {
            const amal::vec2 work_range = depth_work_range(widdepth_range);
            return depth_background_range(work_range).x;
        }

        static inline bool has_any_track_record(const slider_track_visual &visual)
        {
            return has_render_record(visual.background_draw_id) || has_render_record(visual.fill_draw_id) ||
                   has_render_record(visual.border_draw_id);
        }

        static inline void reset_track_draw_records(slider_track_visual &visual)
        {
            visual.background_draw_id = {};
            visual.fill_draw_id = {};
            visual.border_draw_id = {};
        }

        static inline amal::vec2 make_slider_style_size(f32 length, amal::axis axis)
        {
            return axis == amal::axis::y ? amal::vec2{AUIK_SIZE_X_MIN_FIT, length}
                                         : amal::vec2{length, AUIK_SIZE_Y_MIN_FIT};
        }

        static inline amal::vec2 resolve_slider_min_body_size(const widget &widget, const style &track_style,
                                                              amal::axis axis)
        {
            const amal::vec4 margin = track_style.margin();
            const amal::vec4 padding = track_style.padding();
            amal::vec2 min_size = {size_concrete(widget.style_size().x) ? widget.style_size().x : 0.0f,
                                   size_concrete(widget.style_size().y) ? widget.style_size().y : 0.0f};

            const f32 min_track_size =
                amal::max(6.0f, track_style.border_radius() > 0.0f ? track_style.border_radius() * 2.0f : 0.0f);
            const f32 padded_cross = axis == amal::axis::y ? padding.x + padding.z : padding.y + padding.w;
            const f32 total_cross = padded_cross > 0.0f ? padded_cross : min_track_size;

            if (axis == amal::axis::y)
            {
                if (widget.height_fill()) min_size.y = 24.0f;
                else if (!widget.height_fixed()) min_size.y = 0.0f;
                else if (min_size.y <= 0.0f) min_size.y = 160.0f;
                if (widget.width_fill()) min_size.x = 0.0f;
                if (min_size.x <= 0.0f) min_size.x = total_cross;
                else min_size.x = amal::max(min_size.x, total_cross);
                if (min_size.y > 0.0f) min_size.y = amal::max(min_size.y, 24.0f + margin.y + margin.w);
            }
            else
            {
                if (widget.width_fill()) min_size.x = 24.0f;
                else if (!widget.width_fixed()) min_size.x = 0.0f;
                else if (min_size.x <= 0.0f) min_size.x = 160.0f;
                if (widget.height_fill()) min_size.y = 0.0f;
                if (min_size.y <= 0.0f) min_size.y = total_cross;
                else min_size.y = amal::max(min_size.y, total_cross);
                if (min_size.x > 0.0f) min_size.x = amal::max(min_size.x, 24.0f + margin.x + margin.z);
            }
            return min_size;
        }

        static inline rect_data make_slider_track_hit_rect(u32 widget_id, u32 tag_id, const amal::rect &track_rect,
                                                           u16 clip_id, f32 depth, amal::axis axis)
        {
            amal::rect hit_rect = track_rect;
            if (axis == amal::axis::y)
            {
                hit_rect.offset.x -= SLIDER_TRACK_HIT_PAD;
                hit_rect.size.x += SLIDER_TRACK_HIT_PAD * 2.0f;
            }
            else
            {
                hit_rect.offset.y -= SLIDER_TRACK_HIT_PAD;
                hit_rect.size.y += SLIDER_TRACK_HIT_PAD * 2.0f;
            }
            return make_rect_data(widget_id, tag_id, hit_rect, clip_id, depth);
        }

        void build_quad_slider_track_visual(slider_track_visual &visual, const class style &style,
                                            const amal::rect &track_rect, const amal::vec2 &depth_range, u16 clip_id)
        {
            visual.clear_payload();
            visual.background.rect = track_rect;
            visual.background.z_order = next_depth(depth_range);
            if (fill_quads_instance_by_style(style, clip_id, visual.background))
                visual.set_layer(slider_track_visual::layer_bits::background);
        }

        void build_gradient_slider_track_visual(slider_track_visual &visual, gradient_track_visual &gradient_visual,
                                                const class style &style, const amal::rect &track_rect,
                                                const amal::vec2 &depth_range, u16 clip_id, const amal::vec4 *colors,
                                                u32 color_count)
        {
            visual.clear_payload();
            gradient_visual.clear_payload();
            if (!colors || color_count == 0 || amal::is_rect_empty(track_rect)) return;

            gradient_visual.valid =
                build_gradient_rect_vertex_data(gradient_visual.data, track_rect, next_depth(depth_range), clip_id,
                                                colors, color_count, style.border_radius(), style.corner_mask(), 1.0f);

            if (style.has_visible_border())
            {
                visual.set_layer(slider_track_visual::layer_bits::border);
                amal::vec2 border_range{};
                assign_next_depth(depth_range, border_range);
                fill_border_only_instance(style, track_rect, next_depth(border_range), clip_id, visual.border);
            }
        }
    } // namespace detail

    slider::slider(u32 id, f32 value, f32 min_value, f32 max_value, f32 range_start_value, amal::axis axis, f32 size,
                   struct widget_flags widget_flags)
        : widget(id, widget_flags, event_flags::click | event_flags::drag,
                 {{0.0f, 0.0f}, detail::make_slider_style_size(size, axis)}, AUIK_STYLE_TAG_SLIDER),
          _value(value),
          _range_start_value(range_start_value),
          _min_value(min_value),
          _max_value(max_value),
          _axis(axis)
    {
        _track_style.tag_id = AUIK_STYLE_TAG_SLIDER;
        _fill_style.tag_id = AUIK_STYLE_TAG_SLIDER;
        _grab_style.tag_id = AUIK_STYLE_TAG_SLIDER_GRAB;
        _grab_hit_rect = detail::make_rect_data(id, _grab_style.tag_id);
        if (_max_value < _min_value) acul::swap(_min_value, _max_value);
        set_value(value);
    }

    slider::slider(u32 id, struct model_binding *binding, f32 min_value, f32 max_value, f32 range_start_value,
                   amal::axis axis, f32 size, struct widget_flags widget_flags)
        : slider(id, 0.0f, min_value, max_value, range_start_value, axis, size, widget_flags)
    {
        set_model_binding(binding);
    }

    style_update_flags slider::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;

        style_update_flags out = style_update_flags::none;
        bool track_or_fill_changed = false;
        bool grab_changed = false;
        if (style_selector_needs_resolution(_track_style))
            out |= detail::resolve_style_and_mark_redraw(_track_style, _track_style.tag_id, parent_id,
                                                         style_state::normal, track_or_fill_changed);
        apply_style_layout(get_theme()->get_style(_track_style.id));
        if (style_selector_needs_resolution(_fill_style))
            out |= detail::resolve_style_and_mark_redraw(_fill_style, _fill_style.tag_id, parent_id,
                                                         style_state::active, track_or_fill_changed);
        if (style_selector_needs_resolution(_grab_style))
            out |= detail::resolve_selector_style_and_mark_redraw(_grab_style, _grab_style.tag_id, parent_id,
                                                                  style_state::normal, grab_changed);

        const auto transition = detail::get_widget_style_selector_transition(id());
        if (transition.prev_id.tag_id == _grab_style.tag_id &&
            (transition.current_id.tag_id != _grab_style.tag_id || transition.prev_state != transition.current_state))
            out |= detail::resolve_selector_style_and_mark_redraw(_grab_style, _grab_style.tag_id, parent_id,
                                                                  style_state::normal, grab_changed);
        if (transition.current_id.tag_id == _grab_style.tag_id)
            out |= detail::resolve_selector_style_and_mark_redraw(_grab_style, _grab_style.tag_id, parent_id,
                                                                  transition.current_state, grab_changed);

        const enum style_state widget_grab_state = detail::resolve_grab_visual_state(style_state());
        if (widget_grab_state == style_state::active || widget_grab_state == style_state::focus)
            out |= detail::resolve_selector_style_and_mark_redraw(_grab_style, _grab_style.tag_id, parent_id,
                                                                  widget_grab_state, grab_changed);
        else if (transition.current_id.tag_id != _grab_style.tag_id)
            out |= detail::resolve_selector_style_and_mark_redraw(_grab_style, _grab_style.tag_id, parent_id,
                                                                  style_state::normal, grab_changed);

        if (track_or_fill_changed) rebuild_track_visuals();
        if (grab_changed) rebuild_grab_visual();
        return out;
    }

    amal::vec2 slider::resolve_grab_size(const style &grab_style) const
    {
        const amal::vec4 grab_padding = grab_style.padding();
        return {amal::max(grab_padding.x + grab_padding.z, 1.0f), amal::max(grab_padding.y + grab_padding.w, 1.0f)};
    }

    bool slider::resolve_range_values(f32 &out_start, f32 &out_end) const
    {
        if (!amal::isfinite(_range_start_value) || !amal::isfinite(_value)) return false;
        out_start = amal::clamp(_range_start_value, _min_value, _max_value);
        out_end = amal::clamp(_value, _min_value, _max_value);
        if (out_end < out_start) acul::swap(out_start, out_end);
        return true;
    }

    void slider::update_layout_min_size_force()
    {
        const auto &track_style = get_theme()->get_style(_track_style.id);
        const amal::vec4 margin = track_style.margin();
        const amal::vec2 min_size = detail::resolve_slider_min_body_size(*this, track_style, _axis);
        set_required_size({min_size.x + margin.x + margin.z, min_size.y + margin.y + margin.w});
    }

    void slider::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();

        const auto &style = get_theme()->get_style(_track_style.id);
        const amal::vec2 layout_origin = position();
        const amal::vec4 margin = style.margin();
        const amal::vec2 min_required = required_size();
        amal::vec2 slider_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                                  amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (width_fill()) slider_size.x = amal::max(slider_size.x, min_required.x - margin.x - margin.z);
        else if (!width_fixed()) slider_size.x = amal::max(slider_size.x, min_required.x - margin.x - margin.z);
        else slider_size.x = amal::max(slider_size.x, min_required.x - margin.x - margin.z);
        if (!height_fill() && !height_fixed()) slider_size.y = min_required.y - margin.y - margin.w;
        else slider_size.y = amal::max(slider_size.y, min_required.y - margin.y - margin.w);

        const amal::vec2 pos = {layout_origin.x + margin.x, layout_origin.y + margin.y};
        set_position(pos);
        set_layout_size(slider_size);
        widget::update_layout(true);
        ACUL_ENSURE(parent() && "slider must have parent");
        set_clip_id(parent()->content_clip_id());
        _grab_hit_rect.clip_id = clip_id();

        rebuild_track_visuals();
        rebuild_grab_visual();
    }

    void slider::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
        _track_rect.offset += delta;
        _grab_rect.offset += delta;
        _grab_hit_rect.bounds.offset += delta;
        _track_visual.translate(delta);
        _grab_visual.rect.offset += delta;
    }

    void slider::rebuild_clip_rects()
    {
        ACUL_ENSURE(parent() && "slider must have parent");
        set_clip_id(parent()->content_clip_id());
        draw_data_id *hit_ids[] = {&_track_visual.background_draw_id, &_track_visual.fill_draw_id,
                                   &_track_visual.border_draw_id, &_grab_draw_id};
        invalidate_hit_rect_batch(hit_ids, 4);
        _grab_hit_rect.clip_id = clip_id();
        rebuild_track_visuals();
        rebuild_grab_visual();
    }

    void slider::reset_draw_records()
    {
        detail::reset_track_draw_records(_track_visual);
        _grab_draw_id = {};
    }

    void slider::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        detail::assign_next_depth(this->depth_range(), _track_depth_range);
        detail::assign_next_depth(_track_depth_range, _grab_depth_range);
        rebuild_track_visuals();
        rebuild_grab_visual();
    }

    void slider::back_hit_depth()
    {
        widget::back_hit_depth();
        _grab_hit_rect.hit_depth = rect().hit_depth;
    }

    void slider::restore_hit_depth()
    {
        widget::restore_hit_depth();
        _grab_hit_rect.hit_depth = _grab_hit_rect.depth;
    }

    void slider::draw(draw_ctx &ctx)
    {
        auto *quad_stream = get_primary_quads_stream();
        bool hit_pending = can_emit_hit(ctx);
        auto track_hit_rect =
            detail::make_slider_track_hit_rect(id(), _track_style.tag_id, _track_rect, clip_id(),
                                               detail::resolve_slider_track_hit_depth(depth_range()), _axis);
        if (rect().hit_depth != rect().depth) track_hit_rect.hit_depth = rect().hit_depth;

        bool layer_hit = hit_pending;
        emit_quads_instance(ctx, quad_stream, _track_visual.background_draw_id, _track_visual.background,
                            track_hit_rect,
                            _track_visual.has_layer(detail::slider_track_visual::layer_bits::background), layer_hit);
        if (layer_hit) hit_pending = false;
        layer_hit = hit_pending;
        emit_quads_instance(ctx, quad_stream, _track_visual.fill_draw_id, _track_visual.fill, track_hit_rect,
                            _track_visual.has_layer(detail::slider_track_visual::layer_bits::fill), layer_hit);
        if (layer_hit) hit_pending = false;
        layer_hit = hit_pending;
        emit_quads_instance(ctx, quad_stream, _track_visual.border_draw_id, _track_visual.border, track_hit_rect,
                            _track_visual.has_layer(detail::slider_track_visual::layer_bits::border), layer_hit);
        if (layer_hit) hit_pending = false;
        emit_context_draw(ctx, quad_stream, _grab_draw_id, &_grab_visual, _grab_hit_rect, can_emit_hit(ctx));
    }

    bool slider::has_draw_record() const
    {
        return detail::has_render_record(_grab_draw_id) || detail::has_any_track_record(_track_visual);
    }

    void slider::set_value(f32 new_value)
    {
        f32 clamped = amal::clamp(new_value, _min_value, _max_value);
        if (_step > 0.0f)
        {
            const f32 normalized = (clamped - _min_value) / _step;
            clamped = _min_value + amal::round(normalized) * _step;
            clamped = amal::clamp(clamped, _min_value, _max_value);
        }
        if (_value == clamped) return;
        _value = clamped;
        const bool prevented = mark_changed();
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
        rebuild_track_fill_visual();
        rebuild_grab_visual();
        if (!prevented) redraw_external(has_draw_record());
    }

    void slider::set_model_binding(struct model_binding *binding)
    {
        if (_model_binding) _model_binding->on_field_change = nullptr;
        _model_binding = binding;
        if (!_model_binding) return;
        _model_binding->on_field_change = [this](model_record_id, model_field_id) {
            f32 value = 0.0f;
            if (!read_model_binding_value(*_model_binding, value)) return;
            set_value(value);
        };
        attach_model_binding(*_model_binding);
        f32 value = 0.0f;
        if (read_model_binding_value(*_model_binding, value)) set_value(value);
    }

    void slider::set_range_start_value(f32 value)
    {
        _range_start_value = amal::clamp(value, _min_value, _max_value);
        rebuild_track_fill_visual();
    }

    void slider::set_step(f32 step)
    {
        _step = amal::max(step, 0.0f);
        set_value(_value);
    }

    void slider::set_axis(amal::axis axis)
    {
        if (_axis == axis) return;
        _axis = axis;
        rebuild_cached_visuals();
        redraw_external(has_draw_record());
    }

    void slider::set_style_tags(u32 track_tag_id, u32 fill_tag_id, u32 grab_tag_id)
    {
        _track_style = {theme::STYLE_ID_INVALID, track_tag_id};
        _fill_style = {theme::STYLE_ID_INVALID, fill_tag_id};
        _grab_style = {theme::STYLE_ID_INVALID, grab_tag_id};
        _grab_hit_rect.id.tag_id = grab_tag_id;
        rebuild_cached_visuals();
    }

    void slider::update_value_from_mouse()
    {
        const f32 t = detail::resolve_slider_factor_from_mouse(_track_rect, _drag_grab_offset, _axis);
        set_value(_min_value + (_max_value - _min_value) * t);
        if (_model_binding) set_model_binding_value<f32>(*_model_binding, _value);
    }

    void slider::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        (void)click_count;
        if (key != mouse_key::left) return;

        if (state == key_press_state::press)
        {
            if (detail::is_slider_grab_hit(detail::get_context().io.clicked_id, id(), _grab_style.tag_id))
            {
                add_render_command<detail::click_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
                return;
            }
            update_value_from_mouse();
            add_render_command<detail::click_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
            return;
        }

        if (state == key_press_state::release)
            add_render_command<detail::click_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
    }

    void slider::on_drag(const amal::vec2 &delta, key_press_state state)
    {
        (void)delta;
        if (state == key_press_state::press)
        {
            const auto drag_id = detail::get_context().io.drag_id;
            if (detail::is_slider_grab_hit(drag_id, id(), _grab_style.tag_id))
                _drag_grab_offset = detail::resolve_drag_mouse_offset(_grab_rect, _axis);
            else
            {
                _drag_grab_offset = 0.0f;
                update_value_from_mouse();
            }
        }
        else if (state == key_press_state::repeat) update_value_from_mouse();
        else if (state == key_press_state::release) _drag_grab_offset = 0.0f;
        else return;

        add_render_command<detail::drag_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
    }

    void slider::rebuild_track_fill_visual()
    {
        if (_fill_style.id == theme::STYLE_ID_INVALID)
        {
            _track_visual.clear_layer(detail::slider_track_visual::layer_bits::fill);
            return;
        }
        f32 range_start = 0.0f;
        f32 range_end = 0.0f;
        if (!resolve_range_values(range_start, range_end))
        {
            _track_visual.clear_layer(detail::slider_track_visual::layer_bits::fill);
            return;
        }

        const f32 full = amal::max(_max_value - _min_value, 1e-5f);
        const f32 start_t = amal::clamp((range_start - _min_value) / full, 0.0f, 1.0f);
        const f32 end_t = amal::clamp((range_end - _min_value) / full, 0.0f, 1.0f);
        const f32 left_t = amal::min(start_t, end_t);
        const f32 right_t = amal::max(start_t, end_t);

        const auto &fill_style = get_theme()->get_style(_fill_style.id);
        _track_visual.fill.rect = _track_rect;
        if (_axis == amal::axis::y)
        {
            const f32 top_y = _track_rect.offset.y + _track_rect.size.y * (1.0f - right_t);
            const f32 bottom_y = _track_rect.offset.y + _track_rect.size.y * (1.0f - left_t);
            _track_visual.fill.rect.offset.y = top_y;
            _track_visual.fill.rect.size.y = amal::max(bottom_y - top_y, 0.0f);
        }
        else
        {
            const f32 left_x = _track_rect.offset.x + _track_rect.size.x * left_t;
            const f32 right_x = _track_rect.offset.x + _track_rect.size.x * right_t;
            _track_visual.fill.rect.offset.x = left_x;
            _track_visual.fill.rect.size.x = amal::max(right_x - left_x, 0.0f);
        }
        _track_visual.fill.z_order = detail::next_depth(_track_depth_range);
        const bool fill_drawable = fill_quads_instance_by_style(fill_style, clip_id(), _track_visual.fill) &&
                                   !amal::is_rect_empty(_track_rect);
        if (!fill_drawable)
        {
            _track_visual.clear_layer(detail::slider_track_visual::layer_bits::fill);
            _track_visual.fill.background_color = 0;
            _track_visual.fill.border_color = 0;
            _track_visual.fill.border_thickness = 0.0f;
            _track_visual.fill.mask &= ~(static_cast<u32>(AUIK_HAS_BORDER_BIT) << 20u);
            return;
        }
        _track_visual.set_layer(detail::slider_track_visual::layer_bits::fill);

        if (!fill_style.has_visible_border())
        {
            _track_visual.fill.border_thickness = 0.0f;
            _track_visual.fill.mask &= ~(static_cast<u32>(AUIK_HAS_BORDER_BIT) << 20u);
        }
    }

    void slider::rebuild_track_visuals()
    {
        if (_track_style.id == theme::STYLE_ID_INVALID || _grab_style.id == theme::STYLE_ID_INVALID) return;
        const auto &track_style = get_theme()->get_style(_track_style.id);
        _track_rect = detail::resolve_slider_track_rect(bounds(), track_style, _axis);
        detail::build_quad_slider_track_visual(_track_visual, track_style, _track_rect, _track_depth_range, clip_id());
        rebuild_track_fill_visual();
    }

    void slider::rebuild_grab_visual()
    {
        if (_track_style.id == theme::STYLE_ID_INVALID || _grab_style.id == theme::STYLE_ID_INVALID) return;

        const auto &grab_style = get_theme()->get_style(_grab_style.id);
        const amal::vec2 grab_size = resolve_grab_size(grab_style);
        const f32 grab_w = amal::max(amal::round(grab_size.x), 3.0f);
        const f32 grab_h = amal::max(amal::round(grab_size.y), 3.0f);
        const f32 range = amal::max(_max_value - _min_value, 1e-5f);
        const f32 factor = amal::clamp((value() - _min_value) / range, 0.0f, 1.0f);
        _grab_rect = detail::resolve_slider_grab_rect(_track_rect, grab_style, factor, {grab_w, grab_h}, _axis);
        _grab_hit_rect.bounds = _grab_rect;
        _grab_hit_rect.depth = detail::next_depth(_grab_depth_range);
        _grab_hit_rect.hit_depth = _grab_hit_rect.depth;

        const u16 grab_clip_id = clip_id();
        const f32 grab_z = detail::next_depth(_grab_depth_range);
        _grab_visual.rect = _grab_rect;
        _grab_visual.z_order = grab_z;
        fill_quads_instance_by_style(grab_style, grab_clip_id, _grab_visual);
        if (!grab_style.has_visible_border())
        {
            _grab_visual.border_thickness = 0.0f;
            _grab_visual.mask &= ~(static_cast<u32>(AUIK_HAS_BORDER_BIT) << 20u);
        }
    }

    void slider::rebuild_cached_visuals()
    {
        rebuild_track_visuals();
        rebuild_grab_visual();
    }

    gradient_slider::gradient_slider(u32 id, f32 value, f32 min_value, f32 max_value,
                                     const acul::vector<amal::vec4> &colors, amal::axis axis, f32 size,
                                     struct widget_flags widget_flags)
        : widget(id, widget_flags, event_flags::click | event_flags::drag,
                 {{0.0f, 0.0f}, detail::make_slider_style_size(size, axis)}, AUIK_STYLE_TAG_GRADIENT_SLIDER),
          _value(value),
          _min_value(min_value),
          _max_value(max_value),
          _axis(axis),
          _colors(colors)
    {
        _track_style.tag_id = AUIK_STYLE_TAG_GRADIENT_SLIDER;
        _grab_style.tag_id = AUIK_STYLE_TAG_GRADIENT_SLIDER_GRAB;
        _grab_hit_rect = detail::make_rect_data(id, _grab_style.tag_id);
        if (_max_value < _min_value) acul::swap(_min_value, _max_value);
        set_value(value);
    }

    gradient_slider::gradient_slider(u32 id, struct model_binding *binding, f32 min_value, f32 max_value,
                                     const acul::vector<amal::vec4> &colors, amal::axis axis, f32 size,
                                     struct widget_flags widget_flags)
        : gradient_slider(id, 0.0f, min_value, max_value, colors, axis, size, widget_flags)
    {
        set_model_binding(binding);
    }

    style_update_flags gradient_slider::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;

        style_update_flags out = style_update_flags::none;
        bool track_changed = false;
        bool grab_changed = false;

        auto resolve_track_state = [&](enum style_state state) -> style_update_flags {
            const auto flags = resolve_style_selector(_track_style, _track_style.tag_id, parent_id, state);
            if (flags & style_update_flags::redraw) track_changed = true;
            return flags;
        };

        auto resolve_grab_state = [&](enum style_state state) -> style_update_flags {
            const auto flags = detail::resolve_selector_style_and_mark_redraw(_grab_style, _grab_style.tag_id,
                                                                              parent_id, state, grab_changed);
            if (flags & style_update_flags::redraw) grab_changed = true;
            return flags;
        };

        if (style_selector_needs_resolution(_track_style)) out |= resolve_track_state(style_state::normal);
        apply_style_layout(get_theme()->get_style(_track_style.id));
        if (style_selector_needs_resolution(_grab_style)) out |= resolve_grab_state(style_state::normal);

        const auto transition = detail::get_widget_style_selector_transition(id());
        if (transition.prev_id.tag_id == _grab_style.tag_id &&
            (transition.current_id.tag_id != _grab_style.tag_id || transition.prev_state != transition.current_state))
            out |= resolve_grab_state(style_state::normal);
        if (transition.current_id.tag_id == _grab_style.tag_id) out |= resolve_grab_state(transition.current_state);

        const enum style_state widget_grab_state = detail::resolve_grab_visual_state(style_state());
        if (widget_grab_state == style_state::active || widget_grab_state == style_state::focus)
            out |= resolve_grab_state(widget_grab_state);
        else if (transition.current_id.tag_id != _grab_style.tag_id) out |= resolve_grab_state(style_state::normal);

        if (track_changed) rebuild_track_visuals();
        if (grab_changed) rebuild_grab_visual();
        return out;
    }

    amal::vec2 gradient_slider::resolve_grab_size(const style &grab_style) const
    {
        const amal::vec4 grab_padding = grab_style.padding();
        return {amal::max(grab_padding.x + grab_padding.z, 1.0f), amal::max(grab_padding.y + grab_padding.w, 1.0f)};
    }

    amal::vec4 gradient_slider::resolve_active_color(f32 factor) const
    {
        return detail::sample_gradient_color(_colors.data(), static_cast<u32>(_colors.size()), factor);
    }

    void gradient_slider::update_layout_min_size_force()
    {
        const auto &track_style = get_theme()->get_style(_track_style.id);
        const amal::vec4 margin = track_style.margin();
        const amal::vec2 min_size = detail::resolve_slider_min_body_size(*this, track_style, _axis);
        set_required_size({min_size.x + margin.x + margin.z, min_size.y + margin.y + margin.w});
    }

    void gradient_slider::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();

        const auto &style = get_theme()->get_style(_track_style.id);
        const amal::vec2 layout_origin = position();
        const amal::vec4 margin = style.margin();
        const amal::vec2 min_required = required_size();
        amal::vec2 slider_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                                  amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (width_fill()) slider_size.x = amal::max(slider_size.x, min_required.x - margin.x - margin.z);
        else if (!width_fixed()) slider_size.x = amal::max(slider_size.x, min_required.x - margin.x - margin.z);
        else slider_size.x = amal::max(slider_size.x, min_required.x - margin.x - margin.z);
        if (!height_fill() && !height_fixed()) slider_size.y = min_required.y - margin.y - margin.w;
        else slider_size.y = amal::max(slider_size.y, min_required.y - margin.y - margin.w);

        const amal::vec2 pos = {layout_origin.x + margin.x, layout_origin.y + margin.y};
        const amal::vec2 old_pos = position();
        const amal::vec2 old_size = size();
        const bool can_translate_cache = min_size_known && old_size.x == slider_size.x && old_size.y == slider_size.y &&
                                         (old_pos.x != pos.x || old_pos.y != pos.y);
        set_position(pos);
        set_layout_size(slider_size);
        widget::update_layout(true);
        ACUL_ENSURE(parent() && "gradient_slider must have parent");
        set_clip_id(parent()->content_clip_id());
        _grab_hit_rect.clip_id = clip_id();

        if (can_translate_cache)
        {
            const amal::vec2 delta = pos - old_pos;
            detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
            _track_rect.offset += delta;
            _grab_rect.offset += delta;
            _grab_hit_rect.bounds.offset += delta;
            _track_visual.translate(delta);
            _gradient_visual.translate(delta);
            _grab_visual.rect.offset += delta;
            _grab_back_visual.rect.offset += delta;
        }
        else
        {
            rebuild_track_visuals();
            rebuild_grab_visual();
        }
    }

    void gradient_slider::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
        _track_rect.offset += delta;
        _grab_rect.offset += delta;
        _grab_hit_rect.bounds.offset += delta;
        _track_visual.translate(delta);
        _gradient_visual.translate(delta);
        _grab_visual.rect.offset += delta;
        _grab_back_visual.rect.offset += delta;
    }

    void gradient_slider::rebuild_clip_rects()
    {
        ACUL_ENSURE(parent() && "gradient_slider must have parent");
        set_clip_id(parent()->content_clip_id());
        draw_data_id *hit_ids[] = {&_track_visual.background_draw_id,
                                   &_track_visual.fill_draw_id,
                                   &_track_visual.border_draw_id,
                                   &_gradient_visual.draw_id,
                                   &_grab_draw_id,
                                   &_grab_back_draw_id};
        invalidate_hit_rect_batch(hit_ids, 6);
        _grab_hit_rect.clip_id = clip_id();
        rebuild_track_visuals();
        rebuild_grab_visual();
    }

    void gradient_slider::reset_draw_records()
    {
        detail::reset_track_draw_records(_track_visual);
        _gradient_visual.draw_id = {};
        _grab_draw_id = {};
        _grab_back_draw_id = {};
    }

    void gradient_slider::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        detail::assign_next_depth(this->depth_range(), _track_depth_range);
        detail::assign_next_depth(_track_depth_range, _grab_depth_range);
        rebuild_track_visuals();
        rebuild_grab_visual();
    }

    void gradient_slider::back_hit_depth()
    {
        widget::back_hit_depth();
        _grab_hit_rect.hit_depth = rect().hit_depth;
    }

    void gradient_slider::restore_hit_depth()
    {
        widget::restore_hit_depth();
        _grab_hit_rect.hit_depth = _grab_hit_rect.depth;
    }

    void gradient_slider::draw(draw_ctx &ctx)
    {
        auto *quad_stream = get_primary_quads_stream();
        auto *overlay_quad_stream = get_overlay_quads_stream();
        auto *vertex_stream = get_primary_vertex_stream();
        bool hit_pending = can_emit_hit(ctx);
        auto track_hit_rect =
            detail::make_slider_track_hit_rect(id(), _track_style.tag_id, _track_rect, clip_id(),
                                               detail::resolve_slider_track_hit_depth(depth_range()), _axis);
        if (rect().hit_depth != rect().depth) track_hit_rect.hit_depth = rect().hit_depth;

        bool layer_hit = hit_pending;
        emit_quads_instance(ctx, quad_stream, _track_visual.background_draw_id, _track_visual.background,
                            track_hit_rect,
                            _track_visual.has_layer(detail::slider_track_visual::layer_bits::background), layer_hit);
        if (layer_hit) hit_pending = false;
        if (_gradient_visual.valid || ((ctx.reason & draw_reason_flags::invalidate) &&
                                       _gradient_visual.draw_id.render_id != AUIK_INVALID_DRAW_DATA_ID))
        {
            emit_vertex_stream_batch(ctx, vertex_stream, _gradient_visual.draw_id, _gradient_visual.data.batch,
                                     track_hit_rect, hit_pending, _gradient_visual.data.offset_dirty);
            _gradient_visual.data.offset_dirty = false;
            hit_pending = false;
        }
        layer_hit = hit_pending;
        emit_quads_instance(ctx, quad_stream, _track_visual.border_draw_id, _track_visual.border, track_hit_rect,
                            _track_visual.has_layer(detail::slider_track_visual::layer_bits::border), layer_hit);
        if (layer_hit) hit_pending = false;
        const bool grab_back_visible = _grab_back_visual.rect.size.x > 0.0f && _grab_back_visual.rect.size.y > 0.0f;
        emit_quads_instance(ctx, overlay_quad_stream, _grab_back_draw_id, _grab_back_visual, _grab_hit_rect,
                            grab_back_visible, false);
        emit_context_draw(ctx, overlay_quad_stream, _grab_draw_id, &_grab_visual, _grab_hit_rect, can_emit_hit(ctx));
    }

    bool gradient_slider::has_draw_record() const
    {
        return detail::has_render_record(_grab_draw_id) || detail::has_render_record(_grab_back_draw_id) ||
               detail::has_any_track_record(_track_visual) || detail::has_render_record(_gradient_visual.draw_id);
    }

    void gradient_slider::set_value(f32 new_value)
    {
        f32 clamped = amal::clamp(new_value, _min_value, _max_value);
        if (_step > 0.0f)
        {
            const f32 normalized = (clamped - _min_value) / _step;
            clamped = _min_value + amal::round(normalized) * _step;
            clamped = amal::clamp(clamped, _min_value, _max_value);
        }
        if (_value == clamped) return;
        _value = clamped;
        const bool prevented = mark_changed();
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
        rebuild_grab_visual();
        if (!prevented) redraw_external(has_draw_record());
    }

    void gradient_slider::set_model_binding(struct model_binding *binding)
    {
        if (_model_binding) _model_binding->on_field_change = nullptr;
        _model_binding = binding;
        if (!_model_binding) return;
        _model_binding->on_field_change = [this](model_record_id, model_field_id) {
            f32 value = 0.0f;
            if (!read_model_binding_value(*_model_binding, value)) return;
            set_value(value);
        };
        attach_model_binding(*_model_binding);
        f32 value = 0.0f;
        if (read_model_binding_value(*_model_binding, value)) set_value(value);
    }

    void gradient_slider::set_step(f32 step)
    {
        _step = amal::max(step, 0.0f);
        set_value(_value);
    }

    void gradient_slider::set_axis(amal::axis axis)
    {
        if (_axis == axis) return;
        _axis = axis;
        rebuild_cached_visuals();
        redraw_external(has_draw_record());
    }

    void gradient_slider::set_style_tags(u32 track_tag_id, u32 grab_tag_id)
    {
        _track_style = {theme::STYLE_ID_INVALID, track_tag_id};
        _grab_style = {theme::STYLE_ID_INVALID, grab_tag_id};
        _grab_hit_rect.id.tag_id = grab_tag_id;
        rebuild_cached_visuals();
    }

    void gradient_slider::update_value_from_mouse()
    {
        const f32 t = detail::resolve_slider_factor_from_mouse(_track_rect, _drag_grab_offset, _axis);
        set_value(_min_value + (_max_value - _min_value) * t);
        if (_model_binding) set_model_binding_value<f32>(*_model_binding, _value);
    }

    void gradient_slider::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        (void)click_count;
        if (key != mouse_key::left) return;

        if (state == key_press_state::press)
        {
            if (detail::is_slider_grab_hit(detail::get_context().io.clicked_id, id(), _grab_style.tag_id))
            {
                add_render_command<detail::click_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
                return;
            }
            update_value_from_mouse();
            add_render_command<detail::click_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
            return;
        }

        if (state == key_press_state::release)
            add_render_command<detail::click_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
    }

    void gradient_slider::on_drag(const amal::vec2 &delta, key_press_state state)
    {
        (void)delta;
        if (state == key_press_state::press)
        {
            const auto drag_id = detail::get_context().io.drag_id;
            if (detail::is_slider_grab_hit(drag_id, id(), _grab_style.tag_id))
                _drag_grab_offset = detail::resolve_drag_mouse_offset(_grab_rect, _axis);
            else
            {
                _drag_grab_offset = 0.0f;
                update_value_from_mouse();
            }
        }
        else if (state == key_press_state::repeat) update_value_from_mouse();
        else if (state == key_press_state::release) _drag_grab_offset = 0.0f;
        else return;

        add_render_command<detail::drag_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
    }

    void gradient_slider::rebuild_track_visuals()
    {
        if (_track_style.id == theme::STYLE_ID_INVALID || _grab_style.id == theme::STYLE_ID_INVALID) return;
        const auto &track_style = get_theme()->get_style(_track_style.id);
        _track_rect = detail::resolve_slider_track_rect(bounds(), track_style, _axis);
        detail::build_gradient_slider_track_visual(_track_visual, _gradient_visual, track_style, _track_rect,
                                                   _track_depth_range, clip_id(), _colors.data(),
                                                   static_cast<u32>(_colors.size()));
    }

    void gradient_slider::rebuild_grab_visual()
    {
        if (_track_style.id == theme::STYLE_ID_INVALID || _grab_style.id == theme::STYLE_ID_INVALID) return;

        const auto &grab_style = get_theme()->get_style(_grab_style.id);
        const amal::vec2 grab_size = resolve_grab_size(grab_style);
        const f32 grab_w = amal::max(amal::round(grab_size.x), 3.0f);
        const f32 grab_h = amal::max(amal::round(grab_size.y), 3.0f);
        const f32 range = amal::max(_max_value - _min_value, 1e-5f);
        const f32 factor = amal::clamp((value() - _min_value) / range, 0.0f, 1.0f);
        _grab_rect = detail::resolve_slider_grab_rect(_track_rect, grab_style, factor, {grab_w, grab_h}, _axis);
        _grab_hit_rect.bounds = _grab_rect;
        _grab_hit_rect.depth = detail::next_depth(_grab_depth_range);
        _grab_hit_rect.hit_depth = _grab_hit_rect.depth;

        const u16 grab_clip_id = clip_id();
        const f32 grab_z = detail::next_depth(_grab_depth_range);
        _grab_visual.rect = _grab_rect;
        _grab_visual.z_order = grab_z;
        _grab_back_visual = {};

        if (const style *border_style = get_theme()->get_desc_style(AUIK_STYLE_TAG_GRADIENT_SLIDER_GRAB_BORDER))
        {
            const amal::vec2 border_size = resolve_grab_size(*border_style);
            const f32 border_w = amal::max(amal::round(border_size.x), _grab_rect.size.x);
            const f32 border_h = amal::max(amal::round(border_size.y), _grab_rect.size.y);
            const f32 center_x = _grab_rect.offset.x + _grab_rect.size.x * 0.5f;
            const f32 center_y = _grab_rect.offset.y + _grab_rect.size.y * 0.5f;
            const amal::rect border_rect =
                detail::resolve_slider_grab_rect(*border_style, center_x, center_y, {border_w, border_h});
            detail::fill_gradient_grab_instance(*border_style, border_rect, grab_z, grab_clip_id,
                                                border_style->background_color(), border_style->border_thickness(),
                                                _grab_back_visual);
        }

        detail::fill_gradient_grab_instance(grab_style, _grab_rect, grab_z, grab_clip_id,
                                            detail::pack_rgba8(resolve_active_color(factor)),
                                            grab_style.border_thickness(), _grab_visual);
    }

    void gradient_slider::rebuild_cached_visuals()
    {
        rebuild_track_visuals();
        rebuild_grab_visual();
    }

    transparency_slider::transparency_slider(u32 id, f32 value, f32 min_value, f32 max_value, f32 size,
                                             const amal::vec4 &color, amal::axis axis, struct widget_flags widget_flags)
        : widget(id, widget_flags, event_flags::click | event_flags::drag,
                 {{0.0f, 0.0f}, detail::make_slider_style_size(size, axis)}, AUIK_STYLE_TAG_GRADIENT_SLIDER),
          _value(value),
          _min_value(min_value),
          _max_value(max_value),
          _axis(axis),
          _checker(acul::alloc<checker_image>(id, detail::make_slider_style_size(size, axis),
                                              AUIK_STYLE_TAG_GRADIENT_SLIDER, widget_flags::visible)),
          _color(color)
    {
        _track_style.tag_id = AUIK_STYLE_TAG_GRADIENT_SLIDER;
        _grab_style.tag_id = AUIK_STYLE_TAG_GRADIENT_SLIDER_GRAB;
        _grab_hit_rect = detail::make_rect_data(id, _grab_style.tag_id);
        _checker->set_parent(this);
        _colors.resize(2u);
        rebuild_gradient_colors();
        if (_max_value < _min_value) acul::swap(_min_value, _max_value);
        set_value(value);
    }

    transparency_slider::~transparency_slider() { acul::release(_checker); }

    style_update_flags transparency_slider::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;

        style_update_flags out = style_update_flags::none;
        bool track_changed = false;
        bool grab_changed = false;

        auto resolve_track_state = [&](enum style_state state) -> style_update_flags {
            const auto flags = resolve_style_selector(_track_style, _track_style.tag_id, parent_id, state);
            if (flags & style_update_flags::redraw) track_changed = true;
            return flags;
        };

        auto resolve_grab_state = [&](enum style_state state) -> style_update_flags {
            const auto flags = detail::resolve_selector_style_and_mark_redraw(_grab_style, _grab_style.tag_id,
                                                                              parent_id, state, grab_changed);
            if (flags & style_update_flags::redraw) grab_changed = true;
            return flags;
        };

        if (style_selector_needs_resolution(_track_style)) out |= resolve_track_state(style_state::normal);
        apply_style_layout(get_theme()->get_style(_track_style.id));
        if (style_selector_needs_resolution(_grab_style)) out |= resolve_grab_state(style_state::normal);

        const auto transition = detail::get_widget_style_selector_transition(id());
        if (transition.prev_id.tag_id == _grab_style.tag_id &&
            (transition.current_id.tag_id != _grab_style.tag_id || transition.prev_state != transition.current_state))
            out |= resolve_grab_state(style_state::normal);
        if (transition.current_id.tag_id == _grab_style.tag_id) out |= resolve_grab_state(transition.current_state);

        const enum style_state widget_grab_state = detail::resolve_grab_visual_state(style_state());
        if (widget_grab_state == style_state::active || widget_grab_state == style_state::focus)
            out |= resolve_grab_state(widget_grab_state);
        else if (transition.current_id.tag_id != _grab_style.tag_id) out |= resolve_grab_state(style_state::normal);

        if (track_changed) rebuild_track_visuals();
        if (grab_changed) rebuild_grab_visual();
        return out;
    }

    amal::vec2 transparency_slider::resolve_grab_size(const style &grab_style) const
    {
        const amal::vec4 grab_padding = grab_style.padding();
        return {amal::max(grab_padding.x + grab_padding.z, 1.0f), amal::max(grab_padding.y + grab_padding.w, 1.0f)};
    }

    amal::rect transparency_slider::resolve_track_rect(const amal::rect &bounds, const style &track_style) const
    {
        if (_axis != amal::axis::y) return detail::resolve_slider_track_rect(bounds, track_style, _axis);

        const amal::vec4 track_padding = track_style.padding();
        const f32 min_track_w =
            amal::max(6.0f, track_style.border_radius() > 0.0f ? track_style.border_radius() * 2.0f : 0.0f);
        const f32 padded_w = track_padding.x + track_padding.z;
        const f32 desired_track_w = padded_w > 0.0f ? padded_w : min_track_w;
        const f32 track_w = amal::min(bounds.size.x, desired_track_w);
        amal::rect out = bounds;
        out.offset.x += (bounds.size.x - track_w) * 0.5f;
        out.size.x = track_w;
        return out;
    }

    amal::rect transparency_slider::resolve_grab_rect(const style &grab_style, f32 factor,
                                                      const amal::vec2 &visual_size) const
    {
        if (_axis == amal::axis::y)
        {
            const f32 grab_w = amal::max(amal::round(visual_size.x), 3.0f);
            const f32 grab_h = amal::max(amal::round(visual_size.y), 3.0f);
            const amal::vec4 margin = grab_style.margin();
            const f32 outer_half_h = (grab_h + margin.y + margin.w) * 0.5f;
            const f32 min_center_y = _track_rect.offset.y + outer_half_h;
            const f32 max_center_y = _track_rect.offset.y + _track_rect.size.y - outer_half_h;
            f32 center_y = _track_rect.offset.y + _track_rect.size.y * (1.0f - factor);
            if (max_center_y > min_center_y) center_y = min_center_y + (max_center_y - min_center_y) * (1.0f - factor);
            else center_y = _track_rect.offset.y + _track_rect.size.y * 0.5f;
            const f32 center_x = _track_rect.offset.x + _track_rect.size.x * 0.5f;
            return detail::resolve_slider_grab_rect(grab_style, center_x, center_y, {grab_w, grab_h});
        }

        const f32 grab_w = amal::max(amal::round(visual_size.x), 3.0f);
        const f32 grab_h = amal::max(amal::round(visual_size.y), 3.0f);
        const f32 outer_half_w = detail::resolve_slider_grab_outer_half_width(grab_style, grab_w);
        const f32 min_center_x = _track_rect.offset.x + outer_half_w;
        const f32 max_center_x = _track_rect.offset.x + _track_rect.size.x - outer_half_w;
        f32 center_x = _track_rect.offset.x + _track_rect.size.x * factor;
        if (max_center_x > min_center_x) center_x = min_center_x + (max_center_x - min_center_x) * factor;
        else center_x = _track_rect.offset.x + _track_rect.size.x * 0.5f;
        center_x = detail::apply_edge_grab_bias(center_x, factor);
        const f32 center_y = _track_rect.offset.y + _track_rect.size.y * 0.5f;
        return detail::resolve_slider_grab_rect(grab_style, center_x, center_y, {grab_w, grab_h});
    }

    amal::vec4 transparency_slider::resolve_active_color(f32 factor) const
    {
        return {_color.r, _color.g, _color.b, factor};
    }

    void transparency_slider::rebuild_gradient_colors()
    {
        if (_colors.size() < 2u) _colors.resize(2u);
        _colors[0] = {_color.r, _color.g, _color.b, 0.0f};
        _colors[1] = {_color.r, _color.g, _color.b, 1.0f};
    }

    void transparency_slider::update_layout_min_size_force()
    {
        const auto &track_style = get_theme()->get_style(_track_style.id);
        const amal::vec4 margin = track_style.margin();
        const amal::vec4 padding = track_style.padding();

        amal::vec2 min_size = {size_concrete(style_size().x) ? style_size().x : 0.0f,
                               size_concrete(style_size().y) ? style_size().y : 0.0f};
        const f32 min_track_h =
            amal::max(6.0f, track_style.border_radius() > 0.0f ? track_style.border_radius() * 2.0f : 0.0f);
        const f32 padded_h = padding.y + padding.w;
        const f32 total_h = padded_h > 0.0f ? padded_h : min_track_h;

        if (_axis == amal::axis::y)
        {
            if (height_fill()) min_size.y = 24.0f;
            else if (!height_fixed()) min_size.y = 0.0f;
            else if (min_size.y <= 0.0f) min_size.y = 160.0f;
            if (width_fill()) min_size.x = 0.0f;
            if (min_size.x <= 0.0f) min_size.x = total_h;
            else min_size.x = amal::max(min_size.x, total_h);
            if (min_size.y > 0.0f) min_size.y = amal::max(min_size.y, 24.0f + margin.y + margin.w);
        }
        else
        {
            if (width_fill()) min_size.x = 24.0f;
            else if (!width_fixed()) min_size.x = 0.0f;
            else if (min_size.x <= 0.0f) min_size.x = 160.0f;
            if (height_fill()) min_size.y = 0.0f;
            if (min_size.y <= 0.0f) min_size.y = total_h;
            else min_size.y = amal::max(min_size.y, total_h);
            if (min_size.x > 0.0f) min_size.x = amal::max(min_size.x, 24.0f + margin.x + margin.z);
        }
        set_required_size({min_size.x + margin.x + margin.z, min_size.y + margin.y + margin.w});
    }

    void transparency_slider::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();

        const auto &style = get_theme()->get_style(_track_style.id);
        const amal::vec2 layout_origin = position();
        const amal::vec4 margin = style.margin();
        const amal::vec2 min_required = required_size();
        amal::vec2 slider_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                                  amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (width_fill()) slider_size.x = amal::max(slider_size.x, min_required.x - margin.x - margin.z);
        else if (!width_fixed()) slider_size.x = amal::max(slider_size.x, min_required.x - margin.x - margin.z);
        else slider_size.x = amal::max(slider_size.x, min_required.x - margin.x - margin.z);
        if (!height_fill() && !height_fixed()) slider_size.y = min_required.y - margin.y - margin.w;
        else slider_size.y = amal::max(slider_size.y, min_required.y - margin.y - margin.w);

        const amal::vec2 pos = {layout_origin.x + margin.x, layout_origin.y + margin.y};
        const amal::vec2 old_pos = position();
        const amal::vec2 old_size = size();
        const bool can_translate_cache = min_size_known && old_size.x == slider_size.x && old_size.y == slider_size.y &&
                                         (old_pos.x != pos.x || old_pos.y != pos.y);
        set_position(pos);
        set_layout_size(slider_size);
        widget::update_layout(true);
        ACUL_ENSURE(parent() && "transparency_slider must have parent");
        set_clip_id(parent()->content_clip_id());
        _grab_hit_rect.clip_id = clip_id();

        if (can_translate_cache)
        {
            const amal::vec2 delta = pos - old_pos;
            detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
            _track_rect.offset += delta;
            _grab_rect.offset += delta;
            _grab_hit_rect.bounds.offset += delta;
            if (_checker) _checker->translate(delta);
            _track_visual.translate(delta);
            _gradient_visual.translate(delta);
            _grab_visual.rect.offset += delta;
            _grab_back_visual.rect.offset += delta;
        }
        else
        {
            rebuild_track_visuals();
            rebuild_grab_visual();
        }
    }

    transparency_slider::transparency_slider(u32 id, struct model_binding *binding, f32 min_value, f32 max_value,
                                             f32 size, const amal::vec4 &color, amal::axis axis,
                                             struct widget_flags widget_flags)
        : transparency_slider(id, 0.0f, min_value, max_value, size, color, axis, widget_flags)
    {
        set_model_binding(binding);
    }

    void transparency_slider::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
        _track_rect.offset += delta;
        _grab_rect.offset += delta;
        _grab_hit_rect.bounds.offset += delta;
        if (_checker) _checker->translate(delta);
        _track_visual.translate(delta);
        _gradient_visual.translate(delta);
        _grab_visual.rect.offset += delta;
        _grab_back_visual.rect.offset += delta;
    }

    void transparency_slider::rebuild_clip_rects()
    {
        ACUL_ENSURE(parent() && "transparency_slider must have parent");
        set_clip_id(parent()->content_clip_id());
        draw_data_id *hit_ids[] = {&_track_visual.background_draw_id,
                                   &_track_visual.fill_draw_id,
                                   &_track_visual.border_draw_id,
                                   &_gradient_visual.draw_id,
                                   &_grab_draw_id,
                                   &_grab_back_draw_id};
        invalidate_hit_rect_batch(hit_ids, 6);
        _grab_hit_rect.clip_id = clip_id();
        if (_checker) _checker->rebuild_clip_rects();
        rebuild_track_visuals();
        rebuild_grab_visual();
    }

    void transparency_slider::reset_draw_records()
    {
        detail::reset_track_draw_records(_track_visual);
        _gradient_visual.draw_id = {};
        _grab_draw_id = {};
        _grab_back_draw_id = {};
        if (_checker) _checker->reset_draw_records();
    }

    void transparency_slider::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        detail::assign_next_depth(this->depth_range(), _track_depth_range);
        detail::assign_next_depth(_track_depth_range, _grab_depth_range);
        if (_checker) _checker->update_depth(_track_depth_range);
        rebuild_track_visuals();
        rebuild_grab_visual();
    }

    void transparency_slider::back_hit_depth()
    {
        widget::back_hit_depth();
        _grab_hit_rect.hit_depth = rect().hit_depth;
    }

    void transparency_slider::restore_hit_depth()
    {
        widget::restore_hit_depth();
        _grab_hit_rect.hit_depth = _grab_hit_rect.depth;
    }

    void transparency_slider::draw(draw_ctx &ctx)
    {
        auto *quad_stream = get_primary_quads_stream();
        auto *overlay_quad_stream = get_overlay_quads_stream();
        auto *vertex_stream = get_primary_vertex_stream();
        bool hit_pending = can_emit_hit(ctx);
        auto track_hit_rect =
            detail::make_slider_track_hit_rect(id(), _track_style.tag_id, _track_rect, clip_id(),
                                               detail::resolve_slider_track_hit_depth(depth_range()), _axis);
        if (rect().hit_depth != rect().depth) track_hit_rect.hit_depth = rect().hit_depth;

        if (_checker) _checker->draw_local(ctx);
        emit_quads_hit_rect_only(ctx, _track_visual.background_draw_id, track_hit_rect, hit_pending);
        hit_pending = false;
        if (_gradient_visual.valid || ((ctx.reason & draw_reason_flags::invalidate) &&
                                       _gradient_visual.draw_id.render_id != AUIK_INVALID_DRAW_DATA_ID))
        {
            emit_vertex_stream_batch(ctx, vertex_stream, _gradient_visual.draw_id, _gradient_visual.data.batch,
                                     track_hit_rect, hit_pending, _gradient_visual.data.offset_dirty);
            _gradient_visual.data.offset_dirty = false;
            hit_pending = false;
        }
        bool layer_hit = hit_pending;
        emit_quads_instance(ctx, quad_stream, _track_visual.border_draw_id, _track_visual.border, track_hit_rect,
                            _track_visual.has_layer(detail::slider_track_visual::layer_bits::border), layer_hit);
        if (layer_hit) hit_pending = false;
        const bool grab_back_visible = _grab_back_visual.rect.size.x > 0.0f && _grab_back_visual.rect.size.y > 0.0f;
        emit_quads_instance(ctx, overlay_quad_stream, _grab_back_draw_id, _grab_back_visual, _grab_hit_rect,
                            grab_back_visible, false);
        emit_context_draw(ctx, overlay_quad_stream, _grab_draw_id, &_grab_visual, _grab_hit_rect, can_emit_hit(ctx));
    }

    bool transparency_slider::has_draw_record() const
    {
        return detail::has_render_record(_grab_draw_id) || detail::has_render_record(_grab_back_draw_id) ||
               detail::has_any_track_record(_track_visual) || detail::has_render_record(_gradient_visual.draw_id);
    }

    void transparency_slider::set_value(f32 new_value)
    {
        f32 clamped = amal::clamp(new_value, _min_value, _max_value);
        if (_step > 0.0f)
        {
            const f32 normalized = (clamped - _min_value) / _step;
            clamped = _min_value + amal::round(normalized) * _step;
            clamped = amal::clamp(clamped, _min_value, _max_value);
        }
        if (_value == clamped) return;
        _value = clamped;
        const bool prevented = mark_changed();
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
        rebuild_grab_visual();
        if (!prevented) redraw_external(has_draw_record());
    }

    void transparency_slider::set_model_binding(struct model_binding *binding)
    {
        if (_model_binding) _model_binding->on_field_change = nullptr;
        _model_binding = binding;
        if (!_model_binding) return;
        _model_binding->on_field_change = [this](model_record_id, model_field_id) {
            f32 value = 0.0f;
            if (!read_model_binding_value(*_model_binding, value)) return;
            set_value(value);
        };
        attach_model_binding(*_model_binding);
        f32 value = 0.0f;
        if (read_model_binding_value(*_model_binding, value)) set_value(value);
    }

    void transparency_slider::set_step(f32 step)
    {
        _step = amal::max(step, 0.0f);
        set_value(_value);
    }

    void transparency_slider::set_color(const amal::vec4 &color)
    {
        if (_color == color) return;
        _color = color;
        rebuild_gradient_colors();
        rebuild_track_visuals();
        rebuild_grab_visual();
    }

    void transparency_slider::set_axis(amal::axis axis)
    {
        if (_axis == axis) return;
        _axis = axis;
        rebuild_track_visuals();
        rebuild_grab_visual();
        redraw_external(has_draw_record());
    }

    void transparency_slider::set_style_tags(u32 track_tag_id, u32 grab_tag_id)
    {
        _track_style = {theme::STYLE_ID_INVALID, track_tag_id};
        _grab_style = {theme::STYLE_ID_INVALID, grab_tag_id};
        _grab_hit_rect.id.tag_id = grab_tag_id;
        rebuild_cached_visuals();
    }

    void transparency_slider::update_value_from_mouse()
    {
        const auto mouse_pos = get_mouse_pos();
        f32 t = 0.0f;
        if (_axis == amal::axis::y)
        {
            const f32 height = amal::max(_track_rect.size.y, 1e-5f);
            const f32 mouse_y = mouse_pos.y - _drag_grab_offset;
            t = 1.0f - amal::clamp((mouse_y - _track_rect.offset.y) / height, 0.0f, 1.0f);
        }
        else
        {
            const f32 width = amal::max(_track_rect.size.x, 1e-5f);
            const f32 mouse_x = mouse_pos.x - _drag_grab_offset;
            t = amal::clamp((mouse_x - _track_rect.offset.x) / width, 0.0f, 1.0f);
        }
        set_value(_min_value + (_max_value - _min_value) * t);
        if (_model_binding) set_model_binding_value<f32>(*_model_binding, _value);
    }

    void transparency_slider::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        (void)click_count;
        if (key != mouse_key::left) return;

        if (state == key_press_state::press)
        {
            if (detail::is_slider_grab_hit(detail::get_context().io.clicked_id, id(), _grab_style.tag_id))
            {
                add_render_command<detail::click_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
                return;
            }
            update_value_from_mouse();
            add_render_command<detail::click_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
            return;
        }

        if (state == key_press_state::release)
            add_render_command<detail::click_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
    }

    void transparency_slider::on_drag(const amal::vec2 &delta, key_press_state state)
    {
        (void)delta;
        if (state == key_press_state::press)
        {
            const auto drag_id = detail::get_context().io.drag_id;
            if (detail::is_slider_grab_hit(drag_id, id(), _grab_style.tag_id))
            {
                const auto mouse_pos = get_mouse_pos();
                _drag_grab_offset = _axis == amal::axis::y
                                        ? mouse_pos.y - (_grab_rect.offset.y + _grab_rect.size.y * 0.5f)
                                        : mouse_pos.x - (_grab_rect.offset.x + _grab_rect.size.x * 0.5f);
            }
            else
            {
                _drag_grab_offset = 0.0f;
                update_value_from_mouse();
            }
        }
        else if (state == key_press_state::repeat) update_value_from_mouse();
        else if (state == key_press_state::release) _drag_grab_offset = 0.0f;
        else return;

        add_render_command<detail::drag_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
    }

    void transparency_slider::rebuild_track_visuals()
    {
        if (_track_style.id == theme::STYLE_ID_INVALID || _grab_style.id == theme::STYLE_ID_INVALID) return;
        const auto &track_style = get_theme()->get_style(_track_style.id);
        _track_rect = resolve_track_rect(bounds(), track_style);
        _track_visual.clear_payload();
        if (_checker)
        {
            _checker->set_position(_track_rect.offset);
            _checker->set_size(_track_rect.size);
            _checker->set_layout_size(_track_rect.size);
            _checker->set_clip_id(clip_id());
            _checker->update_style_invalidated();
            _checker->update_depth(_track_depth_range);
        }

        _gradient_visual.clear_payload();
        if (!amal::is_rect_empty(_track_rect) && _colors.size() >= 2u)
        {
            _gradient_visual.valid = build_gradient_rect_vertex_data(
                _gradient_visual.data, _track_rect, detail::next_depth(_track_depth_range), clip_id(), _colors.data(),
                static_cast<u32>(_colors.size()), track_style.border_radius(), track_style.corner_mask(), 1.0f);
        }

        if (track_style.has_visible_border())
        {
            _track_visual.set_layer(detail::slider_track_visual::layer_bits::border);
            amal::vec2 border_range{};
            detail::assign_next_depth(_track_depth_range, border_range);
            detail::fill_border_only_instance(track_style, _track_rect, detail::next_depth(border_range), clip_id(),
                                              _track_visual.border);
        }
        else _track_visual.clear_layer(detail::slider_track_visual::layer_bits::border);
    }

    void transparency_slider::rebuild_grab_visual()
    {
        if (_track_style.id == theme::STYLE_ID_INVALID || _grab_style.id == theme::STYLE_ID_INVALID) return;

        const auto &grab_style = get_theme()->get_style(_grab_style.id);
        const amal::vec2 grab_size = resolve_grab_size(grab_style);
        const f32 grab_w = amal::max(amal::round(grab_size.x), 3.0f);
        const f32 grab_h = amal::max(amal::round(grab_size.y), 3.0f);
        const f32 range = amal::max(_max_value - _min_value, 1e-5f);
        const f32 factor = amal::clamp((value() - _min_value) / range, 0.0f, 1.0f);
        _grab_rect = resolve_grab_rect(grab_style, factor, {grab_w, grab_h});
        _grab_hit_rect.bounds = _grab_rect;
        _grab_hit_rect.depth = detail::next_depth(_grab_depth_range);
        _grab_hit_rect.hit_depth = _grab_hit_rect.depth;

        const u16 grab_clip_id = clip_id();
        const f32 grab_z = detail::next_depth(_grab_depth_range);
        _grab_visual.rect = _grab_rect;
        _grab_visual.z_order = grab_z;
        _grab_back_visual = {};

        if (const style *border_style = get_theme()->get_desc_style(AUIK_STYLE_TAG_GRADIENT_SLIDER_GRAB_BORDER))
        {
            const amal::vec2 border_size = resolve_grab_size(*border_style);
            const f32 border_w = amal::max(amal::round(border_size.x), _grab_rect.size.x);
            const f32 border_h = amal::max(amal::round(border_size.y), _grab_rect.size.y);
            const f32 center_x = _grab_rect.offset.x + _grab_rect.size.x * 0.5f;
            const f32 center_y = _grab_rect.offset.y + _grab_rect.size.y * 0.5f;
            const amal::rect border_rect =
                detail::resolve_slider_grab_rect(*border_style, center_x, center_y, {border_w, border_h});
            detail::fill_gradient_grab_instance(*border_style, border_rect, grab_z, grab_clip_id,
                                                border_style->background_color(), border_style->border_thickness(),
                                                _grab_back_visual);
        }

        detail::fill_gradient_grab_instance(grab_style, _grab_rect, grab_z, grab_clip_id,
                                            detail::pack_rgba8(resolve_active_color(factor)),
                                            grab_style.border_thickness(), _grab_visual);
    }

    void transparency_slider::rebuild_cached_visuals()
    {
        rebuild_track_visuals();
        rebuild_grab_visual();
    }

    range_slider::range_slider(u32 id, f32 from_value, f32 to_value, f32 min_value, f32 max_value, amal::axis axis,
                               f32 size, struct widget_flags widget_flags)
        : widget(id, widget_flags, event_flags::click | event_flags::drag,
                 {{0.0f, 0.0f}, detail::make_slider_style_size(size, axis)}, AUIK_STYLE_TAG_SLIDER),
          _from_value(from_value),
          _to_value(to_value),
          _min_value(min_value),
          _max_value(max_value),
          _axis(axis)
    {
        _track_style.tag_id = AUIK_STYLE_TAG_SLIDER;
        _fill_style.tag_id = AUIK_STYLE_TAG_SLIDER;
        _from_grab_style.tag_id = AUIK_STYLE_TAG_SLIDER_GRAB;
        _to_grab_style.tag_id = AUIK_STYLE_TAG_SLIDER_GRAB;
        _from_hit_rect = detail::make_rect_data(id, _from_grab_style.tag_id, {}, 0xFFFFu, 0.0f, 0u,
                                                static_cast<u32>(active_grab::from));
        _to_hit_rect =
            detail::make_rect_data(id, _to_grab_style.tag_id, {}, 0xFFFFu, 0.0f, 0u, static_cast<u32>(active_grab::to));
        if (_max_value < _min_value) acul::swap(_min_value, _max_value);
        set_values(from_value, to_value);
    }

    range_slider::range_slider(u32 id, struct model_binding *binding, f32 min_value, f32 max_value, amal::axis axis,
                               f32 size, struct widget_flags widget_flags)
        : range_slider(id, 0.0f, 0.0f, min_value, max_value, axis, size, widget_flags)
    {
        set_model_binding(binding);
    }

    style_update_flags range_slider::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;

        style_update_flags out = style_update_flags::none;
        bool track_or_fill_changed = false;
        bool grab_changed = false;

        auto resolve_track_state = [&](enum style_state state) -> style_update_flags {
            const auto flags = resolve_style_selector(_track_style, _track_style.tag_id, parent_id, state);
            if (flags & style_update_flags::redraw) track_or_fill_changed = true;
            return flags;
        };

        auto resolve_fill_state = [&](enum style_state state) -> style_update_flags {
            const auto flags = resolve_style_selector(_fill_style, _fill_style.tag_id, parent_id, state);
            if (flags & style_update_flags::redraw) track_or_fill_changed = true;
            return flags;
        };

        auto resolve_grab_state = [&](style_selector &selector, enum style_state state) -> style_update_flags {
            const auto flags = detail::resolve_selector_style_and_mark_redraw(selector, selector.tag_id, parent_id,
                                                                              state, grab_changed);
            if (flags & style_update_flags::redraw) grab_changed = true;
            return flags;
        };

        if (style_selector_needs_resolution(_track_style)) out |= resolve_track_state(style_state::normal);
        apply_style_layout(get_theme()->get_style(_track_style.id));
        if (style_selector_needs_resolution(_fill_style)) out |= resolve_fill_state(style_state::active);
        if (style_selector_needs_resolution(_from_grab_style))
            out |= resolve_grab_state(_from_grab_style, style_state::normal);
        if (style_selector_needs_resolution(_to_grab_style))
            out |= resolve_grab_state(_to_grab_style, style_state::normal);

        const auto transition = detail::get_widget_style_selector_transition(id());
        const bool prev_is_grab = transition.prev_id.tag_id == _from_grab_style.tag_id;
        const bool curr_is_grab = transition.current_id.tag_id == _from_grab_style.tag_id;
        const bool curr_from = curr_is_grab && transition.current_id.element_id == static_cast<u32>(active_grab::from);
        const bool curr_to = curr_is_grab && transition.current_id.element_id == static_cast<u32>(active_grab::to);
        if (prev_is_grab && (!curr_is_grab || transition.current_id.element_id != transition.prev_id.element_id ||
                             transition.current_state != transition.prev_state))
        {
            if (transition.prev_id.element_id == static_cast<u32>(active_grab::from))
                out |= resolve_grab_state(_from_grab_style, style_state::normal);
            else if (transition.prev_id.element_id == static_cast<u32>(active_grab::to))
                out |= resolve_grab_state(_to_grab_style, style_state::normal);
        }
        if (curr_from) out |= resolve_grab_state(_from_grab_style, transition.current_state);
        if (curr_to) out |= resolve_grab_state(_to_grab_style, transition.current_state);

        if (_active_grab != active_grab::none)
        {
            const bool widget_active = detail::get_context().active_id == id();
            if (_active_grab == active_grab::from)
                out |= resolve_grab_state(_from_grab_style, widget_active ? style_state::active : style_state::normal);
            else out |= resolve_grab_state(_to_grab_style, widget_active ? style_state::active : style_state::normal);
        }
        else
        {
            if (!curr_from) out |= resolve_grab_state(_from_grab_style, style_state::normal);
            if (!curr_to) out |= resolve_grab_state(_to_grab_style, style_state::normal);
        }

        if (track_or_fill_changed) rebuild_track_visuals();
        if (grab_changed) rebuild_grab_visuals();
        return out;
    }

    void range_slider::update_layout_min_size_force()
    {
        const auto &track_style = get_theme()->get_style(_track_style.id);
        const amal::vec4 margin = track_style.margin();
        const amal::vec2 min_size = detail::resolve_slider_min_body_size(*this, track_style, _axis);
        set_required_size({min_size.x + margin.x + margin.z, min_size.y + margin.y + margin.w});
    }
    void range_slider::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();

        const auto &style = get_theme()->get_style(_track_style.id);
        const amal::vec2 layout_origin = position();
        const amal::vec4 margin = style.margin();
        const amal::vec2 min_required = required_size();
        amal::vec2 slider_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                                  amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (width_fill()) slider_size.x = amal::max(slider_size.x, min_required.x - margin.x - margin.z);
        else if (!width_fixed()) slider_size.x = amal::max(slider_size.x, min_required.x - margin.x - margin.z);
        else slider_size.x = amal::max(slider_size.x, min_required.x - margin.x - margin.z);
        if (!height_fill() && !height_fixed()) slider_size.y = min_required.y - margin.y - margin.w;
        else slider_size.y = amal::max(slider_size.y, min_required.y - margin.y - margin.w);

        const amal::vec2 pos = {layout_origin.x + margin.x, layout_origin.y + margin.y};
        set_position(pos);
        set_layout_size(slider_size);
        widget::update_layout(true);
        ACUL_ENSURE(parent() && "range_slider must have parent");
        set_clip_id(parent()->content_clip_id());
        _from_hit_rect.clip_id = clip_id();
        _to_hit_rect.clip_id = clip_id();

        rebuild_track_visuals();
        rebuild_grab_visuals();
    }

    void range_slider::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
        _track_rect.offset += delta;
        _from_rect.offset += delta;
        _to_rect.offset += delta;
        _from_hit_rect.bounds.offset += delta;
        _to_hit_rect.bounds.offset += delta;
        rebuild_track_visuals();
        rebuild_grab_visuals();
    }

    void range_slider::rebuild_clip_rects()
    {
        ACUL_ENSURE(parent() && "range_slider must have parent");
        set_clip_id(parent()->content_clip_id());
        draw_data_id *hit_ids[] = {&_track_visual.background_draw_id, &_track_visual.fill_draw_id, &_from_draw_id,
                                   &_to_draw_id};
        invalidate_hit_rect_batch(hit_ids, 4);
        _from_hit_rect.clip_id = clip_id();
        _to_hit_rect.clip_id = clip_id();
        rebuild_track_visuals();
        rebuild_grab_visuals();
    }

    void range_slider::reset_draw_records()
    {
        detail::reset_track_draw_records(_track_visual);
        _from_draw_id = {};
        _to_draw_id = {};
    }

    void range_slider::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        detail::assign_next_depth(this->depth_range(), _track_depth_range);
        detail::assign_next_depth(_track_depth_range, _grab_depth_range);
        rebuild_track_visuals();
        rebuild_grab_visuals();
    }

    void range_slider::back_hit_depth()
    {
        widget::back_hit_depth();
        _from_hit_rect.hit_depth = rect().hit_depth;
        _to_hit_rect.hit_depth = rect().hit_depth;
    }

    void range_slider::restore_hit_depth()
    {
        widget::restore_hit_depth();
        _from_hit_rect.hit_depth = _from_hit_rect.depth;
        _to_hit_rect.hit_depth = _to_hit_rect.depth;
    }

    void range_slider::draw(draw_ctx &ctx)
    {
        auto *quad_stream = get_primary_quads_stream();
        bool hit_pending = can_emit_hit(ctx);
        auto track_hit_rect =
            detail::make_slider_track_hit_rect(id(), _track_style.tag_id, _track_rect, clip_id(),
                                               detail::resolve_slider_track_hit_depth(depth_range()), _axis);
        if (rect().hit_depth != rect().depth) track_hit_rect.hit_depth = rect().hit_depth;

        bool layer_hit = hit_pending;
        emit_quads_instance(ctx, quad_stream, _track_visual.background_draw_id, _track_visual.background,
                            track_hit_rect,
                            _track_visual.has_layer(detail::slider_track_visual::layer_bits::background), layer_hit);
        if (layer_hit) hit_pending = false;
        layer_hit = hit_pending;
        emit_quads_instance(ctx, quad_stream, _track_visual.fill_draw_id, _track_visual.fill, track_hit_rect,
                            _track_visual.has_layer(detail::slider_track_visual::layer_bits::fill), layer_hit);
        if (layer_hit) hit_pending = false;

        emit_context_draw(ctx, quad_stream, _from_draw_id, &_from_visual, _from_hit_rect, can_emit_hit(ctx));
        emit_context_draw(ctx, quad_stream, _to_draw_id, &_to_visual, _to_hit_rect, can_emit_hit(ctx));
    }

    bool range_slider::has_draw_record() const
    {
        return detail::has_render_record(_from_draw_id) || detail::has_render_record(_to_draw_id) ||
               detail::has_any_track_record(_track_visual);
    }

    f32 range_slider::clamped_value(f32 value) const
    {
        f32 out = amal::clamp(value, _min_value, _max_value);
        if (_step > 0.0f)
        {
            const f32 normalized = (out - _min_value) / _step;
            out = _min_value + amal::round(normalized) * _step;
            out = amal::clamp(out, _min_value, _max_value);
        }
        return out;
    }

    void range_slider::set_values(f32 from_value, f32 to_value)
    {
        f32 from_clamped = clamped_value(from_value);
        f32 to_clamped = clamped_value(to_value);
        if (from_clamped > to_clamped) acul::swap(from_clamped, to_clamped);
        const bool changed = (_from_value != from_clamped) || (_to_value != to_clamped);
        _from_value = from_clamped;
        _to_value = to_clamped;
        if (!changed) return;
        if (_model_binding)
        {
            const model_record_id record_id =
                !_model_binding->records.empty() ? _model_binding->records[0] : AUIK_MODEL_RECORD_ID_INVALID;
            model_field_access from_access{};
            model_field_access to_access{};
            acul::vector<model_field *> changed_fields;
            if (access_model_binding_field(*_model_binding, record_id, AUIK_RANGE_SLIDER_START_FIELD, from_access) &&
                write_model_field_access_value<f32>(_model_binding->db, _model_binding->model_id, from_access,
                                                    _from_value))
            {
                if (auto *field = resolve_model_field(_model_binding->db, _model_binding->model_id, from_access))
                    changed_fields.push_back(field);
            }
            if (access_model_binding_field(*_model_binding, record_id, AUIK_RANGE_SLIDER_END_FIELD, to_access) &&
                write_model_field_access_value<f32>(_model_binding->db, _model_binding->model_id, to_access, _to_value))
            {
                if (auto *field = resolve_model_field(_model_binding->db, _model_binding->model_id, to_access))
                    changed_fields.push_back(field);
            }
            for (auto *field : changed_fields)
                if (field) dispatch_model_field(*field);
        }
        const bool prevented = mark_changed();
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
        rebuild_track_visuals();
        rebuild_grab_visuals();
        if (!prevented) redraw_external(has_draw_record());
    }

    void range_slider::set_model_binding(struct model_binding *binding)
    {
        if (_model_binding)
        {
            _model_binding->on_records = nullptr;
            _model_binding->on_field_change = nullptr;
            detach_model_binding(*_model_binding);
        }
        _model_binding = binding;
        if (!_model_binding) return;
        auto sync_from_model = [this]() {
            const model_record_id record_id =
                !_model_binding->records.empty() ? _model_binding->records[0] : AUIK_MODEL_RECORD_ID_INVALID;
            f32 from_value = 0.0f;
            f32 to_value = 0.0f;
            if (read_model_binding_value(*_model_binding, record_id, AUIK_RANGE_SLIDER_START_FIELD, from_value) &&
                read_model_binding_value(*_model_binding, record_id, AUIK_RANGE_SLIDER_END_FIELD, to_value))
                set_values(from_value, to_value);
        };
        _model_binding->on_records = [sync_from_model](const model_records_event &) { sync_from_model(); };
        _model_binding->on_field_change = [sync_from_model](model_record_id, model_field_id) { sync_from_model(); };
        attach_model_binding(*_model_binding);
        rebuild_model_binding_records(*_model_binding);
        sync_from_model();
    }

    void range_slider::set_step(f32 step)
    {
        _step = amal::max(step, 0.0f);
        set_values(_from_value, _to_value);
    }

    void range_slider::set_axis(amal::axis axis)
    {
        if (_axis == axis) return;
        _axis = axis;
        rebuild_cached_visuals();
        redraw_external(has_draw_record());
    }

    void range_slider::set_style_tags(u32 track_tag_id, u32 fill_tag_id, u32 from_grab_tag_id, u32 to_grab_tag_id)
    {
        _track_style = {theme::STYLE_ID_INVALID, track_tag_id};
        _fill_style = {theme::STYLE_ID_INVALID, fill_tag_id};
        _from_grab_style = {theme::STYLE_ID_INVALID, from_grab_tag_id};
        _to_grab_style = {theme::STYLE_ID_INVALID, to_grab_tag_id};
        _from_hit_rect.id.tag_id = from_grab_tag_id;
        _to_hit_rect.id.tag_id = to_grab_tag_id;
        rebuild_track_visuals();
        rebuild_grab_visuals();
    }

    amal::vec2 range_slider::resolve_grab_size(const style &grab_style) const
    {
        const amal::vec4 grab_padding = grab_style.padding();
        return {amal::max(grab_padding.x + grab_padding.z, 1.0f), amal::max(grab_padding.y + grab_padding.w, 1.0f)};
    }

    f32 range_slider::resolve_grab_center(f32 value, f32 outer_half_grab) const
    {
        const f32 range = amal::max(_max_value - _min_value, 1e-5f);
        const f32 factor = amal::clamp((value - _min_value) / range, 0.0f, 1.0f);
        if (_axis == amal::axis::y)
        {
            const f32 min_center_y = _track_rect.offset.y + outer_half_grab;
            const f32 max_center_y = _track_rect.offset.y + _track_rect.size.y - outer_half_grab;
            if (max_center_y > min_center_y) return min_center_y + (max_center_y - min_center_y) * (1.0f - factor);
            return _track_rect.offset.y + _track_rect.size.y * 0.5f;
        }

        const f32 min_center_x = _track_rect.offset.x + outer_half_grab;
        const f32 max_center_x = _track_rect.offset.x + _track_rect.size.x - outer_half_grab;
        if (max_center_x > min_center_x) return min_center_x + (max_center_x - min_center_x) * factor;
        return _track_rect.offset.x + _track_rect.size.x * 0.5f;
    }

    void range_slider::rebuild_track_visuals()
    {
        if (_track_style.id == theme::STYLE_ID_INVALID || _fill_style.id == theme::STYLE_ID_INVALID) return;

        const auto &track_style = get_theme()->get_style(_track_style.id);
        _track_rect = detail::resolve_slider_track_rect(bounds(), track_style, _axis);

        _track_visual.clear_payload();
        _track_visual.background.rect = _track_rect;
        _track_visual.background.z_order = detail::next_depth(_track_depth_range);
        if (fill_quads_instance_by_style(track_style, clip_id(), _track_visual.background))
            _track_visual.set_layer(detail::slider_track_visual::layer_bits::background);

        {
            const f32 from_clamped = amal::clamp(_from_value, _min_value, _max_value);
            const f32 to_clamped = amal::clamp(_to_value, _min_value, _max_value);
            const f32 left_value = amal::min(from_clamped, to_clamped);
            const f32 right_value = amal::max(from_clamped, to_clamped);
            const f32 full = amal::max(_max_value - _min_value, 1e-5f);
            const f32 left_t = amal::clamp((left_value - _min_value) / full, 0.0f, 1.0f);
            const f32 right_t = amal::clamp((right_value - _min_value) / full, 0.0f, 1.0f);
            if (right_t > left_t)
            {
                const auto &fill_style = get_theme()->get_style(_fill_style.id);
                _track_visual.fill.rect = _track_rect;
                if (_axis == amal::axis::y)
                {
                    const f32 top_y = _track_rect.offset.y + _track_rect.size.y * (1.0f - right_t);
                    const f32 bottom_y = _track_rect.offset.y + _track_rect.size.y * (1.0f - left_t);
                    _track_visual.fill.rect.offset.y = top_y;
                    _track_visual.fill.rect.size.y = amal::max(bottom_y - top_y, 0.0f);
                }
                else
                {
                    const f32 left_x = _track_rect.offset.x + _track_rect.size.x * left_t;
                    const f32 right_x = _track_rect.offset.x + _track_rect.size.x * right_t;
                    _track_visual.fill.rect.offset.x = left_x;
                    _track_visual.fill.rect.size.x = amal::max(right_x - left_x, 0.0f);
                }
                _track_visual.fill.z_order = detail::next_depth(_track_depth_range);
                if (fill_quads_instance_by_style(fill_style, clip_id(), _track_visual.fill))
                    _track_visual.set_layer(detail::slider_track_visual::layer_bits::fill);
                if (!fill_style.has_visible_border())
                {
                    _track_visual.fill.border_thickness = 0.0f;
                    _track_visual.fill.mask &= ~(static_cast<u32>(AUIK_HAS_BORDER_BIT) << 20u);
                }
            }
        }
    }

    void range_slider::rebuild_grab_visuals()
    {
        if (_from_grab_style.id == theme::STYLE_ID_INVALID || _to_grab_style.id == theme::STYLE_ID_INVALID)
        {
            const u32 parent_id = parent() ? parent()->id() : 0u;
            if (_from_grab_style.id == theme::STYLE_ID_INVALID)
                resolve_style_selector(_from_grab_style, _from_grab_style.tag_id, parent_id, style_state::normal);
            if (_to_grab_style.id == theme::STYLE_ID_INVALID)
                resolve_style_selector(_to_grab_style, _to_grab_style.tag_id, parent_id, style_state::normal);
            if (_from_grab_style.id == theme::STYLE_ID_INVALID || _to_grab_style.id == theme::STYLE_ID_INVALID) return;
        }

        const auto &from_style = get_theme()->get_style(_from_grab_style.id);
        const auto &to_style = get_theme()->get_style(_to_grab_style.id);
        const amal::vec2 from_size = resolve_grab_size(from_style);
        const amal::vec2 to_size = resolve_grab_size(to_style);
        const f32 from_w = amal::max(amal::round(from_size.x), 3.0f);
        const f32 from_h = amal::max(amal::round(from_size.y), 3.0f);
        const f32 to_w = amal::max(amal::round(to_size.x), 3.0f);
        const f32 to_h = amal::max(amal::round(to_size.y), 3.0f);
        const f32 from_outer_half = _axis == amal::axis::y
                                        ? detail::resolve_slider_grab_outer_half_height(from_style, from_h)
                                        : detail::resolve_slider_grab_outer_half_width(from_style, from_w);
        const f32 to_outer_half = _axis == amal::axis::y ? detail::resolve_slider_grab_outer_half_height(to_style, to_h)
                                                         : detail::resolve_slider_grab_outer_half_width(to_style, to_w);
        const u16 grab_clip_id = clip_id();

        const f32 from_center = resolve_grab_center(_from_value, from_outer_half);
        const f32 to_center = resolve_grab_center(_to_value, to_outer_half);
        const f32 center_x = _track_rect.offset.x + _track_rect.size.x * 0.5f;
        const f32 center_y = _track_rect.offset.y + _track_rect.size.y * 0.5f;

        _from_rect = _axis == amal::axis::y
                         ? detail::resolve_slider_grab_rect(from_style, center_x, from_center, {from_w, from_h})
                         : detail::resolve_slider_grab_rect(from_style, from_center, center_y, {from_w, from_h});
        _from_hit_rect.bounds = _from_rect;
        _from_hit_rect.depth = detail::next_depth(_grab_depth_range);
        _from_hit_rect.hit_depth = _from_hit_rect.depth;
        _from_visual.rect = _from_rect;
        _from_visual.z_order = detail::next_depth(_grab_depth_range);
        fill_quads_instance_by_style(from_style, grab_clip_id, _from_visual);

        _to_rect = _axis == amal::axis::y
                       ? detail::resolve_slider_grab_rect(to_style, center_x, to_center, {to_w, to_h})
                       : detail::resolve_slider_grab_rect(to_style, to_center, center_y, {to_w, to_h});
        _to_hit_rect.bounds = _to_rect;
        _to_hit_rect.depth = detail::next_depth(_grab_depth_range);
        _to_hit_rect.hit_depth = _to_hit_rect.depth;
        _to_visual.rect = _to_rect;
        _to_visual.z_order = detail::next_depth(_grab_depth_range);
        fill_quads_instance_by_style(to_style, grab_clip_id, _to_visual);

        if (!from_style.has_visible_border())
        {
            _from_visual.border_thickness = 0.0f;
            _from_visual.mask &= ~(static_cast<u32>(AUIK_HAS_BORDER_BIT) << 20u);
        }
        if (!to_style.has_visible_border())
        {
            _to_visual.border_thickness = 0.0f;
            _to_visual.mask &= ~(static_cast<u32>(AUIK_HAS_BORDER_BIT) << 20u);
        }
    }

    void range_slider::rebuild_cached_visuals()
    {
        rebuild_track_visuals();
        rebuild_grab_visuals();
    }

    void range_slider::update_active_grab_from_mouse()
    {
        const auto hover_id = detail::get_context().hover_id;
        if (hover_id.widget_id == id() && hover_id.tag_id == _from_grab_style.tag_id &&
            hover_id.element_id == static_cast<u32>(active_grab::from))
        {
            _active_grab = active_grab::from;
            return;
        }
        if (hover_id.widget_id == id() && hover_id.tag_id == _to_grab_style.tag_id &&
            hover_id.element_id == static_cast<u32>(active_grab::to))
        {
            _active_grab = active_grab::to;
            return;
        }

        const auto mouse_pos = get_mouse_pos();
        if (_axis == amal::axis::y)
        {
            const f32 track_mid_y = _track_rect.offset.y + _track_rect.size.y * 0.5f;
            _active_grab = mouse_pos.y < track_mid_y ? active_grab::to : active_grab::from;
        }
        else
        {
            const f32 track_mid_x = _track_rect.offset.x + _track_rect.size.x * 0.5f;
            _active_grab = mouse_pos.x > track_mid_x ? active_grab::to : active_grab::from;
        }
    }

    void range_slider::update_active_value_from_mouse()
    {
        if (_active_grab == active_grab::none) return;
        const f32 t = detail::resolve_slider_factor_from_mouse(_track_rect, _drag_grab_offset, _axis);
        const f32 target = _min_value + (_max_value - _min_value) * t;

        if (_active_grab == active_grab::from) set_values(amal::min(target, _to_value), _to_value);
        else set_values(_from_value, amal::max(target, _from_value));
    }

    void range_slider::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        (void)click_count;
        if (key != mouse_key::left) return;

        if (state == key_press_state::press)
        {
            update_active_grab_from_mouse();
            const auto clicked_id = detail::get_context().io.clicked_id;
            const bool clicked_grab = clicked_id.widget_id == id() && clicked_id.tag_id == _from_grab_style.tag_id &&
                                      (clicked_id.element_id == static_cast<u32>(active_grab::from) ||
                                       clicked_id.element_id == static_cast<u32>(active_grab::to));
            if (!clicked_grab) update_active_value_from_mouse();
            add_render_command<detail::click_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
            return;
        }

        if (state == key_press_state::release)
        {
            _active_grab = active_grab::none;
            add_render_command<detail::click_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
        }
    }

    void range_slider::on_drag(const amal::vec2 &delta, key_press_state state)
    {
        (void)delta;
        if (state == key_press_state::press)
        {
            update_active_grab_from_mouse();
            const auto drag_id = detail::get_context().io.drag_id;
            const bool drag_from = drag_id.widget_id == id() && drag_id.tag_id == _from_grab_style.tag_id &&
                                   drag_id.element_id == static_cast<u32>(active_grab::from);
            const bool drag_to = drag_id.widget_id == id() && drag_id.tag_id == _to_grab_style.tag_id &&
                                 drag_id.element_id == static_cast<u32>(active_grab::to);
            if (drag_from) _drag_grab_offset = detail::resolve_drag_mouse_offset(_from_rect, _axis);
            else if (drag_to) _drag_grab_offset = detail::resolve_drag_mouse_offset(_to_rect, _axis);
            else
            {
                _drag_grab_offset = 0.0f;
                update_active_value_from_mouse();
            }
        }
        else if (state == key_press_state::repeat)
        {
            if (_active_grab == active_grab::none) update_active_grab_from_mouse();
            update_active_value_from_mouse();
        }
        else if (state == key_press_state::release)
        {
            _active_grab = active_grab::none;
            _drag_grab_offset = 0.0f;
        }
        else return;

        add_render_command<detail::drag_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
    }

    namespace
    {
        void write_slider(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<slider *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->value())
                .write(widget->range_start_value())
                .write(widget->min_value())
                .write(widget->max_value())
                .write(widget->step())
                .write(static_cast<u8>(widget->axis()))
                .write(widget->track_style_tag())
                .write(widget->fill_style_tag())
                .write(widget->grab_style_tag());
        }

        umbf::block *read_slider(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            f32 value = 0.0f;
            f32 range_start = 0.0f;
            f32 min_value = 0.0f;
            f32 max_value = 1.0f;
            f32 step = 0.0f;
            u8 axis = static_cast<u8>(amal::axis::x);
            u32 track_style_tag = AUIK_STYLE_TAG_SLIDER;
            u32 fill_style_tag = AUIK_STYLE_TAG_SLIDER;
            u32 grab_style_tag = AUIK_STYLE_TAG_SLIDER_GRAB;
            stream.read(value)
                .read(range_start)
                .read(min_value)
                .read(max_value)
                .read(step)
                .read(axis)
                .read(track_style_tag)
                .read(fill_style_tag)
                .read(grab_style_tag);

            const f32 size = amal::axis(axis) == amal::axis::y ? common.inline_size.y : common.inline_size.x;
            auto *widget = acul::alloc<slider>(common.id, value, min_value, max_value, range_start, amal::axis(axis),
                                               size, widget_flags(common.widget_flags));
            widget->set_style_tags(track_style_tag, fill_style_tag, grab_style_tag);
            widget->set_step(step);
            detail::apply_widget_common_data(widget, common);
            return widget;
        }

        void write_gradient_slider(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<gradient_slider *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->value())
                .write(widget->min_value())
                .write(widget->max_value())
                .write(widget->step())
                .write(static_cast<u8>(widget->axis()))
                .write(widget->track_style_tag())
                .write(widget->grab_style_tag());
            stream.write(static_cast<u32>(widget->colors().size()));
            if (!widget->colors().empty())
                stream.write(widget->colors().data(), static_cast<u32>(widget->colors().size()));
        }

        umbf::block *read_gradient_slider(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            f32 value = 0.0f;
            f32 min_value = 0.0f;
            f32 max_value = 1.0f;
            f32 step = 0.0f;
            u8 axis = static_cast<u8>(amal::axis::x);
            u32 track_style_tag = AUIK_STYLE_TAG_GRADIENT_SLIDER;
            u32 grab_style_tag = AUIK_STYLE_TAG_GRADIENT_SLIDER_GRAB;
            stream.read(value)
                .read(min_value)
                .read(max_value)
                .read(step)
                .read(axis)
                .read(track_style_tag)
                .read(grab_style_tag);

            u32 color_count = 0u;
            stream.read(color_count);
            acul::vector<amal::vec4> colors;
            colors.resize(color_count);
            if (color_count != 0u) stream.read(colors.data(), color_count);

            const f32 size = amal::axis(axis) == amal::axis::y ? common.inline_size.y : common.inline_size.x;
            auto *widget = acul::alloc<gradient_slider>(common.id, value, min_value, max_value, colors,
                                                        amal::axis(axis), size, widget_flags(common.widget_flags));
            widget->set_style_tags(track_style_tag, grab_style_tag);
            widget->set_step(step);
            detail::apply_widget_common_data(widget, common);
            return widget;
        }

        void write_transparency_slider(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<transparency_slider *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->value())
                .write(widget->min_value())
                .write(widget->max_value())
                .write(widget->step())
                .write(widget->color())
                .write(static_cast<u8>(widget->axis()))
                .write(widget->track_style_tag())
                .write(widget->grab_style_tag());
        }

        umbf::block *read_transparency_slider(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            f32 value = 0.0f;
            f32 min_value = 0.0f;
            f32 max_value = 1.0f;
            f32 step = 0.0f;
            amal::vec4 color{1.0f, 1.0f, 1.0f, 1.0f};
            u8 axis = static_cast<u8>(amal::axis::x);
            u32 track_style_tag = AUIK_STYLE_TAG_GRADIENT_SLIDER;
            u32 grab_style_tag = AUIK_STYLE_TAG_GRADIENT_SLIDER_GRAB;
            stream.read(value)
                .read(min_value)
                .read(max_value)
                .read(step)
                .read(color)
                .read(axis)
                .read(track_style_tag)
                .read(grab_style_tag);

            const f32 size = amal::axis(axis) == amal::axis::y ? common.inline_size.y : common.inline_size.x;
            auto *widget = acul::alloc<transparency_slider>(common.id, value, min_value, max_value, size, color,
                                                            amal::axis(axis), widget_flags(common.widget_flags));
            widget->set_style_tags(track_style_tag, grab_style_tag);
            widget->set_step(step);
            detail::apply_widget_common_data(widget, common);
            return widget;
        }

        void write_range_slider(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<range_slider *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->from_value())
                .write(widget->to_value())
                .write(widget->min_value())
                .write(widget->max_value())
                .write(widget->step())
                .write(static_cast<u8>(widget->axis()))
                .write(widget->track_style_tag())
                .write(widget->fill_style_tag())
                .write(widget->from_grab_style_tag())
                .write(widget->to_grab_style_tag());
        }

        umbf::block *read_range_slider(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            f32 from_value = 0.0f;
            f32 to_value = 1.0f;
            f32 min_value = 0.0f;
            f32 max_value = 1.0f;
            f32 step = 0.0f;
            u8 axis = static_cast<u8>(amal::axis::x);
            u32 track_style_tag = AUIK_STYLE_TAG_SLIDER;
            u32 fill_style_tag = AUIK_STYLE_TAG_SLIDER;
            u32 from_grab_style_tag = AUIK_STYLE_TAG_SLIDER_GRAB;
            u32 to_grab_style_tag = AUIK_STYLE_TAG_SLIDER_GRAB;
            stream.read(from_value)
                .read(to_value)
                .read(min_value)
                .read(max_value)
                .read(step)
                .read(axis)
                .read(track_style_tag)
                .read(fill_style_tag)
                .read(from_grab_style_tag)
                .read(to_grab_style_tag);

            const f32 size = amal::axis(axis) == amal::axis::y ? common.inline_size.y : common.inline_size.x;
            auto *widget = acul::alloc<range_slider>(common.id, from_value, to_value, min_value, max_value,
                                                     amal::axis(axis), size, widget_flags(common.widget_flags));
            widget->set_style_tags(track_style_tag, fill_style_tag, from_grab_style_tag, to_grab_style_tag);
            widget->set_step(step);
            detail::apply_widget_common_data(widget, common);
            return widget;
        }
    } // namespace

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream slider{read_slider, write_slider};
        extern AUIK_EXPORT const umbf::registry::block_stream gradient_slider{read_gradient_slider,
                                                                              write_gradient_slider};
        extern AUIK_EXPORT const umbf::registry::block_stream transparency_slider{read_transparency_slider,
                                                                                  write_transparency_slider};
        extern AUIK_EXPORT const umbf::registry::block_stream range_slider{read_range_slider, write_range_slider};
    } // namespace streams
} // namespace auik
