#pragma once

#include <acul/memory/alloc.hpp>
#include "../model.hpp"
#include "../theme.hpp"
#include "widget.hpp"

#define AUIK_TAG_RADIO_BUTTON           0x4D3217F1u
#define AUIK_TAG_RADIO_BUTTON_INDICATOR 0xFE07F470u

namespace auik
{
    class radio_button final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT radio_button(u32 id, bool value, struct widget_flags widget_flags);
        AUIK_EXPORT radio_button(u32 id, struct model_binding *binding, struct widget_flags widget_flags);

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
        u32 signature() const noexcept override { return AUIK_TAG_RADIO_BUTTON; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

        bool value() const { return _value; }
        AUIK_EXPORT void set_value(bool value);
        AUIK_EXPORT void set_model_binding(struct model_binding *binding);

    private:
        bool _value = false;
        model_binding *_model_binding = nullptr;
        draw_data_id _background_draw{};
        draw_data_id _indicator_draw{};
        style_selector _background_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_RADIO_BUTTON};
        style_selector _indicator_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_RADIO_BUTTON_INDICATOR};
        detail::rect_data _indicator_rect{};
        amal::rect _background_rect{};
        amal::vec2 _background_depth_range{0.0f, 1.0f};
        amal::vec2 _indicator_depth_range{0.0f, 1.0f};

        amal::vec2 resolve_indicator_size(const style &indicator_style) const;
        amal::vec2 resolve_background_size(const style &background_style) const;
        void rebuild_indicator_layout();
        bool has_draw_record() const;
    };

    inline radio_button *make_radio_button(u32 id, bool value)
    {
        constexpr widget_flags widget_flags = widget_flags::visible | widget_flags::attachable |
                                             widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<radio_button>(id, value, widget_flags);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream radio_button;
    }
} // namespace auik
