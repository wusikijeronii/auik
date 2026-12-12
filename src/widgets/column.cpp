#include <acul/assert.hpp>
#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/detail/rect.hpp>
#include <auik/widgets/column.hpp>
#include <auik/widgets/containers.hpp>
#include <auik/widgets/detail/draw_cull.hpp>
#include <auik/widgets/text.hpp>
#include "../core/session_stream_utils.hpp"

namespace auik
{
    column::column(u32 id, column_list_type columns, amal::vec2 inline_size, struct widget_flags flags)
        : widget(id, flags, event_flags::none, {{0.0f, 0.0f}, inline_size}, AUIK_TAG_COLUMN),
          _style({theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_COLUMN})
    {
        set_columns(acul::move(columns));
    }

    column::~column()
    {
        if (_model_binding)
        {
            _model_binding->on_records = nullptr;
            detach_model_binding(*_model_binding);
        }
        clear_columns();
    }

    void column::clear_columns()
    {
        for (auto *slot : _columns)
        {
            if (!slot) continue;
            acul::release(slot);
        }
        _columns.clear();
        _column_widths.clear();
    }

    void column::set_model_binding(model_binding *binding, acul::vector<model_field_id> field_ids)
    {
        if (_model_binding)
        {
            _model_binding->on_records = nullptr;
            _model_binding->on_field_change = nullptr;
            detach_model_binding(*_model_binding);
        }
        _model_binding = binding;
        if (!_model_binding) return;

        _model_binding->presenter.field_ids = acul::move(field_ids);
        if (_model_binding->presenter.field_ids.empty()) _model_binding->presenter.field_ids.push_back(1u);
        if (!_model_binding->presenter.present_record)
        {
            _model_binding->presenter.data = nullptr;
            _model_binding->presenter.present_record = present_model_text_record;
        }
        _model_binding->on_records = [this](const model_records_event &) { rebuild_from_model_binding(); };
        _model_binding->on_field_change = [this](model_record_id, model_field_id) { rebuild_from_model_binding(); };
        attach_model_binding(*_model_binding);
        rebuild_model_binding_records(*_model_binding);
        rebuild_from_model_binding();
    }

    void column::set_columns(column_list_type columns)
    {
        clear_columns();
        for (auto &column : columns) add_slot(acul::move(column));
    }

    void column::rebuild_from_model_binding()
    {
        if (!_model_binding || !is_model_binding_valid(*_model_binding))
        {
            set_columns({});
            return;
        }

        auto *model = find_model(_model_binding->db, _model_binding->model_id);
        set_columns({});
        if (model)
        {
            u32 record_index = 0u;
            for (model_record_id record_id : _model_binding->records)
            {
                auto *record = model->find_record(record_id);
                column_type children;
                if (record)
                {
                    const auto &field_ids = _model_binding->presenter.field_ids;
                    acul::vector<class widget *> widgets(field_ids.size(), nullptr);
                    _model_binding->presenter.present_record(_model_binding, *record, record_index, widgets.data(),
                                                             static_cast<u32>(widgets.size()),
                                                             _model_binding->presenter.data);
                    children.reserve(widgets.size());
                    for (auto *widget : widgets)
                        if (widget) children.push_back(widget);
                }
                add_column(acul::move(children));
                ++record_index;
            }
        }
        mark_changed();
    }

    void column::add_column(column_type children) { add_slot(acul::move(children)); }

    void column::add_child(size_t column_index, widget *child, child_layout_flags layout)
    {
        ACUL_ENSURE(column_index < _columns.size() && "column index out of range");
        _columns[column_index]->add_child(child, layout);
    }

    void column::set_child_layout(size_t column_index, size_t row_index, child_layout_flags layout)
    {
        ACUL_ENSURE(column_index < _columns.size() && "column index out of range");
        _columns[column_index]->set_child_layout(row_index, layout);
    }

    const column::column_type &column::column_children(size_t index) const
    {
        static const column_type empty;
        ACUL_ENSURE(index < _columns.size() && "column index out of range", empty);
        return _columns[index]->children;
    }

    column::column_type &column::column_children(size_t index)
    {
        ACUL_REQUIRE(index < _columns.size() && "column index out of range");
        return _columns[index]->children;
    }

    const acul::vector<child_layout_flags> &column::column_layouts(size_t index) const
    {
        static const acul::vector<child_layout_flags> empty;
        ACUL_ENSURE(index < _columns.size() && "column index out of range", empty);
        return _columns[index]->child_layouts();
    }

    ::auik::block *&column::operator[](size_t index)
    {
        ACUL_REQUIRE(index < _columns.size() && "column index out of range");
        return _columns[index];
    }

    const ::auik::block *column::operator[](size_t index) const
    {
        ACUL_ENSURE(index < _columns.size() && "column index out of range", nullptr);
        return _columns[index];
    }

    void column::set_style_tag(u32 tag_id)
    {
        if (_style.tag_id == tag_id) return;
        _style = {theme::STYLE_ID_INVALID, tag_id};
        set_rect_tag_id(tag_id);
    }

    style_update_flags column::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;
        style_update_flags out = resolve_style_selector(_style, id(), parent_id, style_state());
        for (auto *slot : _columns)
        {
            if (!slot || !slot->visible()) continue;
            out |= slot->update_style_invalidated();
        }
        return out;
    }

    void column::update_layout_min_size_force()
    {
        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();
        const f32 spacing = amal::max(style.inline_spacing(), 0.0f);

        _column_widths.clear();
        _column_widths.reserve(_columns.size());
        amal::vec2 content_required{0.0f, 0.0f};
        f32 max_column_width = 0.0f;
        size_t column_count = 0u;
        bool has_column = false;
        for (auto *slot : _columns)
        {
            if (!slot || !slot->visible()) continue;
            if (slot->inline_spacing() != spacing)
            {
                slot->set_inline_spacing(spacing);
                slot->invalidate_layout_measure();
            }
            slot->update_layout_min_size();
            const amal::vec2 slot_required = slot->required_size();
            if (has_column) content_required.x += spacing;
            content_required.x += slot_required.x;
            content_required.y = amal::max(content_required.y, slot_required.y);
            max_column_width = amal::max(max_column_width, slot_required.x);
            _column_widths.push_back(slot_required.x);
            has_column = true;
            ++column_count;
        }
        if (!width_fixed() && column_count > 0u)
            content_required.x =
                max_column_width * static_cast<f32>(column_count) + spacing * static_cast<f32>(column_count - 1u);

        f32 required_width = 0.0f;
        if (size_concrete(style_size().x)) required_width = amal::max(style_size().x, 0.0f);
        else if (!width_fill()) required_width = content_required.x + padding.x + padding.z;
        if (required_width > 0.0f)
            required_width = amal::max(required_width, content_required.x + padding.x + padding.z);

        f32 required_height = 0.0f;
        if (size_concrete(style_size().y)) required_height = amal::max(style_size().y, 0.0f);
        else required_height = content_required.y + padding.y + padding.w;

        set_required_size({required_width + margin.x + margin.z, required_height + margin.y + margin.w});
    }

    void column::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();

        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();
        const f32 spacing = amal::max(style.inline_spacing(), 0.0f);
        const amal::vec2 layout_origin = position();
        const amal::vec2 outer_pos = {layout_origin.x + margin.x, layout_origin.y + margin.y};
        const amal::vec2 required_outer = required_size();
        const amal::vec2 required_inner = {amal::max(required_outer.x - margin.x - margin.z, 0.0f),
                                           amal::max(required_outer.y - margin.y - margin.w, 0.0f)};

        amal::vec2 outer_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                                 amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (!width_fixed())
        {
            if (width_fill())
            {
                if (outer_size.x <= 0.0f) outer_size.x = required_inner.x;
            }
            else outer_size.x = amal::max(outer_size.x, required_inner.x);
        }
        else if (outer_size.x <= 0.0f) outer_size.x = required_inner.x;
        if (outer_size.y <= 0.0f) outer_size.y = required_inner.y;
        if (!height_fixed())
        {
            outer_size.y = amal::max(outer_size.y, required_inner.y);
        }

        set_position(outer_pos);
        set_layout_size(outer_size);
        widget::update_layout(true);
        const amal::vec4 parent_clip = parent() ? parent()->content_clip_rect() : get_main_viewport_rect();
        const amal::vec4 own_rect = {position().x, position().y, size().x, size().y};
        if (parent() && clip_id() == parent()->content_clip_id()) set_clip_id(0xFFFFu);
        ensure_own_clip_rect(detail::intersect_rects(parent_clip, own_rect));

        const amal::vec2 inner_pos = outer_pos + amal::vec2{padding.x, padding.y};
        const amal::vec2 inner_size = {amal::max(outer_size.x - padding.x - padding.z, 0.0f),
                                       amal::max(outer_size.y - padding.y - padding.w, 0.0f)};
        size_t visible_column_count = 0;
        for (auto *slot : _columns)
        {
            if (!slot || !slot->visible()) continue;
            ++visible_column_count;
        }
        const f32 total_spacing =
            visible_column_count > 0 ? spacing * static_cast<f32>(visible_column_count - 1) : 0.0f;
        const f32 stretch_column_width = visible_column_count > 0 ? amal::max(inner_size.x - total_spacing, 0.0f) /
                                                                        static_cast<f32>(visible_column_count)
                                                                  : 0.0f;

        f32 cursor_x = inner_pos.x;
        size_t width_index = 0;
        for (auto *slot : _columns)
        {
            if (!slot || !slot->visible()) continue;
            const f32 column_width = width_fixed()
                                         ? (width_index < _column_widths.size() ? _column_widths[width_index] : 0.0f)
                                         : stretch_column_width;
            slot->set_inline_spacing(spacing);
            slot->set_position({cursor_x, inner_pos.y});
            slot->set_layout_size({column_width, inner_size.y});
            const amal::vec4 own_clip = clip_rect(clip_id());
            const amal::vec4 slot_rect = {slot->position().x, slot->position().y, slot->size().x, slot->size().y};
            if (slot->clip_id() == content_clip_id()) slot->set_clip_id(0xFFFFu);
            slot->ensure_own_clip_rect(detail::intersect_rects(own_clip, slot_rect));
            for (auto *child : slot->children)
            {
                if (!child) continue;
                child->set_clip_id(slot->clip_id());
            }
            slot->update_layout(true);
            cursor_x += column_width + spacing;
            ++width_index;
        }

        update_column_clip_rects();
    }

    void column::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        for (auto *slot : _columns)
        {
            if (!slot) continue;
            slot->translate(delta);
        }
        update_column_clip_rects();
    }

    void column::reset_clip_rect_records()
    {
        widget::reset_clip_rect_records();
        for (auto *slot : _columns)
            if (slot) slot->reset_clip_rect_records();
    }

    void column::rebuild_clip_rects() { update_column_clip_rects(); }

    void column::reset_draw_records()
    {
        for (auto *slot : _columns)
        {
            if (!slot) continue;
            slot->reset_draw_records();
        }
    }

    void column::invalidate_style()
    {
        widget::invalidate_style();
        for (auto *slot : _columns)
            if (slot) slot->invalidate_style();
    }

    bool column::update_locale()
    {
        bool changed = widget::update_locale();
        for (auto *slot : _columns)
            if (slot) changed |= slot->update_locale();
        return changed;
    }

    void column::add_state_flags_inherit(widget_state_flags flags)
    {
        widget::add_state_flags_inherit(flags);
        if ((flags & widget_state_flags::visible) && !visible()) flags &= ~widget_state_flags::visible;
        for (auto *column : _columns)
            if (column) column->add_state_flags_inherit(flags);
    }

    void column::remove_state_flags_inherit(widget_state_flags flags)
    {
        widget::remove_state_flags_inherit(flags);
        for (auto *column : _columns)
            if (column) column->remove_state_flags_inherit(flags);
    }

    void column::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        for (auto *slot : _columns)
        {
            if (!slot || !slot->visible()) continue;
            slot->update_depth(this->depth_range());
        }
    }

    void column::back_hit_depth()
    {
        widget::back_hit_depth();
        for (auto *slot : _columns)
            if (slot) slot->back_hit_depth();
    }

    void column::restore_hit_depth()
    {
        widget::restore_hit_depth();
        for (auto *slot : _columns)
            if (slot) slot->restore_hit_depth();
    }

    void column::draw(draw_ctx &ctx)
    {
        if (!visible() && !(ctx.reason & draw_reason_flags::invalidate)) return;
        const amal::vec4 content_clip = detail::child_culling_rect(*this, ctx);
        for (auto *slot : _columns)
        {
            if (!slot || (!slot->visible() && !(ctx.reason & draw_reason_flags::invalidate))) continue;
            draw_ctx slot_ctx = ctx;
            detail::draw_child_in_clip(slot, slot_ctx, content_clip);
        }
    }

    amal::vec4 column::content_clip_rect() const
    {
        if (clip_id() == 0xFFFFu) return parent() ? parent()->content_clip_rect() : get_main_viewport_rect();
        return clip_rect(content_clip_id());
    }

    void column::on_attach()
    {
        widget::on_attach();
        for (auto *slot : _columns)
        {
            if (!slot) continue;
            if (slot->widget_flags & widget_flags::attachable)
            {
                slot->on_attach();
                continue;
            }
            for (auto *child : slot->children)
                if (child && (child->widget_flags & widget_flags::attachable)) child->on_attach();
        }
    }

    void column::on_detach()
    {
        for (auto *slot : _columns)
        {
            if (!slot) continue;
            if (slot->widget_flags & widget_flags::attachable)
            {
                slot->on_detach();
                continue;
            }
            for (auto *child : slot->children)
                if (child && (child->widget_flags & widget_flags::attachable)) child->on_detach();
        }
        widget::on_detach();
    }

    void column::add_slot(column_type children)
    {
        auto *slot = make_column_block(id());
        slot->set_parent(this);
        slot->set_focus_parent(this);
        for (auto *child : children) slot->add_child(child);
        _columns.push_back(slot);
        _column_widths.push_back(0.0f);
        invalidate_layout_measure();
    }

    void column::update_column_clip_rects()
    {
        const amal::vec4 parent_clip = parent() ? parent()->content_clip_rect() : get_main_viewport_rect();
        const amal::vec4 own_rect = {position().x, position().y, size().x, size().y};
        if (parent() && clip_id() == parent()->content_clip_id()) set_clip_id(0xFFFFu);
        ensure_own_clip_rect(detail::intersect_rects(parent_clip, own_rect));

        const amal::vec4 own_clip = clip_rect(clip_id());
        for (auto *slot : _columns)
        {
            if (!slot) continue;
            const amal::vec4 slot_rect = {slot->position().x, slot->position().y, slot->size().x, slot->size().y};
            if (slot->clip_id() == content_clip_id()) slot->set_clip_id(0xFFFFu);
            slot->ensure_own_clip_rect(detail::intersect_rects(own_clip, slot_rect));
            for (auto *child : slot->children)
            {
                if (!child) continue;
                child->set_clip_id(slot->clip_id());
                child->rebuild_clip_rects();
            }
        }
    }

    namespace
    {
        struct column_child_data
        {
            widget *block = nullptr;
            child_layout_flags layout = default_child_layout_flags();
        };

        using column_data = acul::vector<acul::vector<column_child_data>>;

        column_data collect_column_data(const column &column)
        {
            column_data out;
            for (size_t column_i = 0; column_i < column.column_count(); ++column_i)
            {
                const auto &children = column.column_children(column_i);
                const auto &layouts = column.column_layouts(column_i);

                acul::vector<column_child_data> items;
                for (size_t child_i = 0; child_i < children.size(); ++child_i)
                {
                    auto *child = children[child_i];
                    if (!(child->widget_flags & widget_flags::cache_snapshot)) continue;
                    const child_layout_flags layout =
                        child_i < layouts.size() ? layouts[child_i] : default_child_layout_flags();
                    items.push_back({child, layout});
                }
                if (!items.empty()) out.push_back(acul::move(items));
            }
            return out;
        }

        void write_column(acul::bin_stream &stream, umbf::block *block)
        {
            auto *column = static_cast<class column *>(block);
            detail::write_widget_common_data(stream, *column);
            stream.write(column->style_tag());

            column_data columns = collect_column_data(*column);
            stream.write(static_cast<u32>(columns.size()));
            for (auto &children : columns)
            {
                stream.write(static_cast<u32>(children.size()));
                acul::vector<class widget *> blocks;
                blocks.reserve(children.size());
                for (auto &child : children)
                {
                    stream.write(static_cast<u32>(child.layout));
                    blocks.push_back(child.block);
                }
                stream.write(blocks);
            }
        }

        umbf::block *read_column(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            u32 style_tag = AUIK_STYLE_TAG_COLUMN;
            stream.read(style_tag);

            auto *column = acul::alloc<class column>(common.id, column::column_list_type{}, common.inline_size,
                                                     widget_flags(common.widget_flags));
            column->set_style_tag(style_tag);
            detail::apply_widget_common_data(column, common);

            u32 column_count = 0u;
            stream.read(column_count);
            for (u32 column_i = 0u; column_i < column_count; ++column_i)
            {
                column->add_column();

                u32 child_count = 0u;
                stream.read(child_count);
                acul::vector<child_layout_flags> layouts;
                layouts.reserve(child_count);
                for (u32 child_i = 0u; child_i < child_count; ++child_i)
                {
                    u32 layout = 0u;
                    stream.read(layout);
                    layouts.push_back(child_layout_flags(layout));
                }

                acul::vector<class widget *> children;
                stream.read(children);
                if (children.size() != layouts.size())
                {
                    for (auto *child : children)
                        if (child) acul::release(child);
                    acul::release(column);
                    throw acul::runtime_error("invalid column child count");
                }
                for (u32 child_i = 0u; child_i < child_count; ++child_i)
                {
                    auto *child = children[child_i];
                    if (!child) continue;
                    column->add_child(column_i, child, layouts[child_i]);
                }
            }
            return column;
        }
    } // namespace

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream column{read_column, write_column};
    } // namespace streams

} // namespace auik
