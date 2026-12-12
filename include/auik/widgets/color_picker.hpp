#pragma once

#include <acul/vector.hpp>
#include "../model.hpp"
#include "../pipelines.hpp"
#include "widget.hpp"

#define AUIK_TAG_CIRCLE_COLOR_PICKER        0xD3C6A92Fu
#define AUIK_TAG_CIRCLE_COLOR_PICKER_GRAB   0x5A9E10C4u
#define AUIK_TAG_GRADIENT_COLOR_PICKER      0x254F849Eu
#define AUIK_TAG_GRADIENT_COLOR_PICKER_GRAB 0x74BAB002u
#define AUIK_TAG_SQUARE_COLOR_PICKER        0x18D73B9Au
#define AUIK_TAG_SQUARE_COLOR_PICKER_GRAB   0x9B41E062u

namespace auik
{
    class circle_color_picker final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT circle_color_picker(u32 id, const amal::vec4 &value, f32 inline_width,
                                        struct widget_flags widget_flags);
        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
        AUIK_EXPORT void on_drag(const amal::vec2 &delta, key_press_state state) override;

        const amal::vec4 &color() const { return _value; }
        f32 hue_deg() const { return _hue_deg; }
        f32 radius_norm() const { return _radius_norm; }
        AUIK_EXPORT void set_color(const amal::vec4 &color);
        AUIK_EXPORT void set_model_binding(struct model_binding *binding);
        AUIK_EXPORT void set_hue_radius(f32 hue_deg, f32 radius_t);
        AUIK_EXPORT bool has_draw_record() const;
        virtual u32 signature() const noexcept override { return AUIK_TAG_CIRCLE_COLOR_PICKER; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        amal::vec4 _value = {1.0f, 1.0f, 1.0f, 1.0f};
        model_binding *_model_binding = nullptr;
        f32 _hue_deg = 0.0f;
        f32 _radius_norm = 0.0f;
        struct layout_cache
        {
            amal::vec2 center{0.0f, 0.0f};
            f32 wheel_radius_outer = 0.0f;
            f32 wheel_radius = 0.0f;
        } _layout{};

        style_selector _grab_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_GRADIENT_SLIDER_GRAB};
        draw_data_id _wheel_draw_id{};
        draw_data_id _grab_draw_id{};
        draw_data_id _grab_back_draw_id{};
        vertex_stream_batch_data _wheel_batch{};
        acul::vector<vertex_stream_vertex> _wheel_vertices;
        acul::vector<vertex_stream_index> _wheel_indices;
        quads_instance_data _grab_visual{};
        quads_instance_data _grab_back_visual{};
        detail::rect_data _grab_hit_rect{};
        amal::vec2 _track_depth_range{0.0f, 1.0f};
        amal::vec2 _grab_depth_range{0.0f, 1.0f};
        bool _cache_valid = false;
        bool _wheel_offset_dirty = false;

        void rebuild_wheel_visual();
        void rebuild_grab_visual();
        void rebuild_cached_visuals();
        void translate_cached_visuals(const amal::vec2 &delta);
        void rebuild_layout_cache();
        void update_value_from_mouse();
        void sync_batch();
        static amal::vec2 resolve_grab_size(const style &grab_style);
    };

    inline circle_color_picker *make_circle_color_picker(u32 id, const amal::vec4 &value = {1.0f, 1.0f, 1.0f, 1.0f},
                                                         f32 inline_width = AUIK_SIZE_X_INHERIT)
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<circle_color_picker>(id, value, inline_width, widget_flags);
    }

    class gradient_color_picker final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT gradient_color_picker(u32 id, const amal::vec4 &value, const amal::vec2 &inline_size,
                                          struct widget_flags widget_flags);

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
        AUIK_EXPORT void on_drag(const amal::vec2 &delta, key_press_state state) override;

        const amal::vec4 &color() const { return _value; }
        f32 hue_deg() const { return _hue_deg; }
        f32 saturation() const { return _saturation; }
        f32 value_norm() const { return _value_norm; }
        AUIK_EXPORT void set_color(const amal::vec4 &color);
        AUIK_EXPORT void set_model_binding(struct model_binding *binding);
        AUIK_EXPORT void set_hsv(f32 hue_deg, f32 saturation, f32 value_t);
        AUIK_EXPORT bool has_draw_record() const;
        virtual u32 signature() const noexcept override { return AUIK_TAG_GRADIENT_COLOR_PICKER; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        amal::vec4 _value = {1.0f, 0.0f, 0.0f, 1.0f};
        model_binding *_model_binding = nullptr;
        f32 _hue_deg = 0.0f;
        f32 _saturation = 1.0f;
        f32 _value_norm = 1.0f;
        amal::rect _gradient_rect{};

        style_selector _grab_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_GRADIENT_SLIDER_GRAB};
        draw_data_id _gradient_draw_id{};
        draw_data_id _grab_draw_id{};
        draw_data_id _grab_back_draw_id{};
        vertex_stream_batch_data _gradient_batch{};
        acul::vector<vertex_stream_vertex> _gradient_vertices;
        acul::vector<vertex_stream_index> _gradient_indices;
        quads_instance_data _grab_visual{};
        quads_instance_data _grab_back_visual{};
        detail::rect_data _grab_hit_rect{};
        amal::vec2 _gradient_depth_range{0.0f, 1.0f};
        amal::vec2 _overlay_depth_range{0.0f, 1.0f};
        amal::vec2 _grab_depth_range{0.0f, 1.0f};
        bool _cache_valid = false;
        bool _gradient_offset_dirty = false;

        void rebuild_gradient_visual();
        void rebuild_grab_visual();
        void rebuild_cached_visuals();
        void translate_cached_visuals(const amal::vec2 &delta);
        void update_value_from_mouse();
        void sync_batch();
        static amal::vec2 resolve_grab_size(const style &grab_style);
    };

    inline gradient_color_picker *make_gradient_color_picker(u32 id, const amal::vec4 &value = {1.0f, 0.0f, 0.0f, 1.0f},
                                                             const amal::vec2 &inline_size = AUIK_SIZE_INHERIT)
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<gradient_color_picker>(id, value, inline_size, widget_flags);
    }

    class square_color_picker final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT square_color_picker(u32 id, const amal::vec4 &value, f32 inline_width,
                                        struct widget_flags widget_flags);
        AUIK_EXPORT ~square_color_picker() override;
        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
        AUIK_EXPORT void on_drag(const amal::vec2 &delta, key_press_state state) override;

        const amal::vec4 &color() const;
        f32 hue_deg() const { return _hue_deg; }
        f32 saturation() const;
        f32 value_norm() const;
        AUIK_EXPORT void set_color(const amal::vec4 &color);
        AUIK_EXPORT void set_model_binding(struct model_binding *binding);
        AUIK_EXPORT void set_hsv(f32 hue_deg, f32 saturation, f32 value_t);
        AUIK_EXPORT bool has_draw_record() const;
        virtual u32 signature() const noexcept override { return AUIK_TAG_SQUARE_COLOR_PICKER; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        enum class active_zone : u8
        {
            none = 0,
            ring,
            square
        };

        gradient_color_picker *_gradient = nullptr;
        model_binding *_model_binding = nullptr;
        f32 _hue_deg = 0.0f;
        struct layout_cache
        {
            amal::vec2 center{0.0f, 0.0f};
            f32 ring_outer_radius = 0.0f;
            f32 ring_inner_radius = 0.0f;
            amal::rect sv_rect{};
        } _layout{};

        style_selector _grab_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_GRADIENT_SLIDER_GRAB};
        draw_data_id _ring_draw_id{};
        draw_data_id _ring_grab_draw_id{};
        draw_data_id _ring_grab_back_draw_id{};
        vertex_stream_batch_data _ring_batch{};
        acul::vector<vertex_stream_vertex> _ring_vertices;
        acul::vector<vertex_stream_index> _ring_indices;
        quads_instance_data _ring_grab_visual{};
        quads_instance_data _ring_grab_back_visual{};
        detail::rect_data _ring_grab_hit_rect{};
        amal::vec2 _ring_depth_range{0.0f, 1.0f};
        amal::vec2 _grab_depth_range{0.0f, 1.0f};
        active_zone _active_zone = active_zone::none;
        bool _cache_valid = false;
        bool _ring_offset_dirty = false;

        void rebuild_layout_geometry();
        void rebuild_ring_visual();
        void rebuild_grab_visual();
        void rebuild_cached_visuals();
        void translate_cached_visuals(const amal::vec2 &delta);
        void update_value_from_mouse();
        void sync_batches();
        active_zone pick_active_zone_from_mouse() const;
        static amal::vec2 resolve_grab_size(const style &grab_style);
    };

    inline square_color_picker *make_square_color_picker(u32 id, const amal::vec4 &value = {1.0f, 1.0f, 1.0f, 1.0f},
                                                         f32 inline_width = AUIK_SIZE_X_INHERIT)
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<square_color_picker>(id, value, inline_width, widget_flags);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream circle_color_picker;
        extern AUIK_EXPORT const umbf::registry::block_stream gradient_color_picker;
        extern AUIK_EXPORT const umbf::registry::block_stream square_color_picker;
    } // namespace streams
} // namespace auik
