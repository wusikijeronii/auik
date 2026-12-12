#pragma once

#include <amal/geometric.hpp>
#include "widget.hpp"

#define AUIK_TAG_LINE_WIDGET 0x8CE9217Du
#define AUIK_TAG_RECT_WIDGET 0xD4816E02u

namespace auik
{
    class line_widget final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT explicit line_widget(u32 id, amal::axis axis, struct widget_flags flags);

        amal::axis axis() const { return _axis; }
        u32 style_tag() const { return _style.tag_id; }
        AUIK_EXPORT void set_style_tag(u32 tag_id);

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        u32 signature() const noexcept override { return AUIK_TAG_LINE_WIDGET; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        amal::axis _axis = amal::axis::x;
        style_selector _style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_SEPARATOR};
        draw_data_id _draw{};
    };

    class AUIK_CLASS_EXPORT rect_widget final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT explicit rect_widget(u32 id, const amal::rect &bounds, struct widget_flags flags);

        u32 style_tag() const { return _style.tag_id; }
        AUIK_EXPORT void set_style_tag(u32 tag_id);

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        u32 signature() const noexcept override { return AUIK_TAG_RECT_WIDGET; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        style_selector _style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_SEPARATOR};
        draw_data_id _draw{};
    };

    inline line_widget *make_line_widget(u32 id, amal::axis axis = amal::axis::x)
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot;
        return acul::alloc<line_widget>(id, axis, widget_flags);
    }

    inline rect_widget *make_rect_widget(u32 id, const amal::rect &bounds = {{0.0f, 0.0f}, AUIK_SIZE_INHERIT})
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot;
        return acul::alloc<rect_widget>(id, bounds, widget_flags);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream line_widget;
        extern AUIK_EXPORT const umbf::registry::block_stream rect_widget;
    } // namespace streams
} // namespace auik
