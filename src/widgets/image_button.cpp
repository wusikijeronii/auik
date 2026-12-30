#include <acul/assert.hpp>
#include <auik/auik.hpp>
#include <auik/detail/depth.hpp>
#include <auik/detail/pixel_snap.hpp>
#include <auik/detail/vertex_draw/quads.hpp>
#include <auik/pipelines.hpp>
#include <auik/post_effects.hpp>
#include <auik/widgets/image_button.hpp>
#include "../core/session_stream_utils.hpp"

namespace auik
{
    namespace
    {
        static bool is_limited_content_axis(f32 size) { return size >= 0.0f; }

        static amal::vec2 fit_image_size(const amal::vec2 &image_size, const amal::vec2 &content_size)
        {
            if (image_size.x <= 0.0f || image_size.y <= 0.0f) return {0.0f, 0.0f};
            f32 scale = 1.0f;
            if (is_limited_content_axis(content_size.x))
                scale = amal::min(scale, amal::max(content_size.x, 0.0f) / image_size.x);
            if (is_limited_content_axis(content_size.y))
                scale = amal::min(scale, amal::max(content_size.y, 0.0f) / image_size.y);
            return {image_size.x * scale, image_size.y * scale};
        }

        static amal::vec2 resolve_image_button_content_size(const amal::vec2 &button_size, const amal::vec4 &padding)
        {
            return {button_size.x >= 0.0f ? amal::max(button_size.x - padding.x - padding.z, 0.0f) : -1.0f,
                    button_size.y >= 0.0f ? amal::max(button_size.y - padding.y - padding.w, 0.0f) : -1.0f};
        }

        static amal::vec2 resolve_image_button_size(const amal::vec2 &style_size, const amal::vec2 &image_size,
                                                    const amal::vec4 &padding)
        {
            amal::vec2 button_size = {size_concrete(style_size.x) ? style_size.x : -1.0f,
                                      size_concrete(style_size.y) ? style_size.y : -1.0f};
            const amal::vec2 fitted_image =
                fit_image_size(image_size, resolve_image_button_content_size(button_size, padding));
            if (button_size.x < 0.0f) button_size.x = fitted_image.x + padding.x + padding.z;
            if (button_size.y < 0.0f) button_size.y = fitted_image.y + padding.y + padding.w;
            return button_size;
        }

        static amal::vec2 align_rect_pos(const amal::vec2 &bounds_pos, const amal::vec2 &bounds_size,
                                         const amal::vec2 &rect_size, child_layout_flags layout)
        {
            amal::vec2 out = bounds_pos;
            const amal::vec2 free_size = {amal::max(bounds_size.x - rect_size.x, 0.0f),
                                          amal::max(bounds_size.y - rect_size.y, 0.0f)};
            if (layout & child_layout_flags::aright) out.x += free_size.x;
            else if (layout & child_layout_flags::hcenter) out.x += free_size.x * 0.5f;

            if (layout & child_layout_flags::bottom) out.y += free_size.y;
            else if (layout & child_layout_flags::vcenter) out.y += free_size.y * 0.5f;
            return out;
        }

        static child_layout_flags resolve_style_align_layout(const class style &style)
        {
            const auto *align = style.align_settings();
            return align ? child_layout_flags(align->flags) : default_child_layout_flags();
        }
    } // namespace

    image_button::image_button(u32 id, struct texture_id texture_id, amal::vec2 image_size, amal::vec2 size,
                               amal::rect uv_rect, struct widget_flags widget_flags, u32 style_tag)
        : widget(id, widget_flags, event_flags::click, {{0.0f, 0.0f}, size}, style_tag),
          _style({theme::STYLE_ID_INVALID, style_tag}),
          _texture_id(texture_id),
          _uv_rect(uv_rect),
          _image_rect(detail::make_rect_data(AUIK_TAG_IMAGE, AUIK_TAG_IMAGE)),
          _image_size(image_size)
    {
    }

    image_button::image_button(u32 id, class image *image, amal::vec2 image_size, amal::vec2 size,
                               struct widget_flags widget_flags, u32 style_tag)
        : image_button(id, AUIK_INVALID_TEXTURE_ID, image_size, size, {{0.0f, 0.0f}, {1.0f, 1.0f}}, widget_flags,
                       style_tag)
    {
        _image = image;
    }

    amal::vec2 image_button::resolve_image_size() const
    {
        amal::vec2 fallback = _image ? _image->size() : amal::vec2{0.0f, 0.0f};
        return {_image_size.x > 0.0f ? _image_size.x : fallback.x, _image_size.y > 0.0f ? _image_size.y : fallback.y};
    }

    texture_id image_button::resolve_texture_id() const { return _image ? _image->texture_id() : _texture_id; }

    amal::rect image_button::resolve_uv_rect() const
    {
        return _image ? amal::rect{_image->uv_offset(), _image->uv_size()} : _uv_rect;
    }

    bool image_button::resolve_coverage_mode() const { return _coverage_mode || (_image && _image->coverage_mode()); }

    void image_button::set_selected(bool selected)
    {
        if (_selected == selected) return;
        _selected = selected;
        mark_changed();
    }

    style_update_flags image_button::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;
        const auto flags = resolve_style_selector(_style, id(), parent_id, style_state());
        apply_style_layout(get_theme()->get_style(_style.id));
        return flags;
    }

    void image_button::update_layout_min_size_force()
    {
        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();
        const amal::vec2 button_size = resolve_image_button_size(style_size(), resolve_image_size(), padding);
        set_required_size({button_size.x + margin.x + margin.z, button_size.y + margin.y + margin.w});
    }

    void image_button::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();

        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();
        const amal::vec2 layout_origin = position();
        const amal::vec2 min_required = {amal::max(required_size().x - margin.x - margin.z, 0.0f),
                                         amal::max(required_size().y - margin.y - margin.w, 0.0f)};

        amal::vec2 widsize = {amal::max(size().x - margin.x - margin.z, 0.0f),
                              amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (width_fill() || width_fixed()) widsize.x = amal::max(widsize.x, min_required.x);
        else widsize.x = min_required.x;
        if (height_fill() || height_fixed()) widsize.y = amal::max(widsize.y, min_required.y);
        else widsize.y = min_required.y;

        const amal::vec2 pos = {layout_origin.x + margin.x, layout_origin.y + margin.y};
        set_position(pos);
        set_layout_size(widsize);
        widget::update_layout(true);
        ACUL_ENSURE(parent() && "image_button must have parent");
        set_clip_id(parent()->content_clip_id());

        const amal::vec2 max_image_size = {amal::max(widsize.x - padding.x - padding.z, 0.0f),
                                           amal::max(widsize.y - padding.y - padding.w, 0.0f)};
        const amal::vec2 image_size = fit_image_size(resolve_image_size(), max_image_size);
        const amal::vec2 padded_image_size = {image_size.x + padding.x + padding.z,
                                              image_size.y + padding.y + padding.w};
        const child_layout_flags image_layout = resolve_style_align_layout(style);
        const amal::vec2 padded_image_pos = align_rect_pos(pos, widsize, padded_image_size, image_layout);
        _image_rect.bounds = {{padded_image_pos.x + padding.x, padded_image_pos.y + padding.y}, image_size};
        // Snapping before rotation shifts the icon relative to its pivot on relayout.
        const auto *effect = get_post_effect();
        if (!effect || effect != get_rotate_post_effect())
            _image_rect.bounds = detail::snap_rect_offset_to_pixel_grid(_image_rect.bounds);
        _image_rect.clip_id = clip_id();
        _image_rect.depth = detail::next_depth(_content_depth_range);
        _image_rect.hit_depth = _image_rect.depth;
    }

    void image_button::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        _image_rect.bounds.offset += delta;
    }

    void image_button::rebuild_clip_rects()
    {
        ACUL_ENSURE(parent() && "image_button must have parent");
        const u16 next_clip_id = parent()->content_clip_id();
        const bool clip_changed = clip_id() != next_clip_id || _image_rect.clip_id != next_clip_id;
        set_clip_id(next_clip_id);
        _image_rect.clip_id = next_clip_id;
        if (!clip_changed) return;
        draw_data_id *hit_ids[] = {&_bg, &_image_draw};
        invalidate_hit_rect_batch(hit_ids, 2);
    }

    void image_button::reset_draw_records()
    {
        _bg = {};
        _image_draw = {};
    }

    void image_button::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        detail::assign_next_depth(this->depth_range(), _content_depth_range);
        _image_rect.depth = detail::next_depth(_content_depth_range);
        _image_rect.hit_depth = _image_rect.depth;
    }

    void image_button::back_hit_depth()
    {
        widget::back_hit_depth();
        _image_rect.hit_depth = rect().hit_depth;
    }

    void image_button::restore_hit_depth()
    {
        widget::restore_hit_depth();
        _image_rect.hit_depth = _image_rect.depth;
    }

    void image_button::draw(draw_ctx &ctx)
    {
        auto *theme = get_theme();
        auto *quads_stream = get_primary_quads_stream();

        quads_instance_data bg_data{};
        bg_data.rect = bounds();
        bg_data.z_order = z_order();
        const auto &style = theme->get_style(_style.id);
        const bool bg_visible = fill_quads_instance_by_style(style, clip_id(), bg_data);
        emit_quads_instance(ctx, quads_stream, _bg, bg_data, rect(), bg_visible, can_emit_hit(ctx));

        auto *textured_quads_stream = get_primary_textured_quads_stream();
        struct texture_id texture_id = resolve_texture_id();
        if (!textured_quads_stream || texture_id.handle == 0) return;
        if ((detail::get_context().dirty_flags & dirty_flags::textures) ||
            texture_id.bind_slot == AUIK_INVALID_DRAW_DATA_ID)
            texture_id.bind_slot = get_texture_bind_slot(texture_id.handle);
        if (texture_id.bind_slot == AUIK_INVALID_DRAW_DATA_ID) return;
        if (!_image) _texture_id.bind_slot = texture_id.bind_slot;
        ACUL_ENSURE(texture_id.bind_slot <= 0xFFFFu && "AUIK image_button texture slot overflow");

        textures_instance_data image_data{};
        image_data.rect = _image_rect.bounds;
        image_data.tint_color = style.text_color();
        image_data.uv_rect = resolve_uv_rect();
        image_data.z_order = _image_rect.depth;
        image_data.texture_id = static_cast<u16>(texture_id.bind_slot);
        image_data.clip_id = clip_id();
        image_data.flags = texture_id.flags | (resolve_coverage_mode() ? AUIK_TEXTURE_INSTANCE_TINT_BIT : 0u);
        emit_context_draw(ctx, textured_quads_stream, _image_draw, &image_data, _image_rect, false);
    }

    void vertex_image_button::draw(draw_ctx &ctx)
    {
        const auto &style = get_theme()->get_style(_style.id);
        _vertices.clear();
        _indices.clear();
        const auto half = size() * .5f;
        detail::append_rounded_quad(_vertices, _indices, position() + half, half, {1.f, 0.f}, style.border_radius(),
                                    z_order(), style.background_color(), clip_id());
        vertex_stream_batch_data bg{_vertices.data(), _indices.data(), u32(_vertices.size()), u32(_indices.size())};
        emit_vertex_stream_batch(ctx, get_primary_vertex_stream(), _bg, bg, rect(), can_emit_hit(ctx), false);

        auto tex = resolve_texture_id();
        if (!tex.handle) return;
        tex.bind_slot = get_texture_bind_slot(tex.handle);
        if (tex.bind_slot == AUIK_INVALID_DRAW_DATA_ID) return;
        const auto uv = resolve_uv_rect();
        constexpr amal::vec2 corners[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        constexpr textured_vertex_stream_index indices[] = {0, 1, 2, 0, 2, 3};
        textured_vertex_stream_vertex vertices[4];
        const bool coverage = resolve_coverage_mode();
        const u32 tint = coverage ? style.text_color() : 0xffffffffu;
        for (u32 i = 0; i < 4; ++i)
            vertices[i] = {_image_rect.bounds.offset + corners[i] * _image_rect.bounds.size,
                           _image_rect.depth,
                           0.f,
                           uv.offset + corners[i] * uv.size,
                           clip_id(),
                           tint};
        textured_vertex_stream_batch_data batch{vertices, indices, 4, 6, tex};
        batch.flags = coverage ? AUIK_TEXTURE_INSTANCE_TINT_BIT : 0u;
        emit_context_draw(ctx, get_primary_textured_vertex_stream(), _image_draw, &batch, _image_rect, false);
    }

    bool image_button::has_draw_record() const
    {
        if (_bg.render_id == AUIK_INVALID_DRAW_DATA_ID) return false;
        if (resolve_texture_id().handle != 0 && _image_draw.render_id == AUIK_INVALID_DRAW_DATA_ID) return false;
        return true;
    }

    namespace
    {
        void write_image_button(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<image_button *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->image_size()).write(widget->coverage_mode()).write(widget->style_tag());
        }

        template <class Button> umbf::block *read_image_button(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            amal::vec2 image_size{};
            bool coverage_mode = false;
            u32 style_tag = AUIK_STYLE_TAG_IMAGE_BUTTON;
            stream.read(image_size).read(coverage_mode).read(style_tag);

            auto *widget = acul::alloc<Button>(common.id, AUIK_INVALID_TEXTURE_ID, image_size, common.inline_size,
                                               amal::rect{{0.0f, 0.0f}, {1.0f, 1.0f}},
                                               widget_flags(common.widget_flags), style_tag);
            widget->set_coverage_mode(coverage_mode);
            detail::apply_widget_common_data(widget, common);
            return widget;
        }
    } // namespace

    image_button *make_close_button(u32 id, u32 style_tag)
    {
        return acul::alloc<image_button>(id, get_cached_image(AUIK_ICON_CLOSE), amal::vec2{},
                                         amal::vec2 AUIK_SIZE_INHERIT, widget_flags::visible | widget_flags::hittable,
                                         style_tag);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream image_button{read_image_button<class image_button>,
                                                                           write_image_button};
        extern AUIK_EXPORT const umbf::registry::block_stream vertex_image_button{
            read_image_button<class vertex_image_button>, write_image_button};
    } // namespace streams
} // namespace auik
