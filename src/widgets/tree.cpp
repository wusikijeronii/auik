#include <acul/algorithm.hpp>
#include <acul/utility.hpp>
#include <amal/trigonometric.hpp>
#include <auik/auik.hpp>
#include <auik/detail/depth.hpp>
#include <auik/detail/rect.hpp>
#include <auik/pipelines.hpp>
#include <auik/post_effects.hpp>
#include <auik/widgets/detail/draw_cull.hpp>
#include <auik/widgets/image.hpp>
#include <auik/widgets/text.hpp>
#include <auik/widgets/tree.hpp>
#include "../core/session_stream_utils.hpp"

#define AUIK_TABLE_TREE_ARROW_ROTATE_DURATION 0.16

namespace auik
{
    struct tree::model_data
    {
        model_binding *binding = nullptr;
        acul::vector<model_record_id> record_ids;
        acul::hashmap<model_record_id, size_t> record_nodes;
        model_field_id parent_field_id = AUIK_TREE_PARENT_FIELD;
    };

    static inline bool valid_tree_rect_size(const amal::vec2 &size) { return size.x > 0.0f && size.y > 0.0f; }

    static inline detail::table_column_layout_settings to_layout_settings(const table_column_settings &settings)
    {
        return {static_cast<u8>(settings.sizing), settings.value, settings.min_width};
    }

    static inline amal::vec2 tree_icon_outer_size(const class style &style, amal::vec2 icon_size)
    {
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();
        return {icon_size.x + margin.x + margin.z + padding.x + padding.z,
                icon_size.y + margin.y + margin.w + padding.y + padding.w};
    }

    static inline f32 tree_arrow_slot_width(const class style &style, amal::vec2 icon_size, f32 fallback)
    {
        return amal::max(fallback, tree_icon_outer_size(style, icon_size).x);
    }

    static inline f32 tree_icon_center_x(f32 slot_x, f32 slot_width, const class style &style)
    {
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();
        const f32 content_x = slot_x + margin.x + padding.x;
        const f32 content_w = amal::max(slot_width - margin.x - margin.z - padding.x - padding.z, 0.0f);
        return content_x + content_w * 0.5f;
    }

    static draw_block *wrap_tree_cell(widget *child)
    {
        auto *cell = acul::alloc<draw_block>(AUIK_TAG_TABLE_CELL, widget_flags::visible, AUIK_STYLE_TAG_TREE_CELL);
        if (child) cell->add_child(child);
        return cell;
    }

    static void attach_tree_cell(draw_block *cell, widget *focus_parent)
    {
        if (!cell) return;
        auto &id_map = detail::get_context().id_map;
        if (cell->widget_flags & widget_flags::attachable)
        {
            const auto current = id_map.find(cell->id());
            if (current == id_map.end() || current->second != cell) cell->on_attach();
            return;
        }
        for (auto *child : cell->children)
        {
            if (!child || !(child->widget_flags & widget_flags::attachable)) continue;
            child->set_focus_parent(focus_parent);
            const auto current = id_map.find(child->id());
            if (current == id_map.end() || current->second != child) child->on_attach();
        }
    }

    static void detach_tree_cell(draw_block *cell)
    {
        if (!cell) return;
        if (cell->widget_flags & widget_flags::attachable)
        {
            cell->on_detach();
            return;
        }
        for (auto *child : cell->children)
            if (child && (child->widget_flags & widget_flags::attachable)) child->on_detach();
    }

    static inline void build_tree_arrow_vertices(textured_vertex_stream_vertex (&vertices)[4],
                                                 const amal::rect &icon_rect, const amal::rect &uv_rect, f32 z,
                                                 u32 clip_id)
    {
        const amal::vec2 min = icon_rect.offset;
        const amal::vec2 max = icon_rect.offset + icon_rect.size;
        const amal::vec2 uv_min = uv_rect.offset;
        const amal::vec2 uv_max = uv_rect.offset + uv_rect.size;
        vertices[0] = {{min.x, min.y}, z, 0.0f, {uv_min.x, uv_min.y}, clip_id};
        vertices[1] = {{max.x, min.y}, z, 0.0f, {uv_max.x, uv_min.y}, clip_id};
        vertices[2] = {{max.x, max.y}, z, 0.0f, {uv_max.x, uv_max.y}, clip_id};
        vertices[3] = {{min.x, max.y}, z, 0.0f, {uv_min.x, uv_max.y}, clip_id};
    }

    static inline bool tree_contains_child(const acul::vector<tree::node> &nodes, size_t parent)
    {
        for (const auto &node : nodes)
            if (node.parent == parent) return true;
        return false;
    }

    static inline bool resolve_tree_icon(u32 icon_id, texture_id &texture, amal::rect &uv_rect, amal::vec2 &size)
    {
        if (auto *cached = get_cached_image(icon_id))
        {
            texture = cached->texture_id();
            uv_rect = {cached->uv_offset(), cached->uv_size()};
            size = cached->size();
            return texture.handle != 0;
        }
        texture = {};
        uv_rect = {{0.0f, 0.0f}, {1.0f, 1.0f}};
        size = {0.0f, 0.0f};
        return false;
    }

    tree::tree(u32 id, amal::vec2 inline_size, struct widget_flags flags, u32 style_tag_id)
        : widget(id, flags, event_flags::click | event_flags::hover | event_flags::drag, {{0.0f, 0.0f}, inline_size},
                 style_tag_id),
          _style({theme::STYLE_ID_INVALID, style_tag_id})
    {
    }

    tree::~tree()
    {
        if (_model_data)
        {
            _model_data->binding->on_records = nullptr;
            _model_data->binding->on_field_change = nullptr;
            _model_data->binding->on_field_change_batch = nullptr;
            detach_model_binding(*_model_data->binding);
            acul::release(_model_data);
        }
        release_arrow_animations();
        clear_cells(false);
        clear_nodes();
    }

    void tree::clear()
    {
        if (_model_data)
        {
            _model_data->record_ids.clear();
            _model_data->record_nodes.clear();
        }
        clear_cells();
        clear_nodes();
        release_arrow_animations();
        rebuild_visible_nodes();
        invalidate_layout();
    }

    void tree::set_model_binding(struct model_binding *binding)
    {
        acul::vector<model_field_id> fields;
        fields.push_back(1u);
        set_model_binding(binding, acul::move(fields), AUIK_TREE_PARENT_FIELD);
    }

    void tree::set_model_binding(model_binding *binding, acul::vector<model_field_id> field_ids,
                                 model_field_id parent_field_id)
    {
        if (_model_data)
        {
            _model_data->binding->on_records = nullptr;
            _model_data->binding->on_field_change = nullptr;
            _model_data->binding->on_field_change_batch = nullptr;
            detach_model_binding(*_model_data->binding);
            acul::release(_model_data);
            _model_data = nullptr;
        }
        if (!binding) return;
        _model_data = acul::alloc<model_data>();
        _model_data->binding = binding;
        _model_data->parent_field_id = parent_field_id;

        binding->presenter.field_ids = acul::move(field_ids);
        if (binding->presenter.field_ids.empty()) binding->presenter.field_ids.push_back(1u);
        if (!binding->presenter.present_record)
        {
            binding->presenter.data = nullptr;
            binding->presenter.present_record = present_model_text_record;
        }
        binding->on_records = [this](const model_records_event &event) { defer_model_records(event); };
        binding->on_field_change = [this](model_record_id record_id, model_field_id field_id) {
            if (_model_data && field_id == _model_data->parent_field_id) defer_model_hierarchy_refresh();
            else defer_model_record_refresh(record_id);
        };
        binding->on_field_change_batch = [this](const model_field_change_batch &batch) {
            if (!_model_data) return;
            bool hierarchy_changed = false;
            for (const auto &change : batch)
            {
                if (change.field_id == _model_data->parent_field_id) hierarchy_changed = true;
            }
            if (hierarchy_changed) defer_model_hierarchy_refresh();
            for (const auto &change : batch)
            {
                if (change.field_id != _model_data->parent_field_id) defer_model_record_refresh(change.record_id);
            }
        };
        attach_model_binding(*binding);
        rebuild_model_binding_records(*binding);
        rebuild_from_model_binding();
    }

    void tree::defer_model_records(model_records_event event)
    {
        if (!_model_data) return;
        auto *expected = _model_data;
        const u32 widget_id = id();
        add_render_command([this, widget_id, expected, event]() {
            if (get_widget_by_id(widget_id) != this || _model_data != expected) return;
            apply_model_records(event);
        });
    }

    void tree::defer_model_record_refresh(model_record_id record_id)
    {
        if (!_model_data || record_id == AUIK_MODEL_RECORD_ID_INVALID) return;
        auto *expected = _model_data;
        const u32 widget_id = id();
        add_render_command([this, widget_id, expected, record_id]() {
            if (get_widget_by_id(widget_id) != this || _model_data != expected) return;
            refresh_model_record(record_id);
        });
    }

    void tree::defer_model_hierarchy_refresh()
    {
        if (!_model_data) return;
        auto *expected = _model_data;
        const u32 widget_id = id();
        add_render_command([this, widget_id, expected]() {
            if (get_widget_by_id(widget_id) != this || _model_data != expected) return;
            refresh_model_hierarchy();
        });
    }

    size_t tree::node_from_widget(const widget *widget) const
    {
        while (widget && widget != this)
        {
            const auto it = _widget_nodes.find(widget);
            if (it != _widget_nodes.end()) return it->second;
            widget = widget->parent();
        }
        return invalid_node;
    }

    size_t tree::node_from_element(element_id element) const { return node_from_widget(element_widget(element)); }

    size_t tree::add_node(draw_block *label, row_type cells, size_t parent)
    {
        if (parent >= _nodes.size()) parent = invalid_node;
        const size_t out = _nodes.size();
        _nodes.push_back({label, parent, true});
        _node_cells.push_back(acul::move(cells));
        rebuild_visible_nodes();
        rebuild_cells();
        invalidate_layout();
        return out;
    }

    void tree::set_node_expanded(size_t node, bool expanded, bool animate)
    {
        if (node >= _nodes.size() || _nodes[node].expanded == expanded || !node_has_children(node)) return;
        _nodes[node].expanded = expanded;
        if (animate) start_arrow_animation(node, expanded);
        rebuild_visible_nodes();
        rebuild_cells();
        invalidate_layout();
    }

    bool tree::node_expanded(size_t node) const { return node < _nodes.size() && _nodes[node].expanded; }

    bool tree::node_has_children(size_t node) const
    {
        if (node >= _nodes.size()) return false;
        return tree_contains_child(_nodes, node);
    }

    void tree::set_alternating_rows(bool value)
    {
        if (alternating_rows() == value) return;
        detail::set_table_flag(_tree_flags, AUIK_TABLE_TREE_FLAG_ALTERNATING_ROWS, value);
        invalidate_layout();
    }

    void tree::set_alternating_row_style_tag(u32 tag_id)
    {
        if (_alternating_row_style.tag_id == tag_id) return;
        _alternating_row_style = {theme::STYLE_ID_INVALID, tag_id};
        invalidate_layout();
    }

    void tree::set_default_column_settings(table_column_settings settings)
    {
        _default_column_settings = settings;
        invalidate_layout();
    }

    void tree::set_column_settings(acul::vector<table_column_settings> settings)
    {
        _column_settings = acul::move(settings);
        invalidate_layout();
    }

    void tree::set_column_settings(size_t column, table_column_settings settings)
    {
        if (column >= _column_settings.size()) _column_settings.resize(column + 1u);
        _column_settings[column] = settings;
        invalidate_layout();
    }

    void tree::clear_column_settings()
    {
        _column_settings.clear();
        detail::set_table_flag(_tree_flags, AUIK_TABLE_TREE_FLAG_COLUMN_SIZE_OVERRIDES, false);
        _size_overrides.clear();
        invalidate_layout();
    }

    void tree::set_column_resizable(bool value)
    {
        if (column_resizable() == value) return;
        detail::set_table_flag(_tree_flags, AUIK_TABLE_TREE_FLAG_COLUMN_RESIZABLE, value);
        invalidate_layout();
    }

    void tree::set_size_overrides(acul::vector<amal::vec2> values, bool column_overrides)
    {
        _size_overrides = acul::move(values);
        detail::set_table_flag(_tree_flags, AUIK_TABLE_TREE_FLAG_COLUMN_SIZE_OVERRIDES, column_overrides);
        invalidate_layout();
    }

    void tree::set_style_tag(u32 tag_id)
    {
        if (_style.tag_id == tag_id) return;
        _style = {theme::STYLE_ID_INVALID, tag_id};
        set_rect_tag_id(tag_id);
        invalidate_layout();
    }

    void tree::set_cell_style_tag(u32 tag_id)
    {
        if (_cell_style.tag_id == tag_id) return;
        _cell_style = {theme::STYLE_ID_INVALID, tag_id};
        sync_cell_parents();
        invalidate_layout();
    }

    void tree::set_line_style_tag(u32 tag_id)
    {
        if (_line_style.tag_id == tag_id) return;
        _line_style = {theme::STYLE_ID_INVALID, tag_id};
        invalidate_layout();
    }

    void tree::set_collapse_icon_style_tag(u32 tag_id)
    {
        if (_collapse_icon_style.tag_id == tag_id) return;
        _collapse_icon_style = {theme::STYLE_ID_INVALID, tag_id};
        invalidate_layout();
    }

    bool tree::is_row_hovered(size_t visible_row) const
    {
        const auto hover = detail::get_context().hover_id;
        return hover.widget_id == id() && hover.tag_id == AUIK_TAG_TABLE_CELL && _column_count > 0u &&
               hover.element_id / _column_count == visible_row;
    }

    bool tree::is_arrow_hovered(size_t node) const
    {
        const auto hover = detail::get_context().hover_id;
        return hover.widget_id == id() && hover.tag_id == AUIK_TAG_TABLE_TREE_ARROW && hover.element_id == node;
    }

    bool tree::is_resize_border_hovered(size_t element_id) const
    {
        const auto hover = detail::get_context().hover_id;
        return hover.widget_id == id() && hover.tag_id == AUIK_TAG_TABLE_RESIZE_BORDER_V &&
               hover.element_id == element_id;
    }

    style_update_flags tree::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;
        const auto transition = detail::get_widget_style_selector_transition(id());
        style_update_flags out = resolve_style_selector(_style, id(), parent_id, style_state());
        out |= resolve_style_selector(_cell_style, _cell_style.tag_id, id(), style_state::normal);
        out |= resolve_style_selector(_alternating_row_style, _alternating_row_style.tag_id, id(), style_state::normal);
        out |= resolve_style_selector(_line_style, _line_style.tag_id, id(), style_state::normal);
        out |= resolve_style_selector(_collapse_icon_style, _collapse_icon_style.tag_id, id(), style_state::normal);
        const auto is_local_element_tag = [this](u32 tag_id) {
            return tag_id == signature() || tag_id == AUIK_TAG_TABLE_CELL || tag_id == AUIK_TAG_TABLE_TREE_ARROW ||
                   tag_id == AUIK_TAG_TABLE_RESIZE_BORDER_V;
        };
        if (is_local_element_tag(transition.prev_id.tag_id) || is_local_element_tag(transition.current_id.tag_id))
            out |= style_update_flags::redraw;
        if (supports_columns())
        {
            out |= resolve_style_selector(_resize_border_style, _resize_border_style.tag_id, id(), style_state::normal);
            out |= update_resize_indicator();
        }
        for (auto &row : _cells)
        {
            for (auto *cell : row)
            {
                if (!cell) continue;
                cell->set_style_state(transition.current_id == cell->rect().id ? transition.current_state
                                                                               : style_state::normal);
                for (auto *child : cell->children)
                {
                    if (child)
                        child->set_style_state(transition.current_id == child->rect().id ? transition.current_state
                                                                                         : style_state::normal);
                }
                out |= cell->update_style_invalidated();
            }
        }
        ensure_arrow_resources();
        return out;
    }

    void tree::update_layout_min_size_force()
    {
        rebuild_visible_nodes();
        ensure_arrow_resources();
        _column_count = resolve_column_count();
        _layout_metrics.assign(amal::max(_column_count, _visible_nodes.size()), {});

        for (size_t row = 0; row < _visible_nodes.size(); ++row)
        {
            const size_t node = _visible_nodes[row];
            if (node_has_children(node))
            {
                amal::vec2 arrow_size = _arrow_size;
                if (arrow_size.y <= 0.0f)
                {
                    const auto &cell_style = get_theme()->get_style(_cell_style.id);
                    arrow_size = {cell_style.text_size(), cell_style.text_size()};
                }
                const auto &icon_style = get_theme()->get_style(_collapse_icon_style.id);
                _layout_metrics[row].y.min_value =
                    amal::max(_layout_metrics[row].y.min_value, tree_icon_outer_size(icon_style, arrow_size).y);
            }
            for (size_t column = 0; column < _column_count; ++column)
            {
                auto *cell = cell_widget(row, column);
                if (!cell) continue;
                // measuring a cell must not perform its positioned layout. in particular,
                // container cells need an assigned clip rect before update_layout().
                cell->update_layout_min_size();
                f32 min_width = cell->required_size().x;
                if (column == 0u)
                {
                    const auto &icon_style = get_theme()->get_style(_collapse_icon_style.id);
                    const size_t depth = node_depth(node);
                    // every level owns one disclosure slot. expandable nodes draw an arrow in it; leaves draw a
                    // branch. keeping the slot for root leaves aligns their content with expandable root nodes.
                    const size_t slot_count = depth + 1u;
                    min_width +=
                        static_cast<f32>(slot_count) * tree_arrow_slot_width(icon_style, _arrow_size, _indent_width);
                }
                _layout_metrics[column].x.min_value = amal::max(_layout_metrics[column].x.min_value, min_width);
                _layout_metrics[row].y.min_value = amal::max(_layout_metrics[row].y.min_value, cell->required_size().y);
            }
            _layout_metrics[row].y.value = _layout_metrics[row].y.min_value;
        }

        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();

        update_column_widths(0.0f);

        f32 content_w = 0.0f;
        for (size_t column = 0; column < _column_count; ++column)
            content_w += amal::max(_layout_metrics[column].x.value, _layout_metrics[column].x.min_value);
        f32 content_h = 0.0f;
        for (size_t row = 0; row < _visible_nodes.size(); ++row) content_h += _layout_metrics[row].y.value;

        const f32 natural_width = content_w + padding.x + padding.z;
        const f32 natural_height = content_h + padding.y + padding.w;
        const f32 required_width =
            supports_columns() ? detail::resolve_table_required_axis(style_size().x, width_fill(), natural_width)
                               : natural_width;
        const f32 required_height =
            supports_columns() ? detail::resolve_table_required_axis(style_size().y, height_fill(), natural_height)
                               : natural_height;

        set_required_size({required_width + margin.x + margin.z, required_height + margin.y + margin.w});
    }

    void tree::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();

        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();
        const amal::vec2 layout_origin = position();
        const amal::vec2 outer_pos = {layout_origin.x + margin.x, layout_origin.y + margin.y};
        const amal::vec2 required_inner = {amal::max(required_size().x - margin.x - margin.z, 0.0f),
                                           amal::max(required_size().y - margin.y - margin.w, 0.0f)};

        amal::vec2 outer_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                                 amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (!supports_columns()) outer_size = required_inner;
        else
        {
            if (!width_fixed()) outer_size.x = amal::max(outer_size.x, required_inner.x);
            else if (outer_size.x <= 0.0f) outer_size.x = required_inner.x;
            if (outer_size.y <= 0.0f) outer_size.y = required_inner.y;
            if (!height_fixed()) outer_size.y = amal::max(outer_size.y, required_inner.y);
        }

        set_position(outer_pos);
        set_layout_size(outer_size);
        widget::update_layout(true);
        rebuild_clip_rects();

        const amal::vec2 inner_pos = outer_pos + amal::vec2{padding.x, padding.y};
        const amal::vec2 inner_size = {amal::max(outer_size.x - padding.x - padding.z, 0.0f),
                                       amal::max(outer_size.y - padding.y - padding.w, 0.0f)};
        update_column_widths(inner_size.x);
        resize_visuals();
        for (size_t index = 0; supports_columns() && index < _resize_border_hit_visuals.size(); ++index)
        {
            _resize_border_hit_visuals[index].rect = detail::make_rect_data(
                id(), AUIK_TAG_TABLE_RESIZE_BORDER_V, {{0.0f, 0.0f}, {0.0f, 0.0f}}, clip_id(),
                detail::next_depth(detail::depth_work_range(depth_range())), 0u, static_cast<u32>(index));
        }
        _tree_line_data.clear();

        acul::vector<f32> node_axis_centers(_nodes.size(), 0.0f);
        acul::vector<f32> node_branch_ends(_nodes.size(), 0.0f);
        acul::vector<bool> node_branch_ends_valid(_nodes.size(), false);
        const auto &line_style = get_theme()->get_style(_line_style.id);
        const amal::vec4 line_margin = line_style.margin();
        const amal::vec4 line_padding = line_style.padding();

        f32 cursor_y = inner_pos.y;
        for (size_t row = 0; row < _visible_nodes.size(); ++row)
        {
            const size_t node = _visible_nodes[row];
            const f32 row_h = _layout_metrics[row].y.value;
            // tree padding is a content inset. alternating rows still span the complete
            // widget width so root insets do not shorten row backgrounds.
            _alt_row_visuals[row].rect = detail::make_rect_data(
                id(), AUIK_STYLE_TAG_TREE_ROW_ALT, {{outer_pos.x, cursor_y}, {outer_size.x, row_h}}, clip_id(),
                detail::next_depth(detail::depth_work_range(depth_range())));

            amal::vec2 tree_icon_size = _arrow_size;
            if (tree_icon_size.y <= 0.0f)
            {
                const auto &cell_style = get_theme()->get_style(_cell_style.id);
                tree_icon_size = {cell_style.text_size(), cell_style.text_size()};
            }
            const auto &icon_style = get_theme()->get_style(_collapse_icon_style.id);
            const f32 arrow_slot_w = tree_arrow_slot_width(icon_style, tree_icon_size, _indent_width);
            const size_t depth = node_depth(node);
            const f32 indent = static_cast<f32>(depth) * arrow_slot_w;
            const f32 nominal_arrow_slot_x = inner_pos.x + indent;
            f32 arrow_center = tree_icon_center_x(nominal_arrow_slot_x, arrow_slot_w, icon_style);
            if (depth > 0u)
            {
                const size_t parent = _nodes[node].parent;
                if (parent < node_branch_ends_valid.size() && node_branch_ends_valid[parent])
                    arrow_center = node_branch_ends[parent];
            }
            const f32 arrow_slot_x = arrow_center - tree_icon_center_x(0.0f, arrow_slot_w, icon_style);
            const f32 label_start_x = arrow_slot_x + arrow_slot_w;
            node_axis_centers[node] = arrow_center;
            _arrow_visuals[row].node = node;
            _arrow_visuals[row].rect = detail::make_rect_data(
                id(), AUIK_TAG_TABLE_TREE_ARROW, {{arrow_slot_x, cursor_y}, {arrow_slot_w, row_h}}, clip_id(),
                detail::next_depth(detail::depth_foreground_range(depth_range())), 0u, static_cast<u32>(node));
            _arrow_visuals[row].icon_center_x = arrow_center;
            _arrow_visuals[row].icon_center_y = cursor_y + row_h * 0.5f;

            f32 cursor_x = inner_pos.x;
            for (size_t column = 0; column < _column_count; ++column)
            {
                const f32 column_w = _layout_metrics[column].x.value;
                auto *cell = cell_widget(row, column);
                if (cell)
                {
                    f32 left_offset = 0.0f;
                    if (column == 0u) left_offset = label_start_x - inner_pos.x;
                    cell->set_content_padding({left_offset, 0.0f, 0.0f, 0.0f});
                    cell->set_position({cursor_x, cursor_y});
                    cell->set_layout_size({column_w, row_h});
                    cell->update_layout(true);
                    if (column == 0u)
                        _arrow_visuals[row].icon_center_y = cell->bounds().offset.y + cell->bounds().size.y * 0.5f;
                }
                cursor_x += column_w;
            }

            // left padding advances the child hierarchy axis into the first cell. right margin only shortens the
            // visible horizontal connector, so its gap does not also change the indentation of descendants.
            node_branch_ends[node] = label_start_x + line_padding.x;
            node_branch_ends_valid[node] = true;
            const f32 line_thickness = amal::max(amal::round(line_style.border_thickness()), 1.0f);
            const f32 half_line = line_thickness * 0.5f;
            const f32 row_mid_y = amal::round(_arrow_visuals[row].icon_center_y);
            const f32 connector_gap = 2.0f;
            auto add_line = [&](amal::rect rect) {
                rect.offset.x = amal::round(rect.offset.x);
                rect.offset.y = amal::round(rect.offset.y);
                rect.size.x = amal::round(rect.size.x);
                rect.size.y = amal::round(rect.size.y);
                if (!valid_tree_rect_size(rect.size)) return;
                quads_instance_data line{};
                line.rect = rect;
                _tree_line_data.push_back(line);
            };
            // continue the vertical guides of ancestor levels which still have following siblings.
            for (size_t level = 0u; level < depth; ++level)
            {
                const size_t level_node = node_ancestor_at_depth(node, level);
                if (level_node >= _nodes.size() || node_is_last_sibling(level_node)) continue;
                const f32 line_center_x = node_axis_centers[level_node];
                const f32 line_x = amal::round(line_center_x - half_line);
                add_line({{line_x, amal::round(cursor_y)}, {line_thickness, amal::round(row_h)}});
            }

            // the current level enters the row through the disclosure slot.
            const f32 own_axis = node_axis_centers[node];
            const f32 own_line_x = amal::round(own_axis - half_line);
            const f32 branch_y = amal::round(row_mid_y - half_line);
            const f32 own_bottom =
                node_is_last_sibling(node) ? branch_y + line_thickness : amal::round(cursor_y + row_h);
            if (node_has_children(node))
            {
                const f32 arrow_h = amal::min(tree_icon_outer_size(icon_style, tree_icon_size).y, row_h);
                const f32 arrow_top = amal::round(row_mid_y - arrow_h * 0.5f - connector_gap);
                const f32 arrow_bottom = amal::round(row_mid_y + arrow_h * 0.5f + connector_gap);
                const f32 row_top = amal::round(cursor_y);
                add_line({{own_line_x, row_top},
                          {line_thickness, amal::max(amal::min(arrow_top, own_bottom) - row_top, 0.0f)}});
                if (!node_is_last_sibling(node))
                    add_line(
                        {{own_line_x, arrow_bottom}, {line_thickness, amal::max(own_bottom - arrow_bottom, 0.0f)}});
            }
            else
            {
                add_line({{own_line_x, amal::round(cursor_y)},
                          {line_thickness, amal::max(own_bottom - amal::round(cursor_y), 0.0f)}});
                const f32 branch_origin = amal::round(own_axis + line_margin.x);
                const f32 branch_start = amal::max(branch_origin, own_line_x + line_thickness);
                // snap the connector length independently of its position for consistent widths at fractional DPI.
                const f32 branch_width = amal::round(node_branch_ends[node] - own_axis - line_margin.x - line_margin.z);
                add_line({{branch_start, branch_y},
                          {amal::max(branch_width - (branch_start - branch_origin), 0.0f), line_thickness}});
            }

            cursor_y += row_h;
        }

        auto *theme = get_theme();
        f32 resize_w = 0.0f;
        if (supports_columns())
        {
            const style_id resize_style_id =
                _resize_border_style.id != theme::STYLE_ID_INVALID
                    ? _resize_border_style.id
                    : theme->get_resolved_style(_resize_border_style.tag_id, _resize_border_style.tag_id, id(),
                                                style_state::normal);
            const auto &resize_style = theme->get_style(resize_style_id);
            if ((resize_style.mask() & detail::g_style_visible_draw_mask) != 0u)
            {
                const amal::vec4 resize_margin = resize_style.margin();
                const amal::vec4 resize_padding = resize_style.padding();
                resize_w = amal::max(resize_margin.x + resize_margin.z + resize_padding.x + resize_padding.z,
                                     resize_style.border_thickness());
            }
        }
        if (supports_columns() && resize_w > 0.0f)
        {
            f32 cursor_x = inner_pos.x;
            for (size_t column = 0; column + 1 < _column_count; ++column)
            {
                cursor_x += _layout_metrics[column].x.value;
                if (column >= _resize_border_hit_visuals.size()) continue;
                auto &visual = _resize_border_hit_visuals[column];
                visual.rect = detail::make_rect_data(
                    id(), AUIK_TAG_TABLE_RESIZE_BORDER_V,
                    {{cursor_x - resize_w * 0.5f, inner_pos.y}, {resize_w, cursor_y - inner_pos.y}}, clip_id(),
                    depth_range().y, 0u, static_cast<u32>(column));
            }
        }

        update_resize_indicator();
        update_cell_clip_rects();
    }

    void tree::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        for (auto &visual : _alt_row_visuals) visual.rect.bounds.offset += delta;
        for (auto &visual : _resize_border_hit_visuals) visual.rect.bounds.offset += delta;
        _resize_indicator_visual.rect.bounds.offset += delta;
        for (auto &line : _tree_line_data) line.rect.offset += delta;
        for (auto &visual : _arrow_visuals) visual.rect.bounds.offset += delta;
        for (auto &row : _cells)
        {
            for (auto *cell : row)
            {
                if (cell) cell->translate(delta);
            }
        }
        const amal::vec4 parent_clip = parent() ? parent()->content_clip_rect() : get_main_viewport_rect();
        if (parent() && clip_id() == parent()->content_clip_id()) set_clip_id(0xFFFFu);
        ensure_own_clip_rect(detail::intersect_rects(parent_clip, {position().x, position().y, size().x, size().y}));
        update_cell_clip_rects();
    }

    void tree::reset_clip_rect_records()
    {
        widget::reset_clip_rect_records();
        for (auto &row : _cells)
        {
            for (auto *cell : row)
                if (cell) cell->reset_clip_rect_records();
        }
        for (auto &visual : _alt_row_visuals) visual.rect.clip_id = 0xFFFFu;
        for (auto &visual : _resize_border_hit_visuals) visual.rect.clip_id = 0xFFFFu;
        _resize_indicator_visual.rect.clip_id = 0xFFFFu;
        for (auto &visual : _arrow_visuals) visual.rect.clip_id = 0xFFFFu;
    }

    void tree::rebuild_clip_rects()
    {
        const amal::vec4 parent_clip = parent() ? parent()->content_clip_rect() : get_main_viewport_rect();
        if (parent() && clip_id() == parent()->content_clip_id()) set_clip_id(0xFFFFu);
        ensure_own_clip_rect(detail::intersect_rects(parent_clip, {position().x, position().y, size().x, size().y}));
        update_cell_clip_rects();
    }

    void tree::reset_draw_records()
    {
        widget::reset_draw_records();
        _bg = {};
        for (auto &visual : _alt_row_visuals) visual.draw = {};
        for (auto &visual : _resize_border_hit_visuals) visual.draw = {};
        _resize_indicator_visual.draw = {};
        _tree_line_draws.clear();
        for (auto &visual : _arrow_visuals)
        {
            visual.hit_draw = {};
            visual.icon_draw = {};
        }
        for (auto &animation : _arrow_animations) animation.draw = {};
        for (auto &row : _cells)
        {
            for (auto *cell : row)
                if (cell) cell->reset_draw_records();
        }
    }

    void tree::invalidate_style()
    {
        widget::invalidate_style();
        // collapsed rows still own styles from the previous theme.
        for (const auto &node : _nodes)
            if (node.label) node.label->invalidate_style();
        for (const auto &row : _node_cells)
            for (auto *cell : row)
                if (cell) cell->invalidate_style();
    }

    void tree::add_state_flags_inherit(widget_state_flags flags)
    {
        widget::add_state_flags_inherit(flags);
        if ((flags & widget_state_flags::visible) && !visible()) flags &= ~widget_state_flags::visible;
        for (auto &node : _nodes)
            if (node.label) node.label->add_state_flags_inherit(flags);
        for (auto &row : _node_cells)
        {
            for (auto *cell : row)
                if (cell) cell->add_state_flags_inherit(flags);
        }
    }

    void tree::remove_state_flags_inherit(widget_state_flags flags)
    {
        widget::remove_state_flags_inherit(flags);
        for (auto &node : _nodes)
            if (node.label) node.label->remove_state_flags_inherit(flags);
        for (auto &row : _node_cells)
        {
            for (auto *cell : row)
                if (cell) cell->remove_state_flags_inherit(flags);
        }
    }

    void tree::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        // reserve the upper half of the foreground range for the guides and disclosure arrows.
        const auto foreground = detail::depth_foreground_range(this->depth_range());
        const auto content_range = detail::depth_slice(foreground, 0u, 2u);
        for (auto &row : _cells)
        {
            for (auto *cell : row)
                if (cell) cell->update_depth(content_range);
        }
    }

    void tree::back_hit_depth()
    {
        widget::back_hit_depth();
        for (auto &row : _cells)
        {
            for (auto *cell : row)
                if (cell) cell->back_hit_depth();
        }
        auto lower = [&](detail::table_cell_visual &visual) { visual.rect.hit_depth = rect().hit_depth; };
        for (auto &visual : _alt_row_visuals) lower(visual);
        for (auto &visual : _resize_border_hit_visuals) lower(visual);
        lower(_resize_indicator_visual);
        for (auto &visual : _arrow_visuals) visual.rect.hit_depth = rect().hit_depth;
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
    }

    void tree::restore_hit_depth()
    {
        widget::restore_hit_depth();
        for (auto &row : _cells)
        {
            for (auto *cell : row)
                if (cell) cell->restore_hit_depth();
        }
        auto restore = [](detail::table_cell_visual &visual) { visual.rect.hit_depth = visual.rect.depth; };
        for (auto &visual : _alt_row_visuals) restore(visual);
        for (auto &visual : _resize_border_hit_visuals) restore(visual);
        restore(_resize_indicator_visual);
        for (auto &visual : _arrow_visuals) visual.rect.hit_depth = visual.rect.depth;
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
    }

    void tree::draw(draw_ctx &ctx)
    {
        if (!(widget_flags & widget_flags::visible)) return;
        auto *quads_stream = get_primary_quads_stream();
        auto *theme = get_theme();
        if (quads_stream)
        {
            quads_instance_data bg{};
            bg.rect = bounds();
            bg.z_order = z_order();
            const bool bg_visible = fill_quads_instance_by_style(theme->get_style(_style.id), clip_id(), bg);
            emit_quads_instance(ctx, quads_stream, _bg, bg, rect(), bg_visible, false);

            for (size_t row = 0; row < _alt_row_visuals.size(); ++row)
            {
                if (!alternating_rows() || (row % 2u) == 0u) continue;
                detail::draw_table_cell_visual(ctx, quads_stream, _alt_row_visuals[row],
                                               theme->get_style(_alternating_row_style.id), clip_id(), false);
            }

            if (supports_columns() && !_resize_border_hit_visuals.empty())
            {
                const size_t resize_count = _column_count > 0u ? _column_count - 1u : 0u;
                const bool resize_hit = column_resizable() && can_emit_hit(ctx);
                for (size_t index = 0; index < _resize_border_hit_visuals.size() && index < resize_count; ++index)
                    detail::draw_table_resize_border_visual(ctx, quads_stream, _resize_border_hit_visuals[index], theme,
                                                            _resize_border_style.tag_id, id(), clip_id(), resize_hit);
            }
        }

        const amal::vec4 content_clip = detail::child_culling_rect(*this, ctx);
        for (auto &row : _cells)
        {
            for (auto *cell : row)
            {
                if (!cell) continue;
                draw_ctx cell_ctx = ctx;
                detail::draw_child_in_clip(cell, cell_ctx, content_clip);
            }
        }
        draw_tree_lines(ctx, quads_stream);
        for (auto &visual : _arrow_visuals) draw_arrow(ctx, visual);
    }

    bool tree::update_locale()
    {
        bool changed = widget::update_locale();
        for (auto &row : _cells)
        {
            for (auto *cell : row)
                if (cell) changed |= cell->update_locale();
        }
        return changed;
    }

    void tree::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        auto &ctx = detail::get_context();
        click_event event{};
        event.key = key;
        event.state = state;
        event.click_count = click_count;
        event.target = ctx.io.clicked_id;
        event.drag_id = ctx.io.drag_id;
        event.mods = ctx.io.active_mods;

        const auto hover_id = ctx.hover_id;
        if (key == mouse_key::left && state == key_press_state::press && hover_id.widget_id == id() &&
            hover_id.tag_id == AUIK_TAG_TABLE_TREE_ARROW)
        {
            add_render_command<detail::click_event_traits>(this,
                                                           [this, node = static_cast<size_t>(hover_id.element_id)]() {
                                                               if (node >= _nodes.size() || !node_has_children(node))
                                                                   return;
                                                               set_node_expanded(node, !_nodes[node].expanded);
                                                           });
            mark_host_refresh_request();
            return;
        }
        if (event.target.widget_id == id())
        {
            if (auto *target = element_widget(event.target))
            {
                target->dispatch_click(key, state, click_count);
                return;
            }
        }
        bool row_hit = false;
        if (event.target.element_id < _nodes.size())
        {
            const auto *label = _nodes[event.target.element_id].label;
            if (label)
            {
                const auto bounds = label->bounds();
                const auto mouse = get_mouse_pos();
                row_hit = mouse.x >= bounds.offset.x && mouse.x < bounds.offset.x + bounds.size.x &&
                          mouse.y >= bounds.offset.y && mouse.y < bounds.offset.y + bounds.size.y;
            }
        }
        if (_on_background_click && !row_hit && event.target.widget_id == id() &&
            event.target.tag_id != AUIK_TAG_TABLE_TREE_ARROW && event.target.tag_id != AUIK_TAG_TABLE_RESIZE_BORDER_V)
            _on_background_click(event);
    }

    void tree::on_hover(hover_state state)
    {
        auto &ctx = detail::get_context();
        if (state == hover_state::leave)
        {
            if (auto *target = element_widget(ctx.last_hover_id)) target->dispatch_hover(hover_state::leave);
        }
        else if (auto *target = element_widget(ctx.hover_id)) target->dispatch_hover(hover_state::enter);

        detail::cursor cursor = detail::cursor::arrow;
        bool resize_border_state = state == hover_state::leave;
        if (state != hover_state::leave && supports_columns() && column_resizable() && ctx.hover_id.widget_id == id() &&
            ctx.hover_id.tag_id == AUIK_TAG_TABLE_RESIZE_BORDER_V)
        {
            cursor = detail::cursor::resize_ew;
            resize_border_state = true;
        }
        detail::set_window_cursor(cursor, ctx.window_ctx);
        if (resize_border_state)
        {
            if (supports_columns()) update_resize_indicator();
            ctx.dirty_flags |= dirty_flags::redraw;
            mark_host_refresh_request();
        }
    }

    void tree::on_drag(const amal::vec2 &delta, key_press_state state)
    {
        auto &ctx = detail::get_context();
        const auto drag_id = ctx.io.drag_id;
        const bool bubble_drag = drag_id.widget_id == id() && drag_id.tag_id != AUIK_TAG_TABLE_TREE_ARROW &&
                                 drag_id.tag_id != AUIK_TAG_TABLE_RESIZE_BORDER_V;
        if (bubble_drag)
        {
            auto *target = focus_parent();
            if (target && target != this && target->has_event_handler(event_flags::drag))
            {
                target->dispatch_drag(delta, state);
                return;
            }
        }

        if (state == key_press_state::press)
        {
            _resizing_column = static_cast<size_t>(-1);
            _resize_drag_accum = {0.0f, 0.0f};
            _resize_size_basis.clear();
            if (!supports_columns() || !column_resizable() || drag_id.widget_id != id() ||
                drag_id.tag_id != AUIK_TAG_TABLE_RESIZE_BORDER_V)
                return;

            _resizing_column = drag_id.element_id;
            detail::resize_table_size_points(_resize_size_basis, _column_count);
            if (detail::has_table_flag(_tree_flags, AUIK_TABLE_TREE_FLAG_COLUMN_SIZE_OVERRIDES))
            {
                for (size_t column = 0; column < _column_count; ++column)
                    _resize_size_basis[column].x = column < _size_overrides.size() ? _size_overrides[column].x : 0.0f;
            }
            else
            {
                for (size_t column = 0; column < _column_count; ++column)
                    _resize_size_basis[column].x = _layout_metrics[column].x.value;
            }
            detail::set_window_cursor(detail::cursor::resize_ew, detail::get_context().window_ctx);
            return;
        }

        if (state == key_press_state::release)
        {
            _resizing_column = static_cast<size_t>(-1);
            _resize_drag_accum = {0.0f, 0.0f};
            _resize_size_basis.clear();
            detail::set_window_cursor(detail::cursor::arrow, detail::get_context().window_ctx);
            return;
        }

        _resize_drag_accum += delta;
        const bool changed =
            supports_columns() && column_resizable() &&
            detail::apply_table_column_resize(
                _layout_metrics, _size_overrides, _resize_size_basis, _column_count, _resizing_column,
                _resize_drag_accum.x, detail::has_table_flag(_tree_flags, AUIK_TABLE_TREE_FLAG_COLUMN_SIZE_OVERRIDES),
                [this](size_t column) { return to_layout_settings(settings_for_column(column)); });
        if (!changed) return;
        detail::set_table_flag(_tree_flags, AUIK_TABLE_TREE_FLAG_COLUMN_SIZE_OVERRIDES, true);
        update_own_layout();
    }

    amal::vec4 tree::content_clip_rect() const
    {
        if (clip_id() == 0xFFFFu) return parent() ? parent()->content_clip_rect() : get_main_viewport_rect();
        return clip_rect(content_clip_id());
    }

    void tree::on_attach()
    {
        widget::on_attach();
        sync_cell_parents();
    }

    void tree::on_detach()
    {
        for (auto &row : _cells)
            for (auto *cell : row) detach_tree_cell(cell);
        widget::on_detach();
    }

    void tree::rebuild_visible_nodes()
    {
        _visible_nodes.clear();
        auto append_children = [this](auto &&self, size_t parent) -> void {
            for (size_t index = 0; index < _nodes.size(); ++index)
            {
                if (_nodes[index].parent != parent) continue;
                _visible_nodes.push_back(index);
                if (_nodes[index].expanded) self(self, index);
            }
        };
        append_children(append_children, invalid_node);
    }

    void tree::rebuild_cells()
    {
        auto previous_cells = acul::move(_cells);
        _cells.clear();
        _widget_nodes.clear();
        for (size_t node = 0u; node < _nodes.size(); ++node)
        {
            if (_nodes[node].label) _widget_nodes[_nodes[node].label] = node;
            if (node < _node_cells.size())
            {
                for (auto *cell : _node_cells[node])
                    if (cell) _widget_nodes[cell] = node;
            }
        }
        _column_count = resolve_column_count();
        _cells.reserve(_visible_nodes.size());
        for (size_t visible_row = 0; visible_row < _visible_nodes.size(); ++visible_row)
        {
            const auto &node = _nodes[_visible_nodes[visible_row]];
            _cells.emplace_back();
            auto &row = _cells.back();
            row.reserve(_column_count);
            row.push_back(static_cast<draw_block *>(node.label));
            if (supports_columns())
            {
                for (auto *cell : _node_cells[_visible_nodes[visible_row]])
                    row.push_back(static_cast<draw_block *>(cell));
            }
        }
        // rows are a view of owned nodes. moving a row must not discard the
        // draw IDs of its text, icons or controls.
        acul::hashmap<draw_block *, bool> retained;
        for (auto &row : _cells)
        {
            for (auto *cell : row)
                if (cell) retained[cell] = true;
        }
        for (auto &row : previous_cells)
        {
            for (auto *cell : row)
            {
                if (!cell || retained.find(cell) != retained.end()) continue;
                cell->invalidate_draw_commands(draw_reason_flags::layout);
                detach_tree_cell(cell);
                cell->set_parent(nullptr);
                cell->set_focus_parent(nullptr);
            }
        }
        sync_cell_parents();
        update_depth(depth_range());
    }

    void tree::clear_cells(bool invalidate_draw)
    {
        if (invalidate_draw) invalidate_visual_draw_records();
        if (invalidate_draw)
        {
            for (auto &row : _cells)
            {
                for (auto *cell : row)
                    if (cell) cell->invalidate_draw_commands(draw_reason_flags::layout);
            }
        }
        if (detail::g_context)
        {
            for (auto &row : _cells)
            {
                for (auto *cell : row)
                {
                    if (!cell) continue;
                    detach_tree_cell(cell);
                    cell->set_parent(nullptr);
                    cell->set_focus_parent(nullptr);
                }
            }
        }
        _cells.clear();
        _alt_row_visuals.clear();
        _resize_border_hit_visuals.clear();
        _resize_indicator_visual = {};
        _tree_line_data.clear();
        _tree_line_draws.clear();
        _arrow_visuals.clear();
    }

    void tree::invalidate_visual_draw_records()
    {
        if (!detail::g_context || !detail::get_context().streams.default_streams) return;
        auto *quads_stream = get_primary_quads_stream();
        auto invalidate_quad = [quads_stream](draw_data_id &draw) {
            if (draw.render_id == AUIK_INVALID_DRAW_DATA_ID) return;
            if (quads_stream && quads_stream->invalidate_data_in_stream)
                quads_stream->invalidate_data_in_stream(quads_stream, draw);
            draw = {};
        };
        for (auto &visual : _alt_row_visuals) invalidate_quad(visual.draw);
        invalidate_quad(_resize_indicator_visual.draw);
        for (auto &visual : _resize_border_hit_visuals) visual.draw = {};
        clear_tree_line_draw_records();

        auto *textured_quads_stream = get_primary_textured_quads_stream();
        for (auto &visual : _arrow_visuals)
        {
            if (visual.icon_draw.render_id != AUIK_INVALID_DRAW_DATA_ID && textured_quads_stream &&
                textured_quads_stream->invalidate_data_in_stream)
                textured_quads_stream->invalidate_data_in_stream(textured_quads_stream, visual.icon_draw);
            visual.hit_draw = {};
            visual.icon_draw = {};
        }
    }

    void tree::clear_tree_line_draw_records()
    {
        if (_tree_line_draws.empty()) return;
        auto *quads_stream = get_primary_quads_stream();
        if (quads_stream && quads_stream->invalidate_data_batch_in_stream)
            invalidate_data_batch_in_stream(quads_stream, _tree_line_draws.data(),
                                            static_cast<u32>(_tree_line_draws.size()));
        _tree_line_draws.clear();
    }

    void tree::draw_tree_lines(draw_ctx &ctx, draw_stream *stream)
    {
        if (!stream) return;
        if ((ctx.reason & draw_reason_flags::invalidate))
        {
            clear_tree_line_draw_records();
            return;
        }

        auto &style = get_theme()->get_style(_line_style.id);
        const bool visible = (style.mask() & detail::g_style_visible_draw_mask) != 0u;
        if (!visible || _tree_line_data.empty())
        {
            clear_tree_line_draw_records();
            return;
        }

        const auto foreground = detail::depth_foreground_range(depth_range());
        const f32 guide_depth = detail::depth_slice(foreground, 1u, 2u).x;
        for (auto &line : _tree_line_data)
        {
            line.z_order = guide_depth;
            line.mask = static_cast<u32>(clip_id());
            line.background_color = style.background_color();
            line.border_color = 0u;
            line.border_radius = 0.0f;
            line.border_thickness = 0.0f;
        }

        if ((ctx.reason & draw_reason_flags::record) || _tree_line_draws.empty())
        {
            _tree_line_draws.resize(_tree_line_data.size());
            push_quads_batch_to_stream(stream, _tree_line_data.data(), static_cast<u32>(_tree_line_data.size()),
                                       _tree_line_draws.data());
            return;
        }

        if (_tree_line_draws.size() != _tree_line_data.size())
        {
            clear_tree_line_draw_records();
            _tree_line_draws.resize(_tree_line_data.size());
            push_quads_batch_to_stream(stream, _tree_line_data.data(), static_cast<u32>(_tree_line_data.size()),
                                       _tree_line_draws.data());
            return;
        }

        update_quads_batch_in_stream(stream, _tree_line_draws.data(), _tree_line_data.data(),
                                     static_cast<u32>(_tree_line_data.size()));
    }

    void tree::clear_nodes()
    {
        for (auto &node : _nodes)
            if (node.label) acul::release(node.label);
        for (auto &row : _node_cells)
        {
            for (auto *cell : row)
                if (cell) acul::release(cell);
        }
        _nodes.clear();
        _node_cells.clear();
        _widget_nodes.clear();
    }

    bool tree::present_model_record(size_t record_index, draw_block *&label, row_type &cells,
                                    model_record_id *parent_record_id)
    {
        label = nullptr;
        cells.clear();
        if (!_model_data) return false;
        auto *binding = _model_data->binding;
        if (record_index >= binding->records.size()) return false;
        auto *model = find_model(binding->db, binding->model_id);
        if (!model) return false;
        const model_record_id record_id = binding->records[record_index];
        auto *record = model->find_record(record_id);
        if (!record) return false;

        if (parent_record_id)
        {
            *parent_record_id = AUIK_MODEL_RECORD_ID_INVALID;
            read_model_binding_value(*binding, record_id, _model_data->parent_field_id, *parent_record_id);
        }

        const auto &field_ids = binding->presenter.field_ids;
        acul::vector<class widget *> widgets(field_ids.size(), nullptr);
        binding->presenter.present_record(binding, *record, static_cast<u32>(record_index), widgets.data(),
                                          static_cast<u32>(widgets.size()), binding->presenter.data);
        label = widgets.empty() ? nullptr : dynamic_cast<draw_block *>(widgets[0]);
        if (!label) label = wrap_tree_cell(widgets.empty() ? nullptr : widgets[0]);
        if (supports_columns() && widgets.size() > 1u)
        {
            cells.reserve(widgets.size() - 1u);
            for (size_t index = 1u; index < widgets.size(); ++index) cells.push_back(wrap_tree_cell(widgets[index]));
        }
        return true;
    }

    void tree::apply_model_records(const model_records_event &event)
    {
        if (!_model_data || !is_model_binding_valid(*_model_data->binding))
        {
            clear();
            return;
        }

        if (event.op == model_records_op::create &&
            _model_data->record_nodes.find(event.record_id) != _model_data->record_nodes.end())
            return;
        if ((event.op == model_records_op::destroy || event.op == model_records_op::move) &&
            _model_data->record_nodes.find(event.record_id) == _model_data->record_nodes.end())
            return;

        // model_binding applies the payload before notifying the widget. keep matching nodes alive and reconcile their
        // order against the resulting binding; only genuinely created or destroyed records change widget ownership.
        auto *binding = _model_data->binding;
        release_arrow_animations();
        auto old_nodes = acul::move(_nodes);
        auto old_cells = acul::move(_node_cells);
        auto old_ids = acul::move(_model_data->record_ids);

        acul::hashmap<model_record_id, size_t> old_indices;
        old_indices.reserve(old_ids.size());
        for (size_t index = 0u; index < old_ids.size(); ++index) old_indices[old_ids[index]] = index;
        acul::vector<bool> reused(old_nodes.size(), false);

        _nodes.clear();
        _node_cells.clear();
        _nodes.reserve(binding->records.size());
        _node_cells.reserve(binding->records.size());
        for (size_t index = 0u; index < binding->records.size(); ++index)
        {
            const model_record_id record_id = binding->records[index];
            const auto old = old_indices.find(record_id);
            if (old != old_indices.end() && old->second < old_nodes.size() && old->second < old_cells.size())
            {
                reused[old->second] = true;
                auto node = acul::move(old_nodes[old->second]);
                node.parent = invalid_node;
                _nodes.push_back(acul::move(node));
                _node_cells.push_back(acul::move(old_cells[old->second]));
                continue;
            }

            draw_block *label = nullptr;
            row_type cells;
            if (!present_model_record(index, label, cells)) label = wrap_tree_cell(nullptr);
            node node{};
            node.label = label;
            _nodes.push_back(node);
            _node_cells.push_back(acul::move(cells));
        }

        for (size_t index = 0u; index < old_nodes.size(); ++index)
        {
            if (reused[index]) continue;
            auto release_cell = [this](draw_block *cell) {
                if (!cell) return;
                cell->invalidate_draw_commands(draw_reason_flags::layout);
                detach_tree_cell(cell);
                // rebuild_cells() must not visit a deleted row widget.
                for (auto &row : _cells)
                {
                    for (auto *&entry : row)
                        if (entry == cell) entry = nullptr;
                }
                acul::release(cell);
            };
            release_cell(old_nodes[index].label);
            if (index < old_cells.size())
                for (auto *cell : old_cells[index]) release_cell(cell);
        }

        _model_data->record_ids = binding->records;
        _model_data->record_nodes.clear();
        _model_data->record_nodes.reserve(binding->records.size());
        _widget_nodes.clear();
        for (size_t index = 0u; index < _nodes.size(); ++index)
        {
            _model_data->record_nodes[binding->records[index]] = index;
            auto &node = _nodes[index];
            if (node.label) _widget_nodes[node.label] = index;
            for (auto *cell : _node_cells[index])
                if (cell) _widget_nodes[cell] = index;
        }

        apply_model_hierarchy();
    }

    void tree::refresh_model_hierarchy()
    {
        if (!_model_data || !is_model_binding_valid(*_model_data->binding))
        {
            clear();
            return;
        }

        auto *binding = _model_data->binding;
        if (binding->records.size() != _nodes.size() || binding->records.size() != _model_data->record_ids.size() ||
            !acul::equal(binding->records.begin(), binding->records.end(), _model_data->record_ids.begin()))
        {
            apply_model_records(model_records_event{model_records_op::reset});
            return;
        }

        release_arrow_animations();
        apply_model_hierarchy();
    }

    void tree::apply_model_hierarchy()
    {
        auto *binding = _model_data->binding;
        for (auto &node : _nodes) node.parent = invalid_node;
        for (size_t index = 0u; index < _nodes.size(); ++index)
        {
            model_record_id parent_id = AUIK_MODEL_RECORD_ID_INVALID;
            read_model_binding_value(*binding, binding->records[index], _model_data->parent_field_id, parent_id);
            const auto parent = _model_data->record_nodes.find(parent_id);
            if (parent != _model_data->record_nodes.end() && parent->second != index)
                _nodes[index].parent = parent->second;
        }

        // ignore cyclic parent chains just as the initial model build does.
        for (size_t index = 0u; index < _nodes.size(); ++index)
        {
            size_t parent = _nodes[index].parent;
            for (size_t steps = 0u; parent != invalid_node && steps < _nodes.size(); ++steps)
            {
                if (parent == index)
                {
                    _nodes[index].parent = invalid_node;
                    break;
                }
                parent = parent < _nodes.size() ? _nodes[parent].parent : invalid_node;
            }
        }

        rebuild_visible_nodes();
        rebuild_cells();
        invalidate_layout();
    }

    void tree::refresh_model_record(model_record_id record_id)
    {
        if (!_model_data) return;
        auto *binding = _model_data->binding;
        if (!is_model_binding_valid(*binding) || record_id == AUIK_MODEL_RECORD_ID_INVALID) return;

        acul::vector<size_t> visible_rows(_nodes.size(), invalid_node);
        for (size_t row = 0u; row < _visible_nodes.size(); ++row)
            if (_visible_nodes[row] < visible_rows.size()) visible_rows[_visible_nodes[row]] = row;

        const auto record_it = _model_data->record_nodes.find(record_id);
        if (record_it == _model_data->record_nodes.end()) return;
        const size_t node = record_it->second;
        if (node >= _nodes.size() || node >= _node_cells.size() || node >= binding->records.size() ||
            binding->records[node] != record_id)
        {
            if (acul::find(binding->records.begin(), binding->records.end(), record_id) != binding->records.end())
                defer_model_record_refresh(record_id);
            return;
        }

        auto *old_label = _nodes[node].label;
        row_type old_cells = acul::move(_node_cells[node]);
        auto detach_old = [this](draw_block *cell) {
            if (!cell) return;
            cell->invalidate_draw_commands(draw_reason_flags::layout);
            detach_tree_cell(cell);
            cell->set_parent(nullptr);
            cell->set_focus_parent(nullptr);
            _widget_nodes.erase(cell);
        };
        detach_old(old_label);
        for (auto *cell : old_cells) detach_old(cell);

        if (old_label) acul::release(old_label);
        for (auto *cell : old_cells)
            if (cell) acul::release(cell);

        // presenter-created widgets use stable IDs. the previous row must be fully detached and destroyed before the
        // replacement is constructed; otherwise both widget trees temporarily own the same IDs and destruction of
        // the old textbox can clear state belonging to its replacement.
        draw_block *label = nullptr;
        row_type cells;
        if (!present_model_record(node, label, cells) || !label) label = wrap_tree_cell(nullptr);

        _nodes[node].label = label;
        _node_cells[node] = acul::move(cells);
        _widget_nodes[label] = node;
        for (auto *cell : _node_cells[node])
            if (cell) _widget_nodes[cell] = node;

        const size_t visible_row = node < visible_rows.size() ? visible_rows[node] : invalid_node;
        if (visible_row != invalid_node)
        {
            if (visible_row < _cells.size())
            {
                auto &visible_cells = _cells[visible_row];
                if (!visible_cells.empty()) visible_cells[0] = label;
                for (size_t column = 1u; column < visible_cells.size(); ++column)
                    visible_cells[column] =
                        column - 1u < _node_cells[node].size() ? _node_cells[node][column - 1u] : nullptr;
            }
        }

        sync_cell_parents();
        update_depth(depth_range());
        invalidate_layout();
    }

    void tree::rebuild_from_model_binding()
    {
        if (!_model_data || !is_model_binding_valid(*_model_data->binding))
        {
            if (_model_data) _model_data->record_nodes.clear();
            clear();
            return;
        }

        auto *binding = _model_data->binding;
        auto *model = find_model(binding->db, binding->model_id);
        clear();
        acul::vector<model_record_id> parent_records;
        if (!model) return;
        parent_records.reserve(binding->records.size());
        _model_data->record_ids = binding->records;
        _model_data->record_nodes.reserve(binding->records.size());

        for (size_t record_index = 0u; record_index < binding->records.size(); ++record_index)
        {
            const model_record_id record_id = binding->records[record_index];
            auto *record = model->find_record(record_id);
            if (!record)
            {
                add_node(wrap_tree_cell(nullptr), {}, invalid_node);
                parent_records.push_back(AUIK_MODEL_RECORD_ID_INVALID);
                continue;
            }

            model_record_id parent_record_id = AUIK_MODEL_RECORD_ID_INVALID;
            draw_block *label = nullptr;
            row_type cells;
            if (!present_model_record(record_index, label, cells, &parent_record_id)) label = wrap_tree_cell(nullptr);

            const size_t node = add_node(label, acul::move(cells), invalid_node);
            _model_data->record_nodes[record_id] = node;
            _widget_nodes[label] = node;
            for (auto *cell : _node_cells[node])
                if (cell) _widget_nodes[cell] = node;
            parent_records.push_back(parent_record_id);
        }

        acul::vector<size_t> parent_nodes(_nodes.size(), invalid_node);
        for (size_t index = 0u; index < _nodes.size(); ++index)
        {
            if (parent_records[index] == AUIK_MODEL_RECORD_ID_INVALID) continue;
            const auto parent = _model_data->record_nodes.find(parent_records[index]);
            if (parent != _model_data->record_nodes.end()) parent_nodes[index] = parent->second;
        }
        for (size_t index = 0u; index < _nodes.size(); ++index)
        {
            size_t parent = parent_nodes[index];
            bool cyclic = false;
            for (size_t steps = 0u;
                 parent != invalid_node && parent < parent_nodes.size() && steps < parent_nodes.size(); ++steps)
            {
                if (parent == index)
                {
                    cyclic = true;
                    break;
                }
                parent = parent_nodes[parent];
            }
            if (!cyclic) _nodes[index].parent = parent_nodes[index];
        }
        rebuild_visible_nodes();
        rebuild_cells();
        invalidate_layout();
    }

    size_t tree::node_depth(size_t node) const
    {
        size_t depth = 0u;
        while (node < _nodes.size() && _nodes[node].parent != invalid_node)
        {
            node = _nodes[node].parent;
            ++depth;
        }
        return depth;
    }

    bool tree::node_is_last_sibling(size_t node) const
    {
        if (node >= _nodes.size()) return true;
        const size_t parent = _nodes[node].parent;
        for (size_t index = node + 1u; index < _nodes.size(); ++index)
            if (_nodes[index].parent == parent) return false;
        return true;
    }

    size_t tree::node_ancestor_at_depth(size_t node, size_t depth) const
    {
        if (node >= _nodes.size()) return invalid_node;
        size_t current_depth = node_depth(node);
        while (node < _nodes.size() && current_depth > depth)
        {
            node = _nodes[node].parent;
            --current_depth;
        }
        return current_depth == depth ? node : invalid_node;
    }

    size_t tree::resolve_column_count() const
    {
        size_t count = 1u;
        if (!supports_columns()) return count;
        for (const auto &cells : _node_cells) count = amal::max(count, cells.size() + 1u);
        return count;
    }

    u32 tree::cell_element_id(size_t visible_row, size_t column) const
    {
        return static_cast<u32>(visible_row * _column_count + column);
    }

    draw_block *tree::cell_widget(size_t visible_row, size_t column) const
    {
        if (visible_row >= _cells.size()) return nullptr;
        return column < _cells[visible_row].size() ? _cells[visible_row][column] : nullptr;
    }

    widget *tree::element_widget(element_id element) const
    {
        if (!element || element.widget_id != id()) return nullptr;
        for (const auto &row : _cells)
        {
            for (auto *cell : row)
            {
                if (!cell) continue;
                if (cell->rect().id == element) return cell;
                for (auto *child : cell->children)
                    if (child && child->rect().id == element) return child;
            }
        }
        return nullptr;
    }

    const table_column_settings &tree::settings_for_column(size_t column) const
    {
        return column < _column_settings.size() ? _column_settings[column] : _default_column_settings;
    }

    void tree::update_column_widths(f32 inner_width)
    {
        detail::update_table_column_widths(
            _layout_metrics, _column_count, inner_width, _size_overrides,
            detail::has_table_flag(_tree_flags, AUIK_TABLE_TREE_FLAG_COLUMN_SIZE_OVERRIDES),
            [this](size_t column) { return to_layout_settings(settings_for_column(column)); });
    }

    void tree::resize_visuals()
    {
        if (_visible_nodes.size() < _alt_row_visuals.size() || _visible_nodes.size() < _arrow_visuals.size())
            invalidate_visual_draw_records();
        _alt_row_visuals.resize(_visible_nodes.size());
        _arrow_visuals.resize(_visible_nodes.size());
        _resize_border_hit_visuals.resize(supports_columns() && _column_count > 0u ? _column_count - 1u : 0u);
    }

    void tree::update_cell_clip_rects()
    {
        for (auto &row : _cells)
        {
            for (auto *cell : row)
            {
                if (!cell) continue;
                cell->set_clip_id(content_clip_id());
                cell->rebuild_clip_rects();
            }
        }
        for (auto &visual : _alt_row_visuals) visual.rect.clip_id = clip_id();
        for (auto &visual : _resize_border_hit_visuals) visual.rect.clip_id = clip_id();
        _resize_indicator_visual.rect.clip_id = clip_id();
        for (auto &visual : _arrow_visuals) visual.rect.clip_id = clip_id();
    }

    void tree::sync_cell_parents()
    {
        const bool attached =
            detail::g_context && detail::get_context().id_map.find(id()) != detail::get_context().id_map.end();
        for (size_t row_i = 0u; row_i < _cells.size(); ++row_i)
        {
            for (size_t column = 0u; column < _cells[row_i].size(); ++column)
            {
                auto *cell = _cells[row_i][column];
                if (cell)
                {
                    cell->set_parent(this);
                    cell->set_focus_parent(this);
                    if (cell->id() == AUIK_TAG_TABLE_CELL) cell->set_style_tag(_cell_style.tag_id);
                    cell->update_style_invalidated();
                    if (attached) attach_tree_cell(cell, this);
                }
            }
        }
    }

    void tree::invalidate_layout()
    {
        invalidate_layout_measure();
        auto &ctx = detail::get_context();
        ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        auto *layout_parent = parent();
        if (!layout_parent || clip_id() == 0xFFFFu || layout_parent->clip_id() == 0xFFFFu) return;
        layout_parent->update_layout(false);
        layout_parent->update_draw_commands(draw_reason_flags::layout);
        mark_host_refresh_request();
    }

    void tree::update_own_layout()
    {
        auto &ctx = detail::get_context();
        ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        set_position({position().x - margin.x, position().y - margin.y});
        update_layout(false);
        update_draw_commands(draw_reason_flags::layout);
        mark_host_refresh_request();
    }

    style_update_flags tree::update_resize_indicator()
    {
        const detail::rect_data prev_rect = _resize_indicator_visual.rect;
        const bool prev_active = detail::has_table_flag(_tree_flags, AUIK_TABLE_TREE_FLAG_RESIZE_INDICATOR_ACTIVE);
        const auto &ctx = detail::get_context();
        const auto transition = detail::get_widget_style_selector_transition(id());
        auto target = ctx.io.mouse_down ? ctx.io.drag_id : element_id{};
        if (target.widget_id != id() || target.tag_id != AUIK_TAG_TABLE_RESIZE_BORDER_V) target = transition.current_id;
        const bool active = column_resizable() && target.widget_id == id() &&
                            target.tag_id == AUIK_TAG_TABLE_RESIZE_BORDER_V &&
                            target.element_id < _resize_border_hit_visuals.size();
        detail::set_table_flag(_tree_flags, AUIK_TABLE_TREE_FLAG_RESIZE_INDICATOR_ACTIVE, active);

        if (active)
        {
            _resize_indicator_visual.rect = _resize_border_hit_visuals[target.element_id].rect;
            auto *theme = get_theme();
            const style_id style_id =
                _resize_border_style.id != theme::STYLE_ID_INVALID
                    ? _resize_border_style.id
                    : theme->get_resolved_style(_resize_border_style.tag_id, _resize_border_style.tag_id, id(),
                                                style_state::normal);
            const auto &style = theme->get_style(style_id);
            quads_instance_data indicator{};
            indicator.rect = _resize_indicator_visual.rect.bounds;
            detail::apply_table_resize_border_visual_box(indicator, style);
            _resize_indicator_visual.rect.bounds = indicator.rect;
        }
        else
        {
            _resize_indicator_visual.rect =
                detail::make_rect_data(id(), AUIK_TAG_TABLE_RESIZE_BORDER_V, {{0.0f, 0.0f}, {0.0f, 0.0f}}, clip_id());
        }

        const auto &next_rect = _resize_indicator_visual.rect;
        const bool rect_changed =
            prev_rect.id != next_rect.id || prev_rect.bounds.offset.x != next_rect.bounds.offset.x ||
            prev_rect.bounds.offset.y != next_rect.bounds.offset.y ||
            prev_rect.bounds.size.x != next_rect.bounds.size.x || prev_rect.bounds.size.y != next_rect.bounds.size.y ||
            prev_rect.clip_id != next_rect.clip_id;
        if (prev_active != active || rect_changed) return style_update_flags::redraw;
        return style_update_flags::none;
    }

    void tree::ensure_arrow_resources()
    {
        if (auto *cached = get_cached_image(AUIK_ICON_CHEVRON_RIGHT))
        {
            _arrow_texture = cached->texture_id();
            _arrow_size = cached->size();
            _arrow_uv_rect = {cached->uv_offset(), cached->uv_size()};
            return;
        }
        _arrow_texture = {};
        _arrow_size = {0.0f, 0.0f};
        _arrow_uv_rect = {{0.0f, 0.0f}, {1.0f, 1.0f}};
    }

    tree::arrow_animation *tree::find_arrow_animation(size_t node)
    {
        for (auto &animation : _arrow_animations)
            if (animation.node == node) return &animation;
        return nullptr;
    }

    const tree::arrow_animation *tree::find_arrow_animation(size_t node) const
    {
        for (const auto &animation : _arrow_animations)
            if (animation.node == node) return &animation;
        return nullptr;
    }

    void tree::start_arrow_animation(size_t node, bool opening)
    {
        if (!detail::g_context) return;
        auto *animation = find_arrow_animation(node);
        bool added_animation = false;
        if (!animation)
        {
            _arrow_animations.push_back({});
            animation = &_arrow_animations.back();
            animation->node = node;
            added_animation = true;
        }

        const u32 rotate_post_id = animation->state.post_data_id;
        auto *rotate_data = get_rotate_post_effect_data(get_rotate_post_effect(), rotate_post_id);
        const f32 current_angle = rotate_data && rotate_data->animating ? rotate_data->angle
                                  : opening                             ? 0.0f
                                                                        : amal::half_pi<f32>();
        const f32 target_angle = opening ? amal::half_pi<f32>() : 0.0f;
        configure_rotate_animation(animation->state, AUIK_TABLE_TREE_ARROW_ROTATE_DURATION, {0.0f, 0.0f}, current_angle,
                                   target_angle);
        if (!start_animation(animation->state, this))
        {
            if (added_animation) _arrow_animations.erase(_arrow_animations.end() - 1);
            return;
        }
        mark_host_refresh_request();
    }

    void tree::clear_arrow_animation_draw(arrow_animation &animation)
    {
        if (animation.draw.render_id == AUIK_INVALID_DRAW_DATA_ID) return;
        auto *stream = get_primary_textured_vertex_stream();
        if (!stream || !stream->invalidate_data_in_stream) return;
        stream->invalidate_data_in_stream(stream, animation.draw);
        animation.draw = {};
    }

    void tree::release_arrow_animations()
    {
        for (auto &animation : _arrow_animations)
        {
            animation.state.clear(this);
            clear_arrow_animation_draw(animation);
        }
        _arrow_animations.clear();
        erase_widget_from_transient_cache(this);
    }

    void tree::draw_arrow(draw_ctx &ctx, arrow_visual &visual)
    {
        if (visual.node >= _nodes.size()) return;
        if (!(ctx.reason & draw_reason_flags::invalidate) && visual.rect.clip_id != 0xFFFFu)
        {
            const auto clip = clip_rect(visual.rect.clip_id);
            const auto &rect = visual.rect.bounds;
            const bool culled = rect.offset.x + rect.size.x <= clip.x || rect.offset.y + rect.size.y <= clip.y ||
                                rect.offset.x >= clip.x + clip.z || rect.offset.y >= clip.y + clip.w;
            if (culled)
            {
                draw_ctx invalidate_ctx = ctx;
                invalidate_ctx.reason |= draw_reason_flags::invalidate;
                if (visual.hit_draw.hit_id != AUIK_INVALID_DRAW_DATA_ID)
                {
                    auto hidden_rect = visual.rect;
                    hidden_rect.bounds.size = {0.0f, 0.0f};
                    update_hit_rect(visual.hit_draw.hit_id, hidden_rect, true);
                }
                if (auto *stream = get_primary_textured_quads_stream())
                    emit_context_draw(invalidate_ctx, stream, visual.icon_draw, nullptr, visual.rect, false);
                return;
            }
        }
        if (!node_has_children(visual.node))
        {
            if (visual.hit_draw.hit_id != AUIK_INVALID_DRAW_DATA_ID)
            {
                auto hidden_rect = visual.rect;
                hidden_rect.bounds.size = {0.0f, 0.0f};
                update_hit_rect(visual.hit_draw.hit_id, hidden_rect, true);
            }
            if (visual.icon_draw.render_id != AUIK_INVALID_DRAW_DATA_ID)
            {
                if (auto *stream = get_primary_textured_quads_stream())
                {
                    draw_ctx invalidate_ctx = ctx;
                    invalidate_ctx.reason |= draw_reason_flags::invalidate;
                    emit_context_draw(invalidate_ctx, stream, visual.icon_draw, nullptr, visual.rect, false);
                }
            }
            return;
        }
        detail::emit_table_service_hit_rect(ctx, visual.hit_draw, visual.rect, can_emit_hit(ctx));
        ensure_arrow_resources();
        if (_arrow_texture.handle == 0) return;

        auto *animation = find_arrow_animation(visual.node);
        auto *rotate_effect = get_rotate_post_effect();
        const u32 rotate_post_id = animation ? animation->state.post_data_id : AUIK_INVALID_POST_EFFECT_DATA_ID;
        auto *rotate_data =
            animation && rotate_effect ? get_rotate_post_effect_data(rotate_effect, rotate_post_id) : nullptr;
        const bool animating = rotate_data && rotate_data->animating;
        if (animation && !animating) clear_arrow_animation_draw(*animation);

        texture_id closed_texture{};
        amal::rect closed_uv_rect{};
        amal::vec2 closed_size{};
        if (!resolve_tree_icon(AUIK_ICON_CHEVRON_RIGHT, closed_texture, closed_uv_rect, closed_size)) return;

        texture_id static_texture = closed_texture;
        amal::rect static_uv_rect = closed_uv_rect;
        amal::vec2 icon_size = closed_size;
        if (!animating && _nodes[visual.node].expanded)
            resolve_tree_icon(AUIK_ICON_CHEVRON_DOWN, static_texture, static_uv_rect, icon_size);

        if (icon_size.x <= 0.0f || icon_size.y <= 0.0f)
        {
            const auto &style = get_theme()->get_style(_cell_style.id);
            icon_size = {style.text_size(), style.text_size()};
        }
        const f32 icon_center_y = visual.icon_center_y > 0.0f
                                      ? visual.icon_center_y
                                      : visual.rect.bounds.offset.y + visual.rect.bounds.size.y * 0.5f;
        const auto &icon_style = get_theme()->get_style(_collapse_icon_style.id);
        const amal::vec4 icon_margin = icon_style.margin();
        const amal::vec4 icon_padding = icon_style.padding();
        const f32 icon_content_x = visual.rect.bounds.offset.x + icon_margin.x + icon_padding.x;
        const f32 icon_content_w = amal::max(
            visual.rect.bounds.size.x - icon_margin.x - icon_margin.z - icon_padding.x - icon_padding.z, 0.0f);
        const f32 icon_center_x =
            visual.icon_center_x > 0.0f ? visual.icon_center_x : icon_content_x + icon_content_w * 0.5f;
        amal::rect icon_rect{
            {amal::round(icon_center_x - icon_size.x * 0.5f), amal::round(icon_center_y - icon_size.y * 0.5f)},
            icon_size};

        auto *stream = get_primary_textured_quads_stream();
        if (!stream) return;
        if ((detail::get_context().dirty_flags & dirty_flags::textures) ||
            static_texture.bind_slot == AUIK_INVALID_DRAW_DATA_ID)
            static_texture.bind_slot = get_texture_bind_slot(static_texture.handle);
        if (static_texture.bind_slot == AUIK_INVALID_DRAW_DATA_ID) return;

        textures_instance_data icon{};
        icon.rect = icon_rect;
        icon.uv_rect = static_uv_rect;
        icon.tint_color = animating ? 0u : icon_style.text_color();
        icon.z_order = visual.rect.depth;
        icon.texture_id = static_cast<u16>(static_texture.bind_slot);
        icon.clip_id = visual.rect.clip_id;
        icon.flags = static_texture.flags | AUIK_TEXTURE_INSTANCE_TINT_BIT;
        emit_context_draw(ctx, stream, visual.icon_draw, &icon, visual.rect, false);

        if (animating)
        {
            rotate_data->center = icon_rect.offset + icon_rect.size * 0.5f;
            auto *vertex_stream = get_primary_textured_vertex_stream();
            if (!vertex_stream || !rotate_effect) return;
            texture_id animated_texture = closed_texture;
            if ((detail::get_context().dirty_flags & dirty_flags::textures) ||
                animated_texture.bind_slot == AUIK_INVALID_DRAW_DATA_ID)
                animated_texture.bind_slot = get_texture_bind_slot(animated_texture.handle);
            if (animated_texture.bind_slot == AUIK_INVALID_DRAW_DATA_ID) return;
            textured_vertex_stream_vertex vertices[4]{};
            const textured_vertex_stream_index indices[6]{0u, 1u, 2u, 0u, 2u, 3u};
            build_tree_arrow_vertices(vertices, icon_rect, closed_uv_rect, visual.rect.depth,
                                      static_cast<u32>(visual.rect.clip_id));
            textured_vertex_stream_batch_data batch{};
            batch.vertices = vertices;
            batch.indices = indices;
            batch.vertex_count = 4u;
            batch.index_count = 6u;
            batch.texture_id = animated_texture;
            batch.flags = AUIK_TEXTURE_INSTANCE_TINT_BIT;
            rotate_post_data rotate_post{rotate_post_id};
            post_fx_chain rotate_chain{rotate_effect, &rotate_post, rotate_post_id, ctx.post_fx_chain};
            draw_ctx rotated_ctx = ctx;
            rotated_ctx.post_fx_chain = &rotate_chain;
            emit_context_draw(rotated_ctx, vertex_stream, animation->draw, &batch, visual.rect, false);
        }
    }

    namespace
    {
        constexpr u32 g_persistent_tree_flags = AUIK_TABLE_TREE_FLAG_ALTERNATING_ROWS |
                                                AUIK_TABLE_TREE_FLAG_COLUMN_RESIZABLE |
                                                AUIK_TABLE_TREE_FLAG_COLUMN_SIZE_OVERRIDES;

        void write_column_settings(acul::bin_stream &stream, const table_column_settings &settings)
        {
            stream.write(static_cast<u8>(settings.sizing))
                .write(settings.value)
                .write(settings.min_width)
                // keep the two retired alignment bytes for stream compatibility. cell contents
                // are now laid out entirely by the draw_block stored in the cell.
                .write(static_cast<u8>(horizontal_align::left))
                .write(static_cast<u8>(vertical_align::none));
        }

        table_column_settings read_column_settings(acul::bin_stream &stream)
        {
            table_column_settings settings{};
            u8 sizing = static_cast<u8>(table_column_sizing::stretch);
            u8 halign = static_cast<u8>(horizontal_align::left);
            u8 valign = static_cast<u8>(vertical_align::none);
            stream.read(sizing).read(settings.value).read(settings.min_width).read(halign).read(valign);
            settings.sizing = static_cast<table_column_sizing>(sizing);
            return settings;
        }

        bool is_snapshot_cell(draw_block *cell) { return cell && (cell->widget_flags & widget_flags::cache_snapshot); }

        bool node_has_snapshot_widgets(const table_tree &tree, size_t node_i)
        {
            const auto &node = tree.nodes()[node_i];
            if (is_snapshot_cell(node.label)) return true;
            for (auto *cell : tree.node_cells(node_i))
                if (is_snapshot_cell(cell)) return true;
            return false;
        }

        bool node_has_kept_descendant(const acul::vector<tree::node> &nodes, const acul::vector<bool> &keep,
                                      size_t node)
        {
            for (size_t child_i = 0u; child_i < nodes.size(); ++child_i)
            {
                if (nodes[child_i].parent != node) continue;
                if (keep[child_i] || node_has_kept_descendant(nodes, keep, child_i)) return true;
            }
            return false;
        }

        void write_node_row(acul::bin_stream &stream, draw_block *label, const acul::vector<draw_block *> &cells)
        {
            acul::vector<u32> columns;
            acul::vector<class widget *> blocks;
            if (is_snapshot_cell(label))
            {
                columns.push_back(0u);
                blocks.push_back(label);
            }
            for (size_t column = 0u; column < cells.size(); ++column)
            {
                auto *cell = cells[column];
                if (!is_snapshot_cell(cell)) continue;
                columns.push_back(static_cast<u32>(column + 1u));
                blocks.push_back(cell);
            }

            stream.write(static_cast<u32>(columns.size()));
            if (!columns.empty()) stream.write(columns.data(), columns.size());
            stream.write(blocks);
        }

        void read_node_row(acul::bin_stream &stream, draw_block *&label, acul::vector<draw_block *> *cells)
        {
            u32 cell_count = 0u;
            stream.read(cell_count);

            acul::vector<u32> columns;
            columns.resize(cell_count);
            if (!columns.empty()) stream.read(columns.data(), columns.size());

            acul::vector<acul::unique_ptr<class widget>> blocks;
            stream.read(blocks);
            if (blocks.size() != columns.size())
                throw acul::runtime_error("invalid tree cell block count");

            if (cells)
            {
                size_t column_count = 0u;
                for (u32 column : columns) column_count = amal::max(column_count, static_cast<size_t>(column));
                cells->resize(column_count);
                for (auto &cell : *cells) cell = nullptr;
            }

            for (u32 cell_i = 0u; cell_i < cell_count; ++cell_i)
            {
                auto *cell = dynamic_cast<draw_block *>(blocks[cell_i].get());
                if (!cell || (!cells && columns[cell_i] != 0u)) continue;
                auto &slot = columns[cell_i] == 0u ? label : (*cells)[columns[cell_i] - 1u];
                if (slot) acul::release(slot);
                slot = cell;
                blocks[cell_i].release();
            }
        }

        void write_table_tree(acul::bin_stream &stream, umbf::block *block)
        {
            auto *tree = static_cast<table_tree *>(block);
            detail::write_widget_common_data(stream, *tree);
            stream.write(tree->style_tag())
                .write(tree->cell_style_tag())
                .write(tree->alternating_row_style_tag())
                .write(tree->line_style_tag())
                .write(tree->collapse_icon_style_tag())
                .write(tree->indent_width())
                .write(tree->tree_flags() & g_persistent_tree_flags);

            write_column_settings(stream, tree->default_column_settings());

            const auto &column_settings = tree->column_settings();
            stream.write(static_cast<u32>(column_settings.size()));
            for (const auto &settings : column_settings) write_column_settings(stream, settings);

            const auto &size_overrides = tree->size_overrides();
            stream.write(static_cast<u32>(size_overrides.size()));
            for (const auto &value : size_overrides) stream.write(value);

            const auto &nodes = tree->nodes();
            acul::vector<bool> keep;
            keep.resize(nodes.size());
            for (size_t node_i = 0u; node_i < nodes.size(); ++node_i)
                keep[node_i] = node_has_snapshot_widgets(*tree, node_i);
            for (size_t node_i = 0u; node_i < nodes.size(); ++node_i)
                if (!keep[node_i] && node_has_kept_descendant(nodes, keep, node_i)) keep[node_i] = true;

            u32 kept_count = 0u;
            for (bool value : keep)
                if (value) ++kept_count;
            stream.write(kept_count);

            for (size_t node_i = 0u; node_i < nodes.size(); ++node_i)
            {
                if (!keep[node_i]) continue;
                const auto &node = nodes[node_i];
                stream.write(static_cast<u32>(node_i))
                    .write(node.parent == tree::invalid_node ? static_cast<u32>(tree::invalid_node)
                                                             : static_cast<u32>(node.parent))
                    .write(node.expanded);
                write_node_row(stream, node.label, tree->node_cells(node_i));
            }
        }

        size_t find_new_parent(const acul::vector<acul::pair<u32, size_t>> &remap, u32 original_parent)
        {
            if (original_parent == static_cast<u32>(tree::invalid_node)) return tree::invalid_node;
            for (const auto &item : remap)
                if (item.first == original_parent) return item.second;
            return tree::invalid_node;
        }

        umbf::block *read_table_tree(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            u32 style_tag = AUIK_STYLE_TAG_TREE;
            u32 cell_style_tag = AUIK_STYLE_TAG_TREE_CELL;
            u32 alternating_row_style_tag = AUIK_STYLE_TAG_TREE_ROW_ALT;
            u32 line_style_tag = AUIK_STYLE_TAG_TREE_LINE;
            u32 collapse_icon_style_tag = AUIK_STYLE_TAG_TREE_COLLAPSE_ICON;
            f32 indent_width = 16.0f;
            u32 tree_flags = 0u;
            stream.read(style_tag)
                .read(cell_style_tag)
                .read(alternating_row_style_tag)
                .read(line_style_tag)
                .read(collapse_icon_style_tag)
                .read(indent_width)
                .read(tree_flags);

            auto default_settings = read_column_settings(stream);

            u32 column_settings_count = 0u;
            stream.read(column_settings_count);
            acul::vector<table_column_settings> column_settings;
            column_settings.reserve(column_settings_count);
            for (u32 column_i = 0u; column_i < column_settings_count; ++column_i)
                column_settings.push_back(read_column_settings(stream));

            u32 override_count = 0u;
            stream.read(override_count);
            acul::vector<amal::vec2> size_overrides;
            size_overrides.resize(override_count);
            if (!size_overrides.empty()) stream.read(size_overrides.data(), size_overrides.size());

            auto tree = acul::make_unique<table_tree>(common.id, common.inline_size, widget_flags(common.widget_flags),
                                                      style_tag);
            tree->set_cell_style_tag(cell_style_tag);
            tree->set_alternating_row_style_tag(alternating_row_style_tag);
            tree->set_line_style_tag(line_style_tag);
            tree->set_collapse_icon_style_tag(collapse_icon_style_tag);
            tree->set_indent_width(indent_width);
            tree->set_alternating_rows((tree_flags & AUIK_TABLE_TREE_FLAG_ALTERNATING_ROWS) != 0u);
            tree->set_column_resizable((tree_flags & AUIK_TABLE_TREE_FLAG_COLUMN_RESIZABLE) != 0u);
            tree->set_default_column_settings(default_settings);
            tree->set_column_settings(acul::move(column_settings));
            tree->set_size_overrides(acul::move(size_overrides),
                                     (tree_flags & AUIK_TABLE_TREE_FLAG_COLUMN_SIZE_OVERRIDES) != 0u);

            u32 node_count = 0u;
            stream.read(node_count);
            acul::vector<acul::pair<u32, size_t>> remap;
            remap.reserve(node_count);
            acul::vector<acul::pair<size_t, bool>> expanded_states;
            expanded_states.reserve(node_count);

            for (u32 node_i = 0u; node_i < node_count; ++node_i)
            {
                u32 original_index = 0u;
                u32 original_parent = static_cast<u32>(tree::invalid_node);
                bool expanded = true;
                stream.read(original_index).read(original_parent).read(expanded);

                draw_block *label = nullptr;
                acul::vector<draw_block *> cells;
                read_node_row(stream, label, &cells);

                const size_t new_parent = find_new_parent(remap, original_parent);
                const size_t new_index = tree->add_node(label, acul::move(cells), new_parent);
                remap.push_back({original_index, new_index});
                expanded_states.push_back({new_index, expanded});
            }

            for (const auto &state : expanded_states) tree->set_node_expanded(state.first, state.second, false);

            detail::apply_widget_common_data(tree.get(), common);
            return tree.release();
        }

        bool tree_node_has_snapshot_widget(const tree::node &node) { return is_snapshot_cell(node.label); }

        void write_tree(acul::bin_stream &stream, umbf::block *block)
        {
            auto *tree = static_cast<class tree *>(block);
            detail::write_widget_common_data(stream, *tree);
            stream.write(tree->style_tag())
                .write(tree->cell_style_tag())
                .write(tree->alternating_row_style_tag())
                .write(tree->line_style_tag())
                .write(tree->collapse_icon_style_tag())
                .write(tree->indent_width())
                .write(tree->tree_flags() & AUIK_TABLE_TREE_FLAG_ALTERNATING_ROWS);

            const auto &nodes = tree->nodes();
            acul::vector<bool> keep;
            keep.resize(nodes.size());
            for (size_t node_i = 0u; node_i < nodes.size(); ++node_i)
                keep[node_i] = tree_node_has_snapshot_widget(nodes[node_i]);
            for (size_t node_i = 0u; node_i < nodes.size(); ++node_i)
                if (!keep[node_i] && node_has_kept_descendant(nodes, keep, node_i)) keep[node_i] = true;

            u32 kept_count = 0u;
            for (bool value : keep)
                if (value) ++kept_count;
            stream.write(kept_count);

            for (size_t node_i = 0u; node_i < nodes.size(); ++node_i)
            {
                if (!keep[node_i]) continue;
                const auto &node = nodes[node_i];
                stream.write(static_cast<u32>(node_i))
                    .write(node.parent == tree::invalid_node ? static_cast<u32>(tree::invalid_node)
                                                             : static_cast<u32>(node.parent))
                    .write(node.expanded);
                write_node_row(stream, node.label, {});
            }
        }

        umbf::block *read_tree(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            u32 style_tag = AUIK_STYLE_TAG_TREE;
            u32 cell_style_tag = AUIK_STYLE_TAG_TREE_CELL;
            u32 alternating_row_style_tag = AUIK_STYLE_TAG_TREE_ROW_ALT;
            u32 line_style_tag = AUIK_STYLE_TAG_TREE_LINE;
            u32 collapse_icon_style_tag = AUIK_STYLE_TAG_TREE_COLLAPSE_ICON;
            f32 indent_width = 16.0f;
            u32 tree_flags = 0u;
            stream.read(style_tag)
                .read(cell_style_tag)
                .read(alternating_row_style_tag)
                .read(line_style_tag)
                .read(collapse_icon_style_tag)
                .read(indent_width)
                .read(tree_flags);

            auto tree = acul::make_unique<class tree>(common.id, common.inline_size, widget_flags(common.widget_flags),
                                                      style_tag);
            tree->set_cell_style_tag(cell_style_tag);
            tree->set_alternating_row_style_tag(alternating_row_style_tag);
            tree->set_line_style_tag(line_style_tag);
            tree->set_collapse_icon_style_tag(collapse_icon_style_tag);
            tree->set_indent_width(indent_width);
            tree->set_alternating_rows((tree_flags & AUIK_TABLE_TREE_FLAG_ALTERNATING_ROWS) != 0u);

            u32 node_count = 0u;
            stream.read(node_count);
            acul::vector<acul::pair<u32, size_t>> remap;
            remap.reserve(node_count);
            acul::vector<acul::pair<size_t, bool>> expanded_states;
            expanded_states.reserve(node_count);

            for (u32 node_i = 0u; node_i < node_count; ++node_i)
            {
                u32 original_index = 0u;
                u32 original_parent = static_cast<u32>(tree::invalid_node);
                bool expanded = true;
                stream.read(original_index).read(original_parent).read(expanded);

                draw_block *label = nullptr;
                read_node_row(stream, label, nullptr);

                const size_t new_parent = find_new_parent(remap, original_parent);
                const size_t new_index = tree->add_node(label, new_parent);
                remap.push_back({original_index, new_index});
                expanded_states.push_back({new_index, expanded});
            }

            for (const auto &state : expanded_states) tree->set_node_expanded(state.first, state.second, false);

            detail::apply_widget_common_data(tree.get(), common);
            tree->set_size(AUIK_SIZE_FIT);
            return tree.release();
        }
    } // namespace

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream tree{read_tree, write_tree};
        extern AUIK_EXPORT const umbf::registry::block_stream table_tree{read_table_tree, write_table_tree};
    } // namespace streams
} // namespace auik
