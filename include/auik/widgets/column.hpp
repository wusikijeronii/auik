#pragma once

#include <acul/utility.hpp>
#include <acul/vector.hpp>
#include "../model.hpp"
#include "containers.hpp"
#include "widget.hpp"

#define AUIK_TAG_COLUMN 0x6D89BE20u

namespace auik
{
    class column_block : public block
    {
    public:
        explicit column_block(u32 owner_id) : block(owner_id, widget_flags::visible, AUIK_TAG_BLOCK) {}

        u16 content_clip_id() const override { return clip_id(); }
        amal::vec4 content_clip_rect() const override
        {
            if (clip_id() == 0xFFFFu) return parent() ? parent()->content_clip_rect() : get_main_viewport_rect();
            return clip_rect(content_clip_id());
        }
        void rebuild_clip_rects() override
        {
            for (auto *child : children)
            {
                if (!child) continue;
                child->rebuild_clip_rects();
            }
        }
    };

    class column : public widget, public umbf::block
    {
    public:
        using column_type = acul::vector<class widget *>;
        using column_list_type = acul::vector<column_type>;

        AUIK_EXPORT explicit column(u32 id, column_list_type columns, amal::vec2 inline_size, struct widget_flags flags);
        AUIK_EXPORT ~column() override;

        AUIK_EXPORT void clear_columns();
        AUIK_EXPORT void set_model_binding(model_binding *binding, acul::vector<model_field_id> field_ids = {});
        AUIK_EXPORT void set_columns(column_list_type columns);
        AUIK_EXPORT void add_column(column_type children = {});
        AUIK_EXPORT void add_child(size_t column_index, widget *child,
                                   child_layout_flags layout = default_child_layout_flags());
        AUIK_EXPORT void set_child_layout(size_t column_index, size_t row_index, child_layout_flags layout);

        size_t column_count() const { return _columns.size(); }
        AUIK_EXPORT const column_type &column_children(size_t index) const;
        AUIK_EXPORT column_type &column_children(size_t index);
        AUIK_EXPORT const acul::vector<child_layout_flags> &column_layouts(size_t index) const;
        AUIK_EXPORT ::auik::block *&operator[](size_t index);
        AUIK_EXPORT const ::auik::block *operator[](size_t index) const;

        AUIK_EXPORT void set_style_tag(u32 tag_id);
        u32 style_tag() const { return _style.tag_id; }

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
        u16 content_clip_id() const override { return clip_id(); }
        AUIK_EXPORT amal::vec4 content_clip_rect() const override;
        AUIK_EXPORT void on_attach() override;
        AUIK_EXPORT void on_detach() override;
        u32 signature() const noexcept override { return AUIK_TAG_COLUMN; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        void add_slot(column_type children);
        void update_column_clip_rects();
        void rebuild_from_model_binding();

        acul::vector<::auik::block *> _columns;
        acul::vector<f32> _column_widths;
        style_selector _style;
        model_binding *_model_binding = nullptr;
    };

    inline block *make_column_block(u32 owner_id) { return acul::alloc<column_block>(owner_id); }

    inline block *make_column_block() { return make_column_block(AUIK_TAG_COLUMN); }

    inline column *make_column(u32 id, column::column_list_type columns = {}, amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot;
        return acul::alloc<column>(id, acul::move(columns), inline_size, widget_flags);
    }

    inline column *make_column(u32 id, size_t column_count, amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        column::column_list_type columns;
        columns.resize(column_count);
        return make_column(id, acul::move(columns), inline_size);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream column;
    }
} // namespace auik
