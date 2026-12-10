#include <auik/auik.hpp>
#include <acul/assert.hpp>
#include <auik/detail/pixel_snap.hpp>
#include <auik/pipelines.hpp>
#include <auik/widgets/checkbox.hpp>
#include <auik/widgets/image.hpp>
#include "../core/session_stream_utils.hpp"

namespace auik
{
    Checkbox::Checkbox(u32 id, bool value, WidgetFlags widget_flags)
        : Widget(id, widget_flags, EventFlagBits::click, {{0.0f, 0.0f}, {0.0f, 0.0f}}, AUIK_STYLE_TAG_CHECKBOX),
          _value(value),
          _checkmark_rect(detail::make_rect_data(AUIK_TAG_CHECKBOX_CHECKMARK, AUIK_TAG_CHECKBOX_CHECKMARK))
    {
        ensure_checkmark_resource();
    }

    void Checkbox::ensure_checkmark_resource()
    {
        if (_checkmark_texture.handle != 0) return;
        auto *cached = get_cached_image(AUIK_ICON_CHECKMARK);
        if (!cached) return;

        _checkmark_texture = cached->texture_id();
        _checkmark_size = cached->size();
        _checkmark_uv_rect = {cached->uv_offset(), cached->uv_size()};
    }

    amal::vec2 Checkbox::resolve_box_size(const Style &style) const
    {
        const amal::vec4 padding = style.padding();
        const amal::vec2 base_size =
            _checkmark_size.x > 0.0f && _checkmark_size.y > 0.0f ? _checkmark_size : amal::vec2{12.0f, 12.0f};
        const f32 side =
            amal::max(amal::max(base_size.x + padding.x + padding.z, base_size.y + padding.y + padding.w), 16.0f);
        return {side, side};
    }

    StyleUpdateFlags Checkbox::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;
        return resolve_style_selector(_style, id(), parent_id, style_state());
    }

    void Checkbox::update_layout_min_size_force()
    {
        ensure_checkmark_resource();

        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec2 box_size = resolve_box_size(style);

        set_required_size({box_size.x + margin.x + margin.z, box_size.y + margin.y + margin.w});
    }

    void Checkbox::rebuild_checkmark_layout()
    {
        if (_checkmark_texture.handle == 0) return;
        const amal::vec2 mark_size = _checkmark_size;
        const amal::vec2 mark_pos = {_box_rect.offset.x + amal::max((_box_rect.size.x - mark_size.x) * 0.5f, 0.0f),
                                     _box_rect.offset.y + amal::max((_box_rect.size.y - mark_size.y) * 0.5f, 0.0f)};
        _checkmark_rect.bounds = {mark_pos, mark_size};
        _checkmark_rect.bounds = detail::snap_rect_offset_to_pixel_grid(_checkmark_rect.bounds);
        _checkmark_rect.clip_id = clip_id();
        _checkmark_rect.depth = next_depth(_content_depth_range);
        _checkmark_rect.hit_depth = _checkmark_rect.depth;
    }

    void Checkbox::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();

        ensure_checkmark_resource();

        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec2 layout_origin = position();
        const amal::vec2 min_required = {amal::max(required_size().x - margin.x - margin.z, 0.0f),
                                         amal::max(required_size().y - margin.y - margin.w, 0.0f)};

        amal::vec2 widget_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                                  amal::max(size().y - margin.y - margin.w, 0.0f)};
        widget_size.x = amal::max(widget_size.x, min_required.x);
        widget_size.y = amal::max(widget_size.y, min_required.y);

        const amal::vec2 pos = {layout_origin.x + margin.x, layout_origin.y + margin.y};
        set_position(pos);
        set_layout_size(widget_size);
        Widget::update_layout(true);
        ACUL_ENSURE(parent() && "Checkbox must have parent");
        set_clip_id(parent()->content_clip_id());

        const amal::vec2 box_size = resolve_box_size(style);
        _box_rect.offset = {pos.x + amal::max((widget_size.x - box_size.x) * 0.5f, 0.0f),
                            pos.y + amal::max((widget_size.y - box_size.y) * 0.5f, 0.0f)};
        _box_rect.size = box_size;

        rebuild_checkmark_layout();
    }

    void Checkbox::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        Widget::translate(delta);
        _box_rect.offset += delta;
        _checkmark_rect.bounds.offset += delta;
    }

    void Checkbox::rebuild_clip_rects()
    {
        ACUL_ENSURE(parent() && "Checkbox must have parent");
        set_clip_id(parent()->content_clip_id());
        DrawDataID *hit_ids[] = {&_box_bg, &_checkmark_draw};
        invalidate_hit_rect_batch(hit_ids, 2);
        _checkmark_rect.clip_id = clip_id();
    }

    void Checkbox::update_depth(const amal::vec2 &depth_range)
    {
        Widget::update_depth(depth_range);
        assign_next_depth(this->depth_range(), _box_depth_range);
        assign_next_depth(_box_depth_range, _content_depth_range);
        _checkmark_rect.depth = next_depth(_content_depth_range);
        _checkmark_rect.hit_depth = _checkmark_rect.depth;
    }

    void Checkbox::back_hit_depth()
    {
        Widget::back_hit_depth();
        _checkmark_rect.hit_depth = get_rect().hit_depth;
    }

    void Checkbox::restore_hit_depth()
    {
        Widget::restore_hit_depth();
        _checkmark_rect.hit_depth = _checkmark_rect.depth;
    }

    void Checkbox::draw(DrawCtx &ctx)
    {
        auto *quads_stream = get_primary_quads_stream();

        QuadsInstanceData box_data{};
        box_data.rect = _box_rect;
        box_data.z_order = next_depth(_box_depth_range);
        const bool box_visible = fill_quads_instance_by_style(get_theme()->get_style(_style.id), clip_id(), box_data);
        auto hit_rect = get_rect();
        hit_rect.bounds = _box_rect;
        emit_quads_instance(ctx, quads_stream, _box_bg, box_data, hit_rect, box_visible, can_emit_hit(ctx));

        ensure_checkmark_resource();
        auto *textured_quads_stream = get_primary_textured_quads_stream();
        if (textured_quads_stream && _checkmark_texture.handle != 0)
        {
            if ((detail::get_context().dirty_flags & DirtyFlagBits::textures) ||
                _checkmark_texture.bind_slot == AUIK_INVALID_DRAW_DATA_ID)
                _checkmark_texture.bind_slot = get_texture_bind_slot(_checkmark_texture.handle);

            if (_checkmark_texture.bind_slot != AUIK_INVALID_DRAW_DATA_ID)
            {
                TexturesInstanceData checkmark_data{};
                checkmark_data.rect = _checkmark_rect.bounds;
                checkmark_data.tint_color = value() ? get_theme()->get_style(_style.id).text_color() : 0;
                checkmark_data.uv_rect = _checkmark_uv_rect;
                checkmark_data.z_order = _checkmark_rect.depth;
                checkmark_data.texture_id = static_cast<u16>(_checkmark_texture.bind_slot);
                checkmark_data.clip_id = clip_id();
                checkmark_data.flags = AUIK_TEXTURE_INSTANCE_TINT_BIT;
                emit_context_draw(ctx, textured_quads_stream, _checkmark_draw, &checkmark_data, _checkmark_rect, false);
            }
        }
    }

    bool Checkbox::has_draw_record() const
    {
        if (_box_bg.render_id == AUIK_INVALID_DRAW_DATA_ID) return false;
        if (_checkmark_texture.handle != 0 && _checkmark_draw.render_id == AUIK_INVALID_DRAW_DATA_ID) return false;
        return true;
    }

    Checkbox::Checkbox(u32 id, ModelBinding *binding, WidgetFlags widget_flags) : Checkbox(id, false, widget_flags)
    {
        set_model_binding(binding);
    }

    void Checkbox::set_model_binding(ModelBinding *binding)
    {
        if (_model_binding) _model_binding->on_field_change = nullptr;
        _model_binding = binding;
        if (!_model_binding) return;
        _model_binding->on_field_change = [this](ModelRecordID, ModelFieldID) {
            bool value = false;
            if (read_model_binding_value(*_model_binding, value) && value != this->value())
            {
                set_value(value);
                sync_value();
            }
        };
        attach_model_binding(*_model_binding);
        bool value = false;
        if (read_model_binding_value(*_model_binding, value) && value != this->value())
        {
            set_value(value);
            sync_value();
        }
    }

    void Checkbox::sync_value()
    {
        if (_style.id == Theme::STYLE_ID_INVALID) return;
        if (!dispatch_change()) redraw_external(has_draw_record());
    }

    void Checkbox::on_click(MouseKey key, KeyPressState state, u32 click_count)
    {
        (void)click_count;
        if (key != MouseKey::left || state != KeyPressState::press) return;
        set_value(!value());
        if (_model_binding) set_model_binding_value<bool>(*_model_binding, _value);
        const bool prevented = dispatch_change();
        if (!prevented)
            add_render_command<detail::ClickEventTraits>(this, [this]() { redraw_external(has_draw_record()); });
    }

    namespace
    {
        void write_checkbox(acul::bin_stream &stream, umbf::Block *block)
        {
            auto *widget = static_cast<Checkbox *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->value());
        }

        umbf::Block *read_checkbox(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            bool value = false;
            stream.read(value);
            auto *checkbox = acul::alloc<Checkbox>(common.id, value, WidgetFlags(common.widget_flags));
            detail::apply_widget_common_data(checkbox, common);
            return checkbox;
        }
    } // namespace

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::BlockStream checkbox{read_checkbox, write_checkbox};
    } // namespace streams

} // namespace auik
