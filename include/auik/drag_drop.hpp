#pragma once

#include "widgets/widget.hpp"

namespace auik
{
    inline widget *resolve_drop_target(widget *hit, element_id source, element_id hit_id)
    {
        drop_event event{};
        event.drag_id = source;
        event.drop_id = hit_id;
        return resolve_event_target(hit, event);
    }
} // namespace auik
