#pragma once
#include "../widgets/widget.hpp"

namespace auik::detail
{
    void register_root_widget(class widget *widget, depth_zone zone);
    void update_registered_depth(class widget *widget);
    bool sync_registered_visibility(class widget *widget);
    void unregister_root_widget(class widget *widget);
    AUIK_EXPORT void dismiss_owned_windows(widget *owner);
} // namespace auik::detail
