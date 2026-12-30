#include <acul/limits.hpp>
#include <acul/string/utils.hpp>
#include <acul/type_traits.hpp>
#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/widgets/drag.hpp>
#include "../core/session_stream_utils.hpp"

namespace auik
{
    template <typename T>
    static acul::string format_display_float(T value, u8 precision)
    {
        if (value == static_cast<T>(0)) return "0";

        char buffer[64]{};
        constexpr int auto_precision = 6;
        if (precision == AUIK_DRAG_DISPLAY_PRECISION_AUTO)
        {
            // Prefer a short round-trip decimal over exposing float representation noise.
            const int count = acul::to_string(value, buffer, sizeof(buffer), 0);
            if (count > 0)
            {
                const auto *dot = static_cast<const char *>(memchr(buffer, '.', count));
                if (!memchr(buffer, 'e', count) && (!dot || buffer + count - dot - 1 <= auto_precision))
                    return acul::string(buffer, buffer + count);
            }
        }
        const int display_precision = precision == AUIK_DRAG_DISPLAY_PRECISION_AUTO ? auto_precision : precision;
        const int size = acul::to_string(value, buffer, sizeof(buffer), display_precision);
        if (size > 0)
        {
            char *end = buffer + size;
            if (display_precision > 0)
            {
                while (end > buffer && end[-1] == '0') --end;
                if (end > buffer && end[-1] == '.') --end;
            }
            if (end - buffer == 2 && buffer[0] == '-' && buffer[1] == '0') return "0";
            return acul::string(buffer, end);
        }

        return acul::format("%.*f", display_precision, static_cast<f64>(value));
    }

    template <typename T>
    static T clamp_value(T value, T min_value, T max_value)
    {
        if (min_value > max_value) acul::swap(min_value, max_value);
        return amal::clamp(value, min_value, max_value);
    }

    template <typename T>
    static T cast_drag_value(f64 value)
    {
        if constexpr (acul::is_integral_v<T>) return static_cast<T>(amal::llround(value));
        else return static_cast<T>(value);
    }

    template <typename T>
    static f64 normalize_decimal_noise(f64 value)
    {
        if constexpr (acul::is_integral_v<T>) return value;
        if (!amal::isfinite(value)) return value;

        // values stored in binary floating point often lie a fraction of an ULP away from the decimal value that
        // produced them (350.65f -> 350.649993...). recover that decimal before applying drag steps. this is adaptive
        // to the magnitude and precision of T; unlike a fixed five-decimal rounding it does not turn 350.65 into
        // 350.64999 or discard meaningful precision from small values.
        // A value may pass through several f32 operations before returning to a control (for example,
        // degrees -> radians -> degrees). allow a few ULPs so the accumulated conversion error is still recovered
        // as the original decimal value, without imposing a fixed number of displayed decimal places.
        constexpr f64 max_accumulated_error_ulps = 4.0;
        const f64 tolerance = max_accumulated_error_ulps * static_cast<f64>(acul::numeric_limits<T>::epsilon()) *
                              amal::abs(value);
        f64 scale = 1.0;
        for (int digits = 0; digits < acul::numeric_limits<T>::max_digits10; ++digits)
        {
            const f64 scaled = value * scale;
            if (!amal::isfinite(scaled)) break;
            const f64 rounded = amal::round(scaled) / scale;
            if (amal::abs(value - rounded) <= tolerance) return rounded == 0.0 ? 0.0 : rounded;
            scale *= 10.0;
        }
        return value;
    }

    template <typename T>
    static T cast_relative_stepped_drag_value(f64 origin, f64 step_count, f64 speed)
    {
        if constexpr (acul::is_integral_v<T>) return cast_drag_value<T>(origin + step_count * speed);
        else
        {
            origin = normalize_decimal_noise<T>(origin);
            speed = normalize_decimal_noise<T>(speed);
            const f64 value = normalize_decimal_noise<T>(origin + step_count * speed);
            return cast_drag_value<T>(value);
        }
    }

    template <typename T>
    static f64 resolve_drag_speed(T value, f32 speed)
    {
        if (speed != AUIK_DRAG_SPEED_DYNAMIC) return static_cast<f64>(speed);

        const f64 magnitude = amal::abs(static_cast<f64>(value));
        if (!amal::isfinite(magnitude) || magnitude == 0.0)
        {
            if constexpr (acul::is_integral_v<T>) return 1.0;
            else return 0.01;
        }

        const f64 dynamic_speed = amal::pow(10.0, amal::floor(amal::log10(magnitude)) - 2.0);
        if constexpr (acul::is_integral_v<T>) return amal::max(dynamic_speed, 1.0);
        else return dynamic_speed;
    }

    namespace detail
    {
        enum drag_interaction_flag_bits : u8
        {
            drag_interaction_drag_active = 1u << 0u,
            drag_interaction_select_all_on_next_focus = 1u << 1u,
            drag_interaction_select_all_on_release = 1u << 2u,
            drag_interaction_text_edit_mode = 1u << 3u,
            drag_interaction_edit_text_on_release = 1u << 4u,
        };

        static inline bool has_drag_interaction_flag(u8 flags, drag_interaction_flag_bits bit)
        {
            return (flags & bit) != 0u;
        }

        static inline void set_drag_interaction_flag(u8 &flags, drag_interaction_flag_bits bit) { flags |= bit; }

        static inline void clear_drag_interaction_flag(u8 &flags, drag_interaction_flag_bits bit)
        {
            flags &= static_cast<u8>(~bit);
        }

        static inline void clear_drag_interaction_flags(u8 &flags, u8 bits) { flags &= static_cast<u8>(~bits); }

        class numeric_expression
        {
        public:
            explicit numeric_expression(const acul::string &text) : _cursor(text.c_str()), _end(_cursor + text.size())
            {
            }

            bool parse(f64 &value)
            {
                if (!expression(value, 0) || !amal::isfinite(value)) return false;
                skip_spaces();
                return _cursor == _end;
            }

        private:
            void skip_spaces()
            {
                while (_cursor < _end && acul::is_space(*_cursor)) ++_cursor;
            }

            bool expression(f64 &value, unsigned depth)
            {
                if (!term(value, depth)) return false;
                for (;;)
                {
                    skip_spaces();
                    const char op = *_cursor;
                    if (op != '+' && op != '-') return true;
                    ++_cursor;
                    f64 rhs;
                    if (!term(rhs, depth)) return false;
                    value += op == '+' ? rhs : -rhs;
                }
            }

            bool term(f64 &value, unsigned depth)
            {
                if (!factor(value, depth)) return false;
                for (;;)
                {
                    skip_spaces();
                    const char op = *_cursor;
                    if (op != '*' && op != '/') return true;
                    ++_cursor;
                    f64 rhs;
                    if (!factor(rhs, depth) || (op == '/' && rhs == 0.0)) return false;
                    value = op == '*' ? value * rhs : value / rhs;
                }
            }

            bool factor(f64 &value, unsigned depth)
            {
                skip_spaces();
                const bool negative = *_cursor == '-';
                if (negative || *_cursor == '+')
                {
                    ++_cursor;
                    skip_spaces();
                }
                if (*_cursor == '(')
                {
                    if (depth >= 32) return false;
                    ++_cursor;
                    if (!expression(value, depth + 1) || *_cursor != ')') return false;
                    ++_cursor;
                }
                else
                {
                    if (!acul::stod(_cursor, _end, value) || !amal::isfinite(value)) return false;
                }
                if (negative) value = -value;
                return true;
            }

            const char *_cursor;
            const char *_end;
        };

        template <typename T>
        draggable<T>::draggable(u32 id, u32 tag_id, T value, T min_value, T max_value, f32 speed,
                                amal::vec2 inline_size, struct widget_flags flags)
            : textbox(id, "", inline_size, flags, AUIK_STYLE_TAG_TEXTBOX, text_flags::chars_ascii),
              _value(value),
              _min_value(min_value),
              _max_value(max_value),
              _speed(speed),
              _last_value(value)
        {
            set_rect_tag_id(tag_id);
            set_drag_interaction_flag(_interaction_flags, drag_interaction_select_all_on_next_focus);
            set_value(value);
        }

        template <typename T>
        void draggable<T>::set_value(T value)
        {
            if (!assign_value(value, false)) return;
            if (attached()) mark_host_refresh_request();
        }

        template <typename T>
        bool draggable<T>::assign_value(T value, bool manual_change)
        {
            if constexpr (acul::is_floating_point_v<T>)
                value = cast_drag_value<T>(normalize_decimal_noise<T>(static_cast<f64>(value)));
            value = clamp_value(value, _min_value, _max_value);
            if (_value == value && !manual_change) return false;
            _last_value = _value;
            _value = value;
            _manual_change = manual_change;
            _value_text_dirty = true;
            invalidate_layout_measure();
            return true;
        }

        template <typename T>
        void draggable<T>::set_value_internal(T value, bool manual_change, bool sync_model)
        {
            if (!assign_value(value, manual_change)) return;
            if (sync_model && _value_model_binding) set_model_binding_value<T>(*_value_model_binding, _value);
            mark_changed();
            mark_host_refresh_request();
        }

        template <typename T>
        void draggable<T>::set_model_binding(struct model_binding *binding)
        {
            if (_value_model_binding) _value_model_binding->on_field_change = nullptr;
            _value_model_binding = binding;
            if (!_value_model_binding) return;

            _value_model_binding->on_field_change = [this](model_record_id, model_field_id) {
                T value{};
                if (!read_model_binding_value(*_value_model_binding, value)) return;
                if (value == this->value()) return;
                set_value(value);
                mark_changed();
            };
            attach_model_binding(*_value_model_binding);
            T value{};
            if (read_model_binding_value(*_value_model_binding, value))
            {
                set_value(value);
                mark_changed();
            }
        }

        template <typename T>
        void draggable<T>::set_display_precision(u8 value)
        {
            if (_display_precision == value) return;
            _display_precision = value;
            _value_text_dirty = true;
            invalidate_layout_measure();
        }

        template <typename T>
        void draggable<T>::set_limits(T min_value, T max_value)
        {
            _min_value = min_value;
            _max_value = max_value;
            set_value(value());
        }

        template <typename T>
        void draggable<T>::update_layout_min_size_force()
        {
            if (_value_text_dirty) sync_text_presentation_from_value();
            textbox::update_layout_min_size_force();
        }

        template <typename T>
        void draggable<T>::update_layout(bool min_size_known)
        {
            if (_value_text_dirty) sync_text_presentation_from_value();
            textbox::update_layout(min_size_known);
        }

        template <typename T>
        void draggable<T>::on_focus(bool focused)
        {
            if (!focused && _pending_text_commit)
            {
                if (!commit_text_value()) sync_text_from_value();
                _pending_text_commit = false;
            }
            textbox::on_focus(focused);
            if (focused && has_drag_interaction_flag(_interaction_flags, drag_interaction_select_all_on_next_focus))
            {
                clear_drag_interaction_flag(_interaction_flags, drag_interaction_select_all_on_next_focus);
                set_drag_interaction_flag(_interaction_flags, drag_interaction_select_all_on_release);
            }
            if (!focused)
            {
                _interaction_flags = drag_interaction_select_all_on_next_focus;
            }
        }

        template <typename T>
        void draggable<T>::on_hover(hover_state state)
        {
            auto &ctx = detail::get_context();
            detail::cursor cursor = detail::cursor::arrow;
            if (state != hover_state::leave)
                cursor = has_drag_interaction_flag(_interaction_flags, drag_interaction_text_edit_mode)
                             ? detail::cursor::ibeam
                             : detail::cursor::resize_ew;
            detail::set_window_cursor(cursor, ctx.window_ctx);
        }

        template <typename T>
        void draggable<T>::on_click(mouse_key key, key_press_state state, u32 click_count)
        {
            if (key != mouse_key::left)
            {
                if (has_drag_interaction_flag(_interaction_flags, drag_interaction_text_edit_mode))
                    textbox::on_click(key, state, click_count);
                return;
            }

            if (key == mouse_key::left && state == key_press_state::release &&
                has_drag_interaction_flag(_interaction_flags, drag_interaction_select_all_on_release))
            {
                clear_drag_interaction_flag(_interaction_flags, drag_interaction_select_all_on_release);
                if (!has_drag_interaction_flag(_interaction_flags, drag_interaction_drag_active))
                {
                    set_drag_interaction_flag(_interaction_flags, drag_interaction_text_edit_mode);
                    select_all();
                    add_render_command<detail::click_event_traits>(this, [this]() { apply_render_update(false); });
                }
                return;
            }
            if (key == mouse_key::left && state == key_press_state::press &&
                has_drag_interaction_flag(_interaction_flags, drag_interaction_select_all_on_release))
            {
                return;
            }

            if (has_drag_interaction_flag(_interaction_flags, drag_interaction_text_edit_mode))
            {
                textbox::on_click(key, state, click_count);
                return;
            }

            if (state == key_press_state::press)
            {
                set_drag_interaction_flag(_interaction_flags, drag_interaction_edit_text_on_release);
                return;
            }
            if (state == key_press_state::release &&
                has_drag_interaction_flag(_interaction_flags, drag_interaction_edit_text_on_release))
            {
                clear_drag_interaction_flag(_interaction_flags, drag_interaction_edit_text_on_release);
                if (has_drag_interaction_flag(_interaction_flags, drag_interaction_drag_active)) return;

                set_drag_interaction_flag(_interaction_flags, drag_interaction_text_edit_mode);
                if (click_count > 1) select_all();
                else collapse_cursor_at_point(get_mouse_pos());
                add_render_command<detail::click_event_traits>(this, [this]() { apply_render_update(false); });
            }
        }

        template <typename T>
        bool draggable<T>::allows_unbounded_drag() const
        {
            return !(has_drag_interaction_flag(_interaction_flags, drag_interaction_text_edit_mode) &&
                     !has_drag_interaction_flag(_interaction_flags, drag_interaction_select_all_on_release));
        }

        template <typename T>
        void draggable<T>::on_drag(const amal::vec2 &delta, key_press_state state)
        {
            if (has_drag_interaction_flag(_interaction_flags, drag_interaction_text_edit_mode) &&
                !has_drag_interaction_flag(_interaction_flags, drag_interaction_select_all_on_release))
            {
                textbox::on_drag(delta, state);
                return;
            }

            if (state == key_press_state::press)
            {
                clear_drag_interaction_flag(_interaction_flags, drag_interaction_drag_active);
                _drag_delta_steps = 0.0;
                _active_speed = resolve_drag_speed(value(), _speed);
                return;
            }
            if (state == key_press_state::release)
            {
                if (has_drag_interaction_flag(_interaction_flags, drag_interaction_drag_active))
                    clear_drag_interaction_flag(_interaction_flags, drag_interaction_text_edit_mode);
                clear_drag_interaction_flag(_interaction_flags, drag_interaction_drag_active);
                return;
            }

            clear_drag_interaction_flags(_interaction_flags, drag_interaction_text_edit_mode |
                                                                 drag_interaction_select_all_on_release |
                                                                 drag_interaction_edit_text_on_release);
            if (!has_drag_interaction_flag(_interaction_flags, drag_interaction_drag_active))
            {
                set_drag_interaction_flag(_interaction_flags, drag_interaction_drag_active);
                _drag_origin_value = static_cast<f64>(clamp_value(value(), _drag_min, _drag_max));
                _drag_delta_steps = 0.0;
                _drag_value = _drag_origin_value;
            }
            _drag_delta_steps += static_cast<f64>(delta.x);
            const T next_value =
                clamp_value(cast_relative_stepped_drag_value<T>(_drag_origin_value, _drag_delta_steps, _active_speed),
                            _drag_min, _drag_max);
            _drag_value = static_cast<f64>(next_value);
            set_value_internal(next_value, false);
        }

        template <typename T>
        void draggable<T>::on_change(change_event &event)
        {
            if (event.target != id()) return;
            if (_value_text_dirty) sync_text_from_value();
            if (_style.id == theme::STYLE_ID_INVALID) return;
            apply_render_update(true);
        }

        template <typename T>
        void draggable<T>::on_key(key key, key_press_state state, key_mode mods)
        {
            if (state == key_press_state::release) return;
            if (key == key::escape || key == key::enter || key == key::kp_enter)
            {
                const bool committed = key != key::escape && commit_text_value();
                if (!committed) sync_text_from_value();
                _pending_text_commit = false;
                if (!committed) add_render_command<key_event_traits>(this, [this]() { apply_render_update(true); });
                focus_widget(focus_parent() ? focus_parent() : parent());
                return;
            }
            if (key == key::up || key == key::down)
            {
                step_value(key == key::up ? 1.0 : -1.0);
                return;
            }
            textbox::on_key(key, state, mods);
            _pending_text_commit = true;
        }

        template <typename T>
        void draggable<T>::on_char_input(u32 char_code, u32 count)
        {
            textbox::on_char_input(char_code, count);
            _pending_text_commit = true;
        }

        template <typename T>
        void draggable<T>::sync_text_from_value()
        {
            _value_text_dirty = false;
            textbox::set_value(format_value(value()));
            textbox::sync_value();
            _pending_text_commit = false;
            _manual_change = false;
        }

        template <typename T>
        void draggable<T>::sync_text_presentation_from_value()
        {
            _value_text_dirty = false;
            textbox::_value = format_value(value());
            sync_text_presentation();
            _pending_text_commit = false;
        }

        template <typename T>
        bool draggable<T>::commit_text_value()
        {
            T parsed{};
            if (!parse_text_value(textbox::value(), parsed)) return false;
            set_value_internal(parsed, true);
            return true;
        }

        template <typename T>
        void draggable<T>::step_value(f64 delta)
        {
            const T next_value = cast_relative_stepped_drag_value<T>(static_cast<f64>(value()), delta,
                                                                     resolve_drag_speed(value(), _speed));
            set_value_internal(clamp_value(next_value, _min_value, _max_value), false);
        }

        template <typename T>
        acul::string draggable<T>::format_value(T value) const
        {
            acul::string out;
            if constexpr (acul::is_integral_v<T>) out = acul::to_string(static_cast<int>(value));
            else out = format_display_float(value, _display_precision);

            return out;
        }

        template <typename T>
        void draggable<T>::drop_text(const acul::string &text)
        {
            if (editing_text())
            {
                _pending_text_commit = true;
                textbox::drop_text(text);
                return;
            }
            T parsed{};
            if (!parse_text_value(text, parsed)) return;
            _pending_text_commit = false;
            set_value_internal(parsed, true);
        }

        template <typename T>
        bool draggable<T>::parse_text_value(const acul::string &input, T &out) const
        {
            const acul::string text = acul::trim(input);
            if (text.empty()) return false;

            f64 parsed = 0.0;
            if (!numeric_expression(text).parse(parsed)) return false;
            const f64 lo = static_cast<f64>(amal::min(_min_value, _max_value));
            const f64 hi = static_cast<f64>(amal::max(_min_value, _max_value));
            out = cast_drag_value<T>(amal::clamp(parsed, lo, hi));
            return true;
        }

        template <typename T>
        bool draggable<T>::should_draw_caret() const
        {
            return has_drag_interaction_flag(_interaction_flags, drag_interaction_text_edit_mode);
        }

        template class draggable<int>;
        template class draggable<f32>;
        template class draggable<f64>;
    } // namespace detail

    drag_int::drag_int(u32 id, int value, int min_value, int max_value, f32 speed, amal::vec2 inline_size,
                       struct widget_flags flags)
        : draggable(id, AUIK_TAG_DRAG_INT, value, min_value, max_value, speed, inline_size, flags)
    {
    }

    drag_int::drag_int(u32 id, struct model_binding *binding, int min_value, int max_value, f32 speed,
                       amal::vec2 inline_size, struct widget_flags flags)
        : draggable(id, AUIK_TAG_DRAG_INT, 0, min_value, max_value, speed, inline_size, flags)
    {
        set_model_binding(binding);
    }

    drag_float::drag_float(u32 id, f32 value, f32 min_value, f32 max_value, f32 speed, amal::vec2 inline_size,
                           struct widget_flags flags)
        : draggable(id, AUIK_TAG_DRAG_FLOAT, value, min_value, max_value, speed, inline_size, flags)
    {
    }

    drag_float::drag_float(u32 id, struct model_binding *binding, f32 min_value, f32 max_value, f32 speed,
                           amal::vec2 inline_size, struct widget_flags flags)
        : draggable(id, AUIK_TAG_DRAG_FLOAT, 0, min_value, max_value, speed, inline_size, flags)
    {
        set_model_binding(binding);
    }

    drag_double::drag_double(u32 id, f64 value, f64 min_value, f64 max_value, f32 speed, amal::vec2 inline_size,
                             struct widget_flags flags)
        : draggable(id, AUIK_TAG_DRAG_DOUBLE, value, min_value, max_value, speed, inline_size, flags)
    {
    }

    drag_double::drag_double(u32 id, struct model_binding *binding, f64 min_value, f64 max_value, f32 speed,
                             amal::vec2 inline_size, struct widget_flags flags)
        : draggable(id, AUIK_TAG_DRAG_DOUBLE, 0.0, min_value, max_value, speed, inline_size, flags)
    {
        set_model_binding(binding);
    }

    namespace
    {
        template <typename T>
        void apply_drag_common_data(detail::draggable<T> *widget, const detail::widget_common_data &common,
                                    u32 style_tag, u32 rect_tag)
        {
            widget->set_style_tag(style_tag);
            widget->set_rect_tag_id(rect_tag);
            detail::apply_widget_common_data(widget, common);
        }

        void write_drag_int(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<drag_int *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->value())
                .write(widget->min_value())
                .write(widget->max_value())
                .write(widget->speed())
                .write(static_cast<u32>(widget->text_flags))
                .write(widget->style_tag());
        }

        umbf::block *read_drag_int(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            int value = 0;
            int min_value = acul::numeric_limits<int>::lowest();
            int max_value = acul::numeric_limits<int>::max();
            f32 speed = 1.0f;
            u32 text_flags_mask = 0u;
            u32 style_tag = AUIK_STYLE_TAG_TEXTBOX;
            stream.read(value).read(min_value).read(max_value).read(speed).read(text_flags_mask).read(style_tag);

            auto *widget = acul::alloc<drag_int>(common.id, value, min_value, max_value, speed, common.inline_size,
                                                 widget_flags(common.widget_flags));
            widget->text_flags = text_flags(text_flags_mask);
            apply_drag_common_data(widget, common, style_tag, AUIK_TAG_DRAG_INT);
            return widget;
        }

        void write_drag_float(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<drag_float *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->value())
                .write(widget->min_value())
                .write(widget->max_value())
                .write(widget->speed())
                .write(static_cast<u32>(widget->text_flags))
                .write(widget->style_tag());
        }

        umbf::block *read_drag_float(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            f32 value = 0.0f;
            f32 min_value = acul::numeric_limits<f32>::lowest();
            f32 max_value = acul::numeric_limits<f32>::max();
            f32 speed = 1.0f;
            u32 text_flags_mask = 0u;
            u32 style_tag = AUIK_STYLE_TAG_TEXTBOX;
            stream.read(value).read(min_value).read(max_value).read(speed).read(text_flags_mask).read(style_tag);

            auto *widget = acul::alloc<drag_float>(common.id, value, min_value, max_value, speed, common.inline_size,
                                                   widget_flags(common.widget_flags));
            widget->text_flags = text_flags(text_flags_mask);
            apply_drag_common_data(widget, common, style_tag, AUIK_TAG_DRAG_FLOAT);
            return widget;
        }

        void write_drag_double(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<drag_double *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->value())
                .write(widget->min_value())
                .write(widget->max_value())
                .write(widget->speed())
                .write(static_cast<u32>(widget->text_flags))
                .write(widget->style_tag());
        }

        umbf::block *read_drag_double(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            f64 value = 0.0;
            f64 min_value = acul::numeric_limits<f64>::lowest();
            f64 max_value = acul::numeric_limits<f64>::max();
            f32 speed = 1.0f;
            u32 text_flags_mask = 0u;
            u32 style_tag = AUIK_STYLE_TAG_TEXTBOX;
            stream.read(value).read(min_value).read(max_value).read(speed).read(text_flags_mask).read(style_tag);

            auto *widget = acul::alloc<drag_double>(common.id, value, min_value, max_value, speed, common.inline_size,
                                                    widget_flags(common.widget_flags));
            widget->text_flags = text_flags(text_flags_mask);
            apply_drag_common_data(widget, common, style_tag, AUIK_TAG_DRAG_DOUBLE);
            return widget;
        }
    } // namespace

    namespace detail
    {
        template <class drag>
        drag_with_affixes<drag>::~drag_with_affixes()
        {
            acul::release(_prefix);
            acul::release(_suffix);
        }

        template <class drag>
        bool drag_with_affixes<drag>::update_locale()
        {
            bool changed = drag::update_locale();
            if (_prefix) changed |= _prefix->update_locale();
            if (_suffix) changed |= _suffix->update_locale();
            return changed;
        }

        template <class drag>
        style_update_flags drag_with_affixes<drag>::update_style()
        {
            auto flags = drag::update_style();
            if (_prefix) flags |= _prefix->update_style_invalidated();
            if (_suffix) flags |= _suffix->update_style_invalidated();
            return flags;
        }

        template <class drag>
        void drag_with_affixes<drag>::reset_draw_records()
        {
            drag::reset_draw_records();
            if (_prefix) _prefix->reset_draw_records();
            if (_suffix) _suffix->reset_draw_records();
        }

        template <class drag>
        void drag_with_affixes<drag>::update_depth(const amal::vec2 &depth_range)
        {
            drag::update_depth(depth_range);
            if (_prefix) _prefix->update_depth(this->_text.depth_range());
            if (_suffix) _suffix->update_depth(this->_text.depth_range());
        }

        template <class drag>
        amal::vec2 drag_with_affixes<drag>::text_horizontal_insets()
        {
            const auto spacing = get_theme()->get_style(this->_style.id).inline_spacing();
            const auto width = [spacing](text *label) -> f32 {
                if (!label || label->str().empty()) return 0.0f;
                label->update_style_invalidated();
                label->update_layout_min_size();
                return label->required_size().x + spacing;
            };
            return {width(_prefix), width(_suffix)};
        }

        template <class drag>
        void drag_with_affixes<drag>::set_affix(text *&affix, string_view text)
        {
            if (!affix && (!text.str || !text.str[0])) return;
            if (!affix)
            {
                affix = acul::alloc<class text>(AUIK_TAG_TEXT, text, amal::vec2 AUIK_SIZE_FIT, widget_flags::visible);
                affix->set_parent(this);
                affix->set_style_tag(AUIK_STYLE_TAG_TEXTBOX_AFFIX);
                affix->invalidate_style();
                affix->update_depth(this->_text.depth_range());
            }
            else affix->set_text(text.str ? text : string_view{""});
            affix->invalidate_layout_measure();
        }

        template <class drag>
        void drag_with_affixes<drag>::set_prefix(string_view text)
        {
            set_affix(_prefix, text);
        }
        template <class drag>
        void drag_with_affixes<drag>::set_suffix(string_view text)
        {
            set_affix(_suffix, text);
        }

        template <class drag>
        void drag_with_affixes<drag>::draw_text_content(draw_ctx &ctx)
        {
            if (!_prefix && !_suffix)
            {
                drag::draw_text_content(ctx);
                return;
            }
            const auto &style = get_theme()->get_style(this->_style.id);
            const f32 inner_right = this->position().x + this->size().x - style.padding().z;
            const auto &layout = this->_text.layout_result();
            const f32 baseline = this->text_baseline();
            auto draw_affix = [&](text *affix, f32 x) {
                draw_ctx affix_ctx = ctx;
                affix_ctx.hit_allowed = false;
                if (ctx.reason & draw_reason_flags::invalidate)
                {
                    affix->draw_local(affix_ctx);
                    return;
                }
                affix->update_layout_min_size();
                const f32 width = affix->required_size().x;
                const bool fits = !affix->str().empty() && x + width <= inner_right;
                if (fits)
                {
                    affix->set_position({x, baseline - affix->layout_result().ascender});
                    affix->set_layout_size({width, this->_content_size.y});
                    affix->set_clip_id(this->clip_id());
                    affix->update_layout(true);
                }
                if (!fits) affix_ctx.reason |= draw_reason_flags::invalidate;
                affix->draw_local(affix_ctx);
            };
            if (_prefix) draw_affix(_prefix, this->position().x + style.padding().x);
            drag::draw_text_content(ctx);
            if (_suffix)
            {
                const f32 text_width = layout.lines.empty() ? 0.0f : layout.lines.front().width;
                draw_affix(_suffix, this->_content_pos.x + amal::min(text_width, this->_content_size.x) +
                                        style.inline_spacing());
            }
        }

        template class drag_with_affixes<drag_int>;
        template class drag_with_affixes<drag_float>;
        template class drag_with_affixes<drag_double>;
    } // namespace detail

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream drag_int{read_drag_int, write_drag_int};
        extern AUIK_EXPORT const umbf::registry::block_stream drag_float{read_drag_float, write_drag_float};
        extern AUIK_EXPORT const umbf::registry::block_stream drag_double{read_drag_double, write_drag_double};
    } // namespace streams
} // namespace auik
