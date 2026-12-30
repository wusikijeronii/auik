#include <acul/assert.hpp>
#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/detail/depth.hpp>
#include <auik/drag_drop.hpp>
#include <auik/pipelines.hpp>
#include <auik/widgets/textbox.hpp>
#include "../core/session_stream_utils.hpp"
#include "detail/caret_state.hpp"

#define AUIK_TEXTBOX_CARET_BLINK_TASK_SCHEDULED_BIT   0x01u
#define AUIK_TEXTBOX_SELECTION_DRAG_PRESS_PENDING_BIT 0x02u
#define AUIK_TEXTBOX_SELECTION_DRAG_ACTIVE_BIT        0x04u
#define AUIK_TEXTBOX_SELECTION_DRAG_DOT_COUNT         5u

namespace auik
{
    constexpr detail::style_property_flags g_textbox_content_style_mask =
        detail::style_property_flags::text_color | detail::style_property_flags::text_size |
        detail::style_property_flags::font | detail::style_property_flags::extra;

    static widget_flags resolve_textbox_widget_flags(widget_flags flags)
    {
        flags |= widget_flags::hittable;
        return flags;
    }

    static event_flags resolve_textbox_event_flags()
    {
        return event_flags::hover | event_flags::click | event_flags::drag | event_flags::focus |
               event_flags::key_input | event_flags::char_input | event_flags::drop;
    }

    static acul::string make_password_presentation(const acul::string &value)
    {
        acul::string out;
        for (size_t idx = 0; idx < value.size();)
        {
            detail::decode_utf8_codepoint(value, idx);
            out += 'o';
        }
        return out;
    }

    static acul::string make_textbox_presentation(const acul::string &value, text_flags flags)
    {
        return (flags & text_flags::password) ? make_password_presentation(value) : value;
    }

    static int map_key(key key, key_mode mods, bool multiline, bool read_only, bool password)
    {
        int out = 0;
        if (read_only && (key == key::backspace || key == key::del)) return out;
        switch (key)
        {
            case key::left:
                out =
                    ((mods & key_mode::control) && !password) ? AUIK_TEXT_EDIT_KEY_WORD_LEFT : AUIK_TEXT_EDIT_KEY_LEFT;
                break;
            case key::right:
                out = ((mods & key_mode::control) && !password) ? AUIK_TEXT_EDIT_KEY_WORD_RIGHT
                                                                : AUIK_TEXT_EDIT_KEY_RIGHT;
                break;
            case key::up:
                out = multiline ? AUIK_TEXT_EDIT_KEY_UP : AUIK_TEXT_EDIT_KEY_TEXT_START;
                break;
            case key::down:
                out = multiline ? AUIK_TEXT_EDIT_KEY_DOWN : AUIK_TEXT_EDIT_KEY_TEXT_END;
                break;
            case key::home:
                out = (mods & key_mode::control) ? AUIK_TEXT_EDIT_KEY_TEXT_START : AUIK_TEXT_EDIT_KEY_LINE_START;
                break;
            case key::end:
                out = (mods & key_mode::control) ? AUIK_TEXT_EDIT_KEY_TEXT_END : AUIK_TEXT_EDIT_KEY_LINE_END;
                break;
            case key::backspace:
                out = AUIK_TEXT_EDIT_KEY_BACKSPACE;
                break;
            case key::del:
                out = AUIK_TEXT_EDIT_KEY_DELETE;
                break;
            default:
                break;
        }
        if (out && (mods & key_mode::shift)) out |= AUIK_TEXT_EDIT_KEY_SHIFT;
        return out;
    }

    static f32 resolve_textbox_align_y_offset(const class style &style, f32 content_h, f32 layout_h)
    {
        const auto *align = style.align_settings();
        if (!align) return 0.0f;

        const child_layout_flags flags{align->flags};
        if (flags & child_layout_flags::vcenter) return amal::max((content_h - layout_h) * 0.5f, 0.0f);
        if (flags & child_layout_flags::bottom) return amal::max(content_h - layout_h, 0.0f);
        return 0.0f;
    }

    static f32 snap_textbox_scroll_offset(f32 value) { return amal::round(value); }

    static bool apply_textbox_text_extras(text &text, const class style &style)
    {
        const auto *text_extra = style.text_settings();
        if (!text_extra) return false;

        bool changed = false;
        const bool multiline = text_extra->wrap == text_wrap_mode::word;
        if (text.multiline() != multiline)
        {
            text.set_multiline(multiline);
            changed = true;
        }
        if (text.overflow_mode() != text_extra->overflow)
        {
            text.set_overflow_mode(text_extra->overflow);
            changed = true;
        }
        return changed;
    }

    static void draw_text_drag_icon(draw_ctx &ctx, draw_data_id (&draw_ids)[AUIK_TEXTBOX_SELECTION_DRAG_DOT_COUNT],
                                    const amal::vec2 &drop_pos, f32 line_h, f32 z_order, u16 clip_id,
                                    const class style &style, bool visible)
    {
        auto *stream = get_primary_quads_stream();
        if (!stream) return;

        if (!visible)
        {
            draw_ctx invalidate_ctx = ctx;
            invalidate_ctx.reason |= draw_reason_flags::invalidate;
            emit_context_draw_batch(invalidate_ctx, stream, draw_ids, nullptr, AUIK_TEXTBOX_SELECTION_DRAG_DOT_COUNT);
            return;
        }

        const f32 dot_size = amal::max(amal::round(line_h * 0.14f), 1.5f);
        const f32 dot_step = line_h > dot_size ? (line_h - dot_size) / 4.0f : dot_size;
        const u32 fill = style.background_color();
        const u32 border = style.border_color();
        quads_instance_data dots[AUIK_TEXTBOX_SELECTION_DRAG_DOT_COUNT]{};
        for (u32 i = 0; i < AUIK_TEXTBOX_SELECTION_DRAG_DOT_COUNT; ++i)
        {
            auto &dot = dots[i];
            dot.rect = {{drop_pos.x - dot_size * 0.5f, drop_pos.y + static_cast<f32>(i) * dot_step},
                        {dot_size, dot_size}};
            dot.background_color = fill;
            dot.border_color = border;
            dot.border_radius = dot_size * 0.5f;
            dot.border_thickness = style.border_thickness();
            dot.z_order = z_order;
            u32 flags = 0u;
            if (dot.border_radius > 0.0f) flags |= AUIK_HAS_RADIUS_BIT;
            if (dot.border_thickness > 0.0f) flags |= AUIK_HAS_BORDER_BIT;
            dot.mask = static_cast<u32>(clip_id) | (flags << 20u);
        }

        emit_context_draw_batch(ctx, stream, draw_ids, dots, AUIK_TEXTBOX_SELECTION_DRAG_DOT_COUNT);
    }

    struct text_drag_icon_state
    {
        draw_data_id dots[AUIK_TEXTBOX_SELECTION_DRAG_DOT_COUNT]{};
        style_selector style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_TEXT_DRAG_ICON};
        amal::vec2 position{};
        bool visible = false;

        bool matches(bool show, amal::vec2 pos) const
        {
            return visible == show && (!show || (detail::has_render_record(dots[0]) && position == pos));
        }
    };

    struct textbox_edit_data
    {
        acul::vector<amal::rect> selection_rects;
        acul::vector<draw_data_id> selections;
        acul::vector<draw_data_id> password_dots;
        draw_data_id caret{};
        style_selector caret_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_CARET};
        style_selector selection_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_SELECTION};
        text_drag_icon_state drag_icon;
        detail::caret_state caret_state;
        u8 flags = 0;
    };

    textbox::textbox(u32 id, const acul::string &value, amal::vec2 inline_size, struct widget_flags flags,
                     u32 style_tag_id, struct text_flags text_flags, string_view placeholder,
                     enum text_wrap_mode text_wrap)
        : widget(id, resolve_textbox_widget_flags(flags), resolve_textbox_event_flags(), {{0.0f, 0.0f}, inline_size},
                 style_tag_id),
          _value(value),
          _text(AUIK_TAG_TEXT, make_textbox_presentation(value, text_flags), amal::vec2{0.0f, 0.0f},
                widget_flags::visible,
                make_text_layout_flags(text_overflow_mode::clip, text_wrap,
                                       text_wrap != text_wrap_mode::none ? text_layout_width_mode::bounds
                                                                         : text_layout_width_mode::viewport)),
          _placeholder((!placeholder.str || placeholder.str[0] == '\0')
                           ? nullptr
                           : acul::alloc<text>(AUIK_TAG_TEXT, placeholder, amal::vec2{0.0f, 0.0f},
                                               widget_flags::visible,
                                               make_text_layout_flags(text_overflow_mode::clip, text_wrap))),
          _edit(acul::alloc<textbox_edit_data>())
    {
        _scroll.widget = this;
        _text.set_parent(this);
        _text.set_style_mask(g_textbox_content_style_mask);
        if (_placeholder)
        {
            _placeholder->set_style_tag(AUIK_STYLE_TAG_PLACEHOLDER);
            _placeholder->set_parent(this);
        }
        this->text_flags = text_flags;
        detail::text_edit_initialize_state(&_edit_state, true);
        register_shortcut(this, shortcut{.mods = key_mode::control, .keys = make_shortcut_keys(key::c)},
                          [this]() { copy_selection_to_clipboard(); });
        register_shortcut(this, shortcut{.mods = key_mode::control, .keys = make_shortcut_keys(key::v)},
                          [this]() { paste_clipboard_at_cursor(); });
        register_shortcut(this, shortcut{.mods = key_mode::control, .keys = make_shortcut_keys(key::a)},
                          [this]() { select_all(); });
        register_shortcut(this, shortcut{.mods = key_mode::control, .keys = make_shortcut_keys(key::x)},
                          [this]() { cut_selection_to_clipboard(); });
    }

    textbox::~textbox()
    {
        erase_widget_from_transient_cache(this);
        cancel_delayed_tasks(id());
        acul::release(_scrollbar_y);
        acul::release(_placeholder);
        acul::release(_edit);
    }

    style_update_flags textbox::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;
        auto flags = resolve_style_selector(_style, id(), parent_id, style_state());
        const auto &style = get_theme()->get_style(_style.id);
        apply_style_layout(style);
        if (_edit)
        {
            flags |= resolve_style_selector(_edit->caret_style, id(), parent_id, style_state::normal);
            flags |= resolve_style_selector(_edit->selection_style, id(), parent_id, style_state::normal);
            flags |= resolve_style_selector(_edit->drag_icon.style, id(), parent_id, style_state::normal);
        }
        if (_scrollbar_y) flags |= _scrollbar_y->update_style_invalidated();
        _text.set_style_tag(style_tag());
        flags |= _text.update_style_invalidated();
        if (apply_textbox_text_extras(_text, style)) _text.invalidate_layout_measure();
        if (_placeholder)
        {
            flags |= _placeholder->update_style_invalidated();
            if (apply_textbox_text_extras(*_placeholder, style)) _placeholder->invalidate_layout_measure();
        }
        return flags;
    }

    void textbox::sync_widget_flags()
    {
        widget::sync_widget_flags(disabled() ? event_flags::none : requested_event_flags);
    }

    void textbox::on_disabled_changed(bool disabled)
    {
        if (!disabled || !_edit) return;
        cancel_delayed_tasks(id());
        _edit->flags &= ~(AUIK_TEXTBOX_CARET_BLINK_TASK_SCHEDULED_BIT | AUIK_TEXTBOX_SELECTION_DRAG_PRESS_PENDING_BIT |
                          AUIK_TEXTBOX_SELECTION_DRAG_ACTIVE_BIT);
        _drag_scrollbar = nullptr;
        erase_widget_from_transient_cache(this);
    }

    void textbox::update_layout_min_size_force()
    {
        _text.update_layout_min_size();
        if (_placeholder) _placeholder->update_layout_min_size();
        const auto &style = get_theme()->get_style(_style.id);
        const auto padding = style.padding();
        const auto margin = style.margin();
        f32 text_h = _text.required_size().y;
        if (_placeholder) text_h = amal::max(text_h, _placeholder->required_size().y);

        amal::vec2 min_size = {0.f, height_fixed() ? style_size().y : 0.f};
        if (width_fixed()) min_size.x = style_size().x;
        else
        {
            f32 text_w = 0.f;
            if (!width_fill())
            {
                text_w = _text.layout_result().size.x;
                if (_placeholder) text_w = amal::max(text_w, _placeholder->layout_result().size.x);
            }
            // Reserve one character for fill controls and empty fit controls.
            if (text_w <= 0.f)
            {
                if (auto *font = style.font())
                    text_w = detail::text_font_access::glyph_advance(*font, round_font_px(style.text_size()), '0');
                if (text_w <= 0.f) text_w = style.text_size() * 0.5f;
            }
            const auto insets = text_horizontal_insets();
            min_size.x = text_w + insets.x + insets.y + padding.x + padding.z;
        }
        f32 line_height = _text.layout_result().line_height;
        if (line_height <= 0.0f && style.font())
            line_height = detail::text_font_access::line_height(*style.font(), round_font_px(style.text_size()));
        const f32 content_min_height = amal::max({text_h, line_height, style.text_size()}) + padding.y + padding.w;
        min_size.y = amal::max(min_size.y, content_min_height);
        min_size.x = amal::max(min_size.x, style.min_width());
        min_size.y = amal::max(min_size.y, style.min_height());
        set_required_size({min_size.x + margin.x + margin.z, min_size.y + margin.y + margin.w});
    }

    void textbox::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();

        const auto &style = get_theme()->get_style(_style.id);
        const auto padding = style.padding();
        const auto margin = style.margin();
        const amal::vec2 layout_origin = position();

        amal::vec2 box_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                               amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (!width_fill() && !width_fixed()) box_size.x = required_size().x - margin.x - margin.z;
        else if (box_size.x <= 0.0f) box_size.x = required_size().x - margin.x - margin.z;
        if ((!height_fill() && !height_fixed()) || box_size.y <= 0.0f || (!height_fill() && should_resize_to_content()))
            box_size.y = required_size().y - margin.y - margin.w;
        box_size.x = amal::max(box_size.x, 1.0f);
        box_size.y = amal::max(box_size.y, required_size().y - margin.y - margin.w);

        const amal::vec2 box_pos = {layout_origin.x + margin.x, layout_origin.y + margin.y};
        set_position(box_pos);
        set_layout_size(box_size);
        widget::update_layout(true);
        ACUL_ENSURE(parent() && "textbox must have parent");
        set_clip_id(parent()->content_clip_id());

        _content_pos = {box_pos.x + padding.x, box_pos.y + padding.y};
        _content_size = {amal::max(box_size.x - padding.x - padding.z, 0.0f),
                         amal::max(box_size.y - padding.y - padding.w, 0.0f)};
        const auto insets = text_horizontal_insets();
        _content_pos.x += insets.x;
        _content_size.x = amal::max(_content_size.x - insets.x - insets.y, 0.0f);
        if (should_resize_to_content())
        {
            _text.set_position(_content_pos);
            _text.set_layout_size(_content_size);
            _text.set_clip_id(text_content_clip_id());
            _text.update_layout(false);
            f32 content_h = _text.required_size().y;
            if (_placeholder)
            {
                _placeholder->set_position(_content_pos);
                _placeholder->set_layout_size(_content_size);
                _placeholder->set_clip_id(text_content_clip_id());
                _placeholder->update_layout(false);
                content_h = amal::max(content_h, _placeholder->required_size().y);
            }

            const f32 fit_box_h = amal::max(content_h, style.text_size()) + padding.y + padding.w;
            if (fit_box_h > box_size.y)
            {
                box_size.y = fit_box_h;
                set_layout_size(box_size);
                widget::update_layout(true);
                _content_size.y = amal::max(box_size.y - padding.y - padding.w, 0.0f);
                set_required_size({box_size.x + margin.x + margin.z, box_size.y + margin.y + margin.w});
            }
        }
        update_text_content_clip_rect();
        if (has_internal_scrollbar())
        {
            detail::ensure_internal_y_scrollbar(_scrollbar_y, this, &_scroll);
            _scrollbar_y->update_style_invalidated();
            amal::vec2 scrollbar_range{};
            detail::assign_next_depth(_text.depth_range(), scrollbar_range);
            _scrollbar_y->update_depth(scrollbar_range);
            const amal::vec4 track_margin = _scrollbar_y->get_track_margin();
            const f32 bar_w = _scrollbar_y->get_min_track_thickness();
            const f32 scrollbar_x = box_pos.x + box_size.x - track_margin.z - bar_w;
            const f32 content_view_w = amal::max(scrollbar_x - track_margin.x - _content_pos.x, 0.0f);
            _text.set_position(_content_pos);
            _text.set_layout_size({content_view_w, _content_size.y});
            _text.set_clip_id(text_content_clip_id());
            _text.update_layout(true);
            _text.set_clip_id(text_content_clip_id());
            const f32 content_h = _text.layout_result().size.y;
            _scroll.set_metrics(content_h, _content_size.y, amal::axis::y);
            const bool need_scrollbar = content_h > _content_size.y && !should_resize_to_content();
            if (need_scrollbar)
            {
                _content_size.x = content_view_w;
                _scrollbar_y->set_visible();
                _scrollbar_y->sync_widget_flags();
                add_event_flags(event_flags::scroll);
                _scrollbar_y->set_clip_id(clip_id());
                _scrollbar_y->configure({scrollbar_x, box_pos.y + track_margin.y},
                                        {bar_w, amal::max(box_size.y - track_margin.y - track_margin.w, 0.0f)},
                                        content_h, _content_size.y);
                _scroll.content_offset.y = snap_textbox_scroll_offset(_scrollbar_y->scroll_offset());
                _scrollbar_y->set_scroll_offset(_scroll.content_offset.y);
            }
            else
            {
                _scrollbar_y->unset_visible();
                _scrollbar_y->sync_widget_flags();
                remove_event_flags(event_flags::scroll);
                _scrollbar_y->set_scroll_offset(0.0f);
                _scroll.content_offset.y = 0.0f;
            }
        }
        else if (_scrollbar_y)
        {
            _scrollbar_y->unset_visible();
            _scrollbar_y->sync_widget_flags();
            remove_event_flags(event_flags::scroll);
            _scrollbar_y->set_scroll_offset(0.0f);
            _scroll.content_offset.y = 0.0f;
            _scroll.set_metrics(0.0f, _content_size.y, amal::axis::y);
        }
        _text.set_position(_content_pos);
        _text.set_layout_size(_content_size);
        _text.set_clip_id(text_content_clip_id());
        _text.update_layout(true);
        update_content_scroll_x_for_cursor();
        _text.translate({-_scroll.content_offset.x, -_scroll.content_offset.y});
        _text.set_clip_id(text_content_clip_id());
        refresh_placeholder_layout();
        rebuild_selection_rect_cache();
    }

    void textbox::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        _content_pos += delta;
        update_text_content_clip_rect();
        _text.translate(delta);
        if (_placeholder) _placeholder->translate(delta);
        if (_scrollbar_y) _scrollbar_y->translate(delta);
        if (_edit)
            for (auto &rect : _edit->selection_rects) rect.offset += delta;
    }

    void textbox::reset_clip_rect_records()
    {
        widget::reset_clip_rect_records();
        _content_clip_id = 0xFFFFu;
        _text.reset_clip_rect_records();
        if (_scrollbar_y) _scrollbar_y->reset_clip_rect_records();
        if (_placeholder) _placeholder->reset_clip_rect_records();
    }

    void textbox::reset_draw_records()
    {
        widget::reset_draw_records();
        _bg = {};
        _text.reset_draw_records();
        if (_placeholder) _placeholder->reset_draw_records();
        if (_scrollbar_y) _scrollbar_y->reset_draw_records();
        if (_edit)
        {
            _edit->selections.clear();
            _edit->password_dots.clear();
            _edit->caret = {};
            for (auto &draw : _edit->drag_icon.dots) draw = {};
        }
    }

    void textbox::rebuild_clip_rects()
    {
        ACUL_ENSURE(parent() && "textbox must have parent");
        set_clip_id(parent()->content_clip_id());
        update_text_content_clip_rect();
        invalidate_hit_rect(_bg);
        _text.rebuild_clip_rects();
        _text.set_clip_id(text_content_clip_id());
        if (_scrollbar_y)
        {
            _scrollbar_y->set_clip_id(clip_id());
            _scrollbar_y->rebuild_clip_rects();
        }
        if (_placeholder)
        {
            _placeholder->rebuild_clip_rects();
            _placeholder->set_clip_id(text_content_clip_id());
        }
    }

    void textbox::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        amal::vec2 text_range{};
        detail::assign_next_depth(this->depth_range(), text_range);
        _text.update_depth(text_range);
        if (_placeholder) _placeholder->update_depth(text_range);
        if (_scrollbar_y)
        {
            amal::vec2 scrollbar_range{};
            detail::assign_next_depth(text_range, scrollbar_range);
            _scrollbar_y->update_depth(scrollbar_range);
        }
    }

    void textbox::back_hit_depth()
    {
        widget::back_hit_depth();
        _text.back_hit_depth();
        if (_placeholder) _placeholder->back_hit_depth();
        if (_scrollbar_y) _scrollbar_y->back_hit_depth();
    }

    void textbox::restore_hit_depth()
    {
        widget::restore_hit_depth();
        _text.restore_hit_depth();
        if (_placeholder) _placeholder->restore_hit_depth();
        if (_scrollbar_y) _scrollbar_y->restore_hit_depth();
    }

    void textbox::draw(draw_ctx &ctx)
    {
        const bool transient = ctx.reason & draw_reason_flags::transient;
        // Cached widgets record their overlay separately after the regular widget tree.
        const bool draw_transient_payload =
            transient || (!this->transient() && (ctx.reason & draw_reason_flags::record));
        const f32 selection_z = detail::next_depth(depth_range());
        if (!transient)
        {
            auto *quads_stream = get_primary_quads_stream();
            draw_background(ctx, quads_stream);
            draw_selection(ctx, quads_stream, selection_z);
            draw_text_content(ctx);
            if (_scrollbar_y && _scrollbar_y->visible()) draw_scrollbar(ctx);
        }

        if (!_edit) return;
        if (!draw_transient_payload) return;

        draw_caret(ctx);
        draw_selection_drag_icon(ctx, selection_z);
    }

    f32 textbox::text_baseline() const
    {
        const auto &style = get_theme()->get_style(_style.id);
        const auto &layout = _text.layout_result();
        f32 ascender = layout.ascender, descender = layout.descender;
        if (layout.line_height <= 0.f)
        {
            ascender = style.text_size();
            if (auto *font = style.font())
            {
                const auto px = round_font_px(style.text_size());
                ascender = detail::text_font_access::ascender(*font, px);
                descender = detail::text_font_access::descender(*font, px);
            }
        }
        const f32 metrics_height = amal::max(ascender - descender, 0.0f);
        return _text.position().y + ascender + resolve_textbox_align_y_offset(style, _content_size.y, metrics_height);
    }

    void textbox::draw_background(draw_ctx &ctx, draw_stream *quads_stream)
    {
        quads_instance_data bg{};
        bg.rect = bounds();
        bg.z_order = z_order();
        const bool bg_visible = fill_quads_instance_by_style(get_theme()->get_style(_style.id), clip_id(), bg);
        emit_quads_instance(ctx, quads_stream, _bg, bg, rect(), bg_visible, can_emit_hit(ctx));
    }

    void textbox::draw_selection(draw_ctx &ctx, draw_stream *quads_stream, f32 selection_z)
    {
        if (!_edit) return;

        const auto &selection_style = get_theme()->get_style(_edit->selection_style.id);
        const f32 selection_h =
            amal::max(_text.layout_result().line_height, get_theme()->get_style(_style.id).text_size());
        const u32 selection_slots =
            amal::max(required_selection_draw_slots(), static_cast<u32>(_edit->selections.size()));
        if (_edit->selections.size() < selection_slots) _edit->selections.resize(selection_slots);

        u32 selection_slot = 0;
        auto emit_selection = [&](const amal::rect &rect, bool visible) {
            if (selection_slot >= _edit->selections.size()) return;
            quads_instance_data selection{};
            selection.rect = visible ? rect : amal::rect{_content_pos, {0.0f, selection_h}};
            selection.z_order = selection_z;
            selection.background_color = visible ? selection_style.background_color() : 0;
            selection.mask = text_content_clip_id();

            emit_context_draw(ctx, quads_stream, _edit->selections[selection_slot], &selection,
                              detail::make_rect_data(id(), AUIK_STYLE_TAG_SELECTION, selection.rect), false);
            ++selection_slot;
        };

        for (const auto &rect : _edit->selection_rects) emit_selection(rect, rect.size.x > 0.0f && rect.size.y > 0.0f);
        while (selection_slot < _edit->selections.size()) emit_selection({_content_pos, {0.0f, selection_h}}, false);
    }

    void textbox::draw_text_content(draw_ctx &ctx)
    {
        draw_ctx text_ctx = ctx;
        text_ctx.hit_allowed = false;
        // A local redraw retains the other text widget's glyphs until explicitly retired.
        if (show_placeholder())
        {
            if (_text.draw_record_count()) _text.invalidate_draw_commands();
            if (_edit && !_edit->password_dots.empty())
            {
                draw_ctx invalidate_ctx = text_ctx;
                invalidate_ctx.reason |= draw_reason_flags::invalidate;
                draw_password_content(invalidate_ctx);
            }
            _placeholder->draw_local(text_ctx);
            return;
        }
        if (_placeholder && _placeholder->draw_record_count()) _placeholder->invalidate_draw_commands();
        if (is_password()) draw_password_content(text_ctx);
        else _text.draw_local(text_ctx);
    }

    void textbox::draw_password_content(draw_ctx &ctx)
    {
        auto *quads_stream = get_primary_quads_stream();
        if (!quads_stream || !_edit)
        {
            _text.draw(ctx);
            return;
        }
        if ((ctx.reason & draw_reason_flags::invalidate))
        {
            emit_context_draw_batch(ctx, quads_stream, _edit->password_dots.data(), nullptr,
                                    static_cast<u32>(_edit->password_dots.size()));
            _edit->password_dots.clear();
            return;
        }

        const auto &style = get_theme()->get_style(_style.id);
        const auto &layout = _text.layout_result();
        const f32 line_h = amal::max(layout.line_height, style.text_size());
        const f32 dot_size = amal::max(amal::round(style.text_size() * 0.42f), 2.0f);
        const u32 dot_slots =
            amal::max(static_cast<u32>(layout.glyphs.size()), static_cast<u32>(_edit->password_dots.size()));
        if (_edit->password_dots.size() < dot_slots) _edit->password_dots.resize(dot_slots);

        class style dot_style;
        dot_style.background_color(style.text_color()).border_radius(dot_size * 0.5f).border_thickness(0.0f);
        acul::vector<quads_instance_data> dots;
        dots.resize(dot_slots);

        u32 dot_slot = 0;
        auto push_dot = [&](const amal::rect &rect, bool visible) {
            if (dot_slot >= dots.size()) return;
            auto &dot = dots[dot_slot];
            dot.rect = visible ? rect : amal::rect{_content_pos, {0.0f, 0.0f}};
            dot.z_order = _text.z_order();
            if (!visible || !fill_quads_instance_by_style(dot_style, text_content_clip_id(), dot))
            {
                const amal::rect hidden_rect = dot.rect;
                dot = {};
                dot.rect = hidden_rect;
                dot.z_order = _text.z_order();
                dot.mask = text_content_clip_id();
            }
            ++dot_slot;
        };

        for (const auto &glyph : layout.glyphs)
        {
            const f32 center_x = _text.position().x + glyph.pen.x + glyph.advance.x * 0.5f;
            const f32 center_y = _text.position().y + glyph.pen.y - layout.ascender + line_h * 0.5f;
            push_dot({{amal::round(center_x - dot_size * 0.5f), amal::round(center_y - dot_size * 0.5f)},
                      {dot_size, dot_size}},
                     !amal::is_rect_empty(glyph.rect));
        }

        while (dot_slot < dots.size()) push_dot({_content_pos, {0.0f, 0.0f}}, false);

        emit_context_draw_batch(ctx, quads_stream, _edit->password_dots.data(), dots.data(),
                                static_cast<u32>(dots.size()));
    }

    void textbox::draw_scrollbar(draw_ctx &ctx)
    {
        draw_ctx scrollbar_ctx = ctx;
        _scrollbar_y->draw_local(scrollbar_ctx);
    }

    void textbox::draw_caret(draw_ctx &ctx)
    {
        auto *overlay_stream = get_overlay_quads_stream();
        if (!overlay_stream) return;

        const bool active = detail::get_context().focus_id == id();
        bool blink_on = active;
        if (active)
        {
            detail::update_window_time(detail::get_context().window_ctx);
            blink_on = _edit->caret_state.blink_on(detail::get_context().window_ctx->time);
        }

        const auto &caret_style = get_theme()->get_style(_edit->caret_style.id);
        const auto caret_padding = caret_style.padding();
        const bool has_selection = _edit_state.has_selection();
        const bool visible = blink_on && !_edit_state.cursors.empty() && !has_selection && should_draw_caret();
        quads_instance_data caret{};
        const f32 caret_w = amal::max(amal::round(caret_padding.x), 1.0f);
        if (visible)
        {
            const auto &edit_cursor = _edit_state.primary_cursor();
            const int cursor = edit_cursor.cursor;
            const u32 line_index = line_index_from_cursor(cursor, edit_cursor.cursor_at_end_of_line);
            const f32 x = cursor_x_on_line(line_index, cursor);
            caret.rect = caret_rect(line_index, x, caret_w);
        }
        else caret.rect = {_content_pos, {caret_w, 0.0f}};
        if (ctx.reason == draw_reason_flags::transient)
        {
            if (_edit->caret_state.matches(_edit->caret, caret.rect)) return;
            detail::get_context().dirty_flags |= dirty_flags::redraw;
        }
        _edit->caret_state.last_rect = caret.rect;
        caret.z_order = detail::next_depth(depth_range());
        caret.background_color = visible ? caret_style.background_color() : 0;
        caret.mask = text_content_clip_id();
        emit_context_draw(ctx, overlay_stream, _edit->caret, &caret,
                          detail::make_rect_data(id(), _edit->caret_style.tag_id, caret.rect), false);
    }

    void textbox::draw_selection_drag_icon(draw_ctx &ctx, f32 selection_z)
    {
        if (!_edit) return;

        const bool transient = ctx.reason & draw_reason_flags::transient;
        const auto &style = get_theme()->get_style(_style.id);
        const auto &ui = detail::get_context();
        const bool external =
            transient && ui.hover_id.widget_id == id() && !external_offer().empty() &&
            !detail::is_scrollbar_tag(ui.hover_id.tag_id) &&
            (accepts_newline() || (ui.focus_id == id() && editing_text() && !_edit_state.has_selection())) &&
            preferred_drop_type(external_offer());
        bool show_drag_icon = external || (transient && (_edit->flags & AUIK_TEXTBOX_SELECTION_DRAG_ACTIVE_BIT));
        const auto &drag_icon_style = get_theme()->get_style(_edit->drag_icon.style.id);
        amal::vec2 icon_pos = _content_pos;
        f32 icon_line_h = style.text_size();
        if (show_drag_icon)
        {
            const int drop_cursor = cursor_from_point(get_mouse_pos());
            if (!external)
            {
                const auto &cursor = _edit_state.primary_cursor();
                show_drag_icon = drop_cursor != cursor.select_start && drop_cursor != cursor.select_end;
            }
            icon_pos = cursor_screen_pos(drop_cursor);
        }
        if (ctx.reason == draw_reason_flags::transient)
        {
            if (_edit->drag_icon.matches(show_drag_icon, icon_pos)) return;
            detail::get_context().dirty_flags |= dirty_flags::redraw;
        }
        _edit->drag_icon.visible = show_drag_icon;
        _edit->drag_icon.position = icon_pos;
        draw_text_drag_icon(ctx, _edit->drag_icon.dots, icon_pos, icon_line_h, (selection_z + _text.z_order()) * 0.5f,
                            text_content_clip_id(), drag_icon_style, show_drag_icon);
    }

    void textbox::on_focus(bool focused)
    {
        if (!focused) commit_model_value();
        if (!focused && _edit)
        {
            _edit->flags &= ~AUIK_TEXTBOX_CARET_BLINK_TASK_SCHEDULED_BIT;
            for (auto &cursor : _edit_state.cursors)
            {
                cursor.select_start = cursor.cursor;
                cursor.select_end = cursor.cursor;
            }
        }

        add_render_command<detail::focus_event_traits>(this, [this, focused]() {
            if (focused) push_widget_to_transient_cache(this);
            else
            {
                erase_widget_from_transient_cache(this);
                cancel_delayed_tasks(id());
                if (_edit) _edit->flags &= ~AUIK_TEXTBOX_CARET_BLINK_TASK_SCHEDULED_BIT;
            }
            reset_caret_blink();
            if (focused) schedule_caret_blink();

            auto &ctx = detail::get_context();
            if (ctx.dirty_flags & detail::layout_update_dirty_mask) return;
            const f32 old_scroll_x = _scroll.content_offset.x;
            if (update_content_scroll_x_for_cursor() && old_scroll_x != _scroll.content_offset.x)
                _text.translate({old_scroll_x - _scroll.content_offset.x, 0.0f});
            rebuild_selection_rect_cache();
            redraw_all_commands();
        });
    }

    void textbox::on_hover(hover_state state)
    {
        auto &ctx = detail::get_context();
        if (accepts_newline() && ctx.focus_id != id())
        {
            if (state == hover_state::leave)
            {
                if (erase_widget_from_transient_cache(this))
                    redraw_external(_bg.render_id != AUIK_INVALID_DRAW_DATA_ID, draw_reason_flags::external);
            }
            else if (preferred_drop_type(external_offer())) push_widget_to_transient_cache(this);
        }
        const bool scrollbar_hover = state != hover_state::leave && detail::is_scrollbar_tag(ctx.hover_id.tag_id);
        detail::set_window_cursor(state == hover_state::leave || scrollbar_hover ? detail::cursor::arrow
                                                                                 : detail::cursor::ibeam,
                                  ctx.window_ctx);
    }

    void textbox::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        if (key != mouse_key::left) return;
        auto &ctx = detail::get_context();
        if (_scrollbar_y && _scrollbar_y->visible() && detail::is_scrollbar_tag(ctx.hover_id.tag_id))
        {
            if (state != key_press_state::press) return;
            _drag_scrollbar = nullptr;
            const amal::vec2 old_scroll = _scroll.content_offset;
            bool is_offset_changed = false;
            if (ctx.hover_id.tag_id == AUIK_TAG_SCROLLBAR_THUMB_Y) _drag_scrollbar = _scrollbar_y;
            else if (ctx.hover_id.tag_id == AUIK_TAG_SCROLLBAR_TRACK_Y)
            {
                is_offset_changed = _scrollbar_y->scroll_to_track_click(ctx.io.mouse_pos);
                _drag_scrollbar = _scrollbar_y;
            }
            _scrollbar_y->set_scroll_offset(snap_textbox_scroll_offset(_scrollbar_y->scroll_offset()));
            if (is_offset_changed)
            {
                apply_content_scroll_delta(old_scroll);
                add_render_command<detail::click_event_traits>(this, [this]() { redraw_after_scroll(); });
            }
            return;
        }
        if (state == key_press_state::release)
        {
            if (!_edit || !(_edit->flags & AUIK_TEXTBOX_SELECTION_DRAG_PRESS_PENDING_BIT)) return;
            _edit->flags &= ~AUIK_TEXTBOX_SELECTION_DRAG_PRESS_PENDING_BIT;
            collapse_cursor_at_point(get_mouse_pos());
            add_render_command<detail::click_event_traits>(this, [this]() { apply_render_update(false); });
            return;
        }
        if (state != key_press_state::press) return;
        if (_edit && (_edit->flags & AUIK_TEXTBOX_SELECTION_DRAG_PRESS_PENDING_BIT)) return;
        if (_edit) _edit->flags &= ~AUIK_TEXTBOX_SELECTION_DRAG_ACTIVE_BIT;
        set_style_state(style_state::focus);
        if (click_count >= 3) select_line_at_point(get_mouse_pos());
        else if (click_count == 2) select_word_at_point(get_mouse_pos());
        else collapse_cursor_at_point(get_mouse_pos());
        add_render_command<detail::click_event_traits>(this, [this]() {
            update_style();
            apply_render_update(false);
        });
    }

    void textbox::on_drag(const amal::vec2 &delta, key_press_state state)
    {
        if (_drag_scrollbar && state == key_press_state::release)
        {
            _drag_scrollbar = nullptr;
            return;
        }
        if (_drag_scrollbar)
        {
            const amal::vec2 old_scroll = _scroll.content_offset;
            const bool is_offset_changed = _scrollbar_y->scroll_thumb_by_drag_delta(delta);
            _scrollbar_y->set_scroll_offset(snap_textbox_scroll_offset(_scrollbar_y->scroll_offset()));
            if (is_offset_changed)
            {
                apply_content_scroll_delta(old_scroll);
                add_render_command<detail::drag_event_traits>(this, [this]() { redraw_after_scroll(); });
            }
            return;
        }
        if (state == key_press_state::press)
        {
            begin_selection_drag_press();
            return;
        }
        if ((_edit->flags & AUIK_TEXTBOX_SELECTION_DRAG_PRESS_PENDING_BIT) && state == key_press_state::release)
        {
            _edit->flags &= ~AUIK_TEXTBOX_SELECTION_DRAG_PRESS_PENDING_BIT;
            collapse_cursor_at_point(get_mouse_pos());
            add_render_command<detail::drag_event_traits>(this, [this]() { apply_render_update(false); });
            return;
        }
        if ((_edit->flags & AUIK_TEXTBOX_SELECTION_DRAG_PRESS_PENDING_BIT) && delta != amal::vec2{0.0f})
        {
            _edit->flags &= ~AUIK_TEXTBOX_SELECTION_DRAG_PRESS_PENDING_BIT;
            _edit->flags |= AUIK_TEXTBOX_SELECTION_DRAG_ACTIVE_BIT;
        }
        if (_edit->flags & AUIK_TEXTBOX_SELECTION_DRAG_ACTIVE_BIT)
        {
            if (state == key_press_state::release) end_selection_drag(true);
            add_render_command<detail::drag_event_traits>(this, [this]() { apply_render_update(false); });
            return;
        }
        if (state == key_press_state::release) return;
        auto &cursor = _edit_state.primary_cursor();
        if (!cursor.has_selection()) cursor.select_start = cursor.cursor;
        cursor.cursor = cursor_from_point(get_mouse_pos());
        cursor.select_end = cursor.cursor;
        reset_caret_blink();
        schedule_caret_blink();
        add_render_command<detail::drag_event_traits>(this, [this]() { apply_render_update(false); });
    }

    bool textbox::selection_contains_point(const amal::vec2 &point) const
    {
        if (!_edit) return false;
        for (const auto &rect : _edit->selection_rects)
            if (point.x >= rect.offset.x && point.x <= rect.offset.x + rect.size.x && point.y >= rect.offset.y &&
                point.y <= rect.offset.y + rect.size.y)
                return true;
        return false;
    }

    bool textbox::begin_selection_drag_press()
    {
        if (!_edit) return false;
        if (detail::get_context().io.click_count > 1)
        {
            _edit->flags &= ~(AUIK_TEXTBOX_SELECTION_DRAG_PRESS_PENDING_BIT | AUIK_TEXTBOX_SELECTION_DRAG_ACTIVE_BIT);
            return false;
        }
        const bool press_pending = selection_contains_point(get_mouse_pos());
        if (press_pending) _edit->flags |= AUIK_TEXTBOX_SELECTION_DRAG_PRESS_PENDING_BIT;
        else _edit->flags &= ~AUIK_TEXTBOX_SELECTION_DRAG_PRESS_PENDING_BIT;
        _edit->flags &= ~AUIK_TEXTBOX_SELECTION_DRAG_ACTIVE_BIT;
        return press_pending;
    }

    void textbox::collapse_cursor_at_point(const amal::vec2 &point)
    {
        auto &cursor = _edit_state.primary_cursor();
        cursor.cursor = cursor_from_point(point);
        cursor.select_start = cursor.cursor;
        cursor.select_end = cursor.cursor;
        cursor.has_preferred_x = 0;
        cursor.cursor_at_end_of_line = 0;
        _edit_state.cursors.resize(1);
        reset_caret_blink();
        schedule_caret_blink();
    }

    void textbox::select_text_range(int start, int end)
    {
        const int len = static_cast<int>(value().size());
        start = amal::clamp(start, 0, len);
        end = amal::clamp(end, 0, len);

        auto &cursor = _edit_state.primary_cursor();
        cursor.cursor = end;
        cursor.select_start = start;
        cursor.select_end = end;
        cursor.has_preferred_x = 0;
        cursor.cursor_at_end_of_line = 0;
        _edit_state.cursors.resize(1);
        reset_caret_blink();
        schedule_caret_blink();
    }

    void textbox::select_word_at_point(const amal::vec2 &point)
    {
        const auto &text = value();
        if (text.empty())
        {
            collapse_cursor_at_point(point);
            return;
        }
        const int pos = cursor_from_point(point);
        int start = amal::clamp(pos, 0, static_cast<int>(text.size()));
        if (start == static_cast<int>(text.size()) && start > 0) start = detail::prev_utf8_index(text, start);

        const auto is_word_space = [&](int index) {
            return index >= 0 && index < static_cast<int>(text.size()) &&
                   acul::is_space(static_cast<unsigned char>(text[index]));
        };
        const bool space_word = is_word_space(start);
        int end = space_word ? detail::next_utf8_index(text, start) : start;
        while (start > 0 && is_word_space(detail::prev_utf8_index(text, start)) == space_word)
            start = detail::prev_utf8_index(text, start);
        while (end < static_cast<int>(text.size()) && is_word_space(end) == space_word)
            end = detail::next_utf8_index(text, end);

        select_text_range(start, end);
    }

    void textbox::select_line_at_point(const amal::vec2 &point)
    {
        const auto &text = value();
        if (text.empty())
        {
            collapse_cursor_at_point(point);
            return;
        }
        if (!accepts_newline())
        {
            select_text_range(0, static_cast<int>(text.size()));
            return;
        }

        const int cursor = cursor_from_point(point);
        const auto &layout = _text.layout_result();
        if (layout.lines.empty())
        {
            select_text_range(0, static_cast<int>(text.size()));
            return;
        }
        const auto &line = layout.lines[line_index_from_cursor(cursor)];
        select_text_range(static_cast<int>(line.text_start), static_cast<int>(line.text_end));
    }

    void textbox::select_all()
    {
        const auto &text = value();
        if (text.empty()) return;

        select_text_range(0, static_cast<int>(text.size()));
        add_render_command<detail::key_event_traits>(this, [this]() { apply_render_update(false); });
    }

    bool textbox::copy_selection_to_clipboard()
    {
        if (is_password()) return false;
        if (_edit_state.cursors.empty()) return false;
        const auto &cursor = _edit_state.primary_cursor();
        if (!cursor.has_selection()) return false;

        int start = cursor.select_start < cursor.select_end ? cursor.select_start : cursor.select_end;
        int end = cursor.select_start < cursor.select_end ? cursor.select_end : cursor.select_start;
        const auto &text = value();
        start = amal::clamp(start, 0, static_cast<int>(text.size()));
        end = amal::clamp(end, 0, static_cast<int>(text.size()));
        if (end <= start) return false;

        return detail::set_clipboard_string(detail::get_context().window_ctx,
                                            text.substr(static_cast<size_t>(start), static_cast<size_t>(end - start)));
    }

    void textbox::cut_selection_to_clipboard()
    {
        if (is_password()) return;
        if (read_only()) return;
        if (copy_selection_to_clipboard()) delete_selection();
    }

    void textbox::delete_selection()
    {
        if (read_only()) return;
        if (_edit_state.cursors.empty()) return;
        auto &cursor = _edit_state.primary_cursor();
        if (!cursor.has_selection()) return;

        int start = cursor.select_start < cursor.select_end ? cursor.select_start : cursor.select_end;
        int end = cursor.select_start < cursor.select_end ? cursor.select_end : cursor.select_start;
        acul::string text = value();
        start = amal::clamp(start, 0, static_cast<int>(text.size()));
        end = amal::clamp(end, 0, static_cast<int>(text.size()));
        if (end <= start) return;

        text.erase(static_cast<size_t>(start), static_cast<size_t>(end - start));
        _value = text;
        sync_text_presentation();
        cursor.cursor = start;
        cursor.select_start = start;
        cursor.select_end = start;
        cursor.has_preferred_x = 0;
        cursor.cursor_at_end_of_line = 0;
        _edit_state.cursors.resize(1);
        reset_caret_blink();
        schedule_caret_blink();
        if (!mark_changed())
            add_render_command<detail::key_event_traits>(this, [this]() { apply_render_update(true); });
    }

    void textbox::paste_clipboard_at_cursor()
    {
        if (read_only()) return;
        insert_transfer_text(detail::get_clipboard_string(detail::get_context().window_ctx));
    }

    u64 textbox::preferred_drop_type(acul::span<const u64> types) const
    {
        if (disabled() || read_only()) return 0;
        const auto text = detail::get_context().window_ctx->text_type;
        for (auto type : types)
            if (type == text) return type;
        return 0;
    }

    void textbox::on_drop(element_id drag_id, element_id)
    {
        if (drag_id != AUIK_DROP_ID_EXTERNAL || disabled() || read_only()) return;
        auto *window = detail::get_context().window_ctx;
        auto data = external_drop();
        if (data.type != window->text_type || data.bytes.empty()) return;
        drop_text(acul::string(data.bytes.data(), data.bytes.size()));
    }

    void textbox::drop_text(const acul::string &text)
    {
        const bool replace_value = !accepts_newline() && detail::get_context().focus_id != id();
        focus_widget(this);
        if (replace_value) select_text_range(0, static_cast<int>(value().size()));
        else if (accepts_newline() || !_edit_state.has_selection()) collapse_cursor_at_point(get_mouse_pos());
        insert_transfer_text(text);
    }

    void textbox::insert_transfer_text(const acul::string &text)
    {
        acul::string clip = detail::filter_text_input(text, text_flags, accepts_newline());
        if (clip.empty()) return;

        auto edit_string = make_text_edit_string();
        acul::vector<int> chars;
        chars.reserve(clip.size());
        for (size_t i = 0; i < clip.size(); ++i) chars.push_back(static_cast<unsigned char>(clip[i]));
        detail::text_edit_text(&edit_string, &_edit_state, chars.data(), static_cast<int>(chars.size()));
        for (auto &cursor : _edit_state.cursors) cursor.cursor_at_end_of_line = 0;
        commit_text_edit();
        add_render_command<detail::key_event_traits>(this, [this]() { apply_render_update(true); });
    }

    bool textbox::move_selection_to_cursor(int drop_cursor, bool copy)
    {
        if (read_only()) return false;
        if (_edit_state.cursors.empty()) return false;
        auto &cursor = _edit_state.primary_cursor();
        if (!cursor.has_selection()) return false;

        int start = cursor.select_start < cursor.select_end ? cursor.select_start : cursor.select_end;
        int end = cursor.select_start < cursor.select_end ? cursor.select_end : cursor.select_start;
        if (drop_cursor >= start && drop_cursor <= end) return false;

        acul::string text = value();
        start = amal::clamp(start, 0, static_cast<int>(text.size()));
        end = amal::clamp(end, 0, static_cast<int>(text.size()));
        drop_cursor = amal::clamp(drop_cursor, 0, static_cast<int>(text.size()));
        if (end <= start) return false;

        acul::string selection = text.substr(static_cast<size_t>(start), static_cast<size_t>(end - start));
        if (!copy)
        {
            text.erase(static_cast<size_t>(start), static_cast<size_t>(end - start));
            if (drop_cursor > end) drop_cursor -= end - start;
        }
        drop_cursor = amal::clamp(drop_cursor, 0, static_cast<int>(text.size()));
        acul::string moved = text.substr(0, static_cast<size_t>(drop_cursor));
        moved += selection;
        moved += text.substr(static_cast<size_t>(drop_cursor));
        _value = moved;
        sync_text_presentation();

        cursor.cursor = drop_cursor + static_cast<int>(selection.size());
        cursor.select_start = drop_cursor;
        cursor.select_end = cursor.cursor;
        cursor.has_preferred_x = 0;
        cursor.cursor_at_end_of_line = 0;
        _edit_state.cursors.resize(1);
        reset_caret_blink();
        schedule_caret_blink();
        return true;
    }

    void textbox::end_selection_drag(bool commit)
    {
        if (!_edit) return;
        const bool was_active = _edit->flags & AUIK_TEXTBOX_SELECTION_DRAG_ACTIVE_BIT;
        bool layout_dirty = false;
        if (commit && was_active)
            layout_dirty = move_selection_to_cursor(cursor_from_point(get_mouse_pos()),
                                                    detail::get_context().io.active_mods & key_mode::control);
        _edit->flags &= ~(AUIK_TEXTBOX_SELECTION_DRAG_PRESS_PENDING_BIT | AUIK_TEXTBOX_SELECTION_DRAG_ACTIVE_BIT);
        if (layout_dirty && !mark_changed())
            add_render_command<detail::drag_event_traits>(this, [this]() { apply_render_update(true); });
    }

    void textbox::on_key(key key, key_press_state state, key_mode mods)
    {
        if (state == key_press_state::release) return;
        if (key == key::enter || key == key::kp_enter)
        {
            if (read_only()) return;
            if (accepts_newline())
            {
                int newline = '\n';
                auto edit_string = make_text_edit_string();
                detail::text_edit_text(&edit_string, &_edit_state, &newline, 1);
                for (auto &cursor : _edit_state.cursors) cursor.cursor_at_end_of_line = 0;
                commit_text_edit();
                add_render_command<detail::key_event_traits>(this, [this]() { apply_render_update(true); });
            }
            else focus_widget(focus_parent() ? focus_parent() : parent());
            return;
        }

        if ((key == key::up || key == key::down) && accepts_newline())
        {
            move_cursor_vertical(key == key::up ? -1 : 1, mods & key_mode::shift);
            commit_text_edit(false);
            add_render_command<detail::key_event_traits>(this, [this]() { apply_render_update(false); });
            return;
        }

        const auto edit_key = map_key(key, mods, accepts_newline(), read_only(), is_password());
        if (!edit_key) return;

        const acul::string before_text = value();
        auto edit_string = make_text_edit_string();
        detail::text_edit_key(&edit_string, &_edit_state, edit_key);
        for (auto &cursor : _edit_state.cursors) cursor.cursor_at_end_of_line = 0;
        const bool layout_dirty = before_text != value();
        commit_text_edit(layout_dirty);
        add_render_command<detail::key_event_traits>(this,
                                                     [this, layout_dirty]() { apply_render_update(layout_dirty); });
    }

    void textbox::on_char_input(u32 char_code, u32 count)
    {
        if (read_only()) return;
        if (count == 0) return;
        if (char_code < 32 && char_code != '\t') return;
        const acul::string encoded = detail::encode_utf8_codepoint(char_code, text_flags);
        if (encoded.empty()) return;

        constexpr u32 max_repeat_count = 1024u;
        count = amal::min(count, max_repeat_count);

        acul::vector<int> chars;
        chars.reserve(encoded.size() * static_cast<size_t>(count));
        for (u32 repeat = 0; repeat < count; ++repeat)
            for (size_t i = 0; i < encoded.size(); ++i) chars.push_back(static_cast<unsigned char>(encoded[i]));

        auto edit_string = make_text_edit_string();
        detail::text_edit_text(&edit_string, &_edit_state, chars.data(), static_cast<int>(chars.size()));
        for (auto &cursor : _edit_state.cursors) cursor.cursor_at_end_of_line = 0;
        commit_text_edit();
        add_render_command<detail::char_event_traits>(this, [this]() { apply_render_update(true); });
    }

    void textbox::sync_value()
    {
        sync_text_presentation();

        auto &cursor = _edit_state.primary_cursor();
        cursor.cursor = static_cast<int>(this->value().size());
        cursor.select_start = cursor.cursor;
        cursor.select_end = cursor.cursor;
    }

    void textbox::commit_model_value()
    {
        if (!_model_binding || read_only()) return;
        acul::string model_value{};
        if (read_model_binding_value(*_model_binding, model_value) && model_value == _value) return;
        if (set_model_binding_value<acul::string>(*_model_binding, _value)) return;
        if (read_model_binding_value(*_model_binding, model_value) && model_value != _value)
        {
            set_value(model_value);
            sync_value();
        }
    }

    void textbox::set_model_binding(struct model_binding *binding)
    {
        if (_model_binding) _model_binding->on_field_change = nullptr;
        _model_binding = binding;
        if (!_model_binding) return;
        _model_binding->on_field_change = [this](model_record_id, model_field_id) {
            acul::string value{};
            if (read_model_binding_value(*_model_binding, value) && value != this->value())
            {
                set_value(value);
                sync_value();
                add_render_command([this]() { apply_render_update(true); });
            }
        };
        attach_model_binding(*_model_binding);
        acul::string value{};
        if (read_model_binding_value(*_model_binding, value) && value != this->value())
        {
            set_value(value);
            sync_value();
        }
    }

    void textbox::sync_text_presentation()
    {
        _text.set_text(make_textbox_presentation(_value, text_flags));
        _text.invalidate_layout_measure();
    }

    void textbox::reset_caret_blink()
    {
        if (!_edit) return;
        detail::update_window_time(detail::get_context().window_ctx);
        _edit->caret_state.reset_time = detail::get_context().window_ctx->time;
        cancel_delayed_tasks(id());
        _edit->flags &= ~AUIK_TEXTBOX_CARET_BLINK_TASK_SCHEDULED_BIT;
    }

    void textbox::schedule_caret_blink()
    {
        if (!_edit) return;
        if (detail::get_context().focus_id != id()) return;
        if (_edit->flags & AUIK_TEXTBOX_CARET_BLINK_TASK_SCHEDULED_BIT) return;

        detail::update_window_time(detail::get_context().window_ctx);
        const f64 now = detail::get_context().window_ctx->time;
        _edit->flags |= AUIK_TEXTBOX_CARET_BLINK_TASK_SCHEDULED_BIT;
        schedule_delayed_host_task(id(), _edit->caret_state.next_blink(now), [this]() { tick_caret_blink(); });
    }

    void textbox::tick_caret_blink()
    {
        if (!_edit) return;
        _edit->flags &= ~AUIK_TEXTBOX_CARET_BLINK_TASK_SCHEDULED_BIT;
        if (detail::get_context().focus_id != id()) return;
        if (_bg.render_id == AUIK_INVALID_DRAW_DATA_ID) redraw_external(false);
        else update_draw_commands(draw_reason_flags::transient);
        schedule_caret_blink();
    }

    void textbox::on_scroll(const amal::vec2 &delta)
    {
        if (!_scrollbar_y || !_scrollbar_y->visible()) return;
        const amal::vec2 old_scroll = _scroll.content_offset;
        if (!_scrollbar_y->scroll_by_pixels(-delta.y * static_cast<f32>(AUIK_SCROLL_STEP))) return;
        _scrollbar_y->set_scroll_offset(snap_textbox_scroll_offset(_scrollbar_y->scroll_offset()));
        apply_content_scroll_delta(old_scroll);
        add_render_command<detail::scroll_event_traits>(this, [this]() { redraw_after_scroll(); });
    }

    void textbox::apply_content_scroll_delta(const amal::vec2 &old_scroll)
    {
        const amal::vec2 visual_delta = old_scroll - _scroll.content_offset;
        if (visual_delta.x == 0.0f && visual_delta.y == 0.0f) return;

        _text.translate(visual_delta);
        if (_placeholder) _placeholder->translate(visual_delta);
        if (_edit)
            for (auto &rect : _edit->selection_rects) rect.offset += visual_delta;
    }

    void textbox::redraw_after_scroll()
    {
        update_draw_commands(draw_reason_flags::layout);
        update_transient_draw_commands();
        detail::get_context().dirty_flags |= dirty_flags::redraw;
    }

    void textbox::redraw_after_edit_layout()
    {
        if (edit_draw_slots_need_record())
        {
            invalidate_draw_commands(draw_reason_flags::layout | draw_reason_flags::record);
            update_draw_commands(draw_reason_flags::layout | draw_reason_flags::record);
        }
        else update_draw_commands(draw_reason_flags::layout);
        detail::get_context().dirty_flags |= dirty_flags::redraw;
    }

    void textbox::update_transient_draw_commands()
    {
        if (!_edit) return;
        if (detail::get_context().focus_id != id()) return;
        if (edit_draw_slots_need_record())
        {
            redraw_all_commands();
            return;
        }
        update_draw_commands(draw_reason_flags::transient);
    }

    void textbox::update_layout_from_current_bounds(bool min_size_known)
    {
        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec2 current_pos = position();
        const amal::vec2 current_size = size();
        set_position({current_pos.x - margin.x, current_pos.y - margin.y});
        set_layout_size({current_size.x + margin.x + margin.z, current_size.y + margin.y + margin.w});
        update_layout(min_size_known);
    }

    detail::text_edit_string textbox::make_text_edit_string()
    {
        detail::text_edit_string out{};
        out.user_data = this;
        out.string_len = edit_string_len;
        out.get_char = edit_get_char;
        out.insert_chars = edit_insert_chars;
        out.delete_chars = edit_delete_chars;
        out.replace_chars = edit_replace_chars;
        out.next_char_index = edit_next_char_index;
        out.prev_char_index = edit_prev_char_index;
        return out;
    }

    int textbox::cursor_from_point(const amal::vec2 &point) const
    {
        const auto &layout = _text.layout_result();
        if (layout.lines.empty())
            return point.x < _content_pos.x + _content_size.x * 0.5f ? 0 : static_cast<int>(value().size());

        const f32 local_x = point.x - _content_pos.x + _scroll.content_offset.x;
        const f32 local_y = point.y - _content_pos.y + _scroll.content_offset.y;
        u32 line_index = 0;
        f32 best_dist = 3.4e38f;
        for (u32 i = 0; i < layout.lines.size(); ++i)
        {
            const auto &line = layout.lines[i];
            f32 line_min_y = line.glyph_count > 0 ? 3.4e38f : static_cast<f32>(i) * layout.line_height;
            f32 line_max_y = line.glyph_count > 0 ? -3.4e38f : line_min_y + layout.line_height;
            for (u32 glyph_i = 0; glyph_i < line.glyph_count; ++glyph_i)
            {
                const auto &glyph = layout.glyphs[line.glyph_offset + glyph_i];
                line_min_y = amal::min(line_min_y, glyph.rect.offset.y);
                line_max_y = amal::max(line_max_y, glyph.rect.offset.y + glyph.rect.size.y);
            }

            if (local_y >= line_min_y && local_y <= line_max_y) return cursor_from_line_x(i, local_x);
            const f32 line_center = (line_min_y + line_max_y) * 0.5f;
            const f32 dist = amal::abs(local_y - line_center);
            if (dist < best_dist)
            {
                best_dist = dist;
                line_index = i;
            }
        }
        return cursor_from_line_x(line_index, local_x);
    }

    int textbox::cursor_from_line_x(u32 line_index, f32 x) const
    {
        const auto &layout = _text.layout_result();
        if (layout.lines.empty()) return x < _content_size.x * 0.5f ? 0 : static_cast<int>(value().size());
        if (line_index >= layout.lines.size()) line_index = static_cast<u32>(layout.lines.size() - 1);

        const auto &line = layout.lines[line_index];
        if (x <= 0.0f) return static_cast<int>(line.text_start);
        if (x >= line.width) return static_cast<int>(line.text_end);

        const auto &text = value();
        int best = static_cast<int>(line.text_start);
        f32 best_dist = 3.4e38f;
        for (u32 i = 0; i < line.glyph_count; ++i)
        {
            const auto &glyph = layout.glyphs[line.glyph_offset + i];
            const int glyph_start = static_cast<int>(glyph.cluster);
            const int glyph_end = detail::next_utf8_index(text, glyph_start);
            const f32 start_dist = amal::abs(x - glyph.pen.x);
            if (start_dist < best_dist)
            {
                best_dist = start_dist;
                best = glyph_start;
            }
            const f32 end_dist = amal::abs(x - (glyph.pen.x + glyph.advance.x));
            if (end_dist < best_dist)
            {
                best_dist = end_dist;
                best = glyph_end;
            }
        }
        return best;
    }

    f32 textbox::cursor_x_on_line(u32 line_index, int cursor) const
    {
        const auto &layout = _text.layout_result();
        if (layout.lines.empty()) return 0.0f;
        if (line_index >= layout.lines.size()) line_index = static_cast<u32>(layout.lines.size() - 1);

        const auto &line = layout.lines[line_index];
        if (cursor <= static_cast<int>(line.text_start)) return 0.0f;
        if (cursor >= static_cast<int>(line.text_end)) return line.width;

        f32 x = 0.0f;
        for (u32 i = 0; i < line.glyph_count; ++i)
        {
            const auto &glyph = layout.glyphs[line.glyph_offset + i];
            if (static_cast<int>(glyph.cluster) >= cursor) break;
            x = glyph.pen.x + glyph.advance.x;
        }
        return x;
    }

    f32 textbox::line_screen_y(u32 line_index) const { return line_selection_rect(line_index, 0.0f, 0.0f).offset.y; }

    amal::rect textbox::caret_rect(u32 line_index, f32 x, f32 width) const
    {
        const auto &layout = _text.layout_result();
        const auto &style = get_theme()->get_style(_style.id);
        f32 line_h = layout.line_height;
        if (line_h <= 0.0f)
        {
            if (auto *font = style.font())
                line_h = detail::text_font_access::line_height(*font, round_font_px(style.text_size()));
            if (line_h <= 0.0f) line_h = style.text_size();
        }
        const f32 caret_h = amal::min(style.text_size(), _content_size.y);
        line_h = amal::max(line_h, caret_h);
        const f32 layout_h = accepts_newline() ? amal::max(layout.size.y, line_h) : _content_size.y;
        const f32 align_y = resolve_textbox_align_y_offset(style, _content_size.y, layout_h);

        f32 line_y = amal::max((layout_h - caret_h) * 0.5f, 0.0f);
        if (accepts_newline())
        {
            if (!layout.lines.empty() && line_index >= layout.lines.size())
                line_index = static_cast<u32>(layout.lines.size() - 1);
            line_y = static_cast<f32>(line_index) * line_h + amal::max((line_h - caret_h) * 0.5f, 0.0f);
        }

        return {{amal::round(_content_pos.x + x - _scroll.content_offset.x),
                 amal::round(_content_pos.y + align_y + line_y - _scroll.content_offset.y)},
                {width, caret_h}};
    }

    amal::rect textbox::line_selection_rect(u32 line_index, f32 x0, f32 x1) const
    {
        const auto &layout = _text.layout_result();
        const auto &style = get_theme()->get_style(_style.id);
        const f32 metrics_h = amal::max(layout.ascender - layout.descender, style.text_size());
        const f32 line_h = amal::max(layout.line_height, style.text_size());
        const f32 selection_h = accepts_newline() ? amal::min(style.text_size(), line_h) : line_h;
        const f32 layout_h = layout.lines.size() <= 1 ? (accepts_newline() ? line_h : metrics_h) : layout.size.y;
        const f32 align_y = resolve_textbox_align_y_offset(style, _content_size.y, layout_h);
        if (layout.lines.empty())
            return {
                {_content_pos.x + x0 - _scroll.content_offset.x,
                 _content_pos.y + align_y + amal::max((line_h - selection_h) * 0.5f, 0.0f) - _scroll.content_offset.y},
                {amal::max(x1 - x0, 0.0f), selection_h}};
        if (line_index >= layout.lines.size()) line_index = static_cast<u32>(layout.lines.size() - 1);

        const auto &line = layout.lines[line_index];
        f32 line_y = line.glyph_count > 0 ? layout.glyphs[line.glyph_offset].pen.y - layout.ascender
                                          : static_cast<f32>(line_index) * layout.line_height;
        if (accepts_newline()) line_y += amal::max((line_h - selection_h) * 0.5f, 0.0f);
        return {{_content_pos.x + x0 - _scroll.content_offset.x,
                 _content_pos.y + align_y + line_y - _scroll.content_offset.y},
                {amal::max(x1 - x0, 0.0f), selection_h}};
    }

    bool textbox::update_content_scroll_x_for_cursor()
    {
        const f32 old_scroll_x = _scroll.content_offset.x;
        const bool editing = detail::get_context().focus_id == id() && should_draw_caret();
        if (!editing || accepts_newline() || value().empty() || _edit_state.cursors.empty())
        {
            _scroll.content_offset.x = 0.0f;
            return old_scroll_x != _scroll.content_offset.x;
        }

        const auto &layout = _text.layout_result();
        if (layout.lines.empty() || _content_size.x <= 0.0f)
        {
            _scroll.content_offset.x = 0.0f;
            return old_scroll_x != _scroll.content_offset.x;
        }

        const int cursor = amal::clamp(_edit_state.primary_cursor().cursor, 0, static_cast<int>(value().size()));
        const auto &edit_cursor = _edit_state.primary_cursor();
        const u32 line_index = line_index_from_cursor(cursor, edit_cursor.cursor_at_end_of_line);
        const f32 cursor_x = cursor_x_on_line(line_index, cursor);
        const f32 max_scroll = amal::max(layout.size.x - _content_size.x, 0.0f);
        const f32 right_edge = _scroll.content_offset.x + _content_size.x;
        const f32 caret_margin = 1.0f;
        if (cursor_x > right_edge - caret_margin) _scroll.content_offset.x = cursor_x - _content_size.x + caret_margin;
        if (cursor_x < _scroll.content_offset.x) _scroll.content_offset.x = cursor_x;
        _scroll.content_offset.x = amal::clamp(_scroll.content_offset.x, 0.0f, max_scroll);
        return old_scroll_x != _scroll.content_offset.x;
    }

    bool textbox::update_content_scroll_y_for_cursor()
    {
        const f32 old_scroll_y = _scroll.content_offset.y;
        if (!accepts_newline() || !has_internal_scrollbar() || value().empty() || _edit_state.cursors.empty())
        {
            if (!has_internal_scrollbar()) _scroll.content_offset.y = 0.0f;
            return old_scroll_y != _scroll.content_offset.y;
        }

        const auto &layout = _text.layout_result();
        if (layout.lines.empty() || _content_size.y <= 0.0f)
        {
            _scroll.content_offset.y = 0.0f;
            if (_scrollbar_y) _scrollbar_y->set_scroll_offset(_scroll.content_offset.y);
            return old_scroll_y != _scroll.content_offset.y;
        }

        const auto &edit_cursor = _edit_state.primary_cursor();
        const int cursor = amal::clamp(edit_cursor.cursor, 0, static_cast<int>(value().size()));
        const u32 line_index = line_index_from_cursor(cursor, edit_cursor.cursor_at_end_of_line);
        const auto &style = get_theme()->get_style(_style.id);
        const f32 metrics_h = amal::max(layout.ascender - layout.descender, style.text_size());
        const f32 line_h = amal::max(layout.line_height, style.text_size());
        const f32 layout_h = layout.lines.size() <= 1 ? metrics_h : layout.size.y;
        const f32 align_y = resolve_textbox_align_y_offset(style, _content_size.y, layout_h);

        const auto &line = layout.lines[line_index];
        const f32 line_y = line.glyph_count > 0 ? layout.glyphs[line.glyph_offset].pen.y - layout.ascender
                                                : static_cast<f32>(line_index) * layout.line_height;
        const f32 viewport_top = _scroll.content_offset.y;
        const f32 viewport_bottom = _scroll.content_offset.y + _content_size.y;
        const f32 caret_top = align_y + line_y;
        const f32 caret_bottom = caret_top + line_h;

        if (caret_bottom > viewport_bottom) _scroll.content_offset.y += caret_bottom - viewport_bottom;
        if (caret_top < viewport_top) _scroll.content_offset.y -= viewport_top - caret_top;

        const f32 max_scroll =
            _scrollbar_y ? _scrollbar_y->max_scroll() : amal::max(layout.size.y - _content_size.y, 0.0f);
        _scroll.content_offset.y = snap_textbox_scroll_offset(amal::clamp(_scroll.content_offset.y, 0.0f, max_scroll));
        _scroll.content_offset.y = amal::clamp(_scroll.content_offset.y, 0.0f, max_scroll);
        if (_scrollbar_y) _scrollbar_y->set_scroll_offset(_scroll.content_offset.y);
        return old_scroll_y != _scroll.content_offset.y;
    }

    void textbox::update_text_content_clip_rect()
    {
        if (_content_size.x <= 0.0f || _content_size.y <= 0.0f) return;
        amal::vec4 rect{_content_pos.x, _content_pos.y, _content_size.x, _content_size.y};
        amal::vec4 parent_clip = parent() ? parent()->content_clip_rect() : rect;
        if (parent())
        {
            const amal::vec2 rect_min = {rect.x, rect.y};
            const amal::vec2 rect_max = {rect.x + rect.z, rect.y + rect.w};
            const amal::vec2 parent_min = {parent_clip.x, parent_clip.y};
            const amal::vec2 parent_max = {parent_clip.x + parent_clip.z, parent_clip.y + parent_clip.w};
            const amal::vec2 out_min = {amal::max(rect_min.x, parent_min.x), amal::max(rect_min.y, parent_min.y)};
            const amal::vec2 out_max = {amal::min(rect_max.x, parent_max.x), amal::min(rect_max.y, parent_max.y)};
            rect = {out_min.x, out_min.y, amal::max(out_max.x - out_min.x, 0.0f),
                    amal::max(out_max.y - out_min.y, 0.0f)};
        }
        if (_content_clip_id == 0xFFFFu) _content_clip_id = push_clip_rect(rect);
        else update_clip_rect(_content_clip_id, rect);
    }

    void textbox::rebuild_selection_rect_cache()
    {
        if (!_edit) return;

        _edit->selection_rects.clear();
        if (_edit_state.cursors.empty()) return;

        const auto &cursor = _edit_state.primary_cursor();
        if (!cursor.has_selection()) return;

        const int start = cursor.select_start < cursor.select_end ? cursor.select_start : cursor.select_end;
        const int end = cursor.select_start < cursor.select_end ? cursor.select_end : cursor.select_start;
        const auto &layout = _text.layout_result();
        for (u32 line_i = 0; line_i < layout.lines.size(); ++line_i)
        {
            const auto &line = layout.lines[line_i];
            const int line_start = static_cast<int>(line.text_start);
            const int line_end = static_cast<int>(line.text_end);
            if (end < line_start || start > line_end) continue;

            const int segment_start = amal::max(start, line_start);
            const int segment_end = amal::min(end, line_end);
            if (segment_end < segment_start) continue;

            const f32 x0 = cursor_x_on_line(line_i, segment_start);
            const f32 x1 = cursor_x_on_line(line_i, segment_end);
            if (x1 <= x0) continue;
            _edit->selection_rects.push_back(line_selection_rect(line_i, x0, x1));
        }
    }

    u32 textbox::line_index_from_cursor(int cursor) const { return line_index_from_cursor(cursor, false); }

    u32 textbox::line_index_from_cursor(int cursor, bool cursor_at_end_of_line) const
    {
        const auto &layout = _text.layout_result();
        if (layout.lines.empty()) return 0;

        u32 best = 0;
        for (u32 i = 0; i < layout.lines.size(); ++i)
        {
            const auto &line = layout.lines[i];
            if (cursor < static_cast<int>(line.text_start)) return best;
            best = i;
            if (cursor < static_cast<int>(line.text_end)) return i;
            if (cursor == static_cast<int>(line.text_end))
            {
                const u32 next_i = i + 1;
                if (next_i < layout.lines.size() && cursor >= static_cast<int>(layout.lines[next_i].text_start))
                {
                    if (cursor_at_end_of_line) return i;
                    continue;
                }
                return i;
            }
        }
        return best;
    }

    void textbox::refresh_text_layout_for_editing()
    {
        _text.set_position(_content_pos);
        _text.set_layout_size(_content_size);
        _text.set_clip_id(text_content_clip_id());
        _text.update_layout(true);
        update_content_scroll_x_for_cursor();
        _text.translate({-_scroll.content_offset.x, -_scroll.content_offset.y});
        _text.set_clip_id(text_content_clip_id());
        refresh_placeholder_layout();
        rebuild_selection_rect_cache();
    }

    void textbox::refresh_placeholder_layout()
    {
        if (!_placeholder) return;
        _placeholder->set_position(_content_pos);
        _placeholder->set_layout_size(_content_size);
        _placeholder->set_clip_id(text_content_clip_id());
        _placeholder->update_layout(true);
        _placeholder->translate({0.0f, -_scroll.content_offset.y});
        _placeholder->set_clip_id(text_content_clip_id());
    }

    u32 textbox::required_selection_draw_slots() const
    {
        if (!_edit) return 0;
        return amal::max(static_cast<u32>(_edit->selection_rects.size()), 1u);
    }

    bool textbox::edit_draw_slots_need_record() const
    {
        if (!_edit) return false;
        if (_edit->selections.size() < required_selection_draw_slots()) return true;
        if (is_password() && _edit->password_dots.size() < _text.layout_result().glyphs.size()) return true;
        if (is_password())
            for (const auto &draw_id : _edit->password_dots)
                if (draw_id.render_id == AUIK_INVALID_DRAW_DATA_ID) return true;
        if (_edit->caret.render_id == AUIK_INVALID_DRAW_DATA_ID) return true;
        for (const auto &draw_id : _edit->drag_icon.dots)
            if (draw_id.render_id == AUIK_INVALID_DRAW_DATA_ID) return true;
        if (_scrollbar_y && _scrollbar_y->visible() && !_scrollbar_y->has_draw_record()) return true;
        return false;
    }

    amal::vec2 textbox::cursor_screen_pos(int cursor) const
    {
        const auto &layout = _text.layout_result();
        if (layout.lines.empty()) return {_content_pos.x, line_screen_y(0)};
        const bool is_primary = !_edit_state.cursors.empty() && _edit_state.primary_cursor().cursor == cursor;
        const bool at_end = is_primary && _edit_state.primary_cursor().cursor_at_end_of_line;
        const u32 line_index = line_index_from_cursor(cursor, at_end);
        return {_content_pos.x + cursor_x_on_line(line_index, cursor) - _scroll.content_offset.x,
                line_screen_y(line_index)};
    }

    void textbox::move_cursor_vertical(int dir, bool select)
    {
        if (_edit_state.cursors.empty()) return;
        refresh_text_layout_for_editing();
        const auto &layout = _text.layout_result();
        if (layout.lines.empty()) return;

        for (auto &cursor : _edit_state.cursors)
        {
            cursor.cursor = amal::clamp(cursor.cursor, 0, static_cast<int>(value().size()));
            if (!cursor.has_preferred_x)
            {
                const u32 line_index = line_index_from_cursor(cursor.cursor, cursor.cursor_at_end_of_line);
                cursor.preferred_x = cursor_x_on_line(line_index, cursor.cursor);
                cursor.has_preferred_x = 1;
            }

            const u32 line_index = line_index_from_cursor(cursor.cursor, cursor.cursor_at_end_of_line);
            const u32 target_line = dir < 0 ? (line_index > 0 ? line_index - 1 : 0)
                                            : amal::min(line_index + 1, static_cast<u32>(layout.lines.size() - 1));

            const int new_pos = cursor_from_line_x(target_line, cursor.preferred_x);
            const auto &target = layout.lines[target_line];
            const u32 next_line = target_line + 1;
            cursor.cursor_at_end_of_line = new_pos == static_cast<int>(target.text_end) &&
                                           next_line < layout.lines.size() &&
                                           new_pos == static_cast<int>(layout.lines[next_line].text_start);
            if (select)
            {
                if (!cursor.has_selection()) cursor.select_start = cursor.cursor;
                cursor.select_end = new_pos;
            }
            cursor.cursor = new_pos;
            if (!select)
            {
                cursor.select_start = cursor.cursor;
                cursor.select_end = cursor.cursor;
            }
        }
    }

    int textbox::edit_string_len(void *user_data)
    {
        auto *self = static_cast<textbox *>(user_data);
        return self ? static_cast<int>(self->value().size()) : 0;
    }

    int textbox::edit_get_char(void *user_data, int char_idx)
    {
        auto *self = static_cast<textbox *>(user_data);
        if (!self || char_idx < 0 || char_idx >= static_cast<int>(self->value().size())) return 0;
        return static_cast<unsigned char>(self->value()[char_idx]);
    }

    bool textbox::edit_insert_chars(void *user_data, int pos, const int *text, int text_len)
    {
        return edit_replace_chars(user_data, pos, 0, text, text_len);
    }

    void textbox::edit_delete_chars(void *user_data, int pos, int count)
    {
        edit_replace_chars(user_data, pos, count, nullptr, 0);
    }

    bool textbox::edit_replace_chars(void *user_data, int pos, int delete_count, const int *text, int text_len)
    {
        auto *self = static_cast<textbox *>(user_data);
        if (!self) return false;
        if (self->read_only()) return false;

        const acul::string &value = self->value();
        const int len = static_cast<int>(value.size());
        pos = amal::clamp(pos, 0, len);
        delete_count = amal::clamp(delete_count, 0, len - pos);
        if (delete_count <= 0 && (!text || text_len <= 0)) return true;

        const size_t start = static_cast<size_t>(pos);
        const size_t end = static_cast<size_t>(pos + delete_count);
        acul::string out;
        out.reserve(value.size() - static_cast<size_t>(delete_count) + static_cast<size_t>(amal::max(text_len, 0)));
        out.append(value.c_str(), start);
        for (int i = 0; text && i < text_len; ++i) out += static_cast<char>(text[i]);
        out.append(value.c_str() + end, value.size() - end);
        self->_value = out;
        self->sync_text_presentation();
        self->mark_changed();
        return true;
    }

    int textbox::edit_next_char_index(void *user_data, int idx)
    {
        auto *self = static_cast<textbox *>(user_data);
        return self ? detail::next_utf8_index(self->value(), idx) : idx + 1;
    }

    int textbox::edit_prev_char_index(void *user_data, int idx)
    {
        auto *self = static_cast<textbox *>(user_data);
        return self ? detail::prev_utf8_index(self->value(), idx) : idx - 1;
    }

    multiline_textbox::multiline_textbox(u32 id, const acul::string &value, amal::vec2 inline_size,
                                         bool can_expand_to_content, struct widget_flags flags,
                                         struct text_flags text_flags, string_view placeholder)
        : textbox(id, value, inline_size, flags, AUIK_STYLE_TAG_MULTILINE_TEXTBOX, text_flags, placeholder,
                  text_wrap_mode::word),
          _can_expand_to_content(can_expand_to_content)
    {
        set_rect_tag_id(AUIK_TAG_MULTILINE_TEXTBOX);
        _text.set_trim_trailing_spaces(false);
        if (_placeholder) _placeholder->set_trim_trailing_spaces(false);
        if (_edit) _edit->caret_style.tag_id = AUIK_STYLE_TAG_MULTILINE_CARET;
        detail::text_edit_initialize_state(&_edit_state, false);
    }

    void multiline_textbox::set_can_expand_to_content(bool value)
    {
        if (_can_expand_to_content == value) return;
        _can_expand_to_content = value;
    }

    namespace
    {
        struct textbox_data
        {
            detail::widget_common_data common{};
            acul::string value;
            acul::string placeholder;
            bool placeholder_translated = false;
            u32 text_flags = 0u;
            u32 style_tag = AUIK_STYLE_TAG_TEXTBOX;
            enum text_wrap_mode text_wrap = text_wrap_mode::none;
        };

        void write_textbox_payload(acul::bin_stream &stream, textbox *widget)
        {
            detail::write_widget_common_data(stream, *widget);
            const bool placeholder_translated = widget->translated_placeholder();
            const char *placeholder_literal = placeholder_translated ? widget->placeholder_literal() : nullptr;
            stream.write(widget->value());
            detail::write_localized_string(stream,
                                           placeholder_translated
                                               ? acul::string(placeholder_literal ? placeholder_literal : "")
                                               : widget->placeholder(),
                                           placeholder_translated);
            stream.write(static_cast<u32>(widget->text_flags))
                .write(widget->style_tag())
                .write(static_cast<u32>(widget->text_wrap()));
        }

        textbox_data read_textbox_payload(acul::bin_stream &stream)
        {
            textbox_data out{};
            out.common = detail::read_widget_common_data(stream);
            u32 text_wrap = static_cast<u32>(out.text_wrap);
            stream.read(out.value);
            auto placeholder = detail::read_localized_string(stream);
            out.placeholder = acul::move(placeholder.text);
            out.placeholder_translated = placeholder.translated;
            stream.read(out.text_flags).read(out.style_tag).read(text_wrap);
            out.text_wrap = static_cast<enum text_wrap_mode>(text_wrap);
            return out;
        }

        void write_textbox(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<textbox *>(block);
            write_textbox_payload(stream, widget);
        }

        umbf::block *read_textbox(acul::bin_stream &stream)
        {
            const auto data = read_textbox_payload(stream);
            auto *widget = acul::alloc<textbox>(
                data.common.id, data.value, data.common.inline_size, widget_flags(data.common.widget_flags),
                data.style_tag, text_flags(data.text_flags),
                string_view{data.placeholder.c_str(), data.placeholder_translated}, data.text_wrap);
            detail::apply_widget_common_data(widget, data.common);
            return widget;
        }

        void write_multiline_textbox(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<multiline_textbox *>(block);
            write_textbox_payload(stream, widget);
            stream.write(widget->can_expand_to_content());
        }

        umbf::block *read_multiline_textbox(acul::bin_stream &stream)
        {
            const auto data = read_textbox_payload(stream);
            bool can_expand_to_content = false;
            stream.read(can_expand_to_content);
            auto *widget = acul::alloc<multiline_textbox>(
                data.common.id, data.value, data.common.inline_size, can_expand_to_content,
                widget_flags(data.common.widget_flags), text_flags(data.text_flags),
                string_view{data.placeholder.c_str(), data.placeholder_translated});
            widget->set_style_tag(data.style_tag);
            detail::apply_widget_common_data(widget, data.common);
            return widget;
        }
    } // namespace

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream textbox{read_textbox, write_textbox};
        extern AUIK_EXPORT const umbf::registry::block_stream multiline_textbox{read_multiline_textbox,
                                                                                write_multiline_textbox};
    } // namespace streams

} // namespace auik
