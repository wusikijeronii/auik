#pragma once

#include <auik/drag_drop.hpp>
#include "../detail/text_edit.hpp"
#include "detail/scrollbar.hpp"
#include "text.hpp"

#define AUIK_TAG_TEXTBOX           0x37C7A6D1u
#define AUIK_TAG_MULTILINE_TEXTBOX 0x60854BFFu
#define AUIK_TAG_MULTILINE_CARET   0x7D6F3E2Au

namespace auik
{
    struct textbox_edit_data;

    class AUIK_CLASS_EXPORT textbox : public widget, public umbf::block
    {
    public:
        struct text_flags text_flags = text_flags::none;

        AUIK_EXPORT textbox(u32 id, const acul::string &value, amal::vec2 inline_size, struct widget_flags flags,
                            u32 style_tag_id, struct text_flags text_flags = text_flags::none,
                            string_view placeholder = {}, enum text_wrap_mode text_wrap = text_wrap_mode::none);
        AUIK_EXPORT ~textbox() override;

        AUIK_EXPORT style_update_flags update_style() override;
        bool update_locale() override
        {
            bool changed = _text.update_locale();
            if (_placeholder) changed |= _placeholder->update_locale();
            return changed;
        }
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void reset_clip_rect_records() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_scroll(const amal::vec2 &delta) override;
        AUIK_EXPORT void on_focus(bool focused) override;
        AUIK_EXPORT void on_hover(hover_state state) override;
        AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
        AUIK_EXPORT void on_drag(const amal::vec2 &delta, key_press_state state) override;
        AUIK_EXPORT void on_key(key key, key_press_state state, key_mode mods) override;
        AUIK_EXPORT void on_char_input(u32 char_code, u32 count) override;
        AUIK_EXPORT void sync_widget_flags() override;
        u32 signature() const noexcept override { return AUIK_TAG_TEXTBOX; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

        const acul::string &value() const { return _value; }
        void set_value(const acul::string &value) { _value = value; }
        AUIK_EXPORT void sync_value();

        AUIK_EXPORT void commit_model_value();
        struct model_binding *model_binding() const { return _model_binding; }
        AUIK_EXPORT void set_model_binding(struct model_binding *binding);

        const inline acul::string &placeholder() const
        {
            static const acul::string empty;
            return _placeholder ? _placeholder->str() : empty;
        }
        bool translated_placeholder() const { return _placeholder && _placeholder->translated_text(); }
        const char *placeholder_literal() const
        {
            return _placeholder ? _placeholder->translated_text_literal() : nullptr;
        }
        AUIK_EXPORT void select_all();
        inline void set_style_tag(u32 tag_id)
        {
            if (_style.tag_id == tag_id) return;
            _style = {theme::STYLE_ID_INVALID, tag_id};
        }
        u32 style_tag() const { return _style.tag_id; }
        enum text_wrap_mode text_wrap() const
        {
            return _text.multiline() ? text_wrap_mode::word : text_wrap_mode::none;
        }

    protected:
        inline bool show_placeholder() const
        {
            return detail::get_context().focus_id != id() && value().empty() && _placeholder;
        }

        inline void apply_render_update(bool layout_dirty, draw_reason_flags reason = draw_reason_flags::external)
        {
            if (!visible() || clip_id() == 0xFFFFu) return;
            if (layout_dirty)
            {
                if (should_resize_to_content() && parent())
                {
                    parent()->update_layout(false);
                    rebuild_selection_rect_cache();
                    parent()->update_draw_commands(draw_reason_flags::layout);
                    detail::get_context().dirty_flags |= dirty_flags::redraw;
                    update_transient_draw_commands();
                    return;
                }
                if (has_internal_scrollbar())
                {
                    const f32 old_scroll_y = _scroll.content_offset.y;
                    update_layout_from_current_bounds(false);
                    if (update_content_scroll_y_for_cursor() && old_scroll_y != _scroll.content_offset.y)
                        update_layout_from_current_bounds(true);
                    rebuild_selection_rect_cache();
                    redraw_external(_bg.render_id != AUIK_INVALID_DRAW_DATA_ID, draw_reason_flags::layout);
                    update_transient_draw_commands();
                    return;
                }
                _text.set_position(_content_pos);
                _text.set_layout_size(_content_size);
                _text.set_clip_id(text_content_clip_id());
                _text.update_layout(false);
                update_content_scroll_x_for_cursor();
                update_content_scroll_y_for_cursor();
                _text.translate(-_scroll.content_offset);
                _text.set_clip_id(text_content_clip_id());
                refresh_placeholder_layout();
                rebuild_selection_rect_cache();
                reason |= draw_reason_flags::layout;
            }
            else
            {
                const amal::vec2 old_scroll = _scroll.content_offset;
                if (update_content_scroll_x_for_cursor() && old_scroll.x != _scroll.content_offset.x)
                    _text.translate({old_scroll.x - _scroll.content_offset.x, 0.0f});
                if (update_content_scroll_y_for_cursor() && old_scroll.y != _scroll.content_offset.y)
                    update_layout_from_current_bounds(true);
                rebuild_selection_rect_cache();
            }
            redraw_external(_bg.render_id != AUIK_INVALID_DRAW_DATA_ID, reason);
            update_transient_draw_commands();
        }

        inline void commit_text_edit(bool layout_dirty = true)
        {
            if (layout_dirty)
                for (auto &cursor : _edit_state.cursors) cursor.has_preferred_x = 0;
            reset_caret_blink();
            schedule_caret_blink();
        }

        AUIK_NO_EXPORT detail::text_edit_string make_text_edit_string();
        AUIK_NO_EXPORT void insert_transfer_text(const acul::string &text);
        AUIK_EXPORT virtual void drop_text(const acul::string &text);
        AUIK_NO_EXPORT int cursor_from_point(const amal::vec2 &point) const;
        AUIK_NO_EXPORT amal::vec2 cursor_screen_pos(int cursor) const;
        AUIK_NO_EXPORT int cursor_from_line_x(u32 line_index, f32 x) const;
        AUIK_NO_EXPORT f32 cursor_x_on_line(u32 line_index, int cursor) const;
        AUIK_NO_EXPORT f32 line_screen_y(u32 line_index) const;
        AUIK_NO_EXPORT amal::rect caret_rect(u32 line_index, f32 x, f32 width) const;
        AUIK_NO_EXPORT amal::rect line_selection_rect(u32 line_index, f32 x0, f32 x1) const;
        AUIK_EXPORT bool update_content_scroll_x_for_cursor();
        AUIK_EXPORT bool update_content_scroll_y_for_cursor();
        u16 text_content_clip_id() const { return _content_clip_id != 0xFFFFu ? _content_clip_id : clip_id(); }
        AUIK_NO_EXPORT void update_text_content_clip_rect();
        AUIK_EXPORT void rebuild_selection_rect_cache();
        AUIK_NO_EXPORT void draw_background(draw_ctx &ctx, draw_stream *quads_stream);
        AUIK_NO_EXPORT void draw_selection(draw_ctx &ctx, draw_stream *quads_stream, f32 selection_z);
        AUIK_EXPORT virtual void draw_text_content(draw_ctx &ctx);
        virtual amal::vec2 text_horizontal_insets() { return {}; }
        AUIK_NO_EXPORT f32 text_baseline() const;
        AUIK_NO_EXPORT void draw_password_content(draw_ctx &ctx);
        AUIK_NO_EXPORT void draw_scrollbar(draw_ctx &ctx);
        AUIK_NO_EXPORT void draw_caret(draw_ctx &ctx);
        AUIK_NO_EXPORT void draw_selection_drag_icon(draw_ctx &ctx, f32 selection_z);
        AUIK_NO_EXPORT u32 line_index_from_cursor(int cursor) const;
        AUIK_NO_EXPORT u32 line_index_from_cursor(int cursor, bool cursor_at_end_of_line) const;
        AUIK_NO_EXPORT void refresh_text_layout_for_editing();
        AUIK_EXPORT void refresh_placeholder_layout();
        AUIK_NO_EXPORT u32 required_selection_draw_slots() const;
        AUIK_NO_EXPORT bool edit_draw_slots_need_record() const;
        AUIK_NO_EXPORT void move_cursor_vertical(int dir, bool select);
        AUIK_NO_EXPORT bool selection_contains_point(const amal::vec2 &point) const;
        AUIK_NO_EXPORT bool begin_selection_drag_press();
        AUIK_NO_EXPORT void collapse_cursor_at_point(const amal::vec2 &point);
        AUIK_EXPORT void select_text_range(int start, int end);
        AUIK_NO_EXPORT void select_word_at_point(const amal::vec2 &point);
        AUIK_NO_EXPORT void select_line_at_point(const amal::vec2 &point);
        AUIK_NO_EXPORT bool copy_selection_to_clipboard();
        AUIK_EXPORT void cut_selection_to_clipboard();
        AUIK_NO_EXPORT void paste_clipboard_at_cursor();
        AUIK_EXPORT u64 preferred_drop_type(acul::span<const u64> types) const override;
        AUIK_EXPORT void on_drop(element_id drag_id, element_id drop_id) override;
        bool accepts_event(struct event_flags type, const event_base &event) const override
        {
            if (type == event_flags::drop)
                return static_cast<const drop_event &>(event).drag_id == AUIK_DROP_ID_EXTERNAL;
            return widget::accepts_event(type, event);
        }
        AUIK_NO_EXPORT void delete_selection();
        AUIK_NO_EXPORT bool move_selection_to_cursor(int drop_cursor, bool copy);
        AUIK_NO_EXPORT void end_selection_drag(bool commit);
        virtual bool accepts_newline() const { return false; }
        virtual bool should_resize_to_content() const { return false; }
        virtual bool has_internal_scrollbar() const { return false; }
        bool editing_text() const override { return !read_only() && should_draw_caret(); }
        virtual bool should_draw_caret() const { return true; }
        bool is_password() const { return text_flags & text_flags::password; }
        AUIK_NO_EXPORT void sync_text_presentation();
        AUIK_EXPORT void reset_caret_blink();
        AUIK_EXPORT void schedule_caret_blink();
        AUIK_NO_EXPORT void tick_caret_blink();
        AUIK_NO_EXPORT void apply_content_scroll_delta(const amal::vec2 &old_scroll);
        AUIK_NO_EXPORT void redraw_after_scroll();
        AUIK_NO_EXPORT void redraw_after_edit_layout();
        AUIK_EXPORT void update_transient_draw_commands();
        AUIK_EXPORT void update_layout_from_current_bounds(bool min_size_known);
        AUIK_EXPORT void on_disabled_changed(bool disabled) override;

        acul::string _value;
        struct model_binding *_model_binding = nullptr;
        etext _text;
        text *_placeholder = nullptr;
        textbox_edit_data *_edit = nullptr;
        detail::text_edit_state _edit_state{};
        draw_data_id _bg{};
        style_selector _style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_TEXTBOX};
        amal::vec2 _content_pos{0.0f, 0.0f};
        amal::vec2 _content_size{0.0f, 0.0f};
        u16 _content_clip_id = 0xFFFFu;
        detail::scrollbar *_scrollbar_y = nullptr;
        detail::scrollbar *_drag_scrollbar = nullptr;
        scroll_data _scroll{};

    private:
        AUIK_NO_EXPORT static int edit_string_len(void *user_data);
        AUIK_NO_EXPORT static int edit_get_char(void *user_data, int char_idx);
        AUIK_NO_EXPORT static bool edit_insert_chars(void *user_data, int pos, const int *text, int text_len);
        AUIK_NO_EXPORT static void edit_delete_chars(void *user_data, int pos, int count);
        AUIK_NO_EXPORT static bool edit_replace_chars(void *user_data, int pos, int delete_count, const int *text, int text_len);
        AUIK_NO_EXPORT static int edit_next_char_index(void *user_data, int idx);
        AUIK_NO_EXPORT static int edit_prev_char_index(void *user_data, int idx);
    };

    class multiline_textbox final : public textbox
    {
    public:
        AUIK_EXPORT multiline_textbox(u32 id, const acul::string &value, amal::vec2 inline_size,
                                      bool can_expand_to_content, struct widget_flags flags,
                                      struct text_flags text_flags = text_flags::none, string_view placeholder = {});

        bool can_expand_to_content() const { return _can_expand_to_content; }
        AUIK_EXPORT void set_can_expand_to_content(bool value);
        bool resize_to_content() const { return can_expand_to_content(); }
        void set_resize_to_content(bool value) { set_can_expand_to_content(value); }
        u32 signature() const noexcept override { return AUIK_TAG_MULTILINE_TEXTBOX; }

    protected:
        bool accepts_newline() const override { return true; }
        bool should_resize_to_content() const override { return _can_expand_to_content; }
        bool has_internal_scrollbar() const override { return !_can_expand_to_content; }

    private:
        bool _can_expand_to_content = false;
    };

    inline textbox *make_textbox(u32 id, const acul::string &value, const acul::string &placeholder = {},
                                 struct text_flags text_flags = text_flags::none,
                                 amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<textbox>(id, value, inline_size,
                                    widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot |
                                        widget_flags::hittable,
                                    AUIK_STYLE_TAG_TEXTBOX, text_flags, placeholder);
    }

    inline textbox *make_textbox(u32 id, const acul::string &value, f32 width,
                                 struct text_flags text_flags = text_flags::none, const acul::string &placeholder = {})
    {
        return make_textbox(id, value, placeholder, text_flags, {width, AUIK_SIZE_Y_INHERIT});
    }

    // style-width multiline input. height is the minimum/control height; when can_expand_to_content is true the widget
    // grows vertically to fit text, otherwise overflowing text is clipped and can be scrolled internally.
    inline multiline_textbox *make_multiline_textbox(u32 id, const acul::string &value, f32 height = 96.0f,
                                                     bool can_expand_to_content = false,
                                                     struct text_flags text_flags = text_flags::none,
                                                     const acul::string &placeholder = {})
    {
        return acul::alloc<multiline_textbox>(
            id, value, amal::vec2{AUIK_SIZE_X_INHERIT, height}, can_expand_to_content,
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot, text_flags, placeholder);
    }

    inline multiline_textbox *make_multiline_textbox(u32 id, const acul::string &value, amal::vec2 size,
                                                     bool can_expand_to_content = false,
                                                     struct text_flags text_flags = text_flags::none,
                                                     const acul::string &placeholder = {})
    {
        return acul::alloc<multiline_textbox>(
            id, value, size, can_expand_to_content,
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot, text_flags, placeholder);
    }

    inline multiline_textbox *make_multiline_textbox(u32 id, const acul::string &value, amal::vec2 size,
                                                     struct text_flags text_flags, const acul::string &placeholder = {})
    {
        return make_multiline_textbox(id, value, size, false, text_flags, placeholder);
    }

    inline multiline_textbox *make_multiline_textbox(u32 id, const acul::string &value, bool can_expand_to_content,
                                                     struct text_flags text_flags = text_flags::none,
                                                     const acul::string &placeholder = {})
    {
        return make_multiline_textbox(id, value, 96.0f, can_expand_to_content, text_flags, placeholder);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream textbox;
        extern AUIK_EXPORT const umbf::registry::block_stream multiline_textbox;
    } // namespace streams
} // namespace auik
