#pragma once

#include <acul/memory/alloc.hpp>
#include <amal/geometric.hpp>
#include "../animation.hpp"
#include "../model.hpp"
#include "../pipelines.hpp"
#include "widget.hpp"

#define AUIK_TAG_PROGRESS_BAR 0x243BD97Au

namespace auik
{
    class progress_bar final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT progress_bar(u32 id, f32 value, f32 min_value, f32 max_value, f32 size, amal::axis axis,
                                struct widget_flags widget_flags);
        AUIK_EXPORT progress_bar(u32 id, struct model_binding *binding, f32 min_value, f32 max_value, f32 size, amal::axis axis,
                                struct widget_flags widget_flags);
        AUIK_EXPORT ~progress_bar() override;

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_change(change_event &event) override;

        f32 value() const { return _value; }
        f32 min_value() const { return _min_value; }
        f32 max_value() const { return _max_value; }
        amal::axis axis() const { return _axis; }
        u32 track_style_tag() const { return _track_style.tag_id; }
        u32 active_style_tag() const { return _active_style.tag_id; }
        AUIK_EXPORT void set_value(f32 value);
        AUIK_EXPORT void set_model_binding(struct model_binding *binding);
        AUIK_EXPORT void set_range(f32 min_value, f32 max_value);
        AUIK_EXPORT void set_axis(amal::axis axis);
        AUIK_EXPORT void set_style_tags(u32 track_tag_id, u32 active_tag_id);
        AUIK_EXPORT bool has_draw_record() const;
        u32 signature() const noexcept override { return AUIK_TAG_PROGRESS_BAR; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        f32 _value = 0.0f;
        model_binding *_model_binding = nullptr;
        f32 _min_value = 0.0f;
        f32 _max_value = 1.0f;
        f32 _display_value = 0.0f;
        f32 _change_from_value = 0.0f;
        amal::axis _axis = amal::axis::x;
        style_selector _track_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_PROGRESS_BAR};
        style_selector _active_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_PROGRESS_BAR_ACTIVE};
        draw_data_id _track_draw_id{};
        draw_data_id _active_draw_id{};
        quads_instance_data _track_visual{};
        quads_instance_data _active_visual{};
        amal::rect _track_rect{};
        amal::vec2 _track_depth_range{0.0f, 1.0f};
        amal::vec2 _active_depth_range{0.0f, 1.0f};
        animation_state _animation;

        f32 clamped_value(f32 value) const;
        f32 value_factor(f32 value) const;
        amal::rect resolve_active_rect(f32 factor) const;
        void rebuild_track_visual();
        void rebuild_active_visual(f32 factor);
        void rebuild_cached_visuals();
    };

    inline progress_bar *make_progress_bar(u32 id, f32 value = 0.0f, f32 min_value = 0.0f, f32 max_value = 1.0f,
                                          f32 size = 0.0f, amal::axis axis = amal::axis::x)
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot;
        return acul::alloc<progress_bar>(id, value, min_value, max_value, size, axis, widget_flags);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream progress_bar;
    } // namespace streams
} // namespace auik
