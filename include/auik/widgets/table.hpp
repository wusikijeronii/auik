#pragma once

#include <acul/point.hpp>
#include <acul/utility.hpp>
#include <acul/vector.hpp>
#include "../model.hpp"
#include "../theme.hpp"
#include "containers.hpp"
#include "detail/table_base.hpp"
#include "widget.hpp"

#define AUIK_TAG_TABLE                 0xB82106B6u
#define AUIK_TAG_TABLE_ROW             0x3AB13A86u
#define AUIK_TAG_TABLE_COLUMN          0x729770E6u
#define AUIK_TAG_TABLE_HEADER_CELL     0xF2C1B19Cu
#define AUIK_TAG_TABLE_CELL            0xEDEBDD0Au
#define AUIK_TAG_TABLE_RESIZE_BORDER_V 0x817A4990u
#define AUIK_TAG_TABLE_RESIZE_BORDER_H 0x2F27A33Au

#define AUIK_TABLE_FLAG_ALTERNATING_ROWS        (1u << 0u)
#define AUIK_TABLE_FLAG_COLUMN_RESIZABLE        (1u << 1u)
#define AUIK_TABLE_FLAG_ROW_RESIZABLE           (1u << 2u)
#define AUIK_TABLE_FLAG_RESIZE_INDICATOR_ACTIVE (1u << 3u)
#define AUIK_TABLE_FLAG_COLUMN_SIZE_OVERRIDES   (1u << 4u)
#define AUIK_TABLE_FLAG_ROW_SIZE_OVERRIDES      (1u << 5u)

namespace auik
{
    enum class table_column_sizing : u8
    {
        shrink,
        fixed,
        stretch
    };

    struct table_column_settings
    {
        table_column_sizing sizing = table_column_sizing::stretch;
        f32 value = 1.0f;
        f32 min_width = 0.0f;
    };

    class table final : public widget, public umbf::block
    {
    public:
        using cell_type = ::auik::draw_block *;
        using const_cell_type = const ::auik::draw_block *;
        using row_type = acul::vector<cell_type>;
        using row_list_type = acul::vector<row_type>;

        struct cell_reference
        {
            class table *table = nullptr;
            size_t row_index = 0;
            size_t column_index = 0;

            size_t row() const { return row_index; }
            size_t column() const { return column_index; }
            AUIK_EXPORT bool valid() const;
            cell_type value() const;
        };

        struct const_cell_reference
        {
            const class table *table = nullptr;
            size_t row_index = 0;
            size_t column_index = 0;

            size_t row() const { return row_index; }
            size_t column() const { return column_index; }
            AUIK_EXPORT bool valid() const;
            AUIK_EXPORT const_cell_type value() const;
        };

        struct cell_iterator
        {
            class table *table = nullptr;
            size_t row_index = 0;
            size_t column_index = 0;

            cell_reference operator*() const { return {table, row_index, column_index}; }
            cell_iterator &operator++()
            {
                ++row_index;
                return *this;
            }
            bool operator==(const cell_iterator &rhs) const
            {
                return table == rhs.table && row_index == rhs.row_index && column_index == rhs.column_index;
            }
            bool operator!=(const cell_iterator &rhs) const { return !(*this == rhs); }
        };

        struct const_cell_iterator
        {
            const class table *table = nullptr;
            size_t row_index = 0;
            size_t column_index = 0;

            const_cell_reference operator*() const { return {table, row_index, column_index}; }
            const_cell_iterator &operator++()
            {
                ++row_index;
                return *this;
            }
            bool operator==(const const_cell_iterator &rhs) const
            {
                return table == rhs.table && row_index == rhs.row_index && column_index == rhs.column_index;
            }
            bool operator!=(const const_cell_iterator &rhs) const { return !(*this == rhs); }
        };

        struct column
        {
            size_t column_index() const { return _column_index; }
            cell_type header() const;
            cell_type cell(size_t row) const;
            AUIK_EXPORT table_column_settings *settings() const;
            AUIK_EXPORT f32 width() const;
            AUIK_EXPORT f32 *width_override() const;
            cell_iterator begin() const { return {_table, 0u, _column_index}; }
            AUIK_EXPORT cell_iterator end() const;

            column(class table *table = nullptr, size_t column_index = 0) : _table(table), _column_index(column_index)
            {
            }

        private:
            table *_table = nullptr;
            size_t _column_index = 0;
        };

        struct const_column
        {
            const class table *table = nullptr;
            size_t column_index = 0;

            size_t column() const { return column_index; }
            AUIK_EXPORT const_cell_type header() const;
            AUIK_EXPORT const_cell_type cell(size_t row) const;
            AUIK_EXPORT const table_column_settings *settings() const;
            AUIK_EXPORT f32 width() const;
            AUIK_EXPORT const f32 *width_override() const;
            const_cell_iterator begin() const { return {table, 0u, column_index}; }
            AUIK_EXPORT const_cell_iterator end() const;
        };

        struct column_iterator
        {
            class table *table = nullptr;
            size_t column_index = 0;

            column operator*() const { return {table, column_index}; }
            column_iterator &operator++()
            {
                ++column_index;
                return *this;
            }
            bool operator==(const column_iterator &rhs) const
            {
                return table == rhs.table && column_index == rhs.column_index;
            }
            bool operator!=(const column_iterator &rhs) const { return !(*this == rhs); }
        };

        struct const_column_iterator
        {
            const class table *table = nullptr;
            size_t column_index = 0;

            const_column operator*() const { return {table, column_index}; }
            const_column_iterator &operator++()
            {
                ++column_index;
                return *this;
            }
            bool operator==(const const_column_iterator &rhs) const
            {
                return table == rhs.table && column_index == rhs.column_index;
            }
            bool operator!=(const const_column_iterator &rhs) const { return !(*this == rhs); }
        };

        struct column_list
        {
            class table *table = nullptr;

            column_iterator begin() const { return {table, 0u}; }
            AUIK_EXPORT column_iterator end() const;
        };

        struct const_column_list
        {
            const class table *table = nullptr;

            const_column_iterator begin() const { return {table, 0u}; }
            AUIK_EXPORT const_column_iterator end() const;
        };

        AUIK_EXPORT explicit table(u32 id, row_list_type rows, amal::vec2 inline_size, struct widget_flags flags,
                                   u32 style_tag_id);
        AUIK_EXPORT ~table() override;

        AUIK_EXPORT void clear();
        AUIK_EXPORT void set_model_binding(model_binding *binding, acul::vector<model_field_id> field_ids = {});
        AUIK_EXPORT void set_rows(row_list_type rows);
        AUIK_EXPORT void add_row(row_type row);
        AUIK_EXPORT void set_cell(size_t row, size_t column, cell_type value);

        AUIK_EXPORT void set_header(row_type header);
        AUIK_EXPORT void clear_header();
        bool has_header() const { return !_header.empty(); }

        AUIK_EXPORT void set_alternating_rows(bool value);
        bool alternating_rows() const { return (_table_flags & AUIK_TABLE_FLAG_ALTERNATING_ROWS) != 0u; }
        AUIK_EXPORT void set_alternating_row_style_tag(u32 tag_id);
        u32 alternating_row_style_tag() const { return _alternating_row_style.tag_id; }

        AUIK_EXPORT void set_default_column_settings(table_column_settings settings);
        const table_column_settings &default_column_settings() const { return _default_column_settings; }
        AUIK_EXPORT void set_column_settings(acul::vector<table_column_settings> settings);
        AUIK_EXPORT void set_column_settings(size_t column, table_column_settings settings);
        AUIK_EXPORT void clear_column_settings();
        const acul::vector<table_column_settings> &column_settings() const { return _column_settings; }

        AUIK_EXPORT void set_column_resizable(bool value);
        bool column_resizable() const { return (_table_flags & AUIK_TABLE_FLAG_COLUMN_RESIZABLE) != 0u; }
        AUIK_EXPORT void set_row_resizable(bool value);
        bool row_resizable() const { return (_table_flags & AUIK_TABLE_FLAG_ROW_RESIZABLE) != 0u; }
        u32 table_flags() const { return _table_flags; }
        const acul::vector<amal::vec2> &size_overrides() const { return _size_overrides; }
        AUIK_EXPORT void set_size_overrides(acul::vector<amal::vec2> values, bool column_overrides, bool row_overrides);

        const row_type &header() const { return _header; }
        const row_list_type &rows() const { return _rows; }
        size_t row_count() const { return _rows.size(); }
        size_t column_count() const { return _column_count; }
        column_list columns() { return {this}; }
        const_column_list columns() const { return {this}; }
        column_iterator begin() { return columns().begin(); }
        column_iterator end() { return columns().end(); }
        const_column_iterator begin() const { return columns().begin(); }
        const_column_iterator end() const { return columns().end(); }
        column get_column(size_t column) { return {this, column}; }
        const_column get_column(size_t column) const { return {this, column}; }
        cell_reference get_row(size_t column, size_t row) { return {this, row, column}; }
        const_cell_reference get_row(size_t column, size_t row) const { return {this, row, column}; }
        AUIK_EXPORT void move_rows_before(const acul::vector<size_t> &rows, size_t target_row);
        AUIK_EXPORT void move_rows_after(const acul::vector<size_t> &rows, size_t target_row);
        AUIK_EXPORT void move_columns_before(const acul::vector<size_t> &columns, size_t target_column);
        AUIK_EXPORT void move_columns_after(const acul::vector<size_t> &columns, size_t target_column);

        AUIK_EXPORT void set_style_tag(u32 tag_id);
        u32 style_tag() const { return _style.tag_id; }
        AUIK_EXPORT void set_header_cell_style_tag(u32 tag_id);
        u32 header_cell_style_tag() const { return _header_cell_style.tag_id; }
        AUIK_EXPORT void set_cell_style_tag(u32 tag_id);
        u32 cell_style_tag() const { return _cell_style.tag_id; }
        AUIK_EXPORT void set_cell_style_tag(size_t row, size_t column, u32 tag_id);
        AUIK_EXPORT void clear_cell_style_tag(size_t row, size_t column);
        AUIK_EXPORT u32 cell_style_tag(size_t row, size_t column) const;

        AUIK_EXPORT bool is_header_cell_hovered(size_t column) const;
        AUIK_EXPORT bool is_cell_hovered(size_t row, size_t column) const;
        AUIK_EXPORT bool is_resize_border_hovered(size_t element_id) const;

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_clip_rect_records() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void invalidate_style() override;
        AUIK_EXPORT bool update_locale() override;
        AUIK_EXPORT void add_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT void remove_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_hover(hover_state state) override;
        AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
        AUIK_EXPORT void on_drag(const amal::vec2 &delta, key_press_state state) override;
        u16 content_clip_id() const override { return clip_id(); }
        AUIK_EXPORT amal::vec4 content_clip_rect() const override;
        AUIK_EXPORT void on_attach() override;
        AUIK_EXPORT void on_detach() override;
        u32 depth_requirement() const override { return 3u; }
        virtual u32 signature() const noexcept override { return AUIK_TAG_TABLE; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        using cell_visual = detail::table_cell_visual;
        using track_metrics = detail::table_track_metrics;

        void rebuild_cells();
        void clear_cells(bool invalidate_draw = true);
        size_t resolve_column_count() const;
        u32 cell_element_id(size_t row, size_t column) const;
        cell_type header_block(size_t column) const;
        cell_type cell_block(size_t row, size_t column) const;
        u32 resolved_cell_style_tag(size_t row, size_t column) const;
        const table_column_settings &settings_for_column(size_t column) const;
        void update_column_widths(f32 inner_width);
        void invalidate_layout();
        void update_own_layout();
        void update_cell_clip_rects();
        void resize_visuals();
        void sync_cell_parents();
        style_update_flags update_resize_indicator();
        bool is_resize_border_tag(u32 tag_id) const;
        void defer_model_records(model_records_event event);
        void defer_model_record_refresh(model_record_id record_id);
        void apply_model_records(const model_records_event &event);
        void refresh_model_record(model_record_id record_id);
        bool present_model_record(size_t record_index, row_type &row);
        void rebuild_from_model_binding();

        struct model_data;

        row_type _header;
        row_list_type _rows;
        acul::vector<acul::point<track_metrics>> _layout_metrics;
        acul::vector<cell_visual> _alt_row_visuals;
        acul::vector<u32> _cell_style_tags;
        acul::vector<acul::point<cell_visual>> _resize_border_hit_visuals;
        cell_visual _resize_indicator_visual;
        draw_data_id _bg{};
        draw_data_id _rounded_mask{};
        style_selector _style;
        style_selector _header_cell_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_TABLE_HEADER_CELL};
        style_selector _cell_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_TABLE_CELL};
        style_selector _alternating_row_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_TABLE_ROW_ALT};
        style_selector _resize_border_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_TABLE_RESIZE_BORDER};
        acul::vector<table_column_settings> _column_settings;
        acul::vector<amal::vec2> _size_overrides;
        acul::vector<amal::vec2> _resize_size_basis;
        table_column_settings _default_column_settings{};
        u32 _table_flags = 0u;
        size_t _resizing_column = static_cast<size_t>(-1);
        size_t _resizing_row = static_cast<size_t>(-1);
        amal::vec2 _resize_drag_accum{0.0f, 0.0f};
        size_t _column_count = 0;
        model_data *_model_data = nullptr;
    };

    inline table *make_table(u32 id, table::row_list_type rows = {}, amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<table>(id, acul::move(rows), inline_size, widget_flags, AUIK_STYLE_TAG_TABLE);
    }

    inline table::cell_type make_table_cell(widget *child = nullptr,
                                            widget_flags cell_flags = widget_flags::visible |
                                                                      widget_flags::cache_snapshot,
                                            event_flags cell_event_flags = event_flags::none)
    {
        auto *cell = acul::alloc<draw_block>(AUIK_TAG_TABLE_CELL, cell_flags, AUIK_STYLE_TAG_TABLE_CELL);
        cell->set_event_flags(cell_event_flags);
        if (child) cell->add_child(child);
        return cell;
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream table;
    }
} // namespace auik
