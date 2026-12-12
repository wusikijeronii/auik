#pragma once

#include <acul/utility.hpp>
#include "../animation.hpp"
#include "../post_effects.hpp"
#include "detail/table_base.hpp"
#include "table.hpp"
#include "widget.hpp"

#define AUIK_TAG_TREE             0xC2970B5Eu
#define AUIK_TAG_TABLE_TREE       0x933619CCu
#define AUIK_TAG_TABLE_TREE_ARROW 0x0FB27EE1u

#define AUIK_TABLE_TREE_FLAG_ALTERNATING_ROWS        0x1u
#define AUIK_TABLE_TREE_FLAG_COLUMN_RESIZABLE        0x2u
#define AUIK_TABLE_TREE_FLAG_RESIZE_INDICATOR_ACTIVE 0x4u
#define AUIK_TABLE_TREE_FLAG_COLUMN_SIZE_OVERRIDES   0x8u
#define AUIK_TREE_PARENT_FIELD                       2u

namespace auik
{
    class AUIK_CLASS_EXPORT tree : public widget, public umbf::block
    {
    public:
        static AUIK_EXPORT constexpr size_t invalid_node = static_cast<size_t>(-1);

        struct node
        {
            draw_block *label = nullptr;
            size_t parent = invalid_node;
            bool expanded = true;
        };

        using background_click_callback = acul::unique_function<void(click_event &)>;

        AUIK_EXPORT explicit tree(u32 id, amal::vec2 inline_size, struct widget_flags flags, u32 style_tag_id);
        AUIK_EXPORT ~tree() override;

        AUIK_EXPORT void clear();
        AUIK_EXPORT void set_model_binding(struct model_binding *binding);
        void on_background_click(background_click_callback callback) { _on_background_click = acul::move(callback); }
        AUIK_EXPORT size_t node_from_widget(const widget *widget) const;
        AUIK_EXPORT size_t node_from_element(element_id element) const;
        size_t add_node(draw_block *label, size_t parent = invalid_node) { return add_node(label, row_type{}, parent); }
        AUIK_EXPORT void set_node_expanded(size_t node, bool expanded, bool animate = true);
        AUIK_EXPORT bool node_expanded(size_t node) const;
        AUIK_EXPORT bool node_has_children(size_t node) const;

        AUIK_EXPORT void set_alternating_rows(bool value);
        bool alternating_rows() const
        {
            return detail::has_table_flag(_tree_flags, AUIK_TABLE_TREE_FLAG_ALTERNATING_ROWS);
        }
        AUIK_EXPORT void set_alternating_row_style_tag(u32 tag_id);
        u32 alternating_row_style_tag() const { return _alternating_row_style.tag_id; }

        u32 tree_flags() const { return _tree_flags; }

        AUIK_EXPORT void set_style_tag(u32 tag_id);
        u32 style_tag() const { return _style.tag_id; }
        AUIK_EXPORT void set_cell_style_tag(u32 tag_id);
        u32 cell_style_tag() const { return _cell_style.tag_id; }
        AUIK_EXPORT void set_line_style_tag(u32 tag_id);
        u32 line_style_tag() const { return _line_style.tag_id; }
        AUIK_EXPORT void set_collapse_icon_style_tag(u32 tag_id);
        u32 collapse_icon_style_tag() const { return _collapse_icon_style.tag_id; }

        const acul::vector<node> &nodes() const { return _nodes; }
        const acul::vector<size_t> &visible_nodes() const { return _visible_nodes; }
        size_t visible_row_count() const { return _visible_nodes.size(); }
        f32 indent_width() const { return _indent_width; }
        void set_indent_width(f32 value) { _indent_width = value; }
        AUIK_EXPORT bool is_row_hovered(size_t visible_row) const;
        AUIK_EXPORT bool is_arrow_hovered(size_t node) const;

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void reset_clip_rect_records() override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void invalidate_style() override;
        AUIK_EXPORT bool update_locale() override;
        AUIK_EXPORT void add_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT void remove_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
        AUIK_EXPORT void on_hover(hover_state state) override;
        AUIK_EXPORT void on_drag(const amal::vec2 &delta, key_press_state state) override;
        u16 content_clip_id() const override { return clip_id(); }
        AUIK_EXPORT amal::vec4 content_clip_rect() const override;
        AUIK_EXPORT void on_attach() override;
        AUIK_EXPORT void on_detach() override;
        virtual u32 signature() const noexcept override { return AUIK_TAG_TREE; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    protected:
        using row_type = acul::vector<draw_block *>;

        virtual bool supports_columns() const { return false; }
        AUIK_EXPORT size_t add_node(draw_block *label, row_type cells, size_t parent);
        AUIK_EXPORT void set_default_column_settings(table_column_settings settings);
        const table_column_settings &default_column_settings() const { return _default_column_settings; }
        AUIK_EXPORT void set_column_settings(acul::vector<table_column_settings> settings);
        AUIK_EXPORT void set_column_settings(size_t column, table_column_settings settings);
        AUIK_EXPORT void clear_column_settings();
        const acul::vector<table_column_settings> &column_settings() const { return _column_settings; }
        AUIK_EXPORT void set_column_resizable(bool value);
        bool column_resizable() const
        {
            return detail::has_table_flag(_tree_flags, AUIK_TABLE_TREE_FLAG_COLUMN_RESIZABLE);
        }
        AUIK_EXPORT bool is_resize_border_hovered(size_t element_id) const;
        const acul::vector<amal::vec2> &size_overrides() const { return _size_overrides; }
        AUIK_EXPORT void set_size_overrides(acul::vector<amal::vec2> values, bool column_overrides);
        AUIK_EXPORT void set_model_binding(model_binding *binding, acul::vector<model_field_id> field_ids,
                                           model_field_id parent_field_id = AUIK_TREE_PARENT_FIELD);
        const row_type &node_cells_impl(size_t node) const
        {
            static const row_type empty;
            return node < _node_cells.size() ? _node_cells[node] : empty;
        }
        size_t column_count_impl() const { return _column_count; }

    private:
        struct arrow_visual
        {
            detail::rect_data rect{};
            draw_data_id hit_draw{};
            draw_data_id icon_draw{};
            size_t node = invalid_node;
            f32 icon_center_x = 0.0f;
            f32 icon_center_y = 0.0f;
        };

        struct arrow_animation
        {
            size_t node = invalid_node;
            draw_data_id draw{};
            animation_state state;
        };

        AUIK_NO_EXPORT void rebuild_visible_nodes();
        AUIK_NO_EXPORT void rebuild_cells();
        AUIK_NO_EXPORT void clear_cells(bool invalidate_draw = true);
        AUIK_NO_EXPORT void clear_nodes();
        AUIK_NO_EXPORT void invalidate_visual_draw_records();
        AUIK_NO_EXPORT void clear_tree_line_draw_records();
        AUIK_NO_EXPORT void draw_tree_lines(draw_ctx &ctx, draw_stream *stream);
        AUIK_NO_EXPORT size_t node_depth(size_t node) const;
        AUIK_NO_EXPORT bool node_is_last_sibling(size_t node) const;
        AUIK_NO_EXPORT size_t node_ancestor_at_depth(size_t node, size_t depth) const;
        AUIK_NO_EXPORT size_t resolve_column_count() const;
        AUIK_NO_EXPORT u32 cell_element_id(size_t visible_row, size_t column) const;
        AUIK_NO_EXPORT draw_block *cell_widget(size_t visible_row, size_t column) const;
        AUIK_NO_EXPORT widget *element_widget(element_id element) const;
        AUIK_NO_EXPORT const table_column_settings &settings_for_column(size_t column) const;
        AUIK_NO_EXPORT void update_column_widths(f32 inner_width);
        AUIK_NO_EXPORT void resize_visuals();
        AUIK_NO_EXPORT void update_cell_clip_rects();
        AUIK_NO_EXPORT void sync_cell_parents();
        AUIK_NO_EXPORT void invalidate_layout();
        AUIK_NO_EXPORT void update_own_layout();
        AUIK_NO_EXPORT style_update_flags update_resize_indicator();
        AUIK_NO_EXPORT void defer_model_records(model_records_event event);
        AUIK_NO_EXPORT void defer_model_hierarchy_refresh();
        AUIK_NO_EXPORT void defer_model_record_refresh(model_record_id record_id);
        AUIK_NO_EXPORT void apply_model_records(const model_records_event &event);
        AUIK_NO_EXPORT void refresh_model_hierarchy();
        AUIK_NO_EXPORT void apply_model_hierarchy();
        AUIK_NO_EXPORT void refresh_model_record(model_record_id record_id);
        AUIK_NO_EXPORT bool present_model_record(size_t record_index, draw_block *&label, row_type &cells,
                                                 model_record_id *parent_record_id = nullptr);
        AUIK_NO_EXPORT void rebuild_from_model_binding();

        struct model_data;

        AUIK_NO_EXPORT void ensure_arrow_resources();
        AUIK_NO_EXPORT arrow_animation *find_arrow_animation(size_t node);
        AUIK_NO_EXPORT const arrow_animation *find_arrow_animation(size_t node) const;
        AUIK_NO_EXPORT void start_arrow_animation(size_t node, bool opening);
        AUIK_NO_EXPORT void clear_arrow_animation_draw(arrow_animation &animation);
        AUIK_NO_EXPORT void release_arrow_animations();
        AUIK_NO_EXPORT void draw_arrow(draw_ctx &ctx, arrow_visual &visual);

        acul::vector<node> _nodes;
        acul::vector<row_type> _node_cells;
        acul::hashmap<const widget *, size_t> _widget_nodes;
        acul::vector<size_t> _visible_nodes;
        acul::vector<acul::vector<draw_block *>> _cells;
        acul::vector<acul::point<detail::table_track_metrics>> _layout_metrics;
        acul::vector<detail::table_cell_visual> _alt_row_visuals;
        acul::vector<detail::table_cell_visual> _resize_border_hit_visuals;
        detail::table_cell_visual _resize_indicator_visual;
        acul::vector<quads_instance_data> _tree_line_data;
        acul::vector<draw_data_id> _tree_line_draws;
        acul::vector<arrow_visual> _arrow_visuals;
        acul::vector<arrow_animation> _arrow_animations;
        draw_data_id _bg{};
        style_selector _style;
        style_selector _cell_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_TREE_CELL};
        style_selector _alternating_row_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_TREE_ROW_ALT};
        style_selector _line_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_TREE_LINE};
        style_selector _collapse_icon_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_TREE_COLLAPSE_ICON};
        style_selector _resize_border_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_TABLE_TREE_RESIZE_BORDER};
        acul::vector<table_column_settings> _column_settings;
        acul::vector<amal::vec2> _size_overrides;
        acul::vector<amal::vec2> _resize_size_basis;
        table_column_settings _default_column_settings{};
        texture_id _arrow_texture{};
        amal::rect _arrow_uv_rect{{0.0f, 0.0f}, {1.0f, 1.0f}};
        amal::vec2 _arrow_size{0.0f, 0.0f};
        u32 _tree_flags = 0u;
        size_t _resizing_column = static_cast<size_t>(-1);
        amal::vec2 _resize_drag_accum{0.0f, 0.0f};
        size_t _column_count = 0u;
        f32 _indent_width = 16.0f;
        model_data *_model_data = nullptr;
        background_click_callback _on_background_click = nullptr;
    };

    class table_tree : public tree
    {
    public:
        using row = acul::vector<draw_block *>;

        explicit table_tree(u32 id, amal::vec2 inline_size, struct widget_flags flags, u32 style_tag_id)
            : tree(id, inline_size, flags, style_tag_id)
        {
        }

        size_t add_node(draw_block *label, row_type cells = {}, size_t parent = invalid_node)
        {
            return tree::add_node(label, acul::move(cells), parent);
        }
        const row &node_cells(size_t node) const { return tree::node_cells_impl(node); }
        void set_model_binding(model_binding *binding, acul::vector<model_field_id> field_ids,
                               model_field_id parent_field_id = AUIK_TREE_PARENT_FIELD)
        {
            tree::set_model_binding(binding, acul::move(field_ids), parent_field_id);
        }

        void set_default_column_settings(table_column_settings settings)
        {
            tree::set_default_column_settings(settings);
        }
        const table_column_settings &default_column_settings() const { return tree::default_column_settings(); }
        void set_column_settings(acul::vector<table_column_settings> settings)
        {
            tree::set_column_settings(acul::move(settings));
        }
        void set_column_settings(size_t column, table_column_settings settings)
        {
            tree::set_column_settings(column, settings);
        }
        void clear_column_settings() { tree::clear_column_settings(); }
        const acul::vector<table_column_settings> &column_settings() const { return tree::column_settings(); }
        void set_column_resizable(bool value) { tree::set_column_resizable(value); }
        bool column_resizable() const { return tree::column_resizable(); }
        size_t column_count() const { return tree::column_count_impl(); }
        bool is_resize_border_hovered(size_t element_id) const { return tree::is_resize_border_hovered(element_id); }
        const acul::vector<amal::vec2> &size_overrides() const { return tree::size_overrides(); }
        void set_size_overrides(acul::vector<amal::vec2> values, bool column_overrides)
        {
            tree::set_size_overrides(acul::move(values), column_overrides);
        }

        virtual u32 signature() const noexcept override { return AUIK_TAG_TABLE_TREE; }

    private:
        virtual bool supports_columns() const override { return true; }
    };

    inline tree *make_tree(u32 id, amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<tree>(id, inline_size, widget_flags, AUIK_STYLE_TAG_TREE);
    }

    inline table_tree *make_table_tree(u32 id, amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<table_tree>(id, inline_size, widget_flags, AUIK_STYLE_TAG_TREE);
    }

    template <class T>
    struct model_tree_node
    {
        T label{};
        acul::vector<model_tree_node<T>> children;

        model_tree_node() = default;
        explicit model_tree_node(T node_label) : label(acul::move(node_label)) {}
        model_tree_node(T node_label, acul::vector<model_tree_node<T>> node_children)
            : label(acul::move(node_label)), children(acul::move(node_children))
        {
        }
    };

    template <class N, class LF>
    inline model *make_tree_model(model_db *db, model_id model_id, const acul::vector<N> &nodes,
                                  model_field_id label_field_id, model_field_id parent_field_id, LF &&make_label_field)
    {
        if (!db) return nullptr;
        if (model_id == 0u) model_id = make_generated_model_id();
        if (find_model(db, model_id)) return nullptr;
        model model{};
        model.make_record_id_cb = make_generated_model_record_id;

        auto append_node = [&](auto &&self, const N &node, model_record_id parent_id) -> void {
            model_record record{};
            auto *label_field = make_label_field(label_field_id, node.label);
            auto *parent_field = make_model_field<model_record_id>(parent_field_id, parent_id);
            add_model_field(record, label_field);
            add_model_field(record, parent_field);
            auto &stored = model.add_record(acul::move(record));
            const model_record_id record_id = stored.id;
            for (const auto &child : node.children) self(self, child, record_id);
        };

        for (const auto &node : nodes) append_node(append_node, node, AUIK_MODEL_RECORD_ID_INVALID);

        if (!register_model(db, model_id, acul::move(model), destroy_model_fields))
        {
            destroy_model_fields(&model);
            return nullptr;
        }
        return find_model(db, model_id);
    }

    template <class T = acul::string>
    inline model *make_tree_value_model(model_db *db, model_id model_id, const acul::vector<model_tree_node<T>> &nodes,
                                        model_field_id label_field_id = 1u,
                                        model_field_id parent_field_id = AUIK_TREE_PARENT_FIELD)
    {
        return make_tree_model(db, model_id, nodes, label_field_id, parent_field_id,
                               [](model_field_id field_id, const T &label) -> model_field * {
                                   return make_model_field<T>(field_id, label);
                               });
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream tree;
        extern AUIK_EXPORT const umbf::registry::block_stream table_tree;
    } // namespace streams
} // namespace auik
