#pragma once

#include <acul/enum.hpp>
#include <acul/scalars.hpp>
#include <acul/type_traits.hpp>


namespace auik
{
    struct pending_filter_flags_scope
    {
        enum enum_type : u8
        {
            none = 0x0,
            disallow = 0x1,
            resize = 0x2,
            mouse_move = 0x4
        };
    };
    ACUL_ENUM_FLAGS(pending_filter_flags);

    struct pending_filter
    {
        pending_filter_flags mask = pending_filter_flags::none;

        inline void sync(f64 now)
        {
            if (_min_interval <= 0.0)
            {
                mask &= ~pending_filter_flags::disallow;
                return;
            }
            if (_last_sync_time >= 0.0 && (now - _last_sync_time) < _min_interval)
            {
                mask |= pending_filter_flags::disallow;
                return;
            }
            mask &= ~pending_filter_flags::disallow;
            _last_sync_time = now;
        }

        inline bool allow() const { return !(mask & pending_filter_flags::disallow); }

        inline bool has(pending_filter_flags bit) const { return (mask & bit) != 0; }

        inline void set(pending_filter_flags bit) { mask |= bit; }

        inline void reset() { mask = pending_filter_flags::none; }

        inline void set_frame_rate(f64 frame_rate) { _min_interval = frame_rate > 0.0 ? 1.0 / frame_rate : 0.0; }

        inline f64 get_frame_rate() const { return _min_interval; }

        inline f64 remaining(f64 now) const
        {
            if (_min_interval <= 0.0) return 0.0;
            if (_last_sync_time < 0.0) return 0.0;
            const f64 elapsed = now - _last_sync_time;
            if (elapsed >= _min_interval) return 0.0;
            return _min_interval - elapsed;
        }

    private:
        f64 _last_sync_time = -1.0;
        f64 _min_interval = 1.0 / 60.0;
    };
} // namespace auik
