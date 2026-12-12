#pragma once

#include <acul/memory/alloc.hpp>
#include <amal/geometric.hpp>
#include "../theme.hpp"
#include "widget.hpp"

#define AUIK_TAG_SEPARATOR 0x3EF7C2B1u

namespace auik
{
    class separator : public widget
    {
    public:
        AUIK_EXPORT separator(amal::axis axis, struct widget_flags widget_flags = get_default_widget_flags(),
                              u32 style_tag = AUIK_STYLE_TAG_SEPARATOR);

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;

    protected:
        amal::axis _axis = amal::axis::x;
        style_selector _style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_SEPARATOR};
        draw_data_id _line{};
        amal::rect _line_rect{};
    };

    class HSeparator final : public separator
    {
    public:
        AUIK_EXPORT HSeparator(struct widget_flags widget_flags = get_default_widget_flags(),
                               u32 style_tag = AUIK_STYLE_TAG_SEPARATOR)
            : separator(amal::axis::x, widget_flags, style_tag)
        {
        }

        virtual u32 signature() const noexcept override { return AUIK_TAG_SEPARATOR; }
    };

    class VSeparator final : public separator
    {
    public:
        AUIK_EXPORT VSeparator(struct widget_flags widget_flags = get_default_widget_flags(),
                               u32 style_tag = AUIK_STYLE_TAG_SEPARATOR)
            : separator(amal::axis::y, widget_flags, style_tag)
        {
        }

        virtual u32 signature() const noexcept override { return AUIK_TAG_SEPARATOR; }
    };

    inline HSeparator *make_h_separator() { return acul::alloc<HSeparator>(); }

    inline VSeparator *make_v_separator() { return acul::alloc<VSeparator>(); }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream h_separator;
        extern AUIK_EXPORT const umbf::registry::block_stream v_separator;
    } // namespace streams
} // namespace auik
