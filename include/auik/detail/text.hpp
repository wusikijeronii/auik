#pragma once

#include <acul/type_traits.hpp>
#include <amal/rect.hpp>
#include <auik/auik.hpp>
#include <auik/pipelines.hpp>
#include "acul/enum.hpp"

namespace auik
{
    enum class text_overflow_mode : u8
    {
        clip,
        ellipsis
    };

    enum class text_wrap_mode : u8
    {
        none,
        word
    };

    enum class text_layout_width_mode : u8
    {
        // measure the full natural text width. this is for dynamic labels that should grow their required width and let
        // a parent container/window decide whether scrolling is needed.
        natural,
        // measure the full natural text width, but treat the widget bounds as a viewport. the owner can move the text
        // with an external x offset and clip it to the viewport; single-line textbox uses this for horizontal caret
        // scroll.
        viewport,
        // constrain layout to max_width/widget bounds. this is for fixed text, wrapping, and ellipsis/truncation.
        bounds
    };

    struct text_layout_flags_scope
    {
        enum enum_type
        {
            none = 0x0,
            ellipsis = 0x1,
            wrap_word = 0x2,
            width_viewport = 0x4,
            width_bounds = 0x8,
            trim_trailing_spaces = 0x10
        };
    };

    ACUL_ENUM_FLAGS(text_layout_flags);

    constexpr inline text_layout_flags default_text_layout_flags()
    {
        return text_layout_flags::ellipsis | text_layout_flags::width_bounds | text_layout_flags::trim_trailing_spaces;
    }

    inline text_layout_flags
    make_text_layout_flags(text_overflow_mode overflow = text_overflow_mode::ellipsis,
                           text_wrap_mode wrap = text_wrap_mode::none,
                           text_layout_width_mode width_mode = text_layout_width_mode::bounds,
                           bool trim_trailing_spaces = true)
    {
        text_layout_flags flags = text_layout_flags::none;
        if (overflow == text_overflow_mode::ellipsis) flags |= text_layout_flags::ellipsis;
        if (wrap == text_wrap_mode::word) flags |= text_layout_flags::wrap_word;
        if (width_mode == text_layout_width_mode::viewport) flags |= text_layout_flags::width_viewport;
        else if (width_mode == text_layout_width_mode::bounds) flags |= text_layout_flags::width_bounds;
        if (trim_trailing_spaces) flags |= text_layout_flags::trim_trailing_spaces;
        return flags;
    }

    constexpr inline text_overflow_mode text_overflow_mode(text_layout_flags flags)
    {
        return flags & text_layout_flags::ellipsis ? text_overflow_mode::ellipsis : text_overflow_mode::clip;
    }

    constexpr inline text_wrap_mode text_wrap_mode(text_layout_flags flags)
    {
        return flags & text_layout_flags::wrap_word ? text_wrap_mode::word : text_wrap_mode::none;
    }

    constexpr inline text_layout_width_mode text_width_mode(text_layout_flags flags)
    {
        if (flags & text_layout_flags::width_bounds) return text_layout_width_mode::bounds;
        if (flags & text_layout_flags::width_viewport) return text_layout_width_mode::viewport;
        return text_layout_width_mode::natural;
    }
} // namespace auik

namespace auik::detail
{
    bool is_utf8_trail(unsigned char ch);
    int next_utf8_index(const acul::string &text, int idx);
    int prev_utf8_index(const acul::string &text, int idx);
    acul::string encode_utf8_codepoint(u32 char_code, text_flags flags);
    u32 decode_utf8_codepoint(const acul::string &text, size_t &idx);
    acul::string filter_text_input(const acul::string &input, text_flags flags, bool allow_newline);

    struct text_layout_config
    {
        f32 max_width = 0.0f;
        u32 max_lines = 0;
        text_layout_flags flags = default_text_layout_flags();
    };

    struct text_render_config
    {
        amal::vec2 origin{0.0f, 0.0f};
        amal::vec2 size{0.0f, 0.0f};
        f32 z_order = 0.0f;
        u16 clip_id = 0xFFFFu;
    };

    struct shaped_glyph
    {
        u32 glyph_index = 0;
        u32 cluster = 0;
        amal::vec2 pen{0.0f, 0.0f};
        amal::rect rect{};
        amal::vec2 advance{0.0f, 0.0f};
        amal::vec2 offset{0.0f, 0.0f};
    };

    struct text_line
    {
        u32 glyph_offset = 0;
        u32 glyph_count = 0;
        size_t text_start = 0;
        size_t text_end = 0;
        f32 width = 0.0f;
    };

    struct text_layout_result
    {
        acul::vector<shaped_glyph> glyphs;
        acul::vector<text_line> lines;
        amal::vec2 size{0.0f, 0.0f};
        f32 ascender = 0.0f;
        f32 descender = 0.0f;
        f32 line_height = 0.0f;
        bool truncated = false;

        void clear()
        {
            glyphs.clear();
            lines.clear();
            size = {0.0f, 0.0f};
            ascender = 0.0f;
            descender = 0.0f;
            line_height = 0.0f;
            truncated = false;
        }
    };

    struct text_font_access
    {
        static FT_Face face(font &font, u32 size_px);
        static hb_font_t *shaping_font(font &font, u32 size_px);
        static glyph *find_glyph_by_index(font &font, u32 size_px, u32 glyph_index);
        static const glyph *find_glyph_by_index(const font &font, u32 size_px, u32 glyph_index);
        static bool load_glyph_indices(font &font, u32 size_px, const acul::vector<u32> &glyph_indices);
        static f32 glyph_advance(font &font, u32 size_px, u32 codepoint);
        static f32 ascender(font &font, u32 size_px);
        static f32 descender(font &font, u32 size_px);
        static f32 line_height(font &font, u32 size_px);
    };

    bool layout_single_line(font &font, u32 size_px, const acul::string &utf8_text, const text_layout_config &config,
                            text_layout_result &out);
    bool layout_multiline(font &font, u32 size_px, const acul::string &utf8_text, const text_layout_config &config,
                          text_layout_result &out);
    bool build_text_instances_from_layout(font &font, u32 size_px, const text_layout_result &layout,
                                          const text_render_config &render_config, u32 tint_color,
                                          acul::vector<textures_instance_data> &out);
    bool build_single_line_instances(font &font, u32 size_px, const acul::string &utf8_text,
                                     const text_layout_config &layout_config, const text_render_config &render_config,
                                     u32 tint_color, acul::vector<textures_instance_data> &out,
                                     text_layout_result *layout_result = nullptr);
    bool build_multiline_instances(font &font, u32 size_px, const acul::string &utf8_text,
                                   const text_layout_config &layout_config, const text_render_config &render_config,
                                   u32 tint_color, acul::vector<textures_instance_data> &out,
                                   text_layout_result *layout_result = nullptr);
} // namespace auik::detail
