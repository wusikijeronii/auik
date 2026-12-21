#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/detail/atlas.hpp>
#include <auik/detail/context.hpp>
#include <auik/detail/text.hpp>
#include <auik/widgets/image.hpp>
#include <fontconfig/fontconfig.h>
#include <freetype/freetype.h>
#include <harfbuzz/hb-ft.h>
#include <harfbuzz/hb-ot.h>

namespace auik
{
    namespace
    {
        static FT_Int32 to_ft_load_flags(font_load_flags flags)
        {
            return static_cast<FT_Int32>(static_cast<font_load_flags::mask_t>(flags));
        }

        static FT_Render_Mode to_ft_render_mode(font_render_mode mode)
        {
            return static_cast<FT_Render_Mode>(static_cast<u32>(mode));
        }

        static bool decode_utf8_codepoint(const acul::string &text, size_t &offset, u32 &out_codepoint)
        {
            if (offset >= text.size()) return false;
            const auto *src = reinterpret_cast<const u8 *>(text.data());
            const u8 lead = src[offset];
            if (lead < 0x80u)
            {
                out_codepoint = lead;
                ++offset;
                return true;
            }

            auto read_tail = [&](size_t i) -> u8 { return (i < text.size()) ? src[i] : 0xFFu; };
            if ((lead & 0xE0u) == 0xC0u)
            {
                const u8 b1 = read_tail(offset + 1);
                if ((b1 & 0xC0u) != 0x80u) return false;
                out_codepoint = ((lead & 0x1Fu) << 6) | (b1 & 0x3Fu);
                offset += 2;
                return true;
            }
            if ((lead & 0xF0u) == 0xE0u)
            {
                const u8 b1 = read_tail(offset + 1);
                const u8 b2 = read_tail(offset + 2);
                if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u) return false;
                out_codepoint = ((lead & 0x0Fu) << 12) | ((b1 & 0x3Fu) << 6) | (b2 & 0x3Fu);
                offset += 3;
                return true;
            }
            if ((lead & 0xF8u) == 0xF0u)
            {
                const u8 b1 = read_tail(offset + 1);
                const u8 b2 = read_tail(offset + 2);
                const u8 b3 = read_tail(offset + 3);
                if ((b1 & 0xC0u) != 0x80u || (b2 & 0xC0u) != 0x80u || (b3 & 0xC0u) != 0x80u) return false;
                out_codepoint = ((lead & 0x07u) << 18) | ((b1 & 0x3Fu) << 12) | ((b2 & 0x3Fu) << 6) | (b3 & 0x3Fu);
                offset += 4;
                return true;
            }
            return false;
        }

        static bool make_gray_image_from_bitmap(const FT_Bitmap &bitmap, umbf::image2d &dst)
        {
            dst.width = bitmap.width;
            dst.height = bitmap.rows;
            dst.format = {umbf::image_type::uint, 1};
            dst.channels = {"r"};
            const size_t size = static_cast<size_t>(dst.width) * dst.height;
            auto *pixels = acul::mem_allocator<u8>::allocate(size);
            if (!pixels) return false;

            const int pitch = bitmap.pitch >= 0 ? bitmap.pitch : -bitmap.pitch;
            const u8 *src = bitmap.buffer;
            for (u32 y = 0; y < dst.height; ++y)
            {
                const u8 *src_row = (bitmap.pitch >= 0) ? (src + y * pitch) : (src + (dst.height - 1 - y) * pitch);
                u8 *dst_row = pixels + static_cast<size_t>(y) * dst.width;
                for (u32 x = 0; x < dst.width; ++x) dst_row[x] = src_row[x];
            }
            dst.pixels = pixels;
            return true;
        }

        static bool make_mono_image_from_bitmap(const FT_Bitmap &bitmap, umbf::image2d &dst)
        {
            dst.width = bitmap.width;
            dst.height = bitmap.rows;
            dst.format = {umbf::image_type::uint, 1};
            dst.channels = {"r"};
            const size_t size = static_cast<size_t>(dst.width) * dst.height;
            auto *pixels = acul::mem_allocator<u8>::allocate(size);
            if (!pixels) return false;

            const int pitch = bitmap.pitch >= 0 ? bitmap.pitch : -bitmap.pitch;
            const u8 *src = bitmap.buffer;
            for (u32 y = 0; y < dst.height; ++y)
            {
                const u8 *src_row = (bitmap.pitch >= 0) ? (src + y * pitch) : (src + (dst.height - 1 - y) * pitch);
                u8 *dst_row = pixels + static_cast<size_t>(y) * dst.width;
                for (u32 x = 0; x < dst.width; ++x)
                {
                    const u8 bits = src_row[x / 8];
                    dst_row[x] = (bits & (0x80u >> (x & 7u))) ? 0xFFu : 0x00u;
                }
            }
            dst.pixels = pixels;
            return true;
        }

        static bool make_bgra_image_from_bitmap(const FT_Bitmap &bitmap, umbf::image2d &dst)
        {
            dst.width = bitmap.width;
            dst.height = bitmap.rows;
            dst.format = {umbf::image_type::uint, 1};
            dst.channels = {"r"};
            const size_t size = static_cast<size_t>(dst.width) * dst.height;
            auto *pixels = acul::mem_allocator<u8>::allocate(size);
            if (!pixels) return false;

            const int pitch = bitmap.pitch >= 0 ? bitmap.pitch : -bitmap.pitch;
            const u8 *src = bitmap.buffer;
            for (u32 y = 0; y < dst.height; ++y)
            {
                const u8 *src_row = (bitmap.pitch >= 0) ? (src + y * pitch) : (src + (dst.height - 1 - y) * pitch);
                u8 *dst_row = pixels + static_cast<size_t>(y) * dst.width;
                for (u32 x = 0; x < dst.width; ++x)
                {
                    const u8 *bgra = src_row + x * 4;
                    dst_row[x] = bgra[3];
                }
            }
            dst.pixels = pixels;
            return true;
        }

        static bool make_glyph_image(const FT_Bitmap &bitmap, umbf::image2d &dst, bool &colored)
        {
            colored = bitmap.pixel_mode == FT_PIXEL_MODE_BGRA;
            switch (bitmap.pixel_mode)
            {
                case FT_PIXEL_MODE_GRAY:
                    return make_gray_image_from_bitmap(bitmap, dst);
                case FT_PIXEL_MODE_MONO:
                    return make_mono_image_from_bitmap(bitmap, dst);
                case FT_PIXEL_MODE_BGRA:
                    return make_bgra_image_from_bitmap(bitmap, dst);
                default:
                    return false;
            }
        }

        struct prepared_glyph
        {
            u32 size_px = 0;
            u32 glyph_index = 0;
            struct glyph glyph{};
            umbf::image2d image{};
        };

        static bool prepare_glyph(font &font, u32 size_px, u32 glyph_index, u32 codepoint, prepared_glyph &item)
        {
            auto *face = detail::text_font_access::face(font, size_px);
            if (!face || glyph_index == 0) return false;

            auto error = FT_Load_Glyph(face, glyph_index, to_ft_load_flags(font.load_flags()));
            if (error) return false;

            FT_GlyphSlot slot = face->glyph;
            if (slot->format != FT_GLYPH_FORMAT_BITMAP)
            {
                error = FT_Render_Glyph(slot, to_ft_render_mode(font.render_mode()));
                if (error) return false;
            }

            item.size_px = size_px;
            item.glyph_index = glyph_index;
            item.glyph.codepoint = codepoint;
            item.glyph.offset = {slot->bitmap_left, slot->bitmap_top};
            item.glyph.size = {static_cast<i32>(slot->bitmap.width), static_cast<i32>(slot->bitmap.rows)};
            item.glyph.advance_x = static_cast<f32>(slot->advance.x) / 64.0f;
            item.glyph.empty = (item.glyph.size.x == 0 || item.glyph.size.y == 0) ? 1u : 0u;

            bool is_colored = false;
            if (!item.glyph.empty)
            {
                if (!make_glyph_image(slot->bitmap, item.image, is_colored)) return false;
                item.glyph.colored = is_colored ? 1u : 0u;
            }

            return true;
        }

        static bool finalize_prepared_glyphs(acul::vector<prepared_glyph> &prepared)
        {
            if (prepared.empty()) return false;

            acul::vector<umbf::image2d> images;
            acul::vector<size_t> image_to_glyph;
            images.reserve(prepared.size());
            image_to_glyph.reserve(prepared.size());

            auto release_prepared = [&]() {
                for (auto &item : prepared)
                {
                    if (item.image.pixels) acul::release(item.image.pixels);
                    item.image = {};
                }
            };

            for (size_t i = 0; i < prepared.size(); ++i)
            {
                if (prepared[i].glyph.empty) continue;
                images.push_back(prepared[i].image);
                image_to_glyph.push_back(i);
            }

            if (!images.empty())
            {
                acul::vector<detail::atlas_allocation> allocations;
                if (!detail::allocate_atlas_regions(images, allocations) || allocations.size() != images.size())
                {
                    release_prepared();
                    return false;
                }

                for (size_t i = 0; i < allocations.size(); ++i)
                {
                    auto &glyph = prepared[image_to_glyph[i]].glyph;
                    const auto &allocation = allocations[i];
                    glyph.atlas_id = allocation.atlas_id;
                    glyph.texture_id = allocation.texture_id;
                    glyph.pixel_rect = allocation.pixel_rect;
                    glyph.uv_rect = allocation.uv_rect;
                }
            }

            release_prepared();
            return true;
        }

    } // namespace

    font::font(const font_info &info, int face_index) { load(info, face_index); }
    font::font(const acul::string &path, int face_index) { load(path, face_index); }
    font::~font() { clear(); }

    font::font(font &&other) noexcept
        : _info(acul::move(other._info)),
          _face(other._face),
          _hb_face(other._hb_face),
          _face_index(other._face_index),
          _load_flags(other._load_flags),
          _render_mode(other._render_mode),
          _active_size_px(other._active_size_px),
          _sizes(acul::move(other._sizes))
    {
        other._face = nullptr;
        other._hb_face = nullptr;
        other._face_index = 0;
        other._active_size_px = 0;
    }

    font &font::operator=(font &&other) noexcept
    {
        if (this == &other) return *this;

        clear();
        _info = acul::move(other._info);
        _face = other._face;
        _hb_face = other._hb_face;
        _face_index = other._face_index;
        _load_flags = other._load_flags;
        _render_mode = other._render_mode;
        _active_size_px = other._active_size_px;
        _sizes = acul::move(other._sizes);

        other._face = nullptr;
        other._hb_face = nullptr;
        other._face_index = 0;
        other._active_size_px = 0;
        return *this;
    }

    acul::op_result font::load(const font_info &info, int face_index)
    {
        _info = info;
        return load(info.path, face_index);
    }

    acul::op_result font::load(const acul::string &path, int face_index)
    {
        clear();
        if (path.empty()) return {ACUL_OP_INVALID_SIZE, AUIK_OP_DOMAIN, AUIK_OP_CODE_FONT_PATH_EMPTY};
        if (!detail::g_context || !detail::g_context->ft_library)
            return {ACUL_OP_NULLPTR, AUIK_OP_DOMAIN, AUIK_OP_CODE_FREETYPE_NOT_INITIALIZED};

        _face_index = face_index;
        auto error = FT_New_Face(detail::g_context->ft_library, path.c_str(), face_index, &_face);
        if (error)
        {
            clear();
            return {ACUL_OP_READ_ERROR, AUIK_OP_DOMAIN, static_cast<u32>(error)};
        }

        _hb_face = hb_ft_face_create_referenced(_face);
        if (!_hb_face)
        {
            clear();
            return {ACUL_OP_ERROR_GENERIC, AUIK_OP_DOMAIN, AUIK_OP_CODE_HARFBUZZ_FACE_CREATE_ERROR};
        }

        _info.path = path;
        return {ACUL_OP_SUCCESS, AUIK_OP_DOMAIN};
    }

    acul::string font_load_error_message(acul::op_result result)
    {
        if (result.success()) return {};
        if (result.domain_id != AUIK_OP_DOMAIN)
            return acul::format("foreign operation error (domain=0x%04x, state=%u, code=%u)", result.domain_id,
                                result.state, result.code);

        if (result.state == ACUL_OP_READ_ERROR)
        {
            const char *description = FT_Error_String(static_cast<FT_Error>(result.code));
            return acul::format("FT_New_Face failed with code %u%s%s", result.code, description ? ": " : "",
                                description ? description : "");
        }

        switch (result.code)
        {
            case AUIK_OP_CODE_FONT_PATH_EMPTY:
                return "font path is empty";
            case AUIK_OP_CODE_FREETYPE_NOT_INITIALIZED:
                return "free_type library is not initialized";
            case AUIK_OP_CODE_HARFBUZZ_FACE_CREATE_ERROR:
                return "failed to create harf_buzz face";
            case AUIK_OP_CODE_FONT_NOT_REGISTERED:
                return "font face is not registered";
            default:
                return acul::format("font operation failed (state=%u, code=%u)", result.state, result.code);
        }
    }

    void font::clear()
    {
        for (auto &size : _sizes)
            if (size.hb_font) hb_font_destroy(size.hb_font);
        _sizes.clear();
        if (_hb_face)
        {
            hb_face_destroy(_hb_face);
            _hb_face = nullptr;
        }
        if (_face)
        {
            FT_Done_Face(_face);
            _face = nullptr;
        }
        _active_size_px = 0;
        _face_index = 0;
    }

    bool font::ensure_size_px(u32 size_px)
    {
        if (!_face || size_px == 0) return false;
        if (_active_size_px == size_px) return true;
        if (FT_Set_Pixel_Sizes(_face, 0, size_px) != 0) return false;
        _active_size_px = size_px;
        return true;
    }

    u32 font::find_size_id(u32 size_px) const
    {
        for (u32 i = 0; i < _sizes.size(); ++i)
            if (_sizes[i].size_px == size_px) return i;
        return invalid_size_id;
    }

    u32 font::ensure_size_id(u32 size_px)
    {
        if (!_hb_face || size_px == 0) return invalid_size_id;
        const u32 existing = find_size_id(size_px);
        if (existing != invalid_size_id) return existing;

        hb_font_t *hb_font = hb_font_create(_hb_face);
        if (!hb_font) return invalid_size_id;
        hb_ot_font_set_funcs(hb_font);
        const int scale = static_cast<int>(size_px * 64u);
        hb_font_set_scale(hb_font, scale, scale);
        hb_font_set_ppem(hb_font, size_px, size_px);

        font_size_data data{};
        data.size_px = size_px;
        data.hb_font = hb_font;
        _sizes.push_back(acul::move(data));
        return static_cast<u32>(_sizes.size() - 1u);
    }

    glyph_cache *font::find_cache(u32 size_px)
    {
        const u32 id = find_size_id(size_px);
        return id != invalid_size_id ? &_sizes[id].glyphs : nullptr;
    }

    const glyph_cache *font::find_cache(u32 size_px) const
    {
        const u32 id = find_size_id(size_px);
        return id != invalid_size_id ? &_sizes[id].glyphs : nullptr;
    }

    void font::set_load_flags(font_load_flags flags)
    {
        _load_flags = flags;
        for (auto &size : _sizes) size.glyphs.clear();
        _active_size_px = 0;
    }

    void font::add_load_flags(font_load_flags flags)
    {
        _load_flags |= flags;
        for (auto &size : _sizes) size.glyphs.clear();
        _active_size_px = 0;
    }

    void font::remove_load_flags(font_load_flags flags)
    {
        _load_flags &= ~flags;
        for (auto &size : _sizes) size.glyphs.clear();
        _active_size_px = 0;
    }

    void font::set_render_mode(font_render_mode mode)
    {
        _render_mode = mode;
        for (auto &size : _sizes) size.glyphs.clear();
        _active_size_px = 0;
    }

    size_t font::glyph_count() const
    {
        size_t total = 0;
        for (const auto &size : _sizes) total += size.glyphs.size();
        return total;
    }

    bool font::load_glyph(u32 size_px, u32 codepoint)
    {
        acul::vector<u32> codepoints;
        codepoints.push_back(codepoint);
        return load_glyphs(size_px, codepoints);
    }

    bool font::load_glyphs(u32 size_px, const acul::vector<u32> &codepoints)
    {
        if (!_face || size_px == 0 || codepoints.empty()) return false;

        acul::vector<prepared_glyph> prepared;
        bool loaded_any = false;
        const u32 size_id = ensure_size_id(size_px);
        if (size_id == invalid_size_id) return false;
        auto &cache = _sizes[size_id].glyphs;

        auto release_prepared = [&]() {
            for (auto &item : prepared)
            {
                if (item.image.pixels) acul::release(item.image.pixels);
                item.image = {};
            }
        };

        auto is_pending = [&](u32 codepoint) {
            for (const auto &item : prepared)
                if (item.glyph_index == codepoint) return true;
            return false;
        };

        for (u32 codepoint : codepoints)
        {
            if (codepoint > 0x3FFFFFFFu) continue;

            const FT_UInt glyph_index = FT_Get_Char_Index(_face, codepoint);
            if (glyph_index == 0) continue;
            if (cache.find(glyph_index) != cache.end() || is_pending(glyph_index)) continue;

            prepared_glyph item;
            if (!prepare_glyph(*this, size_px, glyph_index, codepoint, item))
            {
                release_prepared();
                return false;
            }

            prepared.push_back(acul::move(item));
        }

        if (prepared.empty()) return false;

        if (!finalize_prepared_glyphs(prepared)) return false;

        for (auto &item : prepared)
        {
            cache[item.glyph_index] = item.glyph;
            loaded_any = true;
        }

        release_prepared();
        return loaded_any;
    }

    bool font::load_glyphs(u32 size_px, const acul::string &utf8_text)
    {
        acul::vector<u32> codepoints;
        size_t offset = 0;
        while (offset < utf8_text.size())
        {
            u32 codepoint = 0;
            const size_t prev = offset;
            if (!decode_utf8_codepoint(utf8_text, offset, codepoint))
            {
                offset = prev + 1;
                continue;
            }
            codepoints.push_back(codepoint);
        }
        return load_glyphs(size_px, codepoints);
    }

    glyph *font::find_glyph(u32 size_px, u32 codepoint)
    {
        if (!_face) return nullptr;
        const u32 glyph_index = FT_Get_Char_Index(_face, codepoint);
        if (glyph_index == 0) return nullptr;
        auto *cache = find_cache(size_px);
        if (!cache) return nullptr;
        auto it = cache->find(glyph_index);
        return it != cache->end() ? &it->second : nullptr;
    }

    const glyph *font::find_glyph(u32 size_px, u32 codepoint) const
    {
        if (!_face) return nullptr;
        const u32 glyph_index = FT_Get_Char_Index(_face, codepoint);
        if (glyph_index == 0) return nullptr;
        auto *cache = find_cache(size_px);
        if (!cache) return nullptr;
        auto it = cache->find(glyph_index);
        return it != cache->end() ? &it->second : nullptr;
    }

    FT_Face detail::text_font_access::face(font &font, u32 size_px)
    {
        if (!font.ensure_size_px(size_px)) return nullptr;
        return font._face;
    }

    hb_font_t *detail::text_font_access::shaping_font(font &font, u32 size_px)
    {
        const u32 id = font.ensure_size_id(size_px);
        return id != font::invalid_size_id ? font._sizes[id].hb_font : nullptr;
    }

    glyph *detail::text_font_access::find_glyph_by_index(font &font, u32 size_px, u32 glyph_index)
    {
        auto *cache = font.find_cache(size_px);
        if (!cache) return nullptr;
        auto it = cache->find(glyph_index);
        return it != cache->end() ? &it->second : nullptr;
    }

    const glyph *detail::text_font_access::find_glyph_by_index(const font &font, u32 size_px, u32 glyph_index)
    {
        auto *cache = font.find_cache(size_px);
        if (!cache) return nullptr;
        auto it = cache->find(glyph_index);
        return it != cache->end() ? &it->second : nullptr;
    }

    bool detail::text_font_access::load_glyph_indices(font &font, u32 size_px, const acul::vector<u32> &glyph_indices)
    {
        if (!font._face || size_px == 0 || glyph_indices.empty()) return false;

        acul::vector<prepared_glyph> prepared;
        prepared.reserve(glyph_indices.size());
        const u32 size_id = font.ensure_size_id(size_px);
        if (size_id == font::invalid_size_id) return false;
        auto &cache = font._sizes[size_id].glyphs;

        auto is_pending = [&](u32 glyph_index) {
            for (const auto &item : prepared)
                if (item.glyph_index == glyph_index) return true;
            return false;
        };

        bool loaded_any = false;
        for (u32 glyph_index : glyph_indices)
        {
            if (glyph_index == 0 || cache.find(glyph_index) != cache.end() || is_pending(glyph_index)) continue;

            prepared_glyph item;
            if (!prepare_glyph(font, size_px, glyph_index, 0, item))
            {
                for (auto &prepared_item : prepared)
                {
                    if (prepared_item.image.pixels) acul::release(prepared_item.image.pixels);
                    prepared_item.image = {};
                }
                return false;
            }
            prepared.push_back(acul::move(item));
        }

        if (prepared.empty()) return false;
        if (!finalize_prepared_glyphs(prepared)) return false;
        for (auto &item : prepared) cache[item.glyph_index] = item.glyph;
        loaded_any = true;
        return loaded_any;
    }

    f32 detail::text_font_access::ascender(font &font, u32 size_px)
    {
        if (!font.ensure_size_px(size_px) || !font._face->size) return 0.0f;
        return static_cast<f32>(font._face->size->metrics.ascender) / 64.0f;
    }

    f32 detail::text_font_access::descender(font &font, u32 size_px)
    {
        if (!font.ensure_size_px(size_px) || !font._face->size) return 0.0f;
        return static_cast<f32>(font._face->size->metrics.descender) / 64.0f;
    }

    f32 detail::text_font_access::line_height(font &font, u32 size_px)
    {
        if (!font.ensure_size_px(size_px) || !font._face->size) return 0.0f;
        const auto &metrics = font._face->size->metrics;
        const FT_Pos glyph_extents = metrics.ascender - metrics.descender;
        return static_cast<f32>(amal::max(metrics.height, glyph_extents)) / 64.0f;
    }

    bool load_fonts(font_registry &fonts, const acul::vector<acul::string> &search_dirs)
    {
        if (!detail::g_context || !detail::g_context->ft_library) return false;
        FcConfig *config = FcInitLoadConfigAndFonts();
        FcPattern *pat = FcPatternCreate();
        FcObjectSet *os = FcObjectSetBuild(FC_FAMILY, FC_WEIGHT, FC_SLANT, FC_FILE, FC_FULLNAME, FC_LANG, (char *)0);
        if (!search_dirs.empty())
            for (auto &path : search_dirs) FcConfigAppFontAddDir(config, (const FcChar8 *)path.c_str());
        FcFontSet *fs = FcFontList(config, pat, os);
        for (int i = 0; fs && i < fs->nfont; ++i)
        {
            FcPattern *font = fs->fonts[i];

            FcChar8 *file, *family, *fullname;
            FcLangSet *languages = nullptr;
            int slant, weight;
            if (FcPatternGetString(font, FC_FILE, 0, &file) == FcResultMatch &&
                FcPatternGetString(font, FC_FAMILY, 0, &family) == FcResultMatch &&
                FcPatternGetString(font, FC_FULLNAME, 0, &fullname) == FcResultMatch &&
                FcPatternGetInteger(font, FC_WEIGHT, 0, &weight) == FcResultMatch &&
                FcPatternGetInteger(font, FC_SLANT, 0, &slant) == FcResultMatch)
            {
                const bool text_font =
                    FcPatternGetLangSet(font, FC_LANG, 0, &languages) == FcResultMatch && languages &&
                    FcLangSetHasLang(languages, reinterpret_cast<const FcChar8 *>("en")) != FcLangDifferentLang;
                fonts.emplace((char *)family, {(char *)file, (char *)fullname, weight, slant, text_font});
            }
        }
        if (fs) FcFontSetDestroy(fs);
        FcObjectSetDestroy(os);
        FcPatternDestroy(pat);
        FcConfigDestroy(config);
        FcFini();
        return true;
    }

    static bool cache_font_icon_glyphs(font &font, const font_icon_glyph_loader &loader)
    {
        if (loader.size == 0u || loader.codepoints.size() != loader.ids.size()) return false;

        auto *face = detail::text_font_access::face(font, loader.size);
        if (!face) return false;

        acul::vector<prepared_glyph> prepared;
        prepared.reserve(loader.codepoints.size());

        auto release_images = [&]() {
            for (auto &item : prepared)
                if (item.image.pixels) acul::release(item.image.pixels);
        };

        for (u32 codepoint : loader.codepoints)
        {
            const u32 glyph_index = FT_Get_Char_Index(face, codepoint);
            prepared_glyph item;
            if (!prepare_glyph(font, loader.size, glyph_index, codepoint, item))
            {
                release_images();
                return false;
            }
            if (item.glyph.empty || !item.image.pixels)
            {
                if (item.image.pixels) acul::release(item.image.pixels);
                release_images();
                return false;
            }
            prepared.push_back(acul::move(item));
        }

        acul::vector<umbf::image2d> images;
        images.reserve(prepared.size());
        for (const auto &item : prepared) images.push_back(item.image);

        acul::vector<detail::atlas_allocation> allocations;
        if (!detail::allocate_atlas_regions(images, allocations) || allocations.size() != loader.ids.size())
        {
            release_images();
            return false;
        }

        for (u32 i = 0; i < loader.ids.size(); ++i)
        {
            const amal::vec2 image_size{static_cast<f32>(prepared[i].image.width),
                                        static_cast<f32>(prepared[i].image.height)};
            auto *image = get_cached_image(loader.ids[i]);
            if (image)
            {
                image->set_texture_id(allocations[i].texture_id);
                image->set_uv_offset(allocations[i].uv_rect.offset);
                image->set_uv_size(allocations[i].uv_rect.size);
                image->set_size(image_size);
                image->set_layout_size(image_size);
            }
            else image = make_image(loader.ids[i], allocations[i].texture_id, image_size, allocations[i].uv_rect);
            if (!image) continue;
            image->set_coverage_mode(true);
            cache_image(loader.ids[i], image);
        }
        release_images();
        return true;
    }

    static bool load_font_info_icon_glyphs(const font_info &font_info, const font_icon_glyph_loader *loader)
    {
        for (auto *node = loader; node; node = node->next)
        {
            font font;
            if (!font.load(font_info.path).success()) return false;
            font.set_load_flags(node->load_flags);
            font.set_render_mode(node->render_mode);
            if (!cache_font_icon_glyphs(font, *node)) return false;
        }
        return true;
    }

    bool load_font_icons(font *font, const font_icon_glyph_loader *loader)
    {
        if (!font || !font->is_loaded() || !loader) return false;
        for (auto *node = loader; node; node = node->next)
        {
            const auto old_load_flags = font->load_flags();
            const auto old_render_mode = font->render_mode();
            font->set_load_flags(node->load_flags);
            font->set_render_mode(node->render_mode);
            const bool loaded = cache_font_icon_glyphs(*font, *node);
            font->set_load_flags(old_load_flags);
            font->set_render_mode(old_render_mode);
            if (!loaded) return false;
        }
        return true;
    }

    bool load_font_icons(const font_registry &fonts, const acul::string &family, const font_icon_glyph_loader *loader)
    {
        if (!loader) return false;
        font_info *font_info = get_font_info_by_family(fonts, family);
        if (!font_info) return false;
        return load_font_info_icon_glyphs(*font_info, loader);
    }

    bool load_remix_icons(const font_registry &fonts, f32 dpi, const font_icon_glyph_loader *next)
    {
        font_info *font_info = get_font_info_by_family(fonts, "remixicon");
        if (!font_info) return false;

        const font_icon_glyph_loader arrows{
            .size = round_font_px(16.0f * dpi),
            .codepoints = {0xEA6Eu, 0xEA4Eu, 0xEA78u},
            .ids = {AUIK_ICON_CHEVRON_RIGHT, AUIK_ICON_CHEVRON_DOWN, AUIK_ICON_CHEVRON_UP},
            .load_flags = font_load_flags::target_light | font_load_flags::no_bitmap,
            .render_mode = font_render_mode::light,
            .next = next};

        const font_icon_glyph_loader menu{
            .size = round_font_px(12.0f * dpi), .codepoints = {0xEF3Bu}, .ids = {AUIK_ICON_MENU}, .next = &arrows};
        const font_icon_glyph_loader defaults{.size = round_font_px(14.0f * dpi),
                                              .codepoints = {0xEB7Bu, 0xEB99u},
                                              .ids = {AUIK_ICON_CHECKMARK, AUIK_ICON_CLOSE},
                                              .next = &menu};
        return load_font_info_icon_glyphs(*font_info, &defaults);
    }
} // namespace auik
