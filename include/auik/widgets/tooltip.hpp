#pragma once

#include "../string_view.hpp"
#include "widget.hpp"
#include "window.hpp"

#define AUIK_ID_POPUP_TIP 0x1E1CB209u

namespace auik
{
    class text;

    // Return the screen-space top left from the measured extent and viewport (x, y, width, height).
    using popup_tip_position_fn = acul::unique_function<amal::vec2(const amal::vec2 &, const amal::vec4 &)>;
    AUIK_EXPORT amal::vec2 popup_tip_cursor_position(const amal::vec2 &extent, const amal::vec4 &viewport);

    struct popup_tip_settings
    {
        popup_tip_position_fn position = &popup_tip_cursor_position;
        f64 delay = 0.35;
        u32 style_tag = 0; // Keep the popup window's style.
    };

    // Show the full text after the hover delay. A null or untruncated label dismisses the tip.
    AUIK_EXPORT void update_truncated_tip(widget *owner, const text *label);

    // Programmatic tips are controlled by the caller, independent of hover and input capture.
    AUIK_EXPORT void update_popup_tip(widget *owner, string_view label, popup_tip_settings settings);
    AUIK_EXPORT void hide_popup_tip(widget *owner);

    // creates an empty, hidden popup. the caller owns its contents; ownership of
    // the window is transferred to add_popup_tip_to_widget.
    AUIK_EXPORT window *make_popup_tip_window(u32 id = AUIK_ID_POPUP_TIP);
    AUIK_EXPORT bool add_popup_tip_to_widget(class widget *widget, window *window,
                                               popup_tip_settings settings = {});
    AUIK_EXPORT void remove_popup_tip_from_widget(class widget *widget);
} // namespace auik
