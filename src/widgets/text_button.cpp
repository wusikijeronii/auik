#include <acul/assert.hpp>
#include <auik/auik.hpp>
#include <auik/detail/depth.hpp>
#include <auik/pipelines.hpp>
#include <auik/widgets/text_button.hpp>
#include "../core/session_stream_utils.hpp"

namespace auik
{
    namespace
    {
        amal::vec2 resolve_text_button_title_position(const amal::vec2 &content_pos, const amal::vec2 &content_size,
                                                      const amal::vec2 &text_size, child_layout_flags layout)
        {
            amal::vec2 out = content_pos;
            if (layout & child_layout_flags::aright)
                out.x += amal::floor(amal::max(content_size.x - text_size.x, 0.0f));
            else if (layout & child_layout_flags::hcenter)
                out.x += amal::floor(amal::max(content_size.x - text_size.x, 0.0f) * 0.5f);

            if (layout & child_layout_flags::bottom)
                out.y += amal::floor(amal::max(content_size.y - text_size.y, 0.0f));
            else if (layout & child_layout_flags::vcenter)
                out.y += amal::floor(amal::max(content_size.y - text_size.y, 0.0f) * 0.5f);
            return out;
        }

        child_layout_flags resolve_style_align_layout(const class style &style)
        {
            const auto *align = style.align_settings();
            return align ? child_layout_flags(align->flags) : default_child_layout_flags();
        }
    } // namespace

    style_update_flags text_button::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;
        const auto flags = resolve_style_selector(_style, id(), parent_id, style_state());
        const auto &style = get_theme()->get_style(_style.id);
        apply_style_layout(style);
        _text->update_style_invalidated();
        if (_resolved_text_color != style.text_color())
        {
            _resolved_text_color = style.text_color();
            _text_draw_dirty = true;
        }
        return flags;
    }

    void text_button::update_layout_min_size_force()
    {
        auto *theme = get_theme();
        const auto &style = theme->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();

        _text->update_layout_min_size();
        const amal::vec2 text_size = _text->required_size();

        amal::vec2 min_size = {size_concrete(style_size().x) ? style_size().x : 0.0f,
                               size_concrete(style_size().y) ? style_size().y : 0.0f};
        const f32 content_min_width = text_size.x + padding.x + padding.z;
        const f32 content_min_height = amal::max(style.text_size(), text_size.y) + padding.y + padding.w;
        if (!width_fixed() || width_fill())
        {
            min_size.x = content_min_width;
            min_size.y = content_min_height;
        }
        else
        {
            if (min_size.x <= 0.0f) min_size.x = amal::max(120.0f, content_min_width);
            if (min_size.y <= 0.0f) min_size.y = content_min_height;
        }
        if (min_size.x > 0.0f) min_size.x = amal::max(min_size.x, content_min_width);
        min_size.x = amal::max(min_size.x, style.min_width());
        min_size.y = amal::max(min_size.y, style.min_height());
        set_required_size({min_size.x + margin.x + margin.z, min_size.y + margin.y + margin.w});
    }

    void text_button::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();
        auto *theme = get_theme();
        const auto &style = theme->get_style(_style.id);
        const amal::vec2 layout_origin = position();
        const amal::vec4 margin = style.margin();

        const amal::vec2 min_required = required_size();
        const amal::vec2 min_button = {amal::max(min_required.x - margin.x - margin.z, 0.0f),
                                       amal::max(min_required.y - margin.y - margin.w, 0.0f)};
        amal::vec2 button_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                                  amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (width_fill() || width_fixed()) button_size.x = amal::max(button_size.x, min_button.x);
        else button_size.x = min_button.x;

        if (height_fill() || height_fixed()) button_size.y = amal::max(button_size.y, min_button.y);
        else button_size.y = min_button.y;

        const amal::vec2 pos = {layout_origin.x + margin.x, layout_origin.y + margin.y};
        set_position(pos);
        set_layout_size(button_size);
        widget::update_layout(true);
        ACUL_ENSURE(parent() && "text_button must have parent");
        set_clip_id(parent()->content_clip_id());

        const amal::vec4 padding = style.padding();
        const amal::vec2 content_pos = {pos.x + padding.x, pos.y + padding.y};
        const amal::vec2 content_size = {amal::max(button_size.x - padding.x - padding.z, 0.0f),
                                         amal::max(button_size.y - padding.y - padding.w, 0.0f)};
        const amal::vec2 text_size = _text->required_size();
        const child_layout_flags text_layout = resolve_style_align_layout(style);
        const amal::vec2 text_bounds = {amal::min(text_size.x, content_size.x), text_size.y};
        _text->set_position(resolve_text_button_title_position(content_pos, content_size, text_bounds, text_layout));
        _text->set_layout_size(text_bounds);
        _text->update_layout(true);
    }

    void text_button::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        _text->translate(delta);
    }

    void text_button::reset_draw_records()
    {
        widget::reset_draw_records();
        _bg = {};
        if (_text) _text->reset_draw_records();
        _text_draw_dirty = true;
    }

    void text_button::rebuild_clip_rects()
    {
        ACUL_ENSURE(parent() && "text_button must have parent");
        set_clip_id(parent()->content_clip_id());
        invalidate_hit_rect(_bg);
        _text->set_clip_id(clip_id());
        _text->rebuild_clip_rects();
        _text_draw_dirty = true;
    }

    void text_button::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        amal::vec2 text_range{};
        detail::assign_next_depth(this->depth_range(), text_range);
        _text->update_depth(text_range);
    }

    void text_button::back_hit_depth()
    {
        widget::back_hit_depth();
        _text->back_hit_depth();
    }

    void text_button::restore_hit_depth()
    {
        widget::restore_hit_depth();
        _text->restore_hit_depth();
    }

    void text_button::draw(draw_ctx &ctx)
    {
        auto *theme = get_theme();
        auto *quads_stream = get_primary_quads_stream();

        quads_instance_data bg_data{};
        bg_data.rect = bounds();
        bg_data.z_order = z_order();
        const bool bg_visible = fill_quads_instance_by_style(theme->get_style(_style.id), clip_id(), bg_data);
        emit_quads_instance(ctx, quads_stream, _bg, bg_data, rect(), bg_visible, can_emit_hit(ctx));

        _text->draw_local(ctx);
        _text_draw_dirty = false;
    }

    namespace
    {
        void write_text_button(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<text_button *>(block);
            detail::write_widget_common_data(stream, *widget);
            const bool translated = widget->translated_text();
            const char *literal = translated ? widget->translated_text_literal() : nullptr;
            detail::write_localized_string(stream, translated ? acul::string(literal ? literal : "") : widget->str(),
                                           translated);
            stream.write(widget->style_tag());
        }

        umbf::block *read_text_button(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            const auto text = detail::read_localized_string(stream);
            u32 style_tag = AUIK_STYLE_TAG_TEXT_BUTTON;
            stream.read(style_tag);
            text_button *text_button = acul::alloc<class text_button>(
                common.id, string_view{text.text.c_str(), text.translated}, common.inline_size,
                widget_flags(common.widget_flags), event_flags::none, style_tag);
            detail::apply_widget_common_data(text_button, common);
            return text_button;
        }
    } // namespace

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream text_button{read_text_button, write_text_button};
    } // namespace streams

} // namespace auik
