#pragma once

#include "../draw.hpp"
#include "../theme.hpp"

namespace auik
{
    constexpr inline bool size_min_fit(f32 value) { return value == AUIK_SIZE_X_MIN_FIT; }
    constexpr inline bool size_min_fit_require(f32 value) { return value == AUIK_SIZE_X_MIN_FIT_REQUIRE; }
    constexpr inline bool size_fill(f32 value) { return value == AUIK_SIZE_X_FILL; }
    constexpr inline bool size_inherit(f32 value) { return value == AUIK_SIZE_X_INHERIT; }
    constexpr inline bool size_auto(f32 value) { return size_min_fit(value); }
    constexpr inline bool size_fit(f32 value) { return size_min_fit_require(value); }
    constexpr inline bool size_concrete(f32 value) { return value < AUIK_SIZE_X_FILL; }
    constexpr inline bool size_static_layout(f32 value) { return size_concrete(value) && value > 0.0f; }

    constexpr inline bool size_dynamic(f32 value) { return size_min_fit(value) || value >= AUIK_SIZE_X_FILL; }
    constexpr inline bool position_undefined(const amal::vec2 &position)
    {
        return position.x == AUIK_POS_UNDEFINED_VALUE || position.y == AUIK_POS_UNDEFINED_VALUE;
    }

    constexpr inline bool size_dynamic(const amal::vec2 &size) { return size_dynamic(size.x) || size_dynamic(size.y); }

    struct child_layout_flags_scope
    {
        enum enum_type : u32
        {
            none = 0x0,
            linline = 0x1,
            aright = 0x2,
            top = 0x4,
            vcenter = 0x8,
            bottom = 0x10,
            hcenter = 0x20,
            hleft = 0x40,
            block = 0x80
        };
    };
    ACUL_ENUM_FLAGS(child_layout_flags);

    enum class child_layout : u8
    {
        block,
        inline_
    };

    constexpr inline child_layout_flags default_child_layout_flags() { return child_layout_flags::none; }

    inline child_layout_flags make_layout_flags(child_layout layout = child_layout::block,
                                                horizontal_align halign = horizontal_align::none,
                                                vertical_align valign = vertical_align::none)
    {
        child_layout_flags flags = child_layout_flags::none;
        if (layout == child_layout::block) flags |= child_layout_flags::block;
        if (layout == child_layout::inline_) flags |= child_layout_flags::linline;
        if (halign == horizontal_align::left) flags |= child_layout_flags::hleft;
        if (halign == horizontal_align::center) flags |= child_layout_flags::hcenter;
        if (halign == horizontal_align::right) flags |= child_layout_flags::aright;
        if (valign == vertical_align::top) flags |= child_layout_flags::top;
        if (valign == vertical_align::center) flags |= child_layout_flags::vcenter;
        else if (valign == vertical_align::bottom) flags |= child_layout_flags::bottom;
        return flags;
    }

    constexpr inline child_layout_flags child_layout_display_mask()
    {
        return child_layout_flags::block | child_layout_flags::linline;
    }

    constexpr inline child_layout_flags child_layout_halign_mask()
    {
        return child_layout_flags::hleft | child_layout_flags::hcenter | child_layout_flags::aright;
    }

    constexpr inline child_layout_flags child_layout_valign_mask()
    {
        return child_layout_flags::top | child_layout_flags::vcenter | child_layout_flags::bottom;
    }

    inline child_layout_flags merge_child_layout_flags(child_layout_flags style, child_layout_flags layout)
    {
        child_layout_flags out = style;
        if (layout & child_layout_display_mask())
            out = (out & ~child_layout_display_mask()) | (layout & child_layout_display_mask());
        if (layout & child_layout_halign_mask())
            out = (out & ~child_layout_halign_mask()) | (layout & child_layout_halign_mask());
        if (layout & child_layout_valign_mask())
            out = (out & ~child_layout_valign_mask()) | (layout & child_layout_valign_mask());
        return out;
    }

    AUIK_EXPORT class widget *resolve_parent_layout_update_target(class widget *widget, bool visibility_change = false);

    struct style_update_flags_scope
    {
        enum enum_type
        {
            none = 0x0,
            redraw = 0x1,
            layout = 0x2,
            parent_layout = 0x4
        };
    };
    ACUL_ENUM_FLAGS(style_update_flags);

    constexpr inline draw_reason_flags get_draw_reason_from_style_update(style_update_flags flags)
    {
        draw_reason_flags reason = draw_reason_flags::none;
        if ((flags & style_update_flags::layout) || (flags & style_update_flags::parent_layout))
            reason |= draw_reason_flags::layout;
        return reason;
    }

    AUIK_EXPORT bool has_widget_state_style(const class widget &widget, enum style_state state);
    AUIK_EXPORT style_state resolve_widget_visual_state(const class widget &widget, enum style_state state);
    AUIK_EXPORT bool apply_hover_style_state(class widget &widget, hover_state state);
    AUIK_EXPORT style_update_flags make_style_update_flags(
        const style &prev_style, const style &next_style,
        detail::style_property_flags property_mask = acul::flag_traits<detail::style_property_flags>::all_flags);
    AUIK_EXPORT style_update_flags resolve_style_selector(style_selector &selector, u32 self_id, u32 parent_id,
                                                         style_state state = style_state::normal);
    AUIK_EXPORT bool style_selector_needs_resolution(const style_selector &selector);
} // namespace auik
