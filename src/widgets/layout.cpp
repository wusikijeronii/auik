#include <auik/widgets/widget.hpp>

namespace auik
{
    widget *resolve_parent_layout_update_target(class widget *widget, bool visibility_change)
    {
        if (!widget) return nullptr;
        auto *parent = widget->parent();
        if (!parent) return widget;

        const auto source_zone = widget->depth_zone();
        if (parent->depth_zone() != source_zone)
        {
            if (visibility_change && position_undefined(widget->position())) return parent;
            return widget;
        }

        class widget *target = parent;
        while (target->parent() && !target->fixed())
        {
            auto *next = target->parent();
            if (next->depth_zone() != source_zone) break;
            target = next;
        }
        return target;
    }

    static constexpr detail::style_property_flags g_style_layout_mask =
        detail::style_property_flags::padding | detail::style_property_flags::text_size |
        detail::style_property_flags::border_thickness | detail::style_property_flags::font |
        detail::style_property_flags::inline_spacing | detail::style_property_flags::width |
        detail::style_property_flags::height | detail::style_property_flags::min_width |
        detail::style_property_flags::min_height | detail::style_property_flags::max_width |
        detail::style_property_flags::max_height | detail::style_property_flags::extra;
    static constexpr detail::style_property_flags g_style_parent_layout_mask = detail::style_property_flags::margin;

    bool has_widget_state_style(const widget &widget, enum style_state state)
    {
        if (state == style_state::normal) return true;
        auto *theme = detail::get_context().theme;
        const u32 parent_id = widget.parent() ? widget.parent()->id() : 0u;
        return theme && theme->has_state_style(widget.rect().id.tag_id, widget.id(), parent_id, state);
    }

    style_state resolve_widget_visual_state(const widget &widget, enum style_state state)
    {
        return has_widget_state_style(widget, state) ? state : style_state::normal;
    }

    static bool style_extra_equal(const style &left, const style &right)
    {
        const style_extra *left_node = left.extra();
        const style_extra *right_node = right.extra();
        while (left_node || right_node)
        {
            if (!left_node || !right_node) return false;
            if (left_node->id != right_node->id || left_node->size != right_node->size) return false;
            if (acul::memcmp(style::extra_data(left_node), style::extra_data(right_node), left_node->size) != 0)
                return false;
            left_node = left_node->next;
            right_node = right_node->next;
        }
        return true;
    }

    bool apply_hover_style_state(widget &widget, hover_state state)
    {
        if (widget.style_state() == style_state::active || widget.style_state() == style_state::focus) return false;
        if (state == hover_state::leave) return widget.set_style_state(style_state::normal);
        if (!has_widget_state_style(widget, style_state::hover)) return false;
        return widget.set_style_state(style_state::hover);
    }

    style_update_flags make_style_update_flags(
        const style &prev_style, const style &next_style,
        detail::style_property_flags property_mask)
    {
        const auto union_mask = (prev_style.mask() | next_style.mask()) & property_mask;
        detail::style_property_flags changed = detail::style_property_flags::none;
        if ((union_mask & detail::style_property_flags::padding) && prev_style.padding() != next_style.padding())
            changed |= detail::style_property_flags::padding;
        if ((union_mask & detail::style_property_flags::margin) && prev_style.margin() != next_style.margin())
            changed |= detail::style_property_flags::margin;
        if ((union_mask & detail::style_property_flags::background_color) &&
            prev_style.background_color() != next_style.background_color())
            changed |= detail::style_property_flags::background_color;
        if ((union_mask & detail::style_property_flags::text_color) &&
            prev_style.text_color() != next_style.text_color())
            changed |= detail::style_property_flags::text_color;
        if ((union_mask & detail::style_property_flags::border_color) &&
            prev_style.border_color() != next_style.border_color())
            changed |= detail::style_property_flags::border_color;
        if ((union_mask & detail::style_property_flags::border_radius) &&
            prev_style.border_radius() != next_style.border_radius())
            changed |= detail::style_property_flags::border_radius;
        if ((union_mask & detail::style_property_flags::border_thickness) &&
            prev_style.border_thickness() != next_style.border_thickness())
            changed |= detail::style_property_flags::border_thickness;
        if ((union_mask & detail::style_property_flags::border_mask) &&
            prev_style.border_mask() != next_style.border_mask())
            changed |= detail::style_property_flags::border_mask;
        if ((union_mask & detail::style_property_flags::corner_mask) &&
            prev_style.corner_mask() != next_style.corner_mask())
            changed |= detail::style_property_flags::corner_mask;
        if ((union_mask & detail::style_property_flags::text_size) && prev_style.text_size() != next_style.text_size())
            changed |= detail::style_property_flags::text_size;
        if ((union_mask & detail::style_property_flags::font) && prev_style.font() != next_style.font())
            changed |= detail::style_property_flags::font;
        if ((union_mask & detail::style_property_flags::inline_spacing) &&
            prev_style.inline_spacing() != next_style.inline_spacing())
            changed |= detail::style_property_flags::inline_spacing;
        if ((union_mask & detail::style_property_flags::width) && prev_style.width() != next_style.width())
            changed |= detail::style_property_flags::width;
        if ((union_mask & detail::style_property_flags::height) && prev_style.height() != next_style.height())
            changed |= detail::style_property_flags::height;
        if ((union_mask & detail::style_property_flags::min_width) && prev_style.min_width() != next_style.min_width())
            changed |= detail::style_property_flags::min_width;
        if ((union_mask & detail::style_property_flags::min_height) &&
            prev_style.min_height() != next_style.min_height())
            changed |= detail::style_property_flags::min_height;
        if ((union_mask & detail::style_property_flags::max_width) && prev_style.max_width() != next_style.max_width())
            changed |= detail::style_property_flags::max_width;
        if ((union_mask & detail::style_property_flags::max_height) &&
            prev_style.max_height() != next_style.max_height())
            changed |= detail::style_property_flags::max_height;
        if ((union_mask & detail::style_property_flags::extra) && !style_extra_equal(prev_style, next_style))
            changed |= detail::style_property_flags::extra;

        if (changed == detail::style_property_flags::none) return style_update_flags::none;
        style_update_flags out = style_update_flags::redraw;
        if (changed & g_style_layout_mask) out |= style_update_flags::layout;
        if (changed & g_style_parent_layout_mask) out |= style_update_flags::parent_layout;
        return out;
    }

    style_update_flags resolve_style_selector(style_selector &selector, u32 self_id, u32 parent_id,
                                                     style_state state)
    {
        auto *theme = get_theme();
        const bool invalidate_previous = detail::get_context().dirty_flags & dirty_flags::styles;
        const style_id prev_style_id = invalidate_previous ? theme::STYLE_ID_INVALID : selector.id;
        const style_id next_style_id = theme->get_resolved_style(selector.tag_id, self_id, parent_id, state);
        selector.id = next_style_id;
        if (prev_style_id == theme::STYLE_ID_INVALID)
        {
            const style empty_style{};
            return make_style_update_flags(empty_style, theme->get_style(next_style_id));
        }
        if (prev_style_id == next_style_id) return style_update_flags::none;
        return make_style_update_flags(theme->get_style(prev_style_id), theme->get_style(next_style_id));
    }

    bool style_selector_needs_resolution(const style_selector &selector)
    {
        return selector.id == theme::STYLE_ID_INVALID || (detail::get_context().dirty_flags & dirty_flags::styles);
    }
} // namespace auik
