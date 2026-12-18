#include <auik/detail/depth.hpp>
#include <auik/widgets/widget.hpp>

namespace auik
{
    void widget::update_depth(const amal::vec2 &depth_range)
    {
        const f32 prev_depth = _rect.depth;
        _depth_range = detail::normalize_depth_range(depth_range);
        _rect.depth = (_depth_range.x + _depth_range.y) * 0.5f;
        _rect.hit_depth = _rect.depth;
        if (prev_depth != _rect.depth) detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
    }

    void widget::back_hit_depth()
    {
        _rect.hit_depth = detail::get_root_depth_zone_range(depth_zone::background).x;
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
    }

    void widget::restore_hit_depth()
    {
        _rect.hit_depth = _rect.depth;
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
    }

    void widget::on_attach()
    {
        // state changed before attachment has no live draw/event side effects. commit that state as the
        // synchronization baseline so the first change made after attachment is detected correctly.
        if (!attached() && !transient()) commit_initial_widget_state();
        _widget_state_flags |= widget_state_flags::attached;
        if (_user_bind && _user_bind->on_attach_fn) _user_bind->on_attach_fn(this);
        // embedded implementation widgets participate in the live tree without owning an id-map entry.
        if (!(widget_flags & widget_flags::attachable)) return;
        auto &ctx = detail::get_context();
        ctx.id_map.emplace(id(), this);
        if (disabled() && !get_post_effect()) apply_disabled_post_effect();
        auto bind = ctx.widget_attach_binds.find(id());
        if (bind != ctx.widget_attach_binds.end() && bind->second.on_attach) bind->second.on_attach(this);
    }

    void widget::on_detach()
    {
        if (_deferred_update_live) *_deferred_update_live = false;
        if (_user_bind && _user_bind->on_detach_fn) _user_bind->on_detach_fn(this);
        if (!(widget_flags & widget_flags::attachable))
        {
            _widget_state_flags &= ~widget_state_flags::attached;
            return;
        }
        auto &ctx = detail::get_context();
        auto bind = ctx.widget_attach_binds.find(id());
        if (bind != ctx.widget_attach_binds.end() && bind->second.on_detach) bind->second.on_detach(this);
        auto &map = ctx.id_map;
        auto it = map.find(id());
        if (it != map.end() && it->second == this)
        {
            if (ctx.active_shortcut_context == id()) ctx.active_shortcut_context = 0;
            map.erase(it);
        }
        _widget_state_flags &= ~widget_state_flags::attached;
    }
} // namespace auik