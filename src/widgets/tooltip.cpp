#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/detail/context.hpp>
#include <auik/detail/depth.hpp>
#include <auik/widgets/tooltip.hpp>
#include <auik/widgets/text.hpp>

#define AUIK_POPUP_TIP_SCREEN_PADDING  8.0f
#define AUIK_POPUP_TIP_CURSOR_OFFSET_Y 10.0f
#define AUIK_POPUP_TIP_SHOW_DELAY      0.35
#define AUIK_UD_POPUP_TIP              0xB51567D1u

namespace auik
{
    namespace
    {
        struct popup_tip_info
        {
            class widget *widget = nullptr;
            class window *window = nullptr;
            acul::unique_function<void(hover_event &)> previous_hover;
            u64 task_owner = 0u;
            bool tracking = false;

            ~popup_tip_info()
            {
                cancel_delayed_tasks(task_owner);
                acul::release(window);
            }
        };

        void hide_popup_tip(popup_tip_info &info)
        {
            cancel_delayed_tasks(info.task_owner);
            if (!info.window || !info.window->visible()) return;
            info.window->unset_visible();
            info.window->sync_widget_flags();
            mark_host_refresh_request();
        }

        void show_popup_tip(popup_tip_info &info)
        {
            if (!info.tracking || !info.widget || !info.window) return;
            auto &ctx = detail::get_context();
            const auto widget_it = ctx.id_map.find(info.widget->id());
            if (widget_it == ctx.id_map.end() || widget_it->second != info.widget ||
                ctx.hover_id.widget_id != info.widget->id())
                return;

            auto *window = info.window;
            window->set_auto_position(false, false);
            const amal::vec4 viewport = get_widget_viewport_rect(window);
            window->set_root_viewport_origin({viewport.x, viewport.y});
            window->set_visible();
            window->sync_widget_flags();
            prepare_overlay_window(window);
            window->update_style_invalidated();
            window->update_layout_min_size_force();

            const amal::vec2 extent{amal::min(window->required_size().x,
                                              amal::max(viewport.z - AUIK_POPUP_TIP_SCREEN_PADDING * 2.0f, 0.0f)),
                                    window->required_size().y};
            const auto cursor = get_mouse_pos();
            const amal::vec2 min_pos{viewport.x + AUIK_POPUP_TIP_SCREEN_PADDING,
                                     viewport.y + AUIK_POPUP_TIP_SCREEN_PADDING};
            const f32 max_x = amal::max(viewport.x + viewport.z - extent.x - AUIK_POPUP_TIP_SCREEN_PADDING, min_pos.x);
            const f32 x = amal::clamp(cursor.x, min_pos.x, max_x);
            const f32 below = cursor.y + AUIK_POPUP_TIP_CURSOR_OFFSET_Y;
            const f32 max_y = amal::max(viewport.y + viewport.w - extent.y - AUIK_POPUP_TIP_SCREEN_PADDING, min_pos.y);
            const f32 y = below <= max_y
                              ? below
                              : amal::clamp(cursor.y - extent.y - AUIK_POPUP_TIP_CURSOR_OFFSET_Y, min_pos.y, max_y);

            window->set_position({amal::floor(x), amal::floor(y)});
            window->set_size(extent);
            add_overlay_window(window, window->focus_parent(), depth_zone::foreground);
            window->update_layout(false);
            window->rebuild_clip_rects();
            push_widget_to_transient_cache(window);
            detail::get_context().dirty_flags |= dirty_flags::redraw;
            mark_host_refresh_request();
        }

        void schedule_popup_tip(popup_tip_info &info)
        {
            cancel_delayed_tasks(info.task_owner);
            detail::update_window_time(detail::get_context().window_ctx);
            const f64 due_time = detail::get_context().window_ctx->time + AUIK_POPUP_TIP_SHOW_DELAY;
            schedule_delayed_host_task(info.task_owner, due_time, [&info]() { show_popup_tip(info); });
        }
    } // namespace

    window *make_popup_tip_window(u32 id)
    {
        constexpr widget_flags flags = widget_flags::visible | widget_flags::attachable;
        auto *window =
            acul::alloc<class window>(id, "", amal::rect{AUIK_POS_IGNORE, AUIK_SIZE_AUTO}, window_flags::none, flags);
        window->set_window_style_tag(AUIK_STYLE_TAG_TOOLTIP);
        window->set_dock_style_tag(0u);
        window->set_auto_size();
        window->unset_visible();
        window->unset_widget_flag(widget_flags::hittable);
        if (auto *content = window->content_block()) content->unset_widget_flag(widget_flags::hittable);
        return window;
    }

    bool add_popup_tip_to_widget(class widget *widget, window *window)
    {
        if (!widget || !window) return false;
        remove_popup_tip_from_widget(widget);
        window->set_focus_parent(widget);

        auto *info = widget->emplace_user_data_tagged<popup_tip_info>(AUIK_UD_POPUP_TIP);
        info->widget = widget;
        info->window = window;
        info->task_owner = (static_cast<u64>(AUIK_UD_POPUP_TIP) << 32u) | widget->id();
        auto &binding = widget->bind();
        info->previous_hover = acul::move(binding.on_hover_fn);
        binding.on_hover([info](hover_event &event) {
            if (info->previous_hover) info->previous_hover(event);
            info->tracking = event.state == hover_state::enter;
            if (info->tracking) schedule_popup_tip(*info);
            else hide_popup_tip(*info);
        });
        return true;
    }

    void detail::update_truncated_tip(widget *owner, const text *label)
    {
        constexpr u32 tag = 0xB51567D2u;
        auto *info = owner->user_data<popup_tip_info>(tag);
        if (!label || !label->layout_result().truncated)
        {
            if (info && info->tracking)
            {
                info->tracking = false;
                hide_popup_tip(*info);
            }
            return;
        }
        if (!info)
        {
            info = owner->emplace_user_data_tagged<popup_tip_info>(tag);
            info->widget = owner;
            info->window = make_popup_tip_window();
            info->window->set_focus_parent(owner);
            info->window->add_child(make_text(AUIK_TAG_TEXT, label->source_text(), AUIK_SIZE_FIT));
            info->task_owner = (static_cast<u64>(tag) << 32u) | owner->id();
        }
        auto *content = static_cast<text *>(info->window->children.front());
        if (info->tracking && content->str() == label->str()) return;
        hide_popup_tip(*info);
        content->set_text(*label);
        content->invalidate_layout_measure();
        info->tracking = true;
        schedule_popup_tip(*info);
    }

    void remove_popup_tip_from_widget(class widget *widget)
    {
        if (!widget) return;
        auto *info = widget->user_data<popup_tip_info>(AUIK_UD_POPUP_TIP);
        if (!info) return;
        auto previous_hover = acul::move(info->previous_hover);
        widget->bind().on_hover(acul::move(previous_hover));
        widget->erase_user_data(AUIK_UD_POPUP_TIP);
    }
} // namespace auik
