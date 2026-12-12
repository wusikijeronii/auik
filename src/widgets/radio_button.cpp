#include <acul/assert.hpp>
#include <auik/auik.hpp>
#include <auik/detail/depth.hpp>
#include <auik/pipelines.hpp>
#include <auik/widgets/radio_button.hpp>
#include "../core/session_stream_utils.hpp"

namespace auik
{
    radio_button::radio_button(u32 id, bool value, struct widget_flags widget_flags)
        : widget(id, widget_flags, event_flags::click, {{0.0f, 0.0f}, {0.0f, 0.0f}}, AUIK_STYLE_TAG_RADIO_BUTTON),
          _value(value),
          _indicator_rect(detail::make_rect_data(AUIK_TAG_RADIO_BUTTON_INDICATOR, AUIK_TAG_RADIO_BUTTON_INDICATOR))
    {
    }

    amal::vec2 radio_button::resolve_indicator_size(const style &indicator_style) const
    {
        const amal::vec4 padding = indicator_style.padding();
        return {amal::max(padding.x + padding.z, 1.0f), amal::max(padding.y + padding.w, 1.0f)};
    }

    amal::vec2 radio_button::resolve_background_size(const style &background_style) const
    {
        const amal::vec4 padding = background_style.padding();
        const f32 side = amal::max(padding.x + padding.z, padding.y + padding.w);
        return {side, side};
    }

    style_update_flags radio_button::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;
        style_update_flags out = style_update_flags::none;
        out |= resolve_style_selector(_background_style, id(), parent_id, style_state());
        out |= resolve_style_selector(_indicator_style, _indicator_rect.id.tag_id, parent_id, style_state());
        return out;
    }

    void radio_button::update_layout_min_size_force()
    {
        auto *theme = get_theme();
        const auto &background_style = theme->get_style(_background_style.id);
        const amal::vec4 margin = background_style.margin();
        const amal::vec2 background_size = resolve_background_size(background_style);

        amal::vec2 min_size = {size_concrete(style_size().x) ? style_size().x : 0.0f,
                               size_concrete(style_size().y) ? style_size().y : 0.0f};
        if (!width_fixed()) min_size.x = 0.0f;

        if (min_size.x <= 0.0f) min_size.x = background_size.x;
        else min_size.x = amal::max(min_size.x, background_size.x);
        if (min_size.y <= 0.0f) min_size.y = background_size.y;
        else min_size.y = amal::max(min_size.y, background_size.y);

        set_required_size({min_size.x + margin.x + margin.z, min_size.y + margin.y + margin.w});
    }

    void radio_button::rebuild_indicator_layout()
    {
        const auto &indicator_style = get_theme()->get_style(_indicator_style.id);
        const amal::vec2 indicator_size = resolve_indicator_size(indicator_style);
        const amal::vec2 indicator_pos = {
            _background_rect.offset.x + amal::max((_background_rect.size.x - indicator_size.x) * 0.5f, 0.0f),
            _background_rect.offset.y + amal::max((_background_rect.size.y - indicator_size.y) * 0.5f, 0.0f)};
        _indicator_rect.bounds = {indicator_pos, indicator_size};
        _indicator_rect.clip_id = clip_id();
        _indicator_rect.depth = detail::next_depth(_indicator_depth_range);
        _indicator_rect.hit_depth = _indicator_rect.depth;
    }

    void radio_button::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();

        auto *theme = get_theme();
        const auto &background_style = theme->get_style(_background_style.id);
        const amal::vec4 margin = background_style.margin();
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
        ACUL_ENSURE(parent() && "radio_button must have parent");
        set_clip_id(parent()->content_clip_id());

        const amal::vec2 background_size = resolve_background_size(background_style);
        const f32 outer_h = widsize.y + margin.y + margin.w;
        _background_rect.offset = {pos.x + amal::max((widsize.x - background_size.x) * 0.5f, 0.0f),
                                   layout_origin.y + amal::max((outer_h - background_size.y) * 0.5f, 0.0f)};
        _background_rect.size = background_size;
        rebuild_indicator_layout();
    }

    void radio_button::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        _background_rect.offset += delta;
        _indicator_rect.bounds.offset += delta;
    }

    void radio_button::rebuild_clip_rects()
    {
        ACUL_ENSURE(parent() && "radio_button must have parent");
        set_clip_id(parent()->content_clip_id());
        draw_data_id *hit_ids[] = {&_background_draw, &_indicator_draw};
        invalidate_hit_rect_batch(hit_ids, 2);
        _indicator_rect.clip_id = clip_id();
    }

    void radio_button::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        detail::assign_next_depth(this->depth_range(), _background_depth_range);
        detail::assign_next_depth(_background_depth_range, _indicator_depth_range);
        _indicator_rect.depth = detail::next_depth(_indicator_depth_range);
        _indicator_rect.hit_depth = _indicator_rect.depth;
    }

    void radio_button::back_hit_depth()
    {
        widget::back_hit_depth();
        _indicator_rect.hit_depth = rect().hit_depth;
    }

    void radio_button::restore_hit_depth()
    {
        widget::restore_hit_depth();
        _indicator_rect.hit_depth = _indicator_rect.depth;
    }

    void radio_button::draw(draw_ctx &ctx)
    {
        if (!(widget_flags & widget_flags::visible)) return;

        auto *quads_stream = get_primary_quads_stream();
        auto *theme = get_theme();

        quads_instance_data background{};
        background.rect = _background_rect;
        background.z_order = detail::next_depth(_background_depth_range);
        const bool background_visible =
            fill_quads_instance_by_style(theme->get_style(_background_style.id), clip_id(), background);
        auto hit_rect = rect();
        hit_rect.bounds = _background_rect;
        emit_quads_instance(ctx, quads_stream, _background_draw, background, hit_rect, background_visible,
                            can_emit_hit(ctx));

        quads_instance_data indicator{};
        indicator.rect = _indicator_rect.bounds;
        indicator.z_order = _indicator_rect.depth;
        const bool indicator_visible =
            value() && fill_quads_instance_by_style(theme->get_style(_indicator_style.id), clip_id(), indicator);
        emit_quads_instance(ctx, quads_stream, _indicator_draw, indicator, _indicator_rect, indicator_visible, false);
    }

    bool radio_button::has_draw_record() const
    {
        if (_background_draw.render_id == AUIK_INVALID_DRAW_DATA_ID) return false;
        if (value() && _indicator_draw.render_id == AUIK_INVALID_DRAW_DATA_ID) return false;
        return true;
    }

    radio_button::radio_button(u32 id, struct model_binding *binding, struct widget_flags widget_flags)
        : radio_button(id, false, widget_flags)
    {
        set_model_binding(binding);
    }

    void radio_button::set_model_binding(struct model_binding *binding)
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

    void radio_button::set_value(bool new_value)
    {
        if (_value == new_value) return;
        _value = new_value;
        if (!mark_changed()) redraw_external(has_draw_record());
    }

    void radio_button::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        (void)click_count;
        if (key != mouse_key::left || state != key_press_state::press) return;
        _value = !_value;
        if (_model_binding) set_model_binding_value<bool>(*_model_binding, _value);
        const bool prevented = mark_changed();
        if (!prevented)
            add_render_command<detail::click_event_traits>(this, [this]() { redraw_external(has_draw_record()); });
    }

    namespace
    {
        void write_radio_button(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<radio_button *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->value());
        }

        umbf::block *read_radio_button(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            bool value = false;
            stream.read(value);
            auto *widget = acul::alloc<radio_button>(common.id, value, widget_flags(common.widget_flags));
            detail::apply_widget_common_data(widget, common);
            return widget;
        }
    } // namespace

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream radio_button{read_radio_button, write_radio_button};
    } // namespace streams

} // namespace auik
