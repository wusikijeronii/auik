#pragma once

#include <acul/limits.hpp>
#include "textbox.hpp"

#define AUIK_TAG_DRAG_INT                0x000EB95Cu
#define AUIK_TAG_DRAG_FLOAT              0x8054A4DAu
#define AUIK_TAG_DRAG_DOUBLE             0x73F0FEACu
#define AUIK_DRAG_SPEED_DYNAMIC          -1.0f
#define AUIK_DRAG_DISPLAY_PRECISION_AUTO 0xFFu

namespace auik
{
    namespace detail
    {
        template <typename T>
        class draggable : public textbox
        {
        public:
            AUIK_EXPORT draggable(u32 id, u32 tag_id, T value, T min_value, T max_value, f32 speed,
                                  amal::vec2 inline_size, struct widget_flags flags);

            T value() const { return _value; }
            AUIK_EXPORT void set_value(T value);
            T last_value() const { return _last_value; }
            bool is_manual_change() const { return _manual_change; }
            AUIK_EXPORT void set_model_binding(struct model_binding *binding);
            struct model_binding *model_binding() const { return _value_model_binding; }
            void set_speed(f32 value) { _speed = value; }
            f32 speed() const { return _speed; }
            AUIK_EXPORT void set_display_precision(u8 value);
            u8 display_precision() const { return _display_precision; }
            AUIK_EXPORT void set_limits(T min_value, T max_value);
            // Pointer gestures may use a narrower range than typed or bound values.
            void set_drag_limits(T min_value, T max_value)
            {
                _drag_min = min_value;
                _drag_max = max_value;
            }
            T min_value() const { return _min_value; }
            T max_value() const { return _max_value; }
            AUIK_EXPORT void update_layout_min_size_force() override;
            AUIK_EXPORT void update_layout(bool min_size_known) override;
            AUIK_EXPORT void on_focus(bool focused) override;
            AUIK_EXPORT void on_hover(hover_state state) override;
            AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
            AUIK_EXPORT void on_drag(const amal::vec2 &delta, key_press_state state) override;
            AUIK_EXPORT void on_change(change_event &event) override;
            AUIK_EXPORT void on_key(key key, key_press_state state, key_mode mods) override;
            AUIK_EXPORT void on_char_input(u32 char_code, u32 count) override;
            AUIK_EXPORT bool allows_unbounded_drag() const override;

        protected:
            AUIK_NO_EXPORT void sync_text_from_value();
            AUIK_NO_EXPORT bool commit_text_value();
            AUIK_NO_EXPORT void step_value(f64 delta);
            AUIK_EXPORT acul::string format_value(T value) const;
            AUIK_NO_EXPORT void sync_text_presentation_from_value();
            AUIK_EXPORT void drop_text(const acul::string &text) override;
            AUIK_EXPORT bool parse_text_value(const acul::string &input, T &out) const;
            AUIK_EXPORT bool should_draw_caret() const override;
            AUIK_NO_EXPORT bool assign_value(T value, bool manual_change);
            AUIK_EXPORT void set_value_internal(T value, bool manual_change, bool sync_model = true);

            T _value = T(0);
            struct model_binding *_value_model_binding = nullptr;
            T _min_value{};
            T _max_value{};
            T _drag_min = acul::numeric_limits<T>::lowest();
            T _drag_max = acul::numeric_limits<T>::max();
            f32 _speed = 1.0f;
            f64 _drag_origin_value = 0.0;
            f64 _drag_delta_steps = 0.0;
            f64 _drag_value = 0.0;
            f64 _active_speed = 1.0;
            T _last_value{};
            u8 _display_precision = AUIK_DRAG_DISPLAY_PRECISION_AUTO;
            bool _value_text_dirty = true;
            u8 _interaction_flags = 0u;
            bool _pending_text_commit = false;
            bool _manual_change = false;
        };
    } // namespace detail

    class AUIK_CLASS_EXPORT drag_int : public detail::draggable<int>
    {
    public:
        AUIK_EXPORT drag_int(u32 id, int value, int min_value, int max_value, f32 speed, amal::vec2 inline_size,
                             struct widget_flags flags);
        AUIK_EXPORT drag_int(u32 id, struct model_binding *binding, int min_value, int max_value, f32 speed,
                             amal::vec2 inline_size, struct widget_flags flags);

        virtual u32 signature() const noexcept override { return AUIK_TAG_DRAG_INT; }
    };

    class AUIK_CLASS_EXPORT drag_float : public detail::draggable<f32>
    {
    public:
        AUIK_EXPORT drag_float(u32 id, f32 value, f32 min_value, f32 max_value, f32 speed, amal::vec2 inline_size,
                               struct widget_flags flags);
        AUIK_EXPORT drag_float(u32 id, struct model_binding *binding, f32 min_value, f32 max_value, f32 speed,
                               amal::vec2 inline_size, struct widget_flags flags);

        virtual u32 signature() const noexcept override { return AUIK_TAG_DRAG_FLOAT; }
    };

    class AUIK_CLASS_EXPORT drag_double : public detail::draggable<f64>
    {
    public:
        AUIK_EXPORT drag_double(u32 id, f64 value, f64 min_value, f64 max_value, f32 speed, amal::vec2 inline_size,
                                struct widget_flags flags);
        AUIK_EXPORT drag_double(u32 id, struct model_binding *binding, f64 min_value, f64 max_value, f32 speed,
                                amal::vec2 inline_size, struct widget_flags flags);

        virtual u32 signature() const noexcept override { return AUIK_TAG_DRAG_DOUBLE; }
    };

    namespace detail
    {
        template <class drag>
        class drag_with_affixes final : public drag
        {
        public:
            using drag::drag;
            AUIK_EXPORT ~drag_with_affixes() override;

            AUIK_EXPORT void set_prefix(string_view text);
            AUIK_EXPORT void set_suffix(string_view text);
            AUIK_EXPORT bool update_locale() override;
            AUIK_EXPORT style_update_flags update_style() override;
            AUIK_EXPORT void reset_draw_records() override;
            AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;

        protected:
            AUIK_EXPORT amal::vec2 text_horizontal_insets() override;
            AUIK_EXPORT void draw_text_content(draw_ctx &ctx) override;

        private:
            void set_affix(text *&affix, string_view text);

            text *_prefix = nullptr;
            text *_suffix = nullptr;
        };
    } // namespace detail

    using drag_int_ex = detail::drag_with_affixes<drag_int>;
    using drag_float_ex = detail::drag_with_affixes<drag_float>;
    using drag_double_ex = detail::drag_with_affixes<drag_double>;

    inline drag_int *make_drag_int(u32 id, int value, int min_value = acul::numeric_limits<int>::lowest(),
                                   int max_value = acul::numeric_limits<int>::max(), f32 speed = 1.0f,
                                   amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<drag_int>(id, value, min_value, max_value, speed, inline_size,
                                     widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot);
    }

    inline drag_int *make_drag_int(u32 id, struct model_binding *binding,
                                   int min_value = acul::numeric_limits<int>::lowest(),
                                   int max_value = acul::numeric_limits<int>::max(), f32 speed = 1.0f,
                                   amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<drag_int>(id, binding, min_value, max_value, speed, inline_size,
                                     widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot);
    }

    inline drag_float *make_drag_float(u32 id, f32 value, f32 min_value = acul::numeric_limits<f32>::lowest(),
                                       f32 max_value = acul::numeric_limits<f32>::max(), f32 speed = 1.0f,
                                       amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<drag_float>(id, value, min_value, max_value, speed, inline_size,
                                       widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot);
    }

    inline drag_float *make_drag_float(u32 id, struct model_binding *binding,
                                       f32 min_value = acul::numeric_limits<f32>::lowest(),
                                       f32 max_value = acul::numeric_limits<f32>::max(), f32 speed = 1.0f,
                                       amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<drag_float>(id, binding, min_value, max_value, speed, inline_size,
                                       widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot);
    }

    inline drag_double *make_drag_double(u32 id, f64 value, f64 min_value = acul::numeric_limits<f64>::lowest(),
                                         f64 max_value = acul::numeric_limits<f64>::max(), f32 speed = 1.0f,
                                         amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<drag_double>(id, value, min_value, max_value, speed, inline_size,
                                        widget_flags::visible | widget_flags::attachable |
                                            widget_flags::cache_snapshot);
    }

    inline drag_double *make_drag_double(u32 id, struct model_binding *binding,
                                         f64 min_value = acul::numeric_limits<f64>::lowest(),
                                         f64 max_value = acul::numeric_limits<f64>::max(), f32 speed = 1.0f,
                                         amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<drag_double>(id, binding, min_value, max_value, speed, inline_size,
                                        widget_flags::visible | widget_flags::attachable |
                                            widget_flags::cache_snapshot);
    }

    inline drag_int_ex *make_drag_int_ex(u32 id, int value, int min_value = acul::numeric_limits<int>::lowest(),
                                         int max_value = acul::numeric_limits<int>::max(), f32 speed = 1.0f,
                                         amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<drag_int_ex>(id, value, min_value, max_value, speed, inline_size,
                                        widget_flags::visible | widget_flags::attachable);
    }

    inline drag_int_ex *make_drag_int_ex(u32 id, struct model_binding *binding,
                                         int min_value = acul::numeric_limits<int>::lowest(),
                                         int max_value = acul::numeric_limits<int>::max(), f32 speed = 1.0f,
                                         amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<drag_int_ex>(id, binding, min_value, max_value, speed, inline_size,
                                        widget_flags::visible | widget_flags::attachable);
    }

    inline drag_float_ex *make_drag_float_ex(u32 id, f32 value, f32 min_value = acul::numeric_limits<f32>::lowest(),
                                             f32 max_value = acul::numeric_limits<f32>::max(), f32 speed = 1.0f,
                                             amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<drag_float_ex>(id, value, min_value, max_value, speed, inline_size,
                                          widget_flags::visible | widget_flags::attachable);
    }

    inline drag_float_ex *make_drag_float_ex(u32 id, struct model_binding *binding,
                                             f32 min_value = acul::numeric_limits<f32>::lowest(),
                                             f32 max_value = acul::numeric_limits<f32>::max(), f32 speed = 1.0f,
                                             amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<drag_float_ex>(id, binding, min_value, max_value, speed, inline_size,
                                          widget_flags::visible | widget_flags::attachable);
    }

    inline drag_double_ex *make_drag_double_ex(u32 id, f64 value, f64 min_value = acul::numeric_limits<f64>::lowest(),
                                               f64 max_value = acul::numeric_limits<f64>::max(), f32 speed = 1.0f,
                                               amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<drag_double_ex>(id, value, min_value, max_value, speed, inline_size,
                                           widget_flags::visible | widget_flags::attachable);
    }

    inline drag_double_ex *make_drag_double_ex(u32 id, struct model_binding *binding,
                                               f64 min_value = acul::numeric_limits<f64>::lowest(),
                                               f64 max_value = acul::numeric_limits<f64>::max(), f32 speed = 1.0f,
                                               amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<drag_double_ex>(id, binding, min_value, max_value, speed, inline_size,
                                           widget_flags::visible | widget_flags::attachable);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream drag_int;
        extern AUIK_EXPORT const umbf::registry::block_stream drag_float;
        extern AUIK_EXPORT const umbf::registry::block_stream drag_double;
    } // namespace streams
} // namespace auik
