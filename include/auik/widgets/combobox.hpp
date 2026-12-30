#pragma once

#include <acul/functional/unique_function.hpp>
#include <acul/memory/unique_ptr.hpp>
#include <acul/utility.hpp>
#include "../model.hpp"
#include "../string_view.hpp"
#include "../theme.hpp"
#include "containers.hpp"
#include "widget.hpp"

#define AUIK_TAG_COMBO_BOX            0x48F5BBCAu
#define AUIK_TAG_COMBO_BOX_ICON       0xAF09C8C6u
#define AUIK_TAG_COMBO_BOX_POPUP      0xC94B7B61u
#define AUIK_TAG_COMBO_BOX_ITEM       0xF2B7E06Eu
#define AUIK_TAG_MULTIPLE_COMBO_BOX   0x9B26807Du
#define AUIK_COMBO_BOX_TEXT_FIELD     1u
#define AUIK_COMBO_BOX_SELECTED_FIELD 2u

namespace auik
{
    class text;

    inline void push_widget_to_ex_combobox(widget *child, block *row)
    {
        ACUL_ENSURE(child && !child->parent());
        row->add_child(child, make_layout_flags(child_layout::inline_, horizontal_align::left, vertical_align::center));
    }

    using PFN_on_ex_combo_create = acul::unique_function<void(block *, u32)>;

    namespace detail
    {
        class popup_trigger;

        constexpr inline widget_flags get_combobox_widget_flags()
        {
            return widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot |
                   widget_flags::hittable;
        }

        class AUIK_CLASS_EXPORT combobox_list_base : public widget
        {
        public:
            AUIK_EXPORT ~combobox_list_base() override;
            AUIK_EXPORT style_update_flags update_style() override;
            AUIK_EXPORT void update_layout_min_size_force() override;
            AUIK_EXPORT void update_layout(bool min_size_known) override;
            AUIK_EXPORT void translate(const amal::vec2 &delta) override;
            AUIK_EXPORT void remove_state_flags_inherit(widget_state_flags flags) override;
            AUIK_EXPORT void reset_clip_rect_records() override;
            AUIK_EXPORT void reset_draw_records() override;
            AUIK_EXPORT void rebuild_clip_rects() override;
            AUIK_EXPORT void invalidate_style() override;
            AUIK_EXPORT bool update_locale() override;
            AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
            AUIK_EXPORT void back_hit_depth() override;
            AUIK_EXPORT void restore_hit_depth() override;
            AUIK_EXPORT void draw(draw_ctx &ctx) override;
            AUIK_EXPORT void on_focus(bool focused) override;
            AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
            AUIK_EXPORT void on_drag(const amal::vec2 &delta, key_press_state state) override;
            AUIK_EXPORT void on_scroll(const amal::vec2 &delta) override;
            u32 style_tag() const { return _style.tag_id; }
            void set_style_tag(u32 tag_id)
            {
                _style = {theme::STYLE_ID_INVALID, tag_id};
                set_rect_tag_id(tag_id);
            }

            u16 content_clip_id() const override { return _preview_clip_id; }
            bool is_open() const { return _open; }

            AUIK_EXPORT void open();
            AUIK_EXPORT void close();
            AUIK_EXPORT void toggle();

            AUIK_EXPORT u32 item_count() const;

        protected:
            combobox_list_base(u32 id, amal::vec2 size, struct widget_flags flags);
            void sync_preview();
            void update_selection(u32 index);
            virtual bool is_selected(u32 index) const = 0;
            virtual u32 first_selected() const = 0;
            virtual u32 preview_index() const = 0;
            virtual void reset_selection(u32 count) = 0;
            virtual void choose(u32 index) = 0;
            virtual void set_row_selected(widget &row, bool selected) = 0;
            virtual void refresh_preview(u32 index) = 0;
            virtual void configure_preview(enum style_state state, f32 spacing) = 0;
            virtual amal::vec2 measure_preview() = 0;
            virtual void set_preview_width(f32) {}
            virtual f32 popup_width(f32, f32) { return size().x; }
            void items_changed(u32 first = 0);
            widget *_preview = nullptr;
            window *_popup = nullptr;

        private:
            void rebuild_control_layout();
            void update_popup_layout();
            void schedule_outside_click_tick();
            void tick_outside_click();
            bool has_draw_record() const;
            u64 _outside_click_task = 0;
            bool _open = false;
            bool _center_selection_on_open = false;
            style_selector _style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_COMBO_BOX};
            popup_trigger *_trigger = nullptr;
            amal::rect _preview_rect{};
            u16 _preview_clip_id = 0xFFFFu;
            amal::vec2 _content_depth_range{0.f, 1.f};
        };

        class AUIK_CLASS_EXPORT combobox_base : public combobox_list_base
        {
        public:
            u32 selected_index() const { return _selected_index; }
            AUIK_EXPORT void set_selected_index(u32 index);
            AUIK_EXPORT void on_change(change_event &event) override;

        protected:
            combobox_base(u32 id, u32 index, amal::vec2 size, struct widget_flags flags)
                : combobox_list_base(id, size, flags), _selected_index(index)
            {
            }
            virtual void commit_selection(u32 index) { set_selected_index(index); }

        private:
            bool is_selected(u32 index) const override { return index == _selected_index; }
            u32 first_selected() const override { return _selected_index; }
            u32 preview_index() const override { return _selected_index; }
            AUIK_EXPORT void reset_selection(u32 count) override;
            AUIK_EXPORT void choose(u32 index) override;
            u32 _selected_index;
        };

        class AUIK_CLASS_EXPORT multiple_combobox_base : public combobox_list_base
        {
        public:
            const acul::vector<u32> &selected_indices() const { return _selected_indices; }
            AUIK_EXPORT void set_selected_indices(const acul::vector<u32> &indices);
            AUIK_EXPORT bool is_selected(u32 index) const override;

        protected:
            using combobox_list_base::combobox_list_base;

        private:
            u32 first_selected() const override { return _selected_indices.empty() ? ~0u : _selected_indices.front(); }
            u32 preview_index() const override { return _selected_indices.size() == 1 ? first_selected() : ~0u; }
            void reset_selection(u32) override { _selected_indices.clear(); }
            AUIK_EXPORT void choose(u32 index) override;
            acul::vector<u32> _selected_indices;
        };

        template <class Base> class text_combo : public Base
        {
        protected:
            using Base::Base;
            void set_text_items(const acul::vector<string_view> &items, bool append = false);
            AUIK_EXPORT acul::vector<acul::string> text_items() const;
            AUIK_EXPORT acul::vector<string_view> text_views() const;
            virtual const text *placeholder() const { return nullptr; }

        private:
            AUIK_EXPORT void set_row_selected(widget &row, bool selected) override;
            AUIK_EXPORT void refresh_preview(u32 index) override;
            AUIK_EXPORT void configure_preview(enum style_state state, f32 spacing) override;
            AUIK_EXPORT amal::vec2 measure_preview() override;
            AUIK_EXPORT void set_preview_width(f32 width) override;
        };

        template <class Base> class widget_combo : public Base
        {
        protected:
            using Base::Base;
            void set_widget_items(u32 count, PFN_on_ex_combo_create on_ex_combo_create);
            AUIK_EXPORT virtual void build_preview(block *content, u32 index);
            PFN_on_ex_combo_create _on_ex_combo_create;

        private:
            AUIK_EXPORT void set_row_selected(widget &row, bool selected) override;
            AUIK_EXPORT void refresh_preview(u32 index) override;
            AUIK_EXPORT void configure_preview(enum style_state state, f32 spacing) override;
            AUIK_EXPORT amal::vec2 measure_preview() override;
            AUIK_EXPORT f32 popup_width(f32 padding, f32 available) override;
        };
    } // namespace detail

    class combobox final : public detail::text_combo<detail::combobox_base>, public umbf::block
    {
    public:
        AUIK_EXPORT combobox(u32 id, const acul::vector<string_view> &items, u32 selected_index, amal::vec2 inline_size,
                             struct widget_flags widget_flags);
        AUIK_EXPORT ~combobox() override;
        acul::vector<acul::string> items() const { return text_items(); }
        acul::vector<string_view> item_text_views() const { return text_views(); }
        AUIK_EXPORT void set_model_binding(struct model_binding *binding);
        AUIK_EXPORT void set_items(const acul::vector<string_view> &items);
        AUIK_EXPORT void add_item(string_view item);
        AUIK_EXPORT void add_items(const acul::vector<string_view> &items);
        AUIK_EXPORT const acul::string &selected_text() const;
        virtual u32 signature() const noexcept override { return AUIK_TAG_COMBO_BOX; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        void rebuild_from_model_binding();
        AUIK_EXPORT void commit_selection(u32 index) override;
        model_binding *_model_binding = nullptr;
    };

    class multiple_combobox final : public detail::text_combo<detail::multiple_combobox_base>, public umbf::block
    {
    public:
        AUIK_EXPORT multiple_combobox(u32 id, const acul::vector<string_view> &items, string_view placeholder,
                                      amal::vec2 inline_size, struct widget_flags widget_flags);
        acul::vector<acul::string> items() const { return text_items(); }
        acul::vector<string_view> item_text_views() const { return text_views(); }
        AUIK_EXPORT void set_items(const acul::vector<string_view> &items);
        AUIK_EXPORT ~multiple_combobox() override;
        AUIK_EXPORT bool update_locale() override;
        const text *placeholder() const override { return _placeholder.get(); }
        AUIK_EXPORT void set_placeholder(string_view value);
        AUIK_EXPORT void set_placeholder(acul::string value);
        virtual u32 signature() const noexcept override { return AUIK_TAG_MULTIPLE_COMBO_BOX; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        acul::unique_ptr<text> _placeholder;
    };

    // Factories are runtime data. Recreate these controls when restoring a snapshot.
    class ex_combobox final : public detail::widget_combo<detail::combobox_base>
    {
    public:
        AUIK_EXPORT ex_combobox(u32 id, u32 count, PFN_on_ex_combo_create on_ex_combo_create, u32 index,
                                amal::vec2 size);
        AUIK_EXPORT void set_items(u32 count, PFN_on_ex_combo_create on_ex_combo_create);
    };

    class ex_multiple_combobox final : public detail::widget_combo<detail::multiple_combobox_base>
    {
    public:
        AUIK_EXPORT ex_multiple_combobox(u32 id, u32 count, PFN_on_ex_combo_create on_ex_combo_create, amal::vec2 size);
        AUIK_EXPORT void set_items(u32 count, PFN_on_ex_combo_create on_ex_combo_create);
        AUIK_EXPORT ~ex_multiple_combobox() override;
        // Takes ownership of the placeholder. Pass nullptr to clear it.
        AUIK_EXPORT void set_multiple_placeholder(text *placeholder);

    private:
        AUIK_EXPORT void build_preview(block *content, u32 index) override;
        acul::unique_ptr<text> _multiple_placeholder;
    };

    inline ex_combobox *make_ex_combobox(u32 id, u32 count, PFN_on_ex_combo_create on_ex_combo_create, u32 index = 0,
                                         amal::vec2 size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<ex_combobox>(id, count, acul::move(on_ex_combo_create), index, size);
    }

    inline ex_multiple_combobox *
    make_ex_multiple_combobox(u32 id, u32 count,
                              PFN_on_ex_combo_create on_ex_combo_create, amal::vec2 size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<ex_multiple_combobox>(id, count, acul::move(on_ex_combo_create), size);
    }

    inline combobox *make_combobox(u32 id, const acul::vector<string_view> &items = {}, u32 selected_index = 0u,
                                   amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<combobox>(id, items, selected_index, inline_size, detail::get_combobox_widget_flags());
    }

    inline model *make_combobox_value_model(model_db *db, model_id model_id, const acul::vector<string_view> &items,
                                            u32 selected_index = 0u)
    {
        if (!db) return nullptr;
        if (model_id == 0u) model_id = make_generated_model_id();
        if (find_model(db, model_id)) return nullptr;

        model model{};
        model.make_record_id_cb = make_generated_model_record_id;
        for (u32 i = 0; i < items.size(); ++i)
        {
            model_record record{};
            add_model_field(
                record, make_model_field<acul::string>(AUIK_COMBO_BOX_TEXT_FIELD, items[i].str ? items[i].str : ""));
            add_model_field(record, make_model_field<bool>(AUIK_COMBO_BOX_SELECTED_FIELD, i == selected_index));
            model.add_record(acul::move(record));
        }

        if (!register_model(db, model_id, acul::move(model), destroy_model_fields)) return nullptr;
        return find_model(db, model_id);
    }

    inline model_binding *make_combobox_value_model_binding(model_id model_id) { return make_model_binding(model_id); }

    inline multiple_combobox *make_multiple_combobox(u32 id, const acul::vector<string_view> &items = {},
                                                     string_view placeholder = {},
                                                     amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<multiple_combobox>(id, items, placeholder, inline_size, detail::get_combobox_widget_flags());
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream combobox;
        extern AUIK_EXPORT const umbf::registry::block_stream multiple_combobox;
    } // namespace streams
} // namespace auik
