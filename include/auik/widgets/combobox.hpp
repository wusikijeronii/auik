#pragma once

#include <acul/utility.hpp>
#include "../model.hpp"
#include "../string_view.hpp"
#include "../theme.hpp"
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
    namespace detail
    {
        class popup_trigger;

        constexpr inline widget_flags get_combobox_widget_flags()
        {
            return widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot |
                   widget_flags::hittable;
        }
    } // namespace detail

    class combobox final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT combobox(u32 id, const acul::vector<string_view> &items, u32 selected_index, amal::vec2 inline_size,
                             struct widget_flags widget_flags);
        AUIK_EXPORT ~combobox() override;

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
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

        acul::vector<acul::string> items() const;
        AUIK_EXPORT acul::vector<string_view> item_text_views() const;
        AUIK_EXPORT void set_model_binding(struct model_binding *binding);
        AUIK_EXPORT void set_items(const acul::vector<string_view> &items);
        AUIK_EXPORT void add_item(string_view item);
        AUIK_EXPORT void add_items(const acul::vector<string_view> &items);

        u32 selected_index() const { return _selected_index; }
        AUIK_EXPORT const acul::string &selected_text() const;
        AUIK_EXPORT void set_selected_index(u32 index);
        u32 style_tag() const { return _style.tag_id; }
        void set_style_tag(u32 tag_id)
        {
            _style = {theme::STYLE_ID_INVALID, tag_id};
            set_rect_tag_id(tag_id);
        }

        bool is_open() const { return _open; }
        AUIK_EXPORT void open();
        AUIK_EXPORT void close();
        AUIK_EXPORT void toggle();
        virtual u32 signature() const noexcept override { return AUIK_TAG_COMBO_BOX; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        void rebuild_control_layout();
        void sync_label_text();
        void update_popup_layout();
        void schedule_outside_click_tick();
        void tick_outside_click();
        bool has_draw_record() const;
        void rebuild_from_model_binding();
        void request_model_selected_index(u32 index);

        u32 _selected_index = 0u;
        bool _open = false;
        bool _center_selection_on_open = false;

        style_selector _style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_COMBO_BOX};
        detail::popup_trigger *_trigger = nullptr;
        text *_label = nullptr;
        window *_popup = nullptr;

        amal::rect _label_rect{};
        u16 _label_clip_id = 0xFFFFu;
        amal::vec2 _content_depth_range{0.0f, 1.0f};
        model_binding *_model_binding = nullptr;
    };

    class multiple_combobox final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT multiple_combobox(u32 id, const acul::vector<string_view> &items, string_view placeholder,
                                      amal::vec2 inline_size, struct widget_flags widget_flags);
        AUIK_EXPORT ~multiple_combobox() override;

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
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

        acul::vector<acul::string> items() const;
        AUIK_EXPORT acul::vector<string_view> item_text_views() const;
        AUIK_EXPORT void set_items(const acul::vector<string_view> &items);
        const acul::string &placeholder() const { return _placeholder; }
        bool translated_placeholder() const { return _translated_placeholder; }
        const acul::string &placeholder_literal() const { return _placeholder_literal; }
        AUIK_EXPORT void set_placeholder(string_view value);
        AUIK_EXPORT void set_placeholder(acul::string value);

        const acul::vector<u32> &selected_indices() const { return _selected_indices; }
        AUIK_EXPORT void set_selected_indices(const acul::vector<u32> &indices);
        AUIK_EXPORT bool is_selected(u32 index) const;
        u32 style_tag() const { return _style.tag_id; }
        void set_style_tag(u32 tag_id)
        {
            _style = {theme::STYLE_ID_INVALID, tag_id};
            set_rect_tag_id(tag_id);
        }

        bool is_open() const { return _open; }
        AUIK_EXPORT void open();
        AUIK_EXPORT void close();
        AUIK_EXPORT void toggle();
        virtual u32 signature() const noexcept override { return AUIK_TAG_MULTIPLE_COMBO_BOX; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        void rebuild_control_layout();
        void sync_label_text();
        void update_popup_layout();
        void schedule_outside_click_tick();
        void tick_outside_click();
        bool has_draw_record() const;

        acul::vector<u32> _selected_indices;
        acul::string _placeholder;
        acul::string _placeholder_literal;
        bool _translated_placeholder = false;
        bool _open = false;
        bool _center_selection_on_open = false;
        style_selector _style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_COMBO_BOX};
        detail::popup_trigger *_trigger = nullptr;
        text *_label = nullptr;
        window *_popup = nullptr;
        amal::rect _label_rect{};
        u16 _label_clip_id = 0xFFFFu;
        amal::vec2 _content_depth_range{0.0f, 1.0f};
    };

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
