#pragma once

#include <acul/memory/alloc.hpp>
#include "../model.hpp"
#include "../theme.hpp"
#include "widget.hpp"

#define AUIK_TAG_CHECKBOX           0x9224482Cu
#define AUIK_TAG_CHECKBOX_CHECKMARK 0x1F3D44CEu

namespace auik
{
    class checkbox final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT checkbox(u32 id, bool value, struct widget_flags widget_flags);
        AUIK_EXPORT checkbox(u32 id, struct model_binding *binding, struct widget_flags widget_flags);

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
        u32 signature() const noexcept override { return AUIK_TAG_CHECKBOX; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

        bool value() const { return _value; }
        void set_value(bool value) { _value = value; }
        AUIK_EXPORT void sync_value();
        AUIK_EXPORT void set_model_binding(struct model_binding *binding);

    private:
        bool _value = false;
        model_binding *_model_binding = nullptr;
        draw_data_id _box_bg{};
        draw_data_id _checkmark_draw{};
        style_selector _style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_CHECKBOX};
        detail::rect_data _checkmark_rect{};
        amal::rect _box_rect{};
        texture_id _checkmark_texture{};
        amal::rect _checkmark_uv_rect{{0.0f, 0.0f}, {1.0f, 1.0f}};
        amal::vec2 _box_depth_range{0.0f, 1.0f};
        amal::vec2 _content_depth_range{0.0f, 1.0f};
        amal::vec2 _checkmark_size{0.0f, 0.0f};

        void ensure_checkmark_resource();
        void rebuild_checkmark_layout();
        amal::vec2 resolve_box_size(const class style &style) const;
        bool has_draw_record() const;
    };

    inline checkbox *make_checkbox(u32 id, bool value)
    {
        constexpr widget_flags widget_flags = widget_flags::visible | widget_flags::attachable |
                                                 widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<checkbox>(id, value, widget_flags);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream checkbox;
    }
} // namespace auik
