#include <auik/detail/depth.hpp>
#include <auik/pipelines.hpp>
#include <auik/widgets/detail/scrollbar.hpp>

namespace auik::detail
{
    static inline amal::vec4 axis_reverse_offsets(const amal::vec4 &v, amal::axis axis)
    {
        if (axis == amal::axis::x) return {v.y, v.x, v.w, v.z};
        return v;
    }

    bool scrollbar::scroll_to_track_click(const amal::vec2 &mouse_pos)
    {
        const f32 max_scroll_px = max_scroll();
        if (max_scroll_px <= 0.0f) return false;

        if (_axis == amal::axis::y)
        {
            const f32 track_min = position().y;
            const f32 track_len = amal::max(size().y, 1e-6f);
            const f32 t = amal::clamp((mouse_pos.y - track_min) / track_len, 0.0f, 1.0f);
            const bool changed = _scroll->scroll_to(t * max_scroll_px, _axis);
            if (changed) update_thumb_rect();
            return changed;
        }

        const f32 track_min = position().x;
        const f32 track_len = amal::max(size().x, 1e-6f);
        const f32 t = amal::clamp((mouse_pos.x - track_min) / track_len, 0.0f, 1.0f);
        const bool changed = _scroll->scroll_to(t * max_scroll_px, _axis);
        if (changed) update_thumb_rect();
        return changed;
    }

    bool scrollbar::is_point_on_thumb(const amal::vec2 &mouse_pos) const
    {
        const auto &r = _thumb_rect.bounds;
        return mouse_pos.x >= r.offset.x && mouse_pos.y >= r.offset.y && mouse_pos.x < (r.offset.x + r.size.x) &&
               mouse_pos.y < (r.offset.y + r.size.y);
    }

    void scrollbar::begin_thumb_drag(const amal::vec2 &mouse_pos)
    {
        _thumb_drag_grab_offset = (_axis == amal::axis::y) ? mouse_pos.y - _thumb_rect.bounds.offset.y
                                                           : mouse_pos.x - _thumb_rect.bounds.offset.x;
    }

    bool scrollbar::scroll_thumb_to_mouse_pos(const amal::vec2 &mouse_pos)
    {
        const f32 max_scroll_px = max_scroll();
        if (max_scroll_px <= 0.0f) return false;

        auto *theme = get_theme();
        const auto &track_style = theme->get_style(_track_style.id);
        const auto &thumb_style = theme->get_style(_thumb_style.id);
        const amal::vec4 track_padding = axis_reverse_offsets(track_style.padding(), _axis);
        const amal::vec4 thumb_margin = axis_reverse_offsets(thumb_style.margin(), _axis);
        const amal::vec4 thumb_padding = axis_reverse_offsets(thumb_style.padding(), _axis);

        const f32 safe_content = amal::max(_scroll->content(_axis), 1.0f);
        const f32 safe_view = amal::max(_scroll->view(_axis), 0.0f);
        const f32 ratio = amal::clamp(safe_view / safe_content, 0.0f, 1.0f);
        if (_axis == amal::axis::y)
        {
            const f32 lane_y = position().y + track_padding.y + thumb_margin.y;
            const f32 lane_h =
                amal::max(size().y - track_padding.y - track_padding.w - thumb_margin.y - thumb_margin.w, 0.0f);
            const f32 min_thumb_h = 18.0f;
            const f32 base_thumb_h = amal::max(lane_h * ratio, amal::min(min_thumb_h, lane_h));
            const f32 thumb_range = amal::max(lane_h - base_thumb_h, 0.0f);
            if (thumb_range <= 0.0f) return false;

            const f32 thumb_y = mouse_pos.y - _thumb_drag_grab_offset;
            const f32 normalized = (thumb_y - lane_y - thumb_padding.y) / thumb_range;
            const bool changed = _scroll->scroll_to(normalized * max_scroll_px, _axis);
            if (changed) update_thumb_rect();
            return changed;
        }

        const f32 lane_x = position().x + track_padding.x + thumb_margin.x;
        const f32 lane_w =
            amal::max(size().x - track_padding.x - track_padding.z - thumb_margin.x - thumb_margin.z, 0.0f);
        const f32 min_thumb_w = 18.0f;
        const f32 base_thumb_w = amal::max(lane_w * ratio, amal::min(min_thumb_w, lane_w));
        const f32 thumb_range = amal::max(lane_w - base_thumb_w, 0.0f);
        if (thumb_range <= 0.0f) return false;

        const f32 thumb_x = mouse_pos.x - _thumb_drag_grab_offset;
        const f32 normalized = (thumb_x - lane_x - thumb_padding.x) / thumb_range;
        const bool changed = _scroll->scroll_to(normalized * max_scroll_px, _axis);
        if (changed) update_thumb_rect();
        return changed;
    }

    bool scrollbar::scroll_thumb_by_drag_delta(const amal::vec2 &delta)
    {
        const f32 max_scroll_px = max_scroll();
        if (max_scroll_px <= 0.0f) return false;

        auto *theme = get_theme();
        const auto &track_style = theme->get_style(_track_style.id);
        const auto &thumb_style = theme->get_style(_thumb_style.id);
        const amal::vec4 track_padding = axis_reverse_offsets(track_style.padding(), _axis);
        const amal::vec4 thumb_margin = axis_reverse_offsets(thumb_style.margin(), _axis);

        const f32 safe_content = amal::max(_scroll->content(_axis), 1.0f);
        const f32 safe_view = amal::max(_scroll->view(_axis), 0.0f);
        const f32 ratio = amal::clamp(safe_view / safe_content, 0.0f, 1.0f);

        f32 thumb_range = 0.0f;
        f32 delta_axis = 0.0f;
        if (_axis == amal::axis::y)
        {
            const f32 lane_h =
                amal::max(size().y - track_padding.y - track_padding.w - thumb_margin.y - thumb_margin.w, 0.0f);
            const f32 min_thumb_h = 18.0f;
            const f32 base_thumb_h = amal::max(lane_h * ratio, amal::min(min_thumb_h, lane_h));
            thumb_range = amal::max(lane_h - base_thumb_h, 0.0f);
            delta_axis = delta.y;
        }
        else
        {
            const f32 lane_w =
                amal::max(size().x - track_padding.x - track_padding.z - thumb_margin.x - thumb_margin.z, 0.0f);
            const f32 min_thumb_w = 18.0f;
            const f32 base_thumb_w = amal::max(lane_w * ratio, amal::min(min_thumb_w, lane_w));
            thumb_range = amal::max(lane_w - base_thumb_w, 0.0f);
            delta_axis = delta.x;
        }

        if (thumb_range <= 0.0f || delta_axis == 0.0f) return false;
        const f32 scroll_delta_px = delta_axis * (max_scroll_px / thumb_range);
        const bool changed = _scroll->scroll_by(scroll_delta_px, _axis);
        if (changed) update_thumb_rect();
        return changed;
    }

    void scrollbar::set_scroll_normalized(f32 value)
    {
        if (_scroll->scroll_to(amal::clamp(value, 0.0f, 1.0f) * max_scroll(), _axis)) update_thumb_rect();
    }

    void scrollbar::set_scroll_offset(f32 offset_px)
    {
        _scroll->scroll_to(offset_px, _axis);
        update_thumb_rect();
    }

    bool scrollbar::scroll_by_pixels(f32 delta_px)
    {
        const bool changed = _scroll->scroll_by(delta_px, _axis);
        if (changed) update_thumb_rect();
        return changed;
    }

    amal::vec4 scrollbar::get_track_margin() const
    {
        auto *theme = get_theme();
        return axis_reverse_offsets(theme->get_style(_track_style.id).margin(), _axis);
    }

    f32 scrollbar::get_min_track_thickness() const
    {
        auto *theme = get_theme();
        const auto &track_style = theme->get_style(_track_style.id);
        const auto &thumb_style = theme->get_style(_thumb_style.id);
        const amal::vec4 track_padding = axis_reverse_offsets(track_style.padding(), _axis);
        const amal::vec4 thumb_margin = axis_reverse_offsets(thumb_style.margin(), _axis);
        const amal::vec4 thumb_padding = axis_reverse_offsets(thumb_style.padding(), _axis);
        if (_axis == amal::axis::y)
        {
            const f32 desired_thumb_w = amal::max(thumb_padding.x + thumb_padding.z, 1.0f);
            return amal::max(desired_thumb_w + track_padding.x + track_padding.z + thumb_margin.x + thumb_margin.z,
                             1.0f);
        }

        const f32 desired_thumb_h = amal::max(thumb_padding.y + thumb_padding.w, 1.0f);
        return amal::max(desired_thumb_h + track_padding.y + track_padding.w + thumb_margin.y + thumb_margin.w, 1.0f);
    }

    void scrollbar::configure(const amal::vec2 &track_pos, const amal::vec2 &track_size, f32 content_size,
                              f32 view_size)
    {
        _scroll->set_metrics(content_size, view_size, _axis);
        set_position(track_pos);
        set_layout_size(track_size);
        update_thumb_rect();
    }

    void scrollbar::update_thumb_rect()
    {
        auto *theme = get_theme();
        const auto &track_style = theme->get_style(_track_style.id);
        const auto &thumb_style = theme->get_style(_thumb_style.id);
        const amal::vec4 track_padding = axis_reverse_offsets(track_style.padding(), _axis);
        const amal::vec4 thumb_margin = axis_reverse_offsets(thumb_style.margin(), _axis);
        const amal::vec4 thumb_padding = axis_reverse_offsets(thumb_style.padding(), _axis);

        const f32 safe_content = amal::max(_scroll->content(_axis), 1.0f);
        const f32 safe_view = amal::max(_scroll->view(_axis), 0.0f);
        const f32 ratio = amal::clamp(safe_view / safe_content, 0.0f, 1.0f);
        const f32 scroll_norm = amal::clamp(_scroll->normalized(_axis), 0.0f, 1.0f);

        if (_axis == amal::axis::y)
        {
            const amal::vec2 lane_pos = {position().x + track_padding.x + thumb_margin.x,
                                         position().y + track_padding.y + thumb_margin.y};
            const amal::vec2 lane_size = {
                amal::max(size().x - track_padding.x - track_padding.z - thumb_margin.x - thumb_margin.z, 0.0f),
                amal::max(size().y - track_padding.y - track_padding.w - thumb_margin.y - thumb_margin.w, 0.0f)};

            const f32 min_thumb_h = 18.0f;
            const f32 base_thumb_h = amal::max(lane_size.y * ratio, amal::min(min_thumb_h, lane_size.y));
            const f32 thumb_offset_top = thumb_padding.y;
            const f32 thumb_offset_bottom = thumb_padding.w;
            const f32 thumb_h = amal::max(base_thumb_h - thumb_offset_top - thumb_offset_bottom, 0.0f);
            const f32 thumb_range = amal::max(lane_size.y - base_thumb_h, 0.0f);

            const f32 desired_thumb_w = amal::max(thumb_padding.x + thumb_padding.z, 1.0f);
            const f32 thumb_w = amal::min(desired_thumb_w, lane_size.x);
            const f32 thumb_offset_x = amal::max((lane_size.x - thumb_w) * 0.5f, 0.0f);

            _thumb_rect.bounds = {lane_pos.x + thumb_offset_x,
                                  lane_pos.y + thumb_range * scroll_norm + thumb_offset_top, thumb_w, thumb_h};
            _thumb_rect.clip_id = clip_id();
            return;
        }

        const amal::vec2 lane_pos = {position().x + track_padding.x + thumb_margin.x,
                                     position().y + track_padding.y + thumb_margin.y};
        const amal::vec2 lane_size = {
            amal::max(size().x - track_padding.x - track_padding.z - thumb_margin.x - thumb_margin.z, 0.0f),
            amal::max(size().y - track_padding.y - track_padding.w - thumb_margin.y - thumb_margin.w, 0.0f)};
        _thumb_rect.clip_id = clip_id();

        const f32 min_thumb_w = 18.0f;
        const f32 base_thumb_w = amal::max(lane_size.x * ratio, amal::min(min_thumb_w, lane_size.x));
        const f32 thumb_offset_left = thumb_padding.x;
        const f32 thumb_offset_right = thumb_padding.z;
        const f32 thumb_w = amal::max(base_thumb_w - thumb_offset_left - thumb_offset_right, 0.0f);
        const f32 thumb_range = amal::max(lane_size.x - base_thumb_w, 0.0f);

        const f32 desired_thumb_h = amal::max(thumb_padding.y + thumb_padding.w, 1.0f);
        const f32 thumb_h = amal::min(desired_thumb_h, lane_size.y);
        const f32 thumb_offset_y = amal::max((lane_size.y - thumb_h) * 0.5f, 0.0f);

        _thumb_rect.bounds = {lane_pos.x + thumb_range * scroll_norm + thumb_offset_left, lane_pos.y + thumb_offset_y,
                              thumb_w, thumb_h};
    }

    style_update_flags scrollbar::update_style()
    {
        const u32 parent_id = parent() ? parent()->rect().id.widget_id : 0u;
        style_update_flags out = style_update_flags::none;
        const auto transition = detail::get_widget_style_selector_transition(parent_id);
        enum style_state track_state = style_state::normal;
        enum style_state thumb_state = style_state::normal;
        if (transition.current_id.tag_id == _rect.id.tag_id) track_state = transition.current_state;
        else if (transition.current_id.tag_id == _thumb_rect.id.tag_id) thumb_state = transition.current_state;
        out |= resolve_style_selector(_track_style, _rect.id.tag_id, parent_id, track_state);
        out |= resolve_style_selector(_thumb_style, _thumb_rect.id.tag_id, parent_id, thumb_state);
        return out;
    }

    void scrollbar::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        _thumb_rect.bounds.offset += delta;
    }

    void scrollbar::rebuild_clip_rects()
    {
        set_clip_id(parent()->clip_id());
        _thumb_rect.clip_id = clip_id();
        draw_data_id *hit_ids[] = {&_track_draw_id, &_thumb_draw_id};
        invalidate_hit_rect_batch(hit_ids, 2);
    }

    void scrollbar::back_hit_depth()
    {
        widget::back_hit_depth();
        _thumb_rect.hit_depth = get_root_depth_zone_range(depth_zone::background).x;
        get_context().dirty_flags |= dirty_flags::hit_rect_update;
    }

    void scrollbar::restore_hit_depth()
    {
        widget::restore_hit_depth();
        _thumb_rect.hit_depth = _thumb_rect.depth;
        get_context().dirty_flags |= dirty_flags::hit_rect_update;
    }

    void scrollbar::draw(draw_ctx &ctx)
    {
        if (!(widget_flags & widget_flags::visible)) return;
        auto *theme = get_theme();
        auto *quads_stream = get_primary_quads_stream();

        // popup content can be rebound to its public owner's hit ID after this
        // scrollbar was constructed. keep both hit zones routed to that owner.
        const u32 hit_owner = parent()->rect().id.widget_id;
        _rect.id.widget_id = hit_owner;
        _thumb_rect.id.widget_id = hit_owner;
        quads_instance_data track{};
        track.rect = bounds();
        track.z_order = z_order();
        const bool track_visible =
            fill_quads_instance_by_style(theme->get_style(_track_style.id), clip_id(), track);
        emit_quads_instance(ctx, quads_stream, _track_draw_id, track, rect(), track_visible, can_emit_hit(ctx));

        quads_instance_data thumb{};
        thumb.rect = _thumb_rect.bounds;
        thumb.z_order = next_depth(depth_range());
        _thumb_rect.depth = thumb.z_order;
        _thumb_rect.hit_depth = _thumb_rect.depth;
        _thumb_rect.clip_id = clip_id();
        const bool thumb_visible =
            fill_quads_instance_by_style(theme->get_style(_thumb_style.id), clip_id(), thumb);
        emit_quads_instance(ctx, quads_stream, _thumb_draw_id, thumb, _thumb_rect, thumb_visible, can_emit_hit(ctx));
    }

    bool scrollbar::has_draw_record() const
    {
        if (!visible()) return true;
        return _track_draw_id.render_id != AUIK_INVALID_DRAW_DATA_ID &&
               _thumb_draw_id.render_id != AUIK_INVALID_DRAW_DATA_ID;
    }
} // namespace auik::detail
