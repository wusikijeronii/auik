#include <acul/algorithm.hpp>
#include <acul/assert.hpp>
#include <acul/cstring.hpp>
#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/detail/context.hpp>
#include <auik/detail/depth.hpp>
#include <auik/detail/events.hpp>
#include <auik/detail/gpu_context.hpp>
#include <auik/detail/root_registration.hpp>
#include <auik/sound.hpp>
#include <auik/widgets/containers.hpp>
#include <auik/widgets/dockspace.hpp>
#include <auik/widgets/image.hpp>
#include <auik/widgets/slider.hpp>
#include <auik/widgets/tabbar.hpp>
#include <auik/widgets/text.hpp>
#include <auik/widgets/titlebar.hpp>
#include <auik/widgets/window.hpp>
#include <freetype/freetype.h>
#include "pipelines/stream_data.hpp"


namespace auik
{
    namespace
    {
        static void __update_root_widgets_layout(struct viewport *viewport);
        static void __update_root_widgets_layout_fast(struct viewport *viewport);

        static void sync_plain_viewport(struct viewport *viewport)
        {
            if (!viewport) return;
            const amal::vec4 rect{viewport->rect.offset.x, viewport->rect.offset.y, viewport->rect.size.x,
                                  viewport->rect.size.y};
            if (viewport->clip_id == 0xFFFFu) viewport->clip_id = push_clip_rect(rect);
            else update_clip_rect(viewport->clip_id, rect);
        }

        static void update_viewport_layout(struct viewport *viewport)
        {
            if (!viewport) return;
            sync_viewport(viewport);
            __update_root_widgets_layout(viewport);
        }

        static bool sync_viewport_fast_update(struct viewport *viewport, draw_reason_flags reason);
        static void record_viewport_draw_commands(struct viewport *viewport, draw_reason_flags reason);

        static void sync_viewport_group(struct viewport *viewport)
        {
            auto *group = static_cast<viewport_group *>(viewport);
            if (!group) return;
            amal::rect base = group->rect;
            if (group->top)
            {
                group->top->rect = {{base.offset.x, base.offset.y}, {base.size.x, 0.0f}};
                update_viewport_layout(group->top);
                const f32 consumed = amal::clamp(group->top->rect.size.y, 0.0f, base.size.y);
                group->top->rect = {{base.offset.x, base.offset.y}, {base.size.x, consumed}};
                sync_plain_viewport(group->top);
                base.offset.y += consumed;
                base.size.y -= consumed;
            }
            if (group->bottom)
            {
                group->bottom->rect = {{base.offset.x, base.offset.y + base.size.y}, {base.size.x, 0.0f}};
                update_viewport_layout(group->bottom);
                const f32 consumed = amal::clamp(group->bottom->rect.size.y, 0.0f, base.size.y);
                group->bottom->rect = {{base.offset.x, base.offset.y + base.size.y - consumed},
                                       {base.size.x, consumed}};
                sync_plain_viewport(group->bottom);
                __update_root_widgets_layout(group->bottom);
                base.size.y -= consumed;
            }
            if (group->left)
            {
                group->left->rect = {{base.offset.x, base.offset.y}, {0.0f, base.size.y}};
                update_viewport_layout(group->left);
                const f32 consumed = amal::clamp(group->left->rect.size.x, 0.0f, base.size.x);
                group->left->rect = {{base.offset.x, base.offset.y}, {consumed, base.size.y}};
                sync_plain_viewport(group->left);
                base.offset.x += consumed;
                base.size.x -= consumed;
            }
            if (group->right)
            {
                group->right->rect = {{base.offset.x + base.size.x, base.offset.y}, {0.0f, base.size.y}};
                update_viewport_layout(group->right);
                const f32 consumed = amal::clamp(group->right->rect.size.x, 0.0f, base.size.x);
                group->right->rect = {{base.offset.x + base.size.x - consumed, base.offset.y}, {consumed, base.size.y}};
                sync_plain_viewport(group->right);
                __update_root_widgets_layout(group->right);
                base.size.x -= consumed;
            }
            group->rect = base;
            sync_plain_viewport(group);
            __update_root_widgets_layout(group);
        }

        static bool sync_viewport_group_fast(struct viewport *viewport, draw_reason_flags reason)
        {
            auto *group = static_cast<viewport_group *>(viewport);
            if (!group) return false;
            amal::rect base = group->rect;
            if (group->top)
            {
                f32 consumed = amal::clamp(group->top->rect.size.y, 0.0f, base.size.y);
                if (consumed <= 0.0f)
                {
                    group->top->rect = {{base.offset.x, base.offset.y}, {base.size.x, 0.0f}};
                    update_viewport_layout(group->top);
                    consumed = amal::clamp(group->top->rect.size.y, 0.0f, base.size.y);
                }
                group->top->rect = {{base.offset.x, base.offset.y}, {base.size.x, consumed}};
                sync_plain_viewport(group->top);
                if (!sync_viewport_fast_update(group->top, reason))
                {
                    __update_root_widgets_layout_fast(group->top);
                    record_viewport_draw_commands(group->top, reason);
                }
                base.offset.y += consumed;
                base.size.y -= consumed;
            }
            if (group->bottom)
            {
                f32 consumed = amal::clamp(group->bottom->rect.size.y, 0.0f, base.size.y);
                if (consumed <= 0.0f)
                {
                    group->bottom->rect = {{base.offset.x, base.offset.y + base.size.y}, {base.size.x, 0.0f}};
                    update_viewport_layout(group->bottom);
                    consumed = amal::clamp(group->bottom->rect.size.y, 0.0f, base.size.y);
                }
                group->bottom->rect = {{base.offset.x, base.offset.y + base.size.y - consumed},
                                       {base.size.x, consumed}};
                sync_plain_viewport(group->bottom);
                if (!sync_viewport_fast_update(group->bottom, reason))
                {
                    __update_root_widgets_layout_fast(group->bottom);
                    record_viewport_draw_commands(group->bottom, reason);
                }
                base.size.y -= consumed;
            }
            if (group->left)
            {
                f32 consumed = amal::clamp(group->left->rect.size.x, 0.0f, base.size.x);
                if (consumed <= 0.0f)
                {
                    group->left->rect = {{base.offset.x, base.offset.y}, {0.0f, base.size.y}};
                    update_viewport_layout(group->left);
                    consumed = amal::clamp(group->left->rect.size.x, 0.0f, base.size.x);
                }
                group->left->rect = {{base.offset.x, base.offset.y}, {consumed, base.size.y}};
                sync_plain_viewport(group->left);
                if (!sync_viewport_fast_update(group->left, reason))
                {
                    __update_root_widgets_layout_fast(group->left);
                    record_viewport_draw_commands(group->left, reason);
                }
                base.offset.x += consumed;
                base.size.x -= consumed;
            }
            if (group->right)
            {
                f32 consumed = amal::clamp(group->right->rect.size.x, 0.0f, base.size.x);
                if (consumed <= 0.0f)
                {
                    group->right->rect = {{base.offset.x + base.size.x, base.offset.y}, {0.0f, base.size.y}};
                    update_viewport_layout(group->right);
                    consumed = amal::clamp(group->right->rect.size.x, 0.0f, base.size.x);
                }
                group->right->rect = {{base.offset.x + base.size.x - consumed, base.offset.y}, {consumed, base.size.y}};
                sync_plain_viewport(group->right);
                if (!sync_viewport_fast_update(group->right, reason))
                {
                    __update_root_widgets_layout_fast(group->right);
                    record_viewport_draw_commands(group->right, reason);
                }
                base.size.x -= consumed;
            }
            group->rect = base;
            sync_plain_viewport(group);
            __update_root_widgets_layout_fast(group);
            record_viewport_draw_commands(group, reason);
            return true;
        }

        static bool sync_viewport_fast_update(struct viewport *viewport, draw_reason_flags reason)
        {
            if (!viewport) return false;
            if (viewport->sync_viewport == &sync_viewport_group) return sync_viewport_group_fast(viewport, reason);
            sync_plain_viewport(viewport);
            return false;
        }

        static f32 resolve_root_layout_axis(f32 requested, f32 viewport_size, f32 required)
        {
            if (size_concrete(requested)) return requested;
            if (size_fill(requested)) return viewport_size;
            if (size_fit(requested)) return required;
            return viewport_size > 0.0f ? viewport_size : required;
        }

        static amal::vec2 resolve_root_layout_size(const widget *widget, const amal::vec4 &viewport_rect)
        {
            const auto requested = widget->style_size();
            const auto required = widget->required_size();
            return {resolve_root_layout_axis(requested.x, viewport_rect.z, required.x),
                    resolve_root_layout_axis(requested.y, viewport_rect.w, required.y)};
        }

        static bool update_root_widget_layout(class widget *widget, viewport *viewport, const amal::vec4 &layout_rect)
        {
            if (!widget) return false;
            ACUL_ASSERT(widget->viewport() && "root widget viewport is not assigned");
            if (widget->viewport() != viewport) return false;
            ACUL_ASSERT(!widget->parent() && "root widget must not have a parent");
            widget->update_layout_min_size();
            const bool is_window = widget->rect().id.tag_id == AUIK_TAG_WINDOW;
            if (!is_window) widget->set_position({layout_rect.x, layout_rect.y});
            widget->set_layout_size(resolve_root_layout_size(widget, layout_rect));
            widget->update_layout(true);
            return !is_window && widget->visible() && widget->depth_zone() == depth_zone::work;
        }

        static void __update_root_widgets_layout(struct viewport *viewport)
        {
            auto &ctx = detail::get_context();
            const auto viewport_rect = get_viewport_rect(viewport);
            amal::vec4 layout_rect = viewport_rect;
            f32 consumed_h = 0.0f;
            for (class widget *widget : ctx.widget_tree)
            {
                if (!widget || widget->parent()) continue;
                if (!update_root_widget_layout(widget, viewport, layout_rect)) continue;
                const f32 consumed = amal::max(widget->bounds().size.y, 0.0f);
                layout_rect.y += consumed;
                layout_rect.w = amal::max(layout_rect.w - consumed, 0.0f);
                consumed_h += consumed;
            }
            if (viewport && viewport != get_main_viewport() && viewport->fit_content)
            {
                viewport->rect = {{viewport_rect.x, viewport_rect.y}, {viewport_rect.z, consumed_h}};
                sync_viewport(viewport);
            }
        }

        static bool update_widget_layout_fast(class widget *widget, viewport *viewport, const amal::vec4 &layout_rect)
        {
            if (!widget) return false;
            ACUL_ASSERT(widget->viewport() && "root widget viewport is not assigned");
            if (widget->viewport() != viewport) return false;
            if (widget->parent()) return false;

            const bool is_window = widget->rect().id.tag_id == AUIK_TAG_WINDOW;
            const amal::vec2 next_pos = is_window ? widget->position() : amal::vec2{layout_rect.x, layout_rect.y};
            const amal::vec2 next_size = resolve_root_layout_size(widget, layout_rect);
            widget->set_position(next_pos);
            widget->set_layout_size(next_size);
            widget->update_layout(true);
            return !is_window && widget->visible() && widget->depth_zone() == depth_zone::work;
        }

        static void __update_root_widgets_layout_fast(struct viewport *viewport)
        {
            auto &ctx = detail::get_context();
            const auto viewport_rect = get_viewport_rect(viewport);
            amal::vec4 layout_rect = viewport_rect;
            f32 consumed_h = 0.0f;
            for (class widget *widget : ctx.widget_tree)
            {
                if (!widget) continue;
                if (widget->parent()) continue;
                if (!update_widget_layout_fast(widget, viewport, layout_rect)) continue;
                const f32 consumed = amal::max(widget->bounds().size.y, 0.0f);
                layout_rect.y += consumed;
                layout_rect.w = amal::max(layout_rect.w - consumed, 0.0f);
                consumed_h += consumed;
            }
            if (viewport && viewport != get_main_viewport() && viewport->fit_content)
            {
                viewport->rect = {{viewport_rect.x, viewport_rect.y}, {viewport_rect.z, consumed_h}};
                sync_viewport(viewport);
            }
        }

        static bool viewport_tree_contains(viewport *root, viewport *target)
        {
            if (!root || !target) return false;
            if (root == target) return true;
            if (root->sync_viewport != &sync_viewport_group) return false;

            auto *group = static_cast<viewport_group *>(root);
            return viewport_tree_contains(group->top, target) || viewport_tree_contains(group->bottom, target) ||
                   viewport_tree_contains(group->left, target) || viewport_tree_contains(group->right, target);
        }

        static void record_viewport_draw_commands(struct viewport *viewport, draw_reason_flags reason)
        {
            if (!viewport) return;
            for (class widget *widget : detail::get_context().widget_tree)
            {
                if (!widget) continue;
                if (widget->viewport() != viewport) continue;
                widget->update_draw_commands(reason);
            }
        }

        static void record_viewport_tree_draw_commands(struct viewport *viewport, draw_reason_flags reason)
        {
            if (!viewport) return;
            if (viewport->sync_viewport == &sync_viewport_group)
            {
                auto *group = static_cast<viewport_group *>(viewport);
                record_viewport_tree_draw_commands(group->top, reason);
                record_viewport_tree_draw_commands(group->bottom, reason);
                record_viewport_tree_draw_commands(group->left, reason);
                record_viewport_tree_draw_commands(group->right, reason);
            }
            record_viewport_draw_commands(viewport, reason);
        }

        static void compact_delayed_tasks(detail::context &ctx)
        {
            for (size_t i = 0; i < ctx.delayed_tasks.size();)
            {
                if (ctx.delayed_tasks[i].fn) ++i;
                else ctx.delayed_tasks.erase(ctx.delayed_tasks.begin() + i);
            }
            if (ctx.delayed_tasks.empty()) ctx.dirty_flags &= ~dirty_flags::delayed_tasks;
            else ctx.dirty_flags |= dirty_flags::delayed_tasks;
        }

        static void clear_all_streams(detail::context &ctx)
        {
            for (u32 stream_id = 0; stream_id < ctx.streams.stream_count; ++stream_id)
            {
                auto &stream = ctx.streams.attached_streams[stream_id];
                auto *state = static_cast<detail::stream_sync_state *>(stream.runtime_data);
                const bool can_skip_clear =
                    state && state->buffer_versions && stream.draw_sizes && state->master_id < ctx.frames_in_flight &&
                    stream.draw_sizes[ctx.frame_id] == 0 && stream.draw_sizes[state->master_id] == 0 &&
                    state->buffer_versions[ctx.frame_id] == state->master_version && state->invalidation_count == 0;
                if (can_skip_clear) continue;
                clear_draw_stream(&stream, ctx.frame_id);
            }
        }

        // draw_data_id values index a stream, so they become stale as soon as that stream is cleared.
        static void reset_all_draw_records(detail::context &ctx)
        {
            for (class widget *widget : ctx.widget_tree)
                if (widget) widget->reset_draw_records();
            for (class widget *widget : ctx.transient_cache)
                if (widget) widget->reset_draw_records();
        }

        static void destroy_cached_images(detail::context &ctx)
        {
            acul::vector<image *> owned_images;
            for (auto it = ctx.image_cache.begin(); it != ctx.image_cache.end(); ++it)
            {
                image *image = it->second;
                if (!image) continue;

                bool already_added = false;
                for (auto *owned : owned_images)
                {
                    if (owned != image) continue;
                    already_added = true;
                    break;
                }
                if (!already_added) owned_images.push_back(image);
            }

            ctx.image_cache.clear();
            for (auto *image : owned_images) acul::release(image);
        }

        static void reset_clip_rect_records()
        {
            auto &ctx = detail::get_context();
            for (struct viewport *viewport : ctx.viewports)
                if (viewport) viewport->clip_id = 0xFFFFu;
            for (class widget *widget : ctx.widget_tree)
            {
                if (!widget) continue;
                widget->reset_clip_rect_records();
            }
            for (class widget *widget : ctx.transient_cache)
            {
                if (!widget) continue;
                widget->reset_clip_rect_records();
            }

            reset_gpu_clip_rects();
            clear_hit_rects();
        }

        static void rebuild_clip_rect_records()
        {
            auto &ctx = detail::get_context();
            for (class widget *widget : ctx.widget_tree)
            {
                if (!widget) continue;
                widget->rebuild_clip_rects();
            }
            for (class widget *widget : ctx.transient_cache)
            {
                if (!widget) continue;
                widget->rebuild_clip_rects();
            }
        }

        static void release_viewport_tree(struct viewport *viewport)
        {
            if (!viewport) return;
            if (detail::g_context)
            {
                auto &viewports = detail::get_context().viewports;
                for (size_t i = 0; i < viewports.size();)
                {
                    if (viewports[i] == viewport) viewports.erase(viewports.begin() + i);
                    else ++i;
                }
                if (detail::get_context().main_viewport == viewport) detail::get_context().main_viewport = nullptr;
            }
            if (viewport->sync_viewport == &sync_viewport_group)
            {
                auto *group = static_cast<viewport_group *>(viewport);
                release_viewport_tree(group->top);
                release_viewport_tree(group->bottom);
                release_viewport_tree(group->left);
                release_viewport_tree(group->right);
                group->top = nullptr;
                group->bottom = nullptr;
                group->left = nullptr;
                group->right = nullptr;
            }
            acul::release(viewport);
        }
    } // namespace

    namespace detail
    {
        static inline window *as_counted_root_window(class widget *widget)
        {
            if (!widget || widget->parent()) return nullptr;
            if (widget->rect().id.tag_id != AUIK_TAG_WINDOW) return nullptr;
            auto *window = static_cast<class window *>(widget);
            if (window->window_flags & window_flags::docked) return nullptr;
            return window;
        }

        void setup_root_window(class widget *widget)
        {
            if (!as_counted_root_window(widget)) return;
            ++get_context().root_window_count;
        }

        void teardown_root_window(class widget *widget)
        {
            if (!as_counted_root_window(widget)) return;
            auto &count = get_context().root_window_count;
            if (count > 0u) --count;
        }
    } // namespace detail

    namespace detail
    {
        context *g_context = nullptr;

        AUIK_EXPORT u64 schedule_delayed_task_fn(u64 owner_id, f64 due_time, acul::unique_function<void()> fn)
        {
            auto &ctx = detail::get_context();
            compact_delayed_tasks(ctx);
            detail::delayed_host_task task{};
            task.id = ctx.next_delayed_task_id++;
            task.owner_id = owner_id;
            task.due_time = due_time;
            task.fn = acul::move(fn);
            ctx.delayed_tasks.push_back(acul::move(task));
            ctx.dirty_flags |= dirty_flags::delayed_tasks;
            mark_host_refresh_request();
            return ctx.delayed_tasks.back().id;
        }
    } // namespace detail

    AUIK_EXPORT u32 get_service_pipelines_count() { return 1; }
    AUIK_EXPORT u32 get_default_streams_pipelines_count() { return 4; }
    AUIK_EXPORT u32 get_default_streams_count() { return 5; }

    bool init_library(const create_info &create_info)
    {
        if (detail::g_context) destroy_library();
        detail::g_context = acul::alloc<detail::context>();
        auto &ctx = detail::get_context();
        ctx.image_cache.clear();
        ctx.transient_cache.clear();
        ctx.streams.attached_streams = create_info.streams;
        ctx.streams.stream_count = create_info.streams_count;
        const u32 default_streams_count = get_default_streams_count();
        ctx.streams.default_streams = acul::alloc_n<draw_stream *>(default_streams_count);
        acul::memset(ctx.streams.default_streams, 0, sizeof(draw_stream *) * default_streams_count);
        ctx.window_ctx = create_info.window_ctx;
        ctx.gpu_ctx = create_info.gpu_ctx;
        if (FT_Init_FreeType(&ctx.ft_library) != 0)
        {
            acul::release(ctx.streams.default_streams);
            acul::release(detail::g_context);
            detail::g_context = nullptr;
            return false;
        }
        ctx.host_refresh_request = create_info.sync_options.host_refresh_request;
        ctx.pending_filter = create_info.sync_options.pending_filter;
        ctx.string_locale = create_info.string_locale;
        detail::init_atlas_state(ctx.atlas_state);
        ctx.raw_mouse_mode = false;
        if (ctx.window_ctx) ctx.window_ctx->is_unbound_mode = false;
        ctx.frames_in_flight = create_info.frames_in_flight;
        ctx.max_textures_size = create_info.max_textures_size;
        auto &io = ctx.io;
        io.display_size = {0.0f, 0.0f};
        io.mouse_pos = {0.0f, 0.0f};
        io.last_click_pos = {0.0f, 0.0f};
        io.last_drag_pos = {0.0f, 0.0f};
        io.last_click_time = -1.0;
        io.click_count = 0;
        io.click_streak = 0;
        io.clicked_id = {};
        io.drag_id = {};
        io.drag_key_flags = {};
        io.mouse_down = false;
        auto &frame_cache = ctx.frame_cache;
        frame_cache.changes = detail::frame_change_flags::none;
        frame_cache.drag_widget_id = 0;
        frame_cache.drag_delta = {0.0f, 0.0f};
        frame_cache.scroll_delta = {0.0f, 0.0f};
        frame_cache.char_code = 0;
        frame_cache.char_repeat_count = 0;
        ctx.hover_id = {};
        ctx.last_hover_id = {};
        detail::reset_style_selector();
        ctx.active_id = 0;
        ctx.focus_id = 0;
        ctx.viewports.clear();
        ctx.main_viewport = nullptr;
        ctx.root_window_count = 0;
        ctx.window_ctx = create_info.window_ctx;
        detail::construct_window_backend(ctx.window_ctx);
        ctx.sound_ctx = create_info.sound_ctx ? create_info.sound_ctx : get_default_sound_context();
        init_sound_system(ctx.sound_ctx);
        ctx.dirty_flags = dirty_flags::redraw | dirty_flags::layout;
        detail::construct_shared_buffer_sync_state(ctx.shared_sync_state[AUIK_SYNC_CLIP_RECT], ctx.frames_in_flight);
        detail::construct_shared_buffer_sync_state(ctx.shared_sync_state[AUIK_SYNC_HIT_RECT], ctx.frames_in_flight);
        if (detail::create_gpu_resources(ctx.gpu_ctx)) return true;
        destroy_library();
        return false;
    }

    void destroy_library()
    {
        if (!detail::g_context) return;
        detail::g_context->dirty_flags |= dirty_flags::destroying;
        cancel_all_delayed_tasks();
        detail::g_context->disposal_queue.discard();
        for (auto *widget : detail::g_context->widget_tree) detail::dismiss_owned_windows(widget);
        for (auto *widget : detail::g_context->widget_tree) acul::release(widget);
        detail::g_context->widget_tree.clear();
        detail::g_context->transient_cache.clear();
        detail::g_context->id_map.clear();
        detail::g_context->disposal_queue.discard();
        setup_shortcut_model(nullptr);
        detail::destroy_atlas_state(detail::g_context->atlas_state);
        destroy_cached_images(*detail::g_context);
        for (auto *effect : detail::g_context->post_effects)
        {
            if (!effect) continue;
            destroy_post_effect(effect);
        }
        detail::g_context->post_effects.clear();
        destroy_dockspace_context();
        while (!detail::g_context->viewports.empty()) release_viewport_tree(detail::g_context->viewports.back());
        detail::g_context->viewports.clear();
        detail::g_context->main_viewport = nullptr;
        detail::destroy_shared_buffer_sync_state(detail::g_context->shared_sync_state[AUIK_SYNC_CLIP_RECT]);
        detail::destroy_shared_buffer_sync_state(detail::g_context->shared_sync_state[AUIK_SYNC_HIT_RECT]);
        if (detail::g_context->ft_library)
        {
            FT_Done_FreeType(detail::g_context->ft_library);
            detail::g_context->ft_library = nullptr;
        }
        detail::destroy_gpu_context(detail::g_context->gpu_ctx);
        destroy_sound_system(detail::g_context->sound_ctx);
        detail::g_context->sound_ctx = nullptr;
        detail::destroy_window_context(detail::g_context->window_ctx);
        acul::release(detail::g_context->streams.default_streams);
        acul::release(detail::g_context);
        detail::g_context = nullptr;
    }

    void update_root_widgets_layout(struct viewport *viewport)
    {
        auto &ctx = detail::get_context();
        ctx.dirty_flags |= dirty_flags::redraw;
        __update_root_widgets_layout(viewport);
    }

    static void update_all_viewports_layout()
    {
        auto &ctx = detail::get_context();
        if (!ctx.main_viewport) return;
        const amal::vec2 display = get_display_size();
        ctx.main_viewport->rect = {{0.0f, 0.0f}, display};
        sync_viewport(ctx.main_viewport);
        for (auto *viewport : ctx.viewports)
        {
            if (!viewport || viewport == ctx.main_viewport) continue;
            if (viewport_tree_contains(ctx.main_viewport, viewport)) continue;
            update_viewport_layout(viewport);
        }
    }

    static void record_all_viewports_draw_commands(draw_reason_flags reason)
    {
        auto &ctx = detail::get_context();
        if (!ctx.main_viewport) return;
        record_viewport_tree_draw_commands(ctx.main_viewport, reason);
        for (auto *viewport : ctx.viewports)
        {
            if (!viewport || viewport == ctx.main_viewport) continue;
            if (viewport_tree_contains(ctx.main_viewport, viewport)) continue;
            record_viewport_tree_draw_commands(viewport, reason);
        }
        for (auto *widget : ctx.transient_cache)
            if (widget && widget->visible()) widget->update_draw_commands(reason | draw_reason_flags::transient);
    }

    static bool record_fast_update_commands();

    void invalidate_styles()
    {
        auto &ctx = detail::get_context();
        for (class widget *widget : ctx.widget_tree)
            if (widget) widget->invalidate_style();
        for (class widget *widget : ctx.transient_cache)
            if (widget) widget->invalidate_style();
        detail::mark_styles_dirty();
        update_styles();
    }

    static void update_widget_style(class widget *widget)
    {
        if (!widget) return;
        auto &ctx = detail::get_context();
        if (widget->attached())
        {
            const auto it = ctx.id_map.find(widget->id());
            if (it == ctx.id_map.end() || it->second != widget) return;
        }
        else if (!widget->transient()) return;
        widget->update_style_invalidated();
    }

    void update_styles()
    {
        auto &ctx = detail::get_context();
        if (!(ctx.dirty_flags & dirty_flags::styles)) return;
        for (const auto &entry : ctx.id_map) update_widget_style(entry.second);
        for (class widget *widget : ctx.transient_cache)
            if (widget && !widget->attached()) update_widget_style(widget);
        ctx.dirty_flags &= ~dirty_flags::styles;
        ctx.dirty_flags &= ~dirty_flags::fast_update;
    }

    void record_layout_commands()
    {
        auto &ctx = detail::get_context();
        if (!(ctx.dirty_flags & detail::layout_dirty_mask)) return;
        const bool use_fast_path = ctx.dirty_flags & dirty_flags::fast_update;
        if (use_fast_path)
        {
            record_fast_update_commands();
            return;
        }
        const bool need_hit_rect_draw = ctx.dirty_flags & dirty_flags::hit_rect_draw;

        sync_hit_rect_cache();
        ACUL_ASSERT(detail::is_hit_rects_frame_synced(ctx.frame_id) &&
                    "record_layout_commands() started with stale current-frame hit rect cache");
        ctx.dirty_flags |= dirty_flags::hit_rect_draw;
        reset_clip_rect_records();
        reset_all_draw_records(ctx);
        clear_all_streams(ctx);
        update_all_viewports_layout();
        rebuild_clip_rect_records();
        record_all_viewports_draw_commands(draw_reason_flags::layout | draw_reason_flags::record);
        detail::unmark_layout_dirty();
        if (need_hit_rect_draw || (ctx.dirty_flags & dirty_flags::hit_rect_draw))
        {
            ctx.dirty_flags &= ~dirty_flags::hit_rect_draw;
            ctx.dirty_flags |= dirty_flags::hit_rect_sync;
        }
    }

    static bool record_fast_update_commands()
    {
        auto &ctx = detail::get_context();
        if (!ctx.main_viewport) return false;

        const bool need_hit_rect_draw = ctx.dirty_flags & dirty_flags::hit_rect_draw;
        sync_hit_rect_cache();

        const amal::vec2 display = get_display_size();
        ctx.main_viewport->rect = {{0.0f, 0.0f}, display};
        if (!sync_viewport_fast_update(ctx.main_viewport, draw_reason_flags::layout))
        {
            __update_root_widgets_layout_fast(ctx.main_viewport);
            record_viewport_draw_commands(ctx.main_viewport, draw_reason_flags::layout);
        }
        for (auto *viewport : ctx.viewports)
        {
            if (!viewport || viewport == ctx.main_viewport) continue;
            if (viewport_tree_contains(ctx.main_viewport, viewport)) continue;
            if (!sync_viewport_fast_update(viewport, draw_reason_flags::layout))
            {
                __update_root_widgets_layout_fast(viewport);
                record_viewport_draw_commands(viewport, draw_reason_flags::layout);
            }
        }

        detail::unmark_layout_dirty();
        ctx.dirty_flags |= dirty_flags::redraw;
        if (need_hit_rect_draw)
        {
            ctx.dirty_flags &= ~dirty_flags::hit_rect_draw;
            ctx.dirty_flags |= dirty_flags::hit_rect_sync;
        }
        return true;
    }

    viewport *make_viewport()
    {
        auto *viewport = acul::alloc<struct viewport>();
        viewport->sync_viewport = &sync_plain_viewport;
        return viewport;
    }

    viewport_group *make_viewport_group()
    {
        auto *viewport = acul::alloc<viewport_group>();
        viewport->sync_viewport = &sync_viewport_group;
        return viewport;
    }

    void add_viewport(struct viewport *viewport)
    {
        if (!viewport) return;
        auto &viewports = detail::get_context().viewports;
        for (auto *item : viewports)
            if (item == viewport) return;
        viewports.push_back(viewport);
    }

    bool destroy_viewport(struct viewport *viewport)
    {
        if (!viewport) return false;
        auto &ctx = detail::get_context();
        for (size_t i = 0; i < ctx.viewports.size(); ++i)
        {
            if (ctx.viewports[i] != viewport) continue;
            ctx.viewports.erase(ctx.viewports.begin() + i);
            if (ctx.main_viewport == viewport) ctx.main_viewport = nullptr;
            release_viewport_tree(viewport);
            return true;
        }
        return false;
    }

    bool destroy_viewport_group(viewport_group *viewport) { return destroy_viewport(viewport); }

    amal::vec4 get_widget_viewport_rect(const widget *widget)
    {
        return get_viewport_rect(widget ? widget->viewport() : get_main_viewport());
    }

    void set_main_viewport(struct viewport *viewport)
    {
        detail::get_context().main_viewport = viewport;
        add_viewport(viewport);
    }

    void sync_viewport(struct viewport *viewport)
    {
        if (!viewport) return;
        if (viewport->sync_viewport) viewport->sync_viewport(viewport);
        else sync_plain_viewport(viewport);
    }

    void redraw_all_commands()
    {
        auto &ctx = detail::get_context();
        if (ctx.dirty_flags & detail::layout_update_dirty_mask) return;
        ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_draw;
        sync_hit_rect_cache();
        ACUL_ASSERT(detail::is_hit_rects_frame_synced(ctx.frame_id) &&
                    "redraw_all_commands() started with stale current-frame hit rect cache");
        reset_clip_rect_records();
        reset_all_draw_records(ctx);
        clear_all_streams(ctx);
        rebuild_clip_rect_records();
        for (class widget *widget : ctx.widget_tree)
            widget->update_draw_commands(draw_reason_flags::full_redraw | draw_reason_flags::record);
        for (auto *widget : ctx.transient_cache)
            if (widget && widget->visible())
                widget->update_draw_commands(draw_reason_flags::full_redraw | draw_reason_flags::record |
                                             draw_reason_flags::transient);

        ctx.dirty_flags &= ~dirty_flags::hit_rect_draw;
        ctx.dirty_flags |= dirty_flags::hit_rect_sync;
    }

    AUIK_EXPORT void sync_clip_rect_cache()
    {
        auto &ctx = detail::get_context();
        auto &state = detail::clip_rects_sync_state();
        const u32 frame_id = ctx.frame_id;
        ACUL_ASSERT(state.buffer_versions && ctx.frame_id < ctx.frames_in_flight);
        if (state.buffer_versions[frame_id] == state.master_version)
        {
            if (state.invalidation_count == 0) ctx.dirty_flags &= ~dirty_flags::clip_rect;
            return;
        }
        copy_clip_rects_frame(ctx.gpu_ctx, frame_id, state.master_id);
        state.buffer_versions[frame_id] = state.master_version;
        if (state.invalidation_count > 0) --state.invalidation_count;
        if (state.invalidation_count == 0) state.stage_version = state.master_version;
        if (state.invalidation_count == 0) ctx.dirty_flags &= ~dirty_flags::clip_rect;
    }

    AUIK_EXPORT void sync_draw_streams()
    {
        auto &ctx = detail::get_context();
        bool is_any_stream_invalidated = false;
        for (u32 i = 0; i < ctx.streams.stream_count; ++i)
        {
            auto &stream = ctx.streams.attached_streams[i];
            if (!(stream.flags & stream_flags::invalidate)) continue;
            if (stream.sync_stream) stream.sync_stream(&stream, ctx.frame_id);
            is_any_stream_invalidated = is_any_stream_invalidated || stream.flags & stream_flags::invalidate;
        }
        if (!is_any_stream_invalidated) ctx.dirty_flags &= ~dirty_flags::streams;
    }

    AUIK_EXPORT void sync_hit_rect_cache()
    {
        auto &ctx = detail::get_context();
        auto *gpu = ctx.gpu_ctx;
        ACUL_ASSERT(gpu && "GPU context is not initialized");
        auto &state = detail::get_hit_rects_sync_state();
        ACUL_ASSERT(state.buffer_versions && ctx.frame_id < ctx.frames_in_flight);
        const u32 frame_id = ctx.frame_id;
        if (state.buffer_versions[frame_id] == state.master_version)
        {
            if (state.invalidation_count == 0) ctx.dirty_flags &= ~dirty_flags::hit_rect_sync;
            return;
        }
        copy_hit_rects_frame(gpu, frame_id, state.master_id);
        state.buffer_versions[frame_id] = state.master_version;
        if (state.invalidation_count > 0) --state.invalidation_count;
        if (state.invalidation_count == 0) state.stage_version = state.master_version;
        if (state.invalidation_count == 0) ctx.dirty_flags &= ~dirty_flags::hit_rect_sync;
    }

    AUIK_EXPORT void add_widget_to_root(class widget *widget, depth_zone zone)
    {
        ACUL_ASSERT(widget && "widget is null");
        ACUL_ASSERT(widget->parent() == nullptr && "root widget must not have a parent");
        auto &ctx = detail::get_context();
        ACUL_ENSURE(widget->viewport() && "root widget viewport is not assigned");
        widget->set_depth_zone(zone);
        ctx.widget_tree.push_back(widget);
        detail::register_root_widget(widget, zone);
        widget->on_attach();
        widget->update_style_invalidated();
        detail::update_registered_depth(widget);
    }

    AUIK_EXPORT void mark_widget_attached_to_tree(class widget *widget)
    {
        if (!widget || !widget->attached()) return;
        ACUL_ENSURE(!widget->parent() && "dynamically attached widget must be a root widget");
        auto &ctx = detail::get_context();
        if (ctx.dirty_flags & dirty_flags::destroying) return;

        widget->invalidate_layout_measure();
        widget->reset_external_draw_cull_state();
        auto *viewport = widget->viewport();
        ACUL_ENSURE(viewport && "root widget viewport is not assigned");

        const amal::vec4 viewport_rect = get_viewport_rect(viewport);
        update_root_widget_layout(widget, viewport, viewport_rect);

        bool viewport_changed = false;
        if (viewport != get_main_viewport() && viewport->fit_content && widget->rect().id.tag_id != AUIK_TAG_WINDOW &&
            widget->visible())
        {
            const amal::rect widget_rect = widget->bounds();
            const amal::vec2 content_extent{
                amal::max(widget_rect.offset.x + widget_rect.size.x - viewport_rect.x, 0.0f),
                amal::max(widget_rect.offset.y + widget_rect.size.y - viewport_rect.y, 0.0f)};
            const amal::vec2 next_size = amal::max(amal::vec2{viewport_rect.z, viewport_rect.w}, content_extent);
            viewport_changed = next_size != viewport->rect.size;
            if (viewport_changed) viewport->rect.size = next_size;
        }

        if (viewport_changed)
        {
            // A fitted viewport participates in its parent viewport layout. re-run the regular layout cycle so
            // dependent viewports and their root widgets are adapted together.
            ctx.dirty_flags |= dirty_flags::layout | dirty_flags::redraw | dirty_flags::hit_rect_update;
        }
        else
        {
            widget->rebuild_clip_rects();
            widget->update_draw_commands(draw_reason_flags::layout | draw_reason_flags::record);
            ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        }
        mark_host_refresh_request();
    }

    AUIK_EXPORT void mark_locale_changed()
    {
        auto &ctx = detail::get_context();
        bool changed = false;
        for (class widget *widget : ctx.widget_tree)
            if (widget) changed |= widget->update_locale();
        for (class widget *widget : ctx.transient_cache)
            if (widget) changed |= widget->update_locale();
        if (changed) ctx.dirty_flags |= dirty_flags::layout | dirty_flags::redraw;
        mark_host_refresh_request();
    }

    AUIK_EXPORT bool remove_widget_from_root_unsync(class widget *widget)
    {
        if (!widget || widget->parent()) return false;
        auto &ctx = detail::get_context();
        for (size_t i = 0; i < ctx.widget_tree.size(); ++i)
        {
            if (ctx.widget_tree[i] != widget) continue;
            if (widget->attached()) widget->on_detach();
            ctx.widget_tree.erase(ctx.widget_tree.begin() + i);
            detail::unregister_root_widget(widget);
            if (ctx.focus_id && ctx.id_map.find(ctx.focus_id) == ctx.id_map.end()) ctx.focus_id = 0u;
            if (ctx.active_id && ctx.id_map.find(ctx.active_id) == ctx.id_map.end()) ctx.active_id = 0u;
            if (ctx.hover_id && ctx.id_map.find(ctx.hover_id.widget_id) == ctx.id_map.end()) ctx.hover_id = {};
            if (ctx.io.clicked_id && ctx.id_map.find(ctx.io.clicked_id.widget_id) == ctx.id_map.end())
                ctx.io.clicked_id = {};
            if (ctx.io.drag_id && ctx.id_map.find(ctx.io.drag_id.widget_id) == ctx.id_map.end())
            {
                detail::cancel_unbounded_mouse_drag();
                ctx.io.drag_id = {};
                ctx.io.drag_key_flags = {};
            }
            mark_host_refresh_request();
            return true;
        }
        return false;
    }

    AUIK_EXPORT bool remove_widget_from_root_unsync(u32 id)
    {
        if (!id) return false;
        auto &ctx = detail::get_context();
        auto it = ctx.id_map.find(id);
        return it != ctx.id_map.end() ? remove_widget_from_root_unsync(it->second) : false;
    }

    AUIK_EXPORT bool remove_widget(class widget *widget)
    {
        if (!remove_widget_from_root_unsync(widget)) return false;
        widget->invalidate_draw_commands(draw_reason_flags::layout);
        acul::release(widget);
        return true;
    }

    AUIK_EXPORT bool remove_widget(u32 id)
    {
        if (!id) return false;
        auto &ctx = detail::get_context();
        const auto it = ctx.id_map.find(id);
        return it != ctx.id_map.end() ? remove_widget(it->second) : false;
    }

    AUIK_EXPORT bool hide_widget(u32 id)
    {
        if (!id) return false;
        auto &ctx = detail::get_context();
        const auto it = ctx.id_map.find(id);
        if (it == ctx.id_map.end() || !it->second || !it->second->visible()) return false;
        it->second->unset_visible();
        it->second->sync_widget_flags();
        return true;
    }

    AUIK_EXPORT bool show_widget(u32 id)
    {
        if (!id) return false;
        auto &ctx = detail::get_context();
        const auto it = ctx.id_map.find(id);
        if (it == ctx.id_map.end() || !it->second || it->second->visible()) return false;
        it->second->set_visible();
        it->second->sync_widget_flags();
        return true;
    }

    AUIK_EXPORT void push_widget_to_transient_cache(class widget *widget)
    {
        ACUL_ASSERT(widget && "widget is null");
        if (widget->transient()) return;
        auto &ctx = detail::get_context();
        ctx.transient_cache.push_back(widget);
        detail::widget_state_access::set_transient(widget, true);
    }

    AUIK_EXPORT bool erase_widget_from_transient_cache(class widget *widget)
    {
        ACUL_ASSERT(widget && "widget is null");
        if (!widget->transient()) return false;
        auto &transient_cache = detail::get_context().transient_cache;
        auto it = acul::find(transient_cache.begin(), transient_cache.end(), widget);
        if (it == transient_cache.end()) return false;
        transient_cache.erase(it);

        if (detail::get_context().dirty_flags & dirty_flags::destroying)
        {
            // destruction only needs to sever the cache reference. invalidating an attached transient widget here
            // would issue draw work while the widget tree and the resolved theme pool are being torn down.
            detail::widget_state_access::set_transient(widget, false);
            return true;
        }

        if (widget->attached()) widget->invalidate_draw_commands(draw_reason_flags::external);
        widget->invalidate_draw_commands(draw_reason_flags::transient);
        detail::widget_state_access::set_transient(widget, false);
        detail::get_context().dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        return true;
    }

    AUIK_EXPORT void cancel_delayed_tasks(u64 owner_id)
    {
        auto &ctx = detail::get_context();
        for (auto &task : ctx.delayed_tasks)
        {
            if (task.owner_id != owner_id) continue;
            task.fn = nullptr;
        }
        compact_delayed_tasks(ctx);
    }

    AUIK_EXPORT void cancel_all_delayed_tasks()
    {
        auto &ctx = detail::get_context();
        for (auto &task : ctx.delayed_tasks) task.fn = nullptr;
        compact_delayed_tasks(ctx);
    }

    AUIK_EXPORT void pause_delayed_tasks(f64 now)
    {
        auto &ctx = detail::get_context();
        if (ctx.delayed_tasks_pause_time >= 0.0) return;
        ctx.delayed_tasks_pause_time = now;
    }

    AUIK_EXPORT void resume_delayed_tasks(f64 now)
    {
        auto &ctx = detail::get_context();
        if (ctx.delayed_tasks_pause_time < 0.0) return;
        const f64 paused_dt = now - ctx.delayed_tasks_pause_time;
        ctx.delayed_tasks_pause_time = -1.0;
        if (paused_dt <= 0.0) return;

        bool has_live_tasks = false;
        for (auto &task : ctx.delayed_tasks)
        {
            if (!task.fn) continue;
            task.due_time += paused_dt;
            has_live_tasks = true;
        }
        if (has_live_tasks) mark_host_refresh_request();
    }

    AUIK_EXPORT f64 next_delayed_task_in(f64 now)
    {
        auto &ctx = detail::get_context();
        if (ctx.delayed_tasks_pause_time >= 0.0) return -1.0;
        f64 next = -1.0;
        for (const auto &task : ctx.delayed_tasks)
        {
            if (!task.fn) continue;
            const f64 remaining = task.due_time - now;
            if (next < 0.0 || remaining < next) next = remaining;
        }
        if (next < 0.0) return -1.0;
        return next > 0.0 ? next : 0.0;
    }

    AUIK_EXPORT bool dispatch_delayed_tasks(f64 now)
    {
        auto &ctx = detail::get_context();
        if (ctx.delayed_tasks_pause_time >= 0.0) return false;
        acul::vector<acul::unique_function<void()>> due_tasks;
        for (auto &task : ctx.delayed_tasks)
        {
            if (!task.fn || task.due_time > now) continue;
            due_tasks.push_back(acul::move(task.fn));
            task.fn = nullptr;
        }
        compact_delayed_tasks(ctx);
        for (auto &fn : due_tasks)
        {
            ACUL_ASSERT(fn && "fn is null");
            fn();
        }
        return !due_tasks.empty();
    }

} // namespace auik
