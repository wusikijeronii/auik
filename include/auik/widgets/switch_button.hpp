#pragma once

#include <acul/memory/alloc.hpp>
#include "../model.hpp"
#include "../theme.hpp"
#include "widget.hpp"

#define AUIK_TAG_SWITCH_BUTTON      0x5265F0C2u
#define AUIK_TAG_SWITCH_BUTTON_ON   0x8656429Fu
#define AUIK_TAG_SWITCH_BUTTON_GRAB 0xA20B0D91u

namespace auik
{
    class switch_button final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT switch_button(u32 id, bool value, struct widget_flags widget_flags);
        AUIK_EXPORT switch_button(u32 id, struct model_binding *binding, struct widget_flags widget_flags);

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
        u32 signature() const noexcept override { return AUIK_TAG_SWITCH_BUTTON; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

        bool value() const { return _value; }
        AUIK_EXPORT void set_value(bool value);
        AUIK_EXPORT void set_model_binding(struct model_binding *binding);

    private:
        bool _value = false;
        model_binding *_model_binding = nullptr;
        draw_data_id _track_draw{};
        draw_data_id _grab_draw{};
        style_selector _track_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_SWITCH_BUTTON};
        style_selector _grab_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_SWITCH_BUTTON_GRAB};
        detail::rect_data _grab_rect{};
        amal::rect _track_rect{};
        amal::vec2 _track_depth_range{0.0f, 1.0f};
        amal::vec2 _grab_depth_range{0.0f, 1.0f};

        amal::vec2 resolve_grab_size(const style &grab_style) const;
        amal::vec2 resolve_track_size(const style &track_style, const style &grab_style) const;
        u32 track_rect_tag() const;
        u32 track_style_tag() const;
        void sync_track_tag();
        void rebuild_grab_layout();
        bool has_draw_record() const;
    };

    inline switch_button *make_switch_button(u32 id, bool value)
    {
        constexpr widget_flags widget_flags = widget_flags::visible | widget_flags::attachable |
                                             widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<switch_button>(id, value, widget_flags);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream switch_button;
    }
} // namespace auik
