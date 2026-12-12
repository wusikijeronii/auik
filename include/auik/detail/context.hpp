#pragma once

#include <acul/assert.hpp>
#include <acul/disposal_queue.hpp>
#include <acul/enum.hpp>
#include <acul/event.hpp>
#include <acul/functional/unique_function.hpp>
#include <acul/hash/hashmap.hpp>
#include <acul/hash/hashset.hpp>
#include <acul/memory/shared_ptr.hpp>
#include <acul/string/string.hpp>
#include <acul/type_traits.hpp>
#include <acul/utility.hpp>
#include <amal/common.hpp>
#include <amal/vector.hpp>
#include "../cache.hpp"
#include "../pending_filter.hpp"
#include "../viewport.hpp"
#include "atlas.hpp"
#include "events.hpp"
#include "fwd.hpp"
#include "gpu_context.hpp"
#include "pixel_snap.hpp"

struct FT_LibraryRec_;

#define AUIK_SYNC_CLIP_RECT                 0
#define AUIK_SYNC_HIT_RECT                  1
#define AUIK_PRIMARY_QUAD_STREAM            0
#define AUIK_PRIMARY_TEXTURED_QUADS_STREAM  1
#define AUIK_PRIMARY_VERTEX_STREAM          2
#define AUIK_PRIMARY_TEXTURED_VERTEX_STREAM 3
#define AUIK_PRIMARY_OVERLAY_QUADS_STREAM   4

namespace auik
{
    using PFN_translate_string = const char *(*)(const char *literal);

    enum class depth_zone : u8
    {
        background = 0,
        work = 1,
        foreground = 2
    };

    struct dockspace_context;
    inline constexpr u32 global_depth_slot_count = 32;

    struct dirty_flags_scope
    {
        enum enum_type : u16
        {
            none = 0x0,
            redraw = 0x1,
            layout = 0x2,
            streams = 0x4,
            hit_rect_sync = 0x8,
            clip_rect = 0x10,
            host_update = 0x20,
            hit_rect_draw = 0x40,
            hit_rect_update = 0x80,
            textures = 0x100,
            delayed_tasks = 0x200,
            destroying = 0x400,
            fast_update = 0x1000,
            styles = 0x2000
        };
    };

    ACUL_ENUM_FLAGS(dirty_flags);
    using dirty_mask = dirty_flags::mask_t;

    inline void mark_host_refresh_request();

    namespace detail
    {
        struct global_depth_allocation
        {
            u32 index = global_depth_slot_count;
            void *owner = nullptr;
            void (*update_depth)(void *, const amal::vec2 &) = nullptr;
        };
        inline constexpr dirty_mask frame_end_dirty_mask =
            static_cast<dirty_mask>(dirty_flags::redraw | dirty_flags::host_update);
        inline constexpr dirty_mask gpu_cache_update_dirty_mask =
            static_cast<dirty_mask>(dirty_flags::hit_rect_update | dirty_flags::textures);
        inline constexpr dirty_mask layout_update_dirty_mask =
            static_cast<dirty_mask>(dirty_flags::layout | dirty_flags::fast_update);
        inline constexpr dirty_mask layout_dirty_mask =
            static_cast<dirty_mask>(dirty_flags::layout | dirty_flags::fast_update);

        struct shared_buffer_sync_state
        {
            u32 master_id = 0;
            u32 master_version = 0;
            u32 stage_version = 0;
            u32 invalidation_count = 0;
            u32 *buffer_versions = nullptr;
        };

        inline void construct_shared_buffer_sync_state(shared_buffer_sync_state &state, u32 frame_count)
        {
            state.master_id = 0;
            state.master_version = 0;
            state.stage_version = 0;
            state.invalidation_count = 0;
            state.buffer_versions = acul::alloc_n<u32>(frame_count);
            for (u32 i = 0; i < frame_count; ++i) state.buffer_versions[i] = 0;
        }

        inline void destroy_shared_buffer_sync_state(shared_buffer_sync_state &state)
        {
            acul::release(state.buffer_versions);
            state.buffer_versions = nullptr;
        }

        struct IO
        {
            amal::vec2 mouse_pos;
            amal::vec2 display_size;
            amal::vec2 last_click_pos{0.0f, 0.0f};
            amal::vec2 last_drag_pos{0.0f, 0.0f};
            f64 last_click_time = -1.0;
            u32 click_count = 0;
            u32 click_streak = 0;
            element_id clicked_id{};
            element_id drag_id{};
            mouse_key drag_key_flags{};
            bool mouse_down = false;
            model_db *shortcut_model_db = nullptr;
            u64 shortcut_model_id = 0u;
            acul::u128 active_keys{};
            mouse_key active_mouse_buttons{};
            key_mode active_mods = key_mode::none;
        };

        struct frame_cache
        {
            frame_change_flags changes = frame_change_flags::none;
            u32 drag_widget_id = 0;
            amal::vec2 drag_delta{0.0f, 0.0f};
            amal::vec2 scroll_delta{0.0f, 0.0f};
            u32 char_code = 0;
            u32 char_repeat_count = 0;
        };

        struct delayed_host_task
        {
            u64 id = 0;
            u64 owner_id = 0;
            f64 due_time = 0.0;
            acul::unique_function<void()> fn = nullptr;
        };

        struct widget_attach_bind
        {
            acul::unique_function<void(widget *)> on_attach = nullptr;
            acul::unique_function<void(widget *)> on_detach = nullptr;
        };

        struct style_selector_transition
        {
            element_id prev_id{};
            element_id current_id{};
            u8 prev_state = 0;
            u8 current_state = 0;
        };

        extern AUIK_EXPORT struct context
        {
            acul::disposal_queue disposal_queue;
            acul::vector<class widget *> widget_tree;
            global_depth_allocation *global_depth_slots[global_depth_slot_count]{};
            u32 global_depth_end = 0;
            acul::vector<class widget *> transient_cache;
            acul::hashmap<u32, widget *> id_map;
            acul::hashmap<u32, widget_attach_bind> widget_attach_binds;
            acul::hashmap<u32, image *> image_cache;
            acul::hashmap<u32, acul::shared_ptr<widget_state_data>> global_cache;
            acul::vector<texture_id> textures;
            acul::hashmap<u64, u32> texture_bind_slots;
            element_id hover_id{};
            element_id last_hover_id{};
            style_selector_transition style_selector{};
            u32 active_id = 0;
            u32 focus_id = 0;
            gpu_context *gpu_ctx = nullptr;
            window_context *window_ctx = nullptr;
            sound_context *sound_ctx = nullptr;
            ::FT_LibraryRec_ *ft_library = nullptr;
            PFN_translate_string string_locale = nullptr;
            IO io;
            u32 frame_id = 0;
            u32 frames_in_flight = 0;
            u32 max_textures_size = 32;
            shared_buffer_sync_state shared_sync_state[2];
            atlas_state atlas_state;
            acul::vector<viewport *> viewports;
            viewport *main_viewport = nullptr;
            u32 root_window_count = 0;
            dirty_flags dirty_flags = dirty_flags::none;
            theme *theme = nullptr;
            bool *host_refresh_request = nullptr;
            pending_filter *pending_filter = nullptr;
            dockspace_context *dockspace_context = nullptr;
            frame_cache frame_cache;
            acul::vector<delayed_host_task> delayed_tasks;
            u64 next_delayed_task_id = 1;
            f64 delayed_tasks_pause_time = -1.0;
            acul::vector<post_effect *> post_effects;
            bool raw_mouse_mode = false;
            struct
            {
                draw_stream *attached_streams = nullptr;
                u32 stream_count = 0;
                draw_stream **default_streams = nullptr;
            } streams;
        } *g_context;

        inline context &get_context()
        {
            ACUL_ASSERT(g_context && "auik context is not initialized");
            return *g_context;
        }

        inline shared_buffer_sync_state &clip_rects_sync_state()
        {
            return get_context().shared_sync_state[AUIK_SYNC_CLIP_RECT];
        }
        inline shared_buffer_sync_state &get_hit_rects_sync_state()
        {
            return get_context().shared_sync_state[AUIK_SYNC_HIT_RECT];
        }

        inline void sync_current_clip_rect_frame()
        {
            auto &ctx = get_context();
            auto &state = clip_rects_sync_state();
            const u32 frame_id = ctx.frame_id;
            ACUL_ASSERT(state.buffer_versions && frame_id < ctx.frames_in_flight);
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

        inline void mark_shared_buffer_mutation(shared_buffer_sync_state &state, u32 frame_id, u32 frames_in_flight)
        {
            ACUL_ASSERT(state.buffer_versions && frame_id < frames_in_flight);
            const bool already_mutating_same_frame = (state.master_id == frame_id) &&
                                                     (state.master_version != state.stage_version) &&
                                                     (state.buffer_versions[frame_id] == state.master_version);
            if (already_mutating_same_frame) return;
            // version must be strictly monotonic across mutations.
            // buffers can carry different content with the same version.
            state.master_version = amal::max(state.master_version, state.stage_version) + 1;
            state.master_id = frame_id;
            state.buffer_versions[frame_id] = state.master_version;
            state.invalidation_count = (frames_in_flight > 0) ? (frames_in_flight - 1) : 0;
        }

        inline void mark_clip_rects_mutation()
        {
            auto &ctx = get_context();
            mark_shared_buffer_mutation(clip_rects_sync_state(), ctx.frame_id, ctx.frames_in_flight);
            ctx.dirty_flags |= dirty_flags::clip_rect;
        }

        inline void mark_hit_rects_mutation()
        {
            auto &ctx = get_context();
            mark_shared_buffer_mutation(get_hit_rects_sync_state(), ctx.frame_id, ctx.frames_in_flight);
            ctx.dirty_flags |= dirty_flags::hit_rect_sync;
        }

#ifndef NDEBUG
        inline bool is_shared_buffer_frame_synced(const shared_buffer_sync_state &state, u32 frame_id)
        {
            ACUL_ASSERT(state.buffer_versions && frame_id < get_context().frames_in_flight);
            return state.buffer_versions[frame_id] == state.master_version;
        }

        inline bool is_hit_rects_frame_synced(u32 frame_id)
        {
            return is_shared_buffer_frame_synced(get_hit_rects_sync_state(), frame_id);
        }
#endif

        inline void clear_dirty_flags(dirty_mask mask)
        {
            auto &flags = get_context().dirty_flags;
            flags = dirty_flags(static_cast<dirty_mask>(flags) & ~mask);
        }

        inline void mark_layout_dirty() { get_context().dirty_flags |= dirty_flags::layout; }
        inline void mark_styles_dirty()
        {
            get_context().dirty_flags |= dirty_flags::styles | dirty_flags::layout | dirty_flags::redraw;
        }
        inline void mark_fast_update_dirty() { get_context().dirty_flags |= dirty_flags::fast_update; }
        inline bool is_fast_layout_update() { return get_context().dirty_flags & dirty_flags::fast_update; }
        inline void unmark_layout_dirty() { clear_dirty_flags(layout_dirty_mask); }

        inline PFN_translate_string get_default_string_locale_cb() { return get_context().string_locale; }

        inline void mark_texture_bindings_mutation()
        {
            auto &ctx = get_context();
            ctx.dirty_flags |= dirty_flags::textures | dirty_flags::redraw;
        }

        window_context *create_window_context();

        inline window_context *get_window_context()
        {
            auto *ctx = get_context().window_ctx;
            ACUL_ASSERT(ctx && "auik window context is not initialized");
            return ctx;
        }

        inline dockspace_context *get_dockspace_context() { return get_context().dockspace_context; }

        inline IO &get_io() { return get_context().io; }

        inline const style_selector_transition &get_style_selector_transition() { return get_context().style_selector; }

        inline element_id get_prev_style_selector_id() { return get_style_selector_transition().prev_id; }

        inline element_id get_style_selector_id() { return get_style_selector_transition().current_id; }

        inline style_state get_prev_style_selector_state()
        {
            return static_cast<style_state>(get_style_selector_transition().prev_state);
        }

        inline style_state get_style_selector_state()
        {
            return static_cast<style_state>(get_style_selector_transition().current_state);
        }

        inline bool set_style_selector(const element_id &id, enum style_state state)
        {
            auto &transition = get_context().style_selector;
            const u8 encoded_state = static_cast<u8>(state);
            if (transition.current_id == id && transition.current_state == encoded_state) return false;
            transition.prev_id = transition.current_id;
            transition.prev_state = transition.current_state;
            transition.current_id = id;
            transition.current_state = encoded_state;
            return true;
        }

        inline void reset_style_selector(const element_id &id = {},
                                         enum style_state state = static_cast<style_state>(0))
        {
            auto &transition = get_context().style_selector;
            transition.prev_id = id;
            transition.current_id = id;
            transition.prev_state = static_cast<u8>(state);
            transition.current_state = static_cast<u8>(state);
        }

        struct widget_style_selector_transition
        {
            element_id prev_id{};
            element_id current_id{};
            style_state prev_state = static_cast<style_state>(0);
            style_state current_state = static_cast<style_state>(0);
        };

        inline widget_style_selector_transition get_widget_style_selector_transition(u32 widget_id)
        {
            const auto &transition = get_style_selector_transition();
            widget_style_selector_transition out{};
            if (transition.prev_id.widget_id == widget_id)
            {
                out.prev_id = transition.prev_id;
                out.prev_state = static_cast<style_state>(transition.prev_state);
            }
            if (transition.current_id.widget_id == widget_id)
            {
                out.current_id = transition.current_id;
                out.current_state = static_cast<style_state>(transition.current_state);
            }
            return out;
        }

        inline acul::shared_ptr<widget_state_data> find_widget_global_cache(u32 widget_id)
        {
            const auto &cache = get_context().global_cache;
            const auto it = cache.find(widget_id);
            return it == cache.end() ? nullptr : it->second;
        }

        inline void set_widget_global_cache(u32 widget_id, acul::shared_ptr<widget_state_data> state)
        {
            ACUL_ENSURE(state && "widget state is null");
            state->widget_id = widget_id;
            get_context().global_cache[widget_id] = acul::move(state);
        }
    } // namespace detail

    inline void mark_host_refresh_request()
    {
        auto &ctx = detail::get_context();
        if (ctx.host_refresh_request) *ctx.host_refresh_request = true;
        ctx.dirty_flags |= dirty_flags::host_update;
    }

    AUIK_EXPORT void update_styles();
    AUIK_EXPORT void invalidate_styles();

    inline theme *get_theme() { return detail::get_context().theme; }
    inline void set_theme(theme *theme)
    {
        auto &ctx = detail::get_context();
        if (ctx.theme == theme) return;
        const bool replacing_theme = ctx.theme != nullptr;
        ctx.theme = theme;
        if (replacing_theme) invalidate_styles();
    }

    inline draw_stream *get_primary_quads_stream()
    {
        auto *defaults = detail::get_context().streams.default_streams;
        ACUL_ASSERT(defaults && "default streams are not initialized");
        return defaults[AUIK_PRIMARY_QUAD_STREAM];
    }
    inline void set_primary_quad_stream(draw_stream *stream)
    {
        auto *defaults = detail::get_context().streams.default_streams;
        ACUL_ASSERT(defaults && "default streams are not initialized");
        defaults[AUIK_PRIMARY_QUAD_STREAM] = stream;
    }

    inline draw_stream *get_primary_textured_quads_stream()
    {
        auto *defaults = detail::get_context().streams.default_streams;
        ACUL_ASSERT(defaults && "default streams are not initialized");
        return defaults[AUIK_PRIMARY_TEXTURED_QUADS_STREAM];
    }

    inline void set_primary_textured_quads_stream(draw_stream *stream)
    {
        auto *defaults = detail::get_context().streams.default_streams;
        ACUL_ASSERT(defaults && "default streams are not initialized");
        defaults[AUIK_PRIMARY_TEXTURED_QUADS_STREAM] = stream;
    }

    inline draw_stream *get_overlay_quads_stream()
    {
        auto *defaults = detail::get_context().streams.default_streams;
        ACUL_ASSERT(defaults && "default streams are not initialized");
        return defaults[AUIK_PRIMARY_OVERLAY_QUADS_STREAM];
    }

    inline void set_overlay_quads_stream(draw_stream *stream)
    {
        auto *defaults = detail::get_context().streams.default_streams;
        ACUL_ASSERT(defaults && "default streams are not initialized");
        defaults[AUIK_PRIMARY_OVERLAY_QUADS_STREAM] = stream;
    }

    inline draw_stream *get_primary_vertex_stream()
    {
        auto *defaults = detail::get_context().streams.default_streams;
        ACUL_ASSERT(defaults && "default streams are not initialized");
        return defaults[AUIK_PRIMARY_VERTEX_STREAM];
    }

    inline void set_primary_vertex_stream(draw_stream *stream)
    {
        auto *defaults = detail::get_context().streams.default_streams;
        ACUL_ASSERT(defaults && "default streams are not initialized");
        defaults[AUIK_PRIMARY_VERTEX_STREAM] = stream;
    }

    inline draw_stream *get_primary_image_stream() { return get_primary_textured_quads_stream(); }
    inline void set_primary_image_stream(draw_stream *stream) { set_primary_textured_quads_stream(stream); }

    inline draw_stream *get_primary_textured_vertex_stream()
    {
        auto *defaults = detail::get_context().streams.default_streams;
        ACUL_ASSERT(defaults && "default streams are not initialized");
        return defaults[AUIK_PRIMARY_TEXTURED_VERTEX_STREAM];
    }

    inline void set_primary_textured_vertex_stream(draw_stream *stream)
    {
        auto *defaults = detail::get_context().streams.default_streams;
        ACUL_ASSERT(defaults && "default streams are not initialized");
        defaults[AUIK_PRIMARY_TEXTURED_VERTEX_STREAM] = stream;
    }

    inline u16 push_clip_rect(const amal::vec4 &rect)
    {
        auto *gpu = detail::get_context().gpu_ctx;
        ACUL_ASSERT(gpu && gpu->push_clip_rect && "GPU clip rect dispatch is not initialized");
        detail::sync_current_clip_rect_frame();
        const u16 id = gpu->push_clip_rect(gpu, detail::snap_clip_rect_to_pixel_grid(rect));
        detail::mark_clip_rects_mutation();
        return id;
    }

    inline void update_clip_rect(u16 clip_id, const amal::vec4 &rect)
    {
        auto *gpu = detail::get_context().gpu_ctx;
        ACUL_ASSERT(gpu && gpu->update_clip_rect && "GPU clip rect dispatch is not initialized");
        detail::sync_current_clip_rect_frame();
        gpu->update_clip_rect(gpu, clip_id, detail::snap_clip_rect_to_pixel_grid(rect));
        detail::mark_clip_rects_mutation();
    }

    inline void reset_gpu_clip_rects()
    {
        auto *gpu = detail::get_context().gpu_ctx;
        ACUL_ASSERT(gpu && gpu->reset_clip_rects && "GPU clip rect dispatch is not initialized");
        gpu->reset_clip_rects(gpu);
        detail::mark_clip_rects_mutation();
    }

    inline void clear_hit_rects()
    {
        auto *gpu = detail::get_context().gpu_ctx;
        ACUL_ASSERT(gpu && gpu->clear_hit_rects && "GPU hover rect dispatch is not initialized");
        gpu->clear_hit_rects(gpu);
        detail::mark_hit_rects_mutation();
    }

    inline amal::vec4 &clip_rect(u16 clip_id)
    {
        auto *gpu = detail::get_context().gpu_ctx;
        ACUL_ASSERT(gpu && gpu->get_clip_rect && "GPU clip rect dispatch is not initialized");
        detail::sync_current_clip_rect_frame();
        auto *rect = gpu->get_clip_rect(gpu, clip_id);
        ACUL_REQUIRE(rect && "invalid clip rect id");
        return *rect;
    }

    inline const amal::vec2 &get_mouse_pos() { return detail::get_io().mouse_pos; }
    inline void set_mouse_pos(const amal::vec2 &position) { detail::get_io().mouse_pos = position; }

    inline const amal::vec2 &get_display_size() { return detail::get_io().display_size; }

    inline viewport *get_main_viewport() { return detail::get_context().main_viewport; }

    inline amal::vec4 get_main_viewport_rect()
    {
        auto *viewport = get_main_viewport();
        ACUL_ASSERT(viewport && "main viewport is not set");
        return {viewport->rect.offset.x, viewport->rect.offset.y, viewport->rect.size.x, viewport->rect.size.y};
    }

    inline viewport *resolve_viewport(struct viewport *viewport)
    {
        auto *main_viewport = get_main_viewport();
        ACUL_ASSERT((viewport || main_viewport) && "viewport is not set");
        return viewport ? viewport : main_viewport;
    }

    inline amal::vec4 get_viewport_rect(struct viewport *viewport)
    {
        auto *resolved = resolve_viewport(viewport);
        return {resolved->rect.offset.x, resolved->rect.offset.y, resolved->rect.size.x, resolved->rect.size.y};
    }

    AUIK_EXPORT amal::vec4 get_widget_viewport_rect(const widget *widget);

    inline u32 get_texture_bind_slot(u64 handle)
    {
        auto &ctx = detail::get_context();
        auto it = ctx.texture_bind_slots.find(handle);
        return (it != ctx.texture_bind_slots.end()) ? it->second : AUIK_INVALID_DRAW_DATA_ID;
    }

    inline sound_context *get_sound_context() { return detail::get_context().sound_ctx; }
} // namespace auik
