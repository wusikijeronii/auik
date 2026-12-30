#pragma once

#include <amal/rect.hpp>
#include <auik/detail/ids.hpp>

namespace auik::detail
{
    struct caret_state
    {
        static constexpr f64 on_time = 0.80;
        static constexpr f64 period = 1.20;

        amal::rect last_rect{};
        f64 reset_time = 0.0;

        bool blink_on(f64 now) const { return amal::fmod(now - reset_time, period) < on_time; }

        f64 next_blink(f64 now) const
        {
            const f64 phase = amal::fmod(now - reset_time, period);
            const f64 remaining = (phase < on_time ? on_time : period) - phase;
            return now + (remaining > 0.001 ? remaining : 0.001);
        }

        bool matches(const draw_data_id &draw, const amal::rect &rect) const
        {
            return has_render_record(draw) && last_rect.offset == rect.offset && last_rect.size == rect.size;
        }
    };
} // namespace auik::detail
