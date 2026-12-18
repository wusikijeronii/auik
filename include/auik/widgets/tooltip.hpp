#pragma once

#include "widget.hpp"
#include "window.hpp"

#define AUIK_ID_POPUP_TIP 0x1E1CB209u

namespace auik
{
    class text;
    namespace detail
    {
        void update_truncated_tip(widget *owner, const text *label);
    }

    // creates an empty, hidden popup. the caller owns its contents; ownership of
    // the window is transferred to add_popup_tip_to_widget.
    AUIK_EXPORT window *make_popup_tip_window(u32 id = AUIK_ID_POPUP_TIP);
    AUIK_EXPORT bool add_popup_tip_to_widget(class widget *widget, window *window);
    AUIK_EXPORT void remove_popup_tip_from_widget(class widget *widget);
} // namespace auik
