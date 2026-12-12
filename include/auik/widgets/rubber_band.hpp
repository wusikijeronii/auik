#pragma once

#include "widget.hpp"

#define AUIK_TAG_RUBBER_BAND 0x46F839BFu

namespace auik
{
    enum class rubber_band_match_mode : u8
    {
        overlap,
        contains
    };

    struct rubber_band_search
    {
        widget **widgets = nullptr;
        u32 count = 0;
        amal::rect rect = {};
        rubber_band_match_mode mode = rubber_band_match_mode::overlap;
    };

    class rubber_band final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT explicit rubber_band(u32 id, struct widget_flags widget_flags = widget_flags::none);

        bool active() const { return _active; }
        bool committed() const { return _committed; }
        const amal::rect &selection_rect() const { return _selection_rect; }
        void clear_commit() { _committed = false; }

        AUIK_EXPORT void filter_elements(rubber_band_search &search) const;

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
        AUIK_EXPORT void on_drag(const amal::vec2 &delta, key_press_state state) override;
        virtual u32 signature() const noexcept override { return AUIK_TAG_RUBBER_BAND; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        static amal::rect make_rect_from_points(const amal::vec2 &a, const amal::vec2 &b);
        bool has_draw_record() const { return _draw_id.render_id != AUIK_INVALID_DRAW_DATA_ID; }
        void update_selection_rect();
        void redraw_band();

        style_selector _style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_RUBBER_BAND};
        draw_data_id _draw_id;
        amal::vec2 _start{0.0f, 0.0f};
        amal::vec2 _end{0.0f, 0.0f};
        amal::rect _selection_rect{};
        bool _active = false;
        bool _committed = false;
    };

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream rubber_band;
    } // namespace streams
} // namespace auik
