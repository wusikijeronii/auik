#pragma once

#include <acul/utility.hpp>
#include <auik/detail/text.hpp>
#include <auik/detail/text_edit.hpp>
#include <auik/model.hpp>
#include "../string_view.hpp"
#include "../theme.hpp"
#include "widget.hpp"

#define AUIK_TAG_TEXT  0x60F46B05u
#define AUIK_TAG_ETEXT 0x25CF6588u

namespace auik
{
    class AUIK_CLASS_EXPORT text : public widget, public umbf::block
    {
    public:
        struct text_flags text_flags = text_flags::none;

        text(u32 id, acul::string text, amal::vec2 inline_size, struct widget_flags flags,
             text_layout_flags layout_flags = default_text_layout_flags())
            : widget(id, flags, event_flags::none, {{0.0f}, inline_size}, AUIK_TAG_TEXT),
              _text(acul::move(text)),
              _style({theme::STYLE_ID_INVALID, theme::STYLE_ID_INVALID})
        {
            _layout_config.flags = layout_flags;
        }
        text(u32 id, string_view text, amal::vec2 inline_size, struct widget_flags flags,
             text_layout_flags layout_flags = default_text_layout_flags())
            : auik::text(id, acul::string(text.str ? text.str : ""), inline_size, flags, layout_flags)
        {
            if (text.translated) set_translated_text_literal(text.str);
        }
        text(u32 id, const char *text, amal::vec2 inline_size, struct widget_flags flags,
             text_layout_flags layout_flags = default_text_layout_flags())
            : auik::text(id, string_view{text}, inline_size, flags, layout_flags)
        {
        }

        text(u32 id, struct model_binding *binding, amal::vec2 inline_size, struct widget_flags flags,
             text_layout_flags layout_flags = default_text_layout_flags())
            : text(id, acul::string{}, inline_size, flags, layout_flags)
        {
            set_model_binding(binding);
        }

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT bool update_locale() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void invalidate_draw_records();
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        u32 signature() const noexcept override { return AUIK_TAG_TEXT; }
        umbf::block *as_snapshot_block() noexcept override { return this; }
        AUIK_EXPORT class text *clone(u32 id) const;

        const acul::string &str() const { return _text; }
        struct model_binding *model_binding() const { return _model_value_binding; }
        string_view source_text() const
        {
            const char *literal = _translated_text ? translated_text_literal() : nullptr;
            return _translated_text ? string_view{literal, true} : string_view{_text};
        }
        void set_text(const text &source) { set_text(source.source_text()); }
        void set_text(const acul::string &text)
        {
            if (_text == text)
            {
                if (_translated_text) clear_translated_text_literal();
                return;
            }
            _text = text;
            clear_translated_text_literal();
        }
        AUIK_EXPORT void set_text(string_view text);
        AUIK_EXPORT void set_model_binding(auik::model_binding *binding);
        AUIK_EXPORT void set_translated_text_literal(const char *literal);
        AUIK_EXPORT void clear_translated_text_literal();
        AUIK_EXPORT const char *translated_text_literal() const;
        bool translated_text() const { return _translated_text; }
        AUIK_EXPORT bool update_translated_text();
        const detail::text_layout_result &layout_result() const { return _layout_result; }
        u32 style_tag() const { return _style.tag_id; }
        void set_style_tag(u32 tag_id)
        {
            if (_style.tag_id == tag_id) return;
            _style = {theme::STYLE_ID_INVALID, tag_id};
        }
        void set_style_mask(detail::style_property_flags mask) { _style_mask = mask; }
        detail::style_property_flags style_mask() const { return _style_mask; }

        bool multiline() const { return text_wrap_mode(_layout_config.flags) == text_wrap_mode::word; }
        void set_multiline(bool value)
        {
            if (multiline() == value) return;
            if (value) _layout_config.flags |= text_layout_flags::wrap_word;
            else _layout_config.flags &= ~text_layout_flags::wrap_word;
        }

        text_layout_flags layout_flags() const { return _layout_config.flags; }
        void set_layout_flags(text_layout_flags value) { _layout_config.flags = value; }

        enum text_overflow_mode overflow_mode() const { return text_overflow_mode(_layout_config.flags); }
        void set_overflow_mode(enum text_overflow_mode value)
        {
            if (overflow_mode() == value) return;
            if (value == text_overflow_mode::ellipsis) _layout_config.flags |= text_layout_flags::ellipsis;
            else _layout_config.flags &= ~text_layout_flags::ellipsis;
        }

        bool trim_trailing_spaces() const { return _layout_config.flags & text_layout_flags::trim_trailing_spaces; }
        void set_trim_trailing_spaces(bool value)
        {
            if (trim_trailing_spaces() == value) return;
            if (value) _layout_config.flags |= text_layout_flags::trim_trailing_spaces;
            else _layout_config.flags &= ~text_layout_flags::trim_trailing_spaces;
        }

        text_layout_width_mode width_mode() const { return text_width_mode(_layout_config.flags); }
        void set_width_mode(text_layout_width_mode value)
        {
            if (width_mode() == value) return;
            _layout_config.flags &= ~(text_layout_flags::width_viewport | text_layout_flags::width_bounds);
            if (value == text_layout_width_mode::viewport) _layout_config.flags |= text_layout_flags::width_viewport;
            else if (value == text_layout_width_mode::bounds) _layout_config.flags |= text_layout_flags::width_bounds;
        }

        u32 max_lines() const { return _layout_config.max_lines; }
        void set_max_lines(u32 value)
        {
            if (_layout_config.max_lines == value) return;
            _layout_config.max_lines = value;
        }

        f32 max_width() const { return _layout_config.max_width; }
        void set_max_width(f32 value)
        {
            if (_layout_config.max_width == value) return;
            _layout_config.max_width = value;
        }

        bool tight_content_height() const { return _tight_content_height; }
        void set_tight_content_height(bool value)
        {
            if (_tight_content_height == value) return;
            _tight_content_height = value;
        }

        size_t draw_record_count() const { return _draw_ids.size(); }
        size_t layout_instance_count() const { return _instances.size(); }

    protected:
        acul::string _text;
        acul::string _translation_literal;
        auik::model_binding *_model_value_binding = nullptr;
        style_selector _style;
        detail::text_layout_config _layout_config{};
        detail::text_render_config _render_config{};
        detail::text_layout_result _layout_result{};
        amal::rect _content_bounds{};
        acul::vector<textures_instance_data> _instances;
        acul::vector<draw_data_id> _draw_ids;
        u32 _hit_id = AUIK_INVALID_DRAW_DATA_ID;
        bool _instances_gpu_dirty = true;
        bool _tight_content_height = false;
        bool _translated_text = false;
        detail::style_property_flags _style_mask = acul::flag_traits<detail::style_property_flags>::all_flags;
        u16 _applied_clip_id = 0xFFFFu;
        const post_fx_chain *_applied_post_fx_chain = nullptr;

        AUIK_EXPORT void update_content_bounds();

    private:
        AUIK_NO_EXPORT bool apply_model_binding_value();
        AUIK_NO_EXPORT bool rebuild_text_buffers(const amal::vec2 &bounds_size, bool reuse_layout);
    };

    class etext : public text
    {
        bool editing_text() const override { return !read_only(); }

    public:
        AUIK_EXPORT etext(u32 id, acul::string text, amal::vec2 inline_size, struct widget_flags flags,
                          text_layout_flags layout_flags);
        AUIK_EXPORT etext(u32 id, string_view text, amal::vec2 inline_size, struct widget_flags flags,
                          text_layout_flags layout_flags);
        AUIK_EXPORT ~etext() override;

        AUIK_EXPORT void sync_widget_flags() override;
        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_hover(hover_state state) override;
        AUIK_EXPORT void on_focus(bool focused) override;
        AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
        AUIK_EXPORT void on_drag(const amal::vec2 &delta, key_press_state state) override;
        AUIK_EXPORT void on_key(key key, key_press_state state, key_mode mods) override;
        AUIK_EXPORT void on_char_input(u32 char_code, u32 count) override;
        u32 signature() const noexcept override { return AUIK_TAG_ETEXT; }

    private:
        struct etext_edit_data *_edit = nullptr;
        detail::text_edit_state _edit_state{};
        style_selector _caret_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_CARET};
        style_selector _selection_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_SELECTION};
        draw_data_id _caret{};
        acul::vector<draw_data_id> _selection_draw_ids;
        acul::vector<amal::rect> _selection_rects;
        int _drag_anchor = 0;
        bool _dragging_selection = false;

        detail::text_edit_string make_text_edit_string();
        int cursor_from_point(const amal::vec2 &point) const;
        int cursor_from_line_x(u32 line_index, f32 x) const;
        f32 cursor_x_on_line(u32 line_index, int cursor) const;
        u32 line_index_from_cursor(int cursor) const;
        amal::vec2 cursor_screen_pos(int cursor) const;
        amal::rect caret_rect(u32 line_index, f32 x, f32 width) const;
        amal::rect line_selection_rect(u32 line_index, f32 x0, f32 x1) const;
        void collapse_cursor_at_point(const amal::vec2 &point);
        void select_text_range(int start, int end);
        void select_word_at_point(const amal::vec2 &point);
        void select_all_text();
        void copy_selection_to_clipboard();
        void delete_selection();
        void rebuild_selection_rect_cache();
        void reset_caret_blink();
        void schedule_caret_blink();
        void apply_edit_render_update(bool layout_dirty);
        void update_transient_draw_commands();
        bool edit_draw_slots_need_record() const;
        void on_disabled_changed(bool disabled) override;
    };

    inline text *make_text(u32 id, string_view text = "", amal::vec2 inline_size = AUIK_SIZE_INHERIT,
                           text_layout_flags layout_flags = default_text_layout_flags())
    {
        constexpr widget_flags flags = widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot;
        auto *out = acul::alloc<auik::text>(id, text, inline_size, flags, layout_flags);
        return out;
    }

    inline model *make_text_value_model(model_db *db, model_id model_id = 0u, model_field_id field_id = 1u,
                                        acul::string value = {})
    {
        return make_value_model<acul::string>(db, model_id, field_id, acul::move(value));
    }

    AUIK_EXPORT void present_model_text_record(model_binding *binding, model_record &record, u32 record_index,
                                               widget **widgets, u32 widget_count, void *data);

    inline etext *make_etext(u32 id, string_view text = "", amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        constexpr widget_flags flags = widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot |
                                       widget_flags::hittable | widget_flags::read_only;
        auto *out = acul::alloc<etext>(id, text, inline_size, flags, default_text_layout_flags());
        if (text.translated) out->set_translated_text_literal(text.str);
        return out;
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream text;
        extern AUIK_EXPORT const umbf::registry::block_stream etext;
    } // namespace streams
} // namespace auik
