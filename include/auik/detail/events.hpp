#pragma once

#include <acul/enum.hpp>
#include <acul/pair.hpp>
#include <acul/scalars.hpp>
#include <acul/span.hpp>
#include <acul/type_traits.hpp>
#include <amal/rect.hpp>
#include <auik/symbol_export.h>
#include <umbf/ext/image/image.hpp>
#include "../events.hpp"

#define AUIK_TAG_HITBOX 0xBF9B2277u

namespace auik::detail
{
    struct immediate_event_traits_tag
    {
    };
    struct deferred_event_traits_tag
    {
    };

    struct immediate_event_traits
    {
        using category = immediate_event_traits_tag;
    };

    struct deferred_event_traits
    {
        using category = deferred_event_traits_tag;
    };

    using hover_event_traits = deferred_event_traits;
    using drag_event_traits = immediate_event_traits;
    using scroll_event_traits = immediate_event_traits;
    using click_event_traits = deferred_event_traits;
    using focus_event_traits = deferred_event_traits;
    using key_event_traits = deferred_event_traits;
    using char_event_traits = deferred_event_traits;

    struct frame_change_flags_scope
    {
        enum enum_type : u8
        {
            none = 0x0,
            drag_delta = 0x1,
            scroll_delta = 0x2,
            key_input = 0x4,
            char_input = 0x8
        };
    };
    ACUL_ENUM_FLAGS(frame_change_flags);

    struct rect_data;
    struct rect_bits
    {
        enum enum_type : u16
        {
            none = 0x0,
            hitbox = 0x1
        };
    };

    using cursor = auik::cursor;

    using PFN_get_window_handle = void *(*)(struct window_context *);
    using PFN_set_window_cursor = void (*)(cursor, struct window_context *);
    using PFN_set_unbounded_mouse_drag = amal::vec2 (*)(bool, struct window_context *);
    struct transfer_data
    {
        u64 type;
        acul::span<const char> bytes;
    };
    using PFN_clipboard_offer = acul::vector<u64> (*)(window_context *);
    using PFN_read_clipboard = bool (*)(window_context *, u64, acul::string &);
    using PFN_write_clipboard = bool (*)(window_context *, acul::span<const transfer_data>);
    using PFN_destroy_window_backend = void (*)(struct window_context *);
    using PFN_update_window_time = void (*)(struct window_context *);
    using PFN_window_new_frame = void (*)(struct window_context *);
    using PFN_construct_window_backend = void (*)(struct window_context *);
    using PFN_get_window_icon_image = bool (*)(struct window_context *, umbf::image2d &);

    struct window_context
    {
        f64 time = 0.0;
        host_window_state host_state = host_window_state::normal;
        bool is_unbound_mode = false;
        PFN_get_window_handle get_window_handle = nullptr;
        PFN_set_window_cursor set_cursor = nullptr;
        PFN_set_unbounded_mouse_drag set_unbounded_mouse_drag = nullptr;
        PFN_clipboard_offer clipboard_offer = nullptr;
        PFN_read_clipboard read_clipboard = nullptr;
        PFN_write_clipboard write_clipboard = nullptr;
        u64 text_type = 0;
        acul::vector<u64> external_offer;
        transfer_data external_drop{};
        PFN_construct_window_backend construct_backend = nullptr;
        PFN_destroy_window_backend destroy_backend = nullptr;
        PFN_update_window_time update_time = nullptr;
        PFN_window_new_frame new_frame = nullptr;
        PFN_get_window_icon_image get_window_icon_image = nullptr;
    };

    AUIK_EXPORT void on_mouse_move(const amal::vec2 &delta);
    AUIK_EXPORT void on_scroll_event(const amal::vec2 &pos);
    AUIK_EXPORT void on_mouse_click_event(mouse_key key, key_press_state state);
    AUIK_EXPORT void on_key_event(key key, key_press_state state, key_mode mods);
    AUIK_EXPORT void on_char_event(u32 char_code);
    AUIK_EXPORT void flush_frame_change_flags();
    AUIK_EXPORT void reset_event_state();
    AUIK_EXPORT void cancel_unbounded_mouse_drag();
    AUIK_EXPORT void on_hover_id_updated(const element_id &prev_hover_id, const element_id &hover_id);
    AUIK_EXPORT void register_shortcut_record(const shortcut &shortcut, u32 id, u32 tag,
                                              acul::unique_function<void()> callback);
    AUIK_EXPORT void deregister_shortcut_record(const shortcut &shortcut, u32 id);
    AUIK_EXPORT bool has_widget_shortcuts(u32 widget_id);
    AUIK_EXPORT void deregister_widget_shortcuts(u32 widget_id);
    inline void *get_window_handle(window_context *window_ctx)
    {
        ACUL_ASSERT(window_ctx && "auik window context is not initialized");
        ACUL_ASSERT(window_ctx->get_window_handle);
        return window_ctx->get_window_handle(window_ctx);
    }

    inline void set_window_cursor(cursor id, window_context *window_ctx)
    {
        ACUL_ASSERT(window_ctx && "auik window context is not initialized");
        ACUL_ASSERT(window_ctx->set_cursor);
        window_ctx->set_cursor(id, window_ctx);
    }

    inline amal::vec2 set_unbounded_mouse_drag(bool enabled, window_context *window_ctx)
    {
        ACUL_ASSERT(window_ctx && "auik window context is not initialized");
        return window_ctx->set_unbounded_mouse_drag ? window_ctx->set_unbounded_mouse_drag(enabled, window_ctx)
                                                    : amal::vec2{};
    }

    inline acul::string get_clipboard_string(window_context *window_ctx)
    {
        ACUL_ASSERT(window_ctx && "auik window context is not initialized");
        acul::string bytes;
        if (window_ctx->read_clipboard) window_ctx->read_clipboard(window_ctx, window_ctx->text_type, bytes);
        return bytes;
    }

    inline bool set_clipboard_string(window_context *window_ctx, const acul::string &text)
    {
        ACUL_ASSERT(window_ctx && "auik window context is not initialized");
        transfer_data item{window_ctx->text_type, {text.data(), text.size()}};
        return window_ctx->write_clipboard && window_ctx->write_clipboard(window_ctx, {&item, 1});
    }

    inline void construct_window_backend(window_context *window_ctx) { window_ctx->construct_backend(window_ctx); }

    inline void destroy_window_context(window_context *window_ctx)
    {
        ACUL_ASSERT(window_ctx && "auik window context is not initialized");
        ACUL_ASSERT(window_ctx->destroy_backend);
        window_ctx->destroy_backend(window_ctx);
    }

    inline void update_window_time(window_context *window_ctx)
    {
        ACUL_ASSERT(window_ctx && "auik window context is not initialized");
        if (window_ctx->update_time) window_ctx->update_time(window_ctx);
    }

    inline void new_window_frame(window_context *window_ctx) { window_ctx->new_frame(window_ctx); }

    inline bool get_window_icon_image(window_context *window_ctx, umbf::image2d &image)
    {
        ACUL_ASSERT(window_ctx && "auik window context is not initialized");
        if (!window_ctx->get_window_icon_image) return false;
        return window_ctx->get_window_icon_image(window_ctx, image);
    }

    struct rect_data
    {
        element_id id{};
        f32 hit_depth = 0.0f;
        amal::rect bounds;
        f32 depth = 0.0f;
        u16 clip_id = 0xFFFFu;
        u16 flags = 0;
    };
    static_assert(sizeof(rect_data) == 40, "rect_data must match picker std430 layout");

    inline rect_data make_rect_data(u32 widget_id, u32 tag_id, amal::rect bounds = {}, u16 clip_id = 0xFFFFu,
                                    f32 depth = 0.0f, u16 flags = 0, u32 element_id = 0)
    {
        rect_data rect{};
        rect.id = make_element_id(widget_id, tag_id, element_id);
        rect.bounds = bounds;
        rect.depth = depth;
        rect.hit_depth = depth;
        rect.clip_id = clip_id;
        rect.flags = flags;
        return rect;
    }
} // namespace auik::detail
