#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/detail/context.hpp>
#include <auik/detail/depth.hpp>
#include <auik/widgets/text.hpp>
#include <auik/widgets/tooltip.hpp>


#define AUIK_POPUP_TIP_SCREEN_PADDING  8.0f
#define AUIK_POPUP_TIP_CURSOR_OFFSET_Y 10.0f
#define AUIK_UD_POPUP_TIP              0xB51567D1u

namespace auik
{
    amal::vec2 popup_tip_cursor_position(const amal::vec2 &extent, const amal::vec4 &viewport)
    {
        const auto cursor = get_mouse_pos();
        const f32 below = cursor.y + AUIK_POPUP_TIP_CURSOR_OFFSET_Y;
        const f32 bottom = viewport.y + viewport.w - AUIK_POPUP_TIP_SCREEN_PADDING;
        return {cursor.x, below + extent.y <= bottom ? below : cursor.y - extent.y - AUIK_POPUP_TIP_CURSOR_OFFSET_Y};
    }

    namespace
    {
        constexpr u32 text_tip_tag = 0xB51567D2u;

        struct popup_tip_info
        {
            class widget *widget = nullptr;
            class window *window = nullptr;
            acul::unique_function<void(hover_event &)> previous_hover;
            u64 task_owner = 0u;
            u64 show_task = 0u;
            bool require_hover = false;
            popup_tip_settings settings;

            void cancel_show()
            {
                if (!show_task) return;
                cancel_delayed_task(show_task);
                show_task = 0u;
            }

            ~popup_tip_info()
            {
                cancel_show();
                acul::release(window);
            }
        };

        void hide_popup_tip(popup_tip_info &info)
        {
            info.cancel_show();
            if (!info.window || !info.window->visible()) return;
            info.window->unset_visible();
            info.window->sync_widget_flags();
            mark_host_refresh_request();
        }

        amal::vec2 tip_position(const popup_tip_info &info, const amal::vec2 &extent, const amal::vec4 &viewport)
        {
            const auto pos = info.settings.position(extent, viewport);
            const auto min_pos = amal::vec2{viewport.x, viewport.y} + amal::vec2{AUIK_POPUP_TIP_SCREEN_PADDING};
            const auto max_pos = amal::vec2{viewport.x + viewport.z, viewport.y + viewport.w} -
                                 amal::vec2{AUIK_POPUP_TIP_SCREEN_PADDING} - extent;
            return {amal::floor(amal::clamp(pos.x, min_pos.x, amal::max(min_pos.x, max_pos.x))),
                    amal::floor(amal::clamp(pos.y, min_pos.y, amal::max(min_pos.y, max_pos.y)))};
        }

        void show_popup_tip(popup_tip_info &info)
        {
            if (!info.widget || !info.window) return;
            auto &ctx = detail::get_context();
            const auto widget_it = ctx.id_map.find(info.widget->id());
            if (widget_it == ctx.id_map.end() || widget_it->second != info.widget ||
                (info.require_hover && ctx.hover_id.widget_id != info.widget->id()))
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
            window->set_position(tip_position(info, extent, viewport));
            window->set_layout_size(extent);
            add_overlay_window(window, window->focus_parent(), depth_zone::foreground);
            window->update_layout(false);
            window->rebuild_clip_rects();
            push_widget_to_transient_cache(window);
            detail::get_context().dirty_flags |= dirty_flags::redraw;
            mark_host_refresh_request();
        }

        void schedule_popup_tip(popup_tip_info &info, bool require_hover)
        {
            info.cancel_show();
            info.require_hover = require_hover;
            if (info.settings.delay <= 0.) return show_popup_tip(info);
            detail::update_window_time(detail::get_context().window_ctx);
            const f64 due_time = detail::get_context().window_ctx->time + info.settings.delay;
            info.show_task = schedule_delayed_host_task(info.task_owner, due_time, [&info]() {
                info.show_task = 0u;
                show_popup_tip(info);
            });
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

    bool add_popup_tip_to_widget(class widget *widget, window *window, popup_tip_settings settings)
    {
        if (!widget || !window || !settings.position) return false;
        remove_popup_tip_from_widget(widget);
        window->set_focus_parent(widget);

        auto *info = widget->emplace_user_data_tagged<popup_tip_info>(AUIK_UD_POPUP_TIP);
        info->widget = widget;
        info->window = window;
        if (settings.style_tag) window->set_window_style_tag(settings.style_tag);
        info->settings = acul::move(settings);
        info->task_owner = (static_cast<u64>(AUIK_UD_POPUP_TIP) << 32u) | widget->id();
        auto &binding = widget->bind();
        info->previous_hover = acul::move(binding.on_hover_fn);
        binding.on_hover([info](hover_event &event) {
            if (info->previous_hover) info->previous_hover(event);
            if (event.state == hover_state::enter) schedule_popup_tip(*info, true);
            else hide_popup_tip(*info);
        });
        return true;
    }

    void hide_popup_tip(widget *owner)
    {
        auto *info = owner->user_data<popup_tip_info>(text_tip_tag);
        if (info) hide_popup_tip(*info);
    }

    static void update_text_tip(widget *owner, string_view label, popup_tip_settings settings, bool require_hover)
    {
        if (!label.str || !label.str[0] || !settings.position) return hide_popup_tip(owner);
        auto *info = owner->user_data<popup_tip_info>(text_tip_tag);
        if (!info)
        {
            info = owner->emplace_user_data_tagged<popup_tip_info>(text_tip_tag);
            info->widget = owner;
            info->window = make_popup_tip_window();
            info->window->set_focus_parent(owner);
            info->window->add_child(make_text(AUIK_TAG_TEXT, label, AUIK_SIZE_FIT));
            info->task_owner = (static_cast<u64>(text_tip_tag) << 32u) | owner->id();
        }
        auto *content = static_cast<text *>(info->window->children.front());
        const bool same = (info->show_task || info->window->visible()) && info->require_hover == require_hover &&
                          content->str() == translate_string(label);
        if (require_hover && same) return;
        if (require_hover) hide_popup_tip(*info);
        const u32 style = settings.style_tag ? settings.style_tag : AUIK_STYLE_TAG_TOOLTIP;
        auto *window = info->window;
        const bool same_style = window->window_style_tag() == style;
        const bool pending = same && info->show_task && info->settings.delay == settings.delay;
        info->settings = acul::move(settings);
        if (!same_style) window->set_window_style_tag(style);
        if (pending) return;
        if (same && same_style && !info->show_task && window->visible() &&
            tip_position(*info, window->size(), get_widget_viewport_rect(window)) == window->position())
            return;
        if (!same)
        {
            content->set_text(label);
            content->invalidate_layout_measure();
        }
        schedule_popup_tip(*info, require_hover);
    }

    void update_truncated_tip(widget *owner, const text *label)
    {
        if (!label || !label->layout_result().truncated) return hide_popup_tip(owner);
        update_text_tip(owner, label->source_text(), {}, true);
    }

    void update_popup_tip(widget *owner, string_view label, popup_tip_settings settings)
    {
        update_text_tip(owner, label, acul::move(settings), false);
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
