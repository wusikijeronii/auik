#pragma once

#include <acul/functional/unique_function.hpp>
#include <acul/utility.hpp>
#include "detail/menu_base.hpp"
#include "detail/popup_trigger.hpp"
#include "tabbar.hpp"

#define AUIK_TAG_MENU              0x53F486E7u
#define AUIK_TAG_MENU_BAR          0xC37C8F4Bu
#define AUIK_TAG_MENU_BAR_ITEM     0x62F8CAAAu
#define AUIK_TAG_MENU_POPUP        0x0EF2EE30u
#define AUIK_TAG_MENU_SHORTCUT     0x94020AC8u
#define AUIK_TAG_MAIN_MENU_BAR     0x5F42BA15u
#define AUIK_TAG_MAIN_MENU_ITEM    0xDD0667CDu
#define AUIK_TAG_POPUP_MENU        0x2AF466E1u
#define AUIK_TAG_POPUP_MENU_BUTTON 0x34EF928Au

namespace auik
{
    class window;

    class menu_bar final : public tabbar
    {
        friend class popup_menu;

    public:
        enum class popup_depth_mode : u8
        {
            workzone_overlay,
            root_overlay,
            root_overlay_next
        };

        using menu_item = detail::menu_item;
        using menu_group = detail::menu_group;
        using menu_group_layer = detail::menu_group_layer;

        AUIK_EXPORT menu_bar(u32 id, const acul::vector<string_view> &items = {},
                             amal::vec2 inline_size = AUIK_SIZE_INHERIT,
                             struct widget_flags widget_flags = detail::get_tabbar_widget_flags());
        AUIK_EXPORT ~menu_bar() override;

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void invalidate_style() override;
        AUIK_EXPORT bool update_locale() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void reset_clip_rect_records() override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
        AUIK_EXPORT void on_hover(hover_state state) override;
        AUIK_EXPORT void on_focus(bool focused) override;

        using menu_group_strings = acul::vector<acul::string>;
        using menu_groups = acul::vector<menu_group_strings>;
        struct serialized_item
        {
            u32 id = 0u;
            acul::string text;
            bool translated = false;
            acul::string shortcut;
            acul::vector<acul::vector<u32>> next_groups;
            bool selected = false;
        };

        AUIK_EXPORT void set_item_shortcut(u32 element_id, acul::string shortcut);
        AUIK_EXPORT void set_item_disabled(u32 element_id, bool disabled = true);
        AUIK_EXPORT void set_item_selected(u32 element_id, bool selected = true);
        AUIK_EXPORT void set_selected_items(const acul::vector<u32> &element_ids);
        AUIK_EXPORT bool is_item_selected(u32 element_id) const;
        AUIK_EXPORT void set_menu_style_tag(u32 tag_id);
        u32 menu_style_tag() const { return _menu_style.tag_id; }
        AUIK_EXPORT void set_menu_item_style_tag(u32 tag_id);
        u32 menu_item_style_tag() const { return _item_style_tag; }
        AUIK_EXPORT void set_popup_depth_mode(enum popup_depth_mode mode);
        AUIK_EXPORT void set_popup_viewport(struct viewport *viewport);
        popup_depth_mode popup_depth_mode() const { return _popup_depth_mode; }
        void set_popup_parent(widget *parent) { _popup_parent = parent; }
        widget *popup_parent() const { return _popup_parent; }
        AUIK_EXPORT void set_selected_enabled(bool value);
        bool selected_enabled() const { return _selected_enabled; }
        AUIK_EXPORT void sync_selection_mode_changes();
        AUIK_EXPORT menu_item *append_item(const char *text,
                                           acul::unique_function<void(click_event &)> callback = nullptr);
        AUIK_EXPORT menu_item *append_item(acul::string text,
                                           acul::unique_function<void(click_event &)> callback = nullptr);
        AUIK_EXPORT menu_item *append_item(string_view text,
                                           acul::unique_function<void(click_event &)> callback = nullptr);
        detail::menu_base *menu_base() { return &_menu_base; }
        const detail::menu_base *menu_base() const { return &_menu_base; }
        AUIK_EXPORT bool open_root_items_at(const amal::rect &anchor, menu_group_layer *groups);
        AUIK_EXPORT bool open_content_at(const amal::vec2 &position);
        AUIK_EXPORT bool open_root_at(u32 element_id, const amal::rect &anchor);
        AUIK_EXPORT void close_all();
        AUIK_EXPORT void discard_popups();
        AUIK_EXPORT void add_items(u32 count);
        AUIK_EXPORT void add_items(const acul::vector<string_view> &items);
        AUIK_EXPORT void add_items(acul::initializer_list<const char *> items);
        AUIK_EXPORT menu_item *item(u32 element_id);
        AUIK_EXPORT const menu_item *item(u32 element_id) const;
        AUIK_EXPORT acul::vector<u32> element_ids() const;
        menu_item *operator[](size_t index) { return (*_menu_base.root_layer()[0])[index]; }
        const menu_item *operator[](size_t index) const { return (*_menu_base.root_layer()[0])[index]; }
        AUIK_EXPORT void draw_popups(draw_ctx &ctx);
        AUIK_EXPORT acul::vector<serialized_item> serialized_items() const;
        AUIK_EXPORT void restore_serialized_items(const acul::vector<u32> &root_ids,
                                                  const acul::vector<serialized_item> &items);
        virtual u32 signature() const noexcept override { return AUIK_TAG_MENU_BAR; }

    private:
        friend class popup_menu;

        class popup_item;
        menu_item *create_item(string_view text, widget *parent = nullptr);
        menu_item *find_item(u32 element_id);
        const menu_item *find_item(u32 element_id) const;
        detail::selectable *create_root_tab(menu_item *item);
        void append_root_tab(menu_item *item);
        void release_root_tabs();
        acul::vector<acul::vector<u32>> group_layer_ids(const menu_group_layer *layer) const;
        acul::vector<u32> root_ids() const;
        void open_root(u32 element_id);
        amal::rect resolve_root_popup_anchor(const amal::rect &anchor) const;
        bool open_next(u32 element_id, u32 depth, const amal::rect &anchor);
        void close_from_depth(u32 depth);
        style_update_flags update_root_item_state(u32 element_id);
        bool is_item_open(u32 element_id) const;
        bool popup_item_focused(u32 element_id) const;
        enum style_state resolve_popup_item_state(widget *child) const;
        void sync_popup_item_states();
        widget *find_popup_child(u32 element_id) const;
        widget *find_popup_child_with_depth(u32 element_id, u32 *out_depth = nullptr) const;
        widget *find_popup_child_by_transition_id(element_id id);
        u32 popup_child_item_id(const widget *child) const;
        style_update_flags update_popup_transition(element_id id);
        enum style_state
        resolve_tab_item_state(u32 index, const detail::widget_style_selector_transition &transition) const override;
        bool auto_select_first_item() const override { return false; }
        window *ensure_popup(u32 depth);
        void layout_popup(u32 depth, const amal::rect &anchor, const acul::vector<acul::vector<u32>> &groups);
        void reposition_open_popups();
        amal::vec2 resolve_popup_position(u32 depth, const amal::rect &anchor, const amal::vec2 &popup_size,
                                          u32 popup_id) const;
        void refresh_menu_clip_rects();
        amal::vec4 get_popup_bounds_rect() const
        {
            if (_popup_viewport) return get_viewport_rect(_popup_viewport);
            if (_popup_depth_mode != popup_depth_mode::workzone_overlay) return get_main_viewport_rect();
            return get_widget_viewport_rect(this);
        }
        struct viewport *get_popup_viewport() const
        {
            if (_popup_viewport) return _popup_viewport;
            if (_popup_depth_mode != popup_depth_mode::workzone_overlay) return get_main_viewport();
            return this->viewport();
        }
        amal::vec4 get_popup_clip_rect(window *popup) const;
        void refresh_popup_clip_rect(window *popup);
        void request_redraw();
        u16 get_layout_parent_clip_id() const override;
        amal::vec4 get_layout_parent_clip_rect() const override;

        draw_data_id _bg{};
        detail::menu_base _menu_base;
        acul::vector<window *> _popups;
        acul::vector<u32> _open_path;
        style_selector _menu_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_WINDOW_MENU_BAR};
        widget *_popup_parent = nullptr;
        struct viewport *_popup_viewport = nullptr;
        enum popup_depth_mode _popup_depth_mode = popup_depth_mode::root_overlay;
        bool _selected_enabled = false;
    };

    inline menu_bar *make_menu_bar(u32 id, const acul::vector<string_view> &items = {})
    {
        return acul::alloc<menu_bar>(id, items);
    }

    inline menu_bar *make_menu_bar(u32 id, acul::initializer_list<const char *> items)
    {
        acul::vector<string_view> values;
        values.reserve(items.size());
        for (const char *item : items) values.push_back(string_view{item});
        return acul::alloc<menu_bar>(id, values);
    }

    inline menu_bar *make_main_menu_bar(u32 id, const acul::vector<string_view> &items = {})
    {
        auto *menu_bar = acul::alloc<auik::menu_bar>(id, items);
        menu_bar->set_menu_style_tag(AUIK_STYLE_TAG_MAIN_MENU_BAR);
        menu_bar->set_menu_item_style_tag(AUIK_STYLE_TAG_MAIN_MENU_ITEM);
        menu_bar->set_popup_depth_mode(menu_bar::popup_depth_mode::root_overlay);
        return menu_bar;
    }

    inline menu_bar *make_main_menu_bar(u32 id, acul::initializer_list<const char *> items)
    {
        acul::vector<string_view> values;
        values.reserve(items.size());
        for (const char *item : items) values.push_back(string_view{item});
        return make_main_menu_bar(id, values);
    }

    class popup_menu final : public widget, public umbf::block
    {
    public:
        using menu_group = menu_bar::menu_group;

        AUIK_EXPORT popup_menu(u32 id, const acul::vector<string_view> &items, struct widget_flags widget_flags,
                               bool selected_enabled);
        AUIK_EXPORT popup_menu(u32 id, menu_bar *menu, struct widget_flags widget_flags, bool selected_enabled);
        AUIK_EXPORT explicit popup_menu(menu_bar *menu,
                                        struct widget_flags widget_flags = detail::get_tabbar_widget_flags(),
                                        bool selected_enabled = false);
        AUIK_EXPORT ~popup_menu() override;

        menu_bar::menu_item *item(u32 element_id) { return _menu ? _menu->item(element_id) : nullptr; }
        menu_bar::menu_item *operator[](size_t index) { return _menu ? (*_menu)[index] : nullptr; }
        acul::vector<u32> element_ids() const { return _menu ? _menu->element_ids() : acul::vector<u32>{}; }

        void set_popup_anchor_override(const amal::rect &anchor)
        {
            if (_popup_anchor_overridden && _popup_anchor_override.offset.x == anchor.offset.x &&
                _popup_anchor_override.offset.y == anchor.offset.y && _popup_anchor_override.size.x == anchor.size.x &&
                _popup_anchor_override.size.y == anchor.size.y)
                return;
            _popup_anchor_override = anchor;
            _popup_anchor_overridden = true;
            if (_open) open_menu();
        }

        void clear_popup_anchor_override()
        {
            _popup_anchor_overridden = false;
            if (_open) open_menu();
        }

        void set_button_update_target(widget *target) { _button.set_update_target(target ? target : this); }
        void set_button_hit_id(element_id id)
        {
            _button_hit_id = id;
            _button.set_hit_id(id);
        }

        void set_button_style_tag(u32 style_tag) { _button.set_style_tag(style_tag); }
        void set_selected_enabled(bool value)
        {
            if (_menu) _menu->set_selected_enabled(value);
        }

        void sync_selection_mode_changes()
        {
            if (_menu) _menu->sync_selection_mode_changes();
        }

        AUIK_EXPORT bool open_context_at(const amal::vec2 &position);
        AUIK_EXPORT void set_open(bool value);
        AUIK_EXPORT void discard_popup();
        bool is_open() const { return _open; }
        menu_bar *menu_model() const { return _menu; }

        AUIK_EXPORT style_update_flags update_style() override;
        void invalidate_style() override
        {
            widget::invalidate_style();
            _button.invalidate_style();
            if (_menu) _menu->invalidate_style();
        }
        bool update_locale() override { return _menu && _menu->update_locale(); }
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void reset_clip_rect_records() override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void draw_button(draw_ctx &ctx);
        AUIK_EXPORT void draw_popups(draw_ctx &ctx);
        AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
        AUIK_EXPORT void on_focus(bool focused) override;
        AUIK_EXPORT void on_attach() override;
        AUIK_EXPORT void on_detach() override;
        AUIK_EXPORT u32 depth_requirement() const override;
        virtual u32 signature() const noexcept override { return AUIK_TAG_POPUP_MENU; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        bool menu_attached() const
        {
            if (!_menu) return false;
            const auto &map = detail::get_context().id_map;
            const auto it = map.find(_menu->id());
            return it != map.end() && it->second == _menu;
        }

        void attach_menu_for_popup()
        {
            if (!_menu || !(_menu->widget_flags & widget_flags::attachable) || menu_attached()) return;
            _menu->on_attach();
        }

        void detach_menu_from_popup()
        {
            if (!_menu || !(_menu->widget_flags & widget_flags::attachable) || !menu_attached()) return;
            _menu->on_detach();
        }

        void open_menu();
        bool is_button_hit(element_id id) const { return id == _button_hit_id; }
        menu_bar::menu_group_layer *root_items();
        enum style_state resolve_button_state() const
        {
            const auto &ctx = detail::get_context();
            if (ctx.io.drag_id == _button_hit_id) return style_state::active;
            if (ctx.hover_id == _button_hit_id) return style_state::hover;
            return style_state::normal;
        }

        detail::popup_trigger _button;
        menu_bar *_menu = nullptr;
        element_id _button_hit_id{};
        bool _context_open = false;
        amal::vec2 _context_position{};
        amal::rect _popup_anchor_override{};
        bool _popup_anchor_overridden = false;
        bool _open = false;
    };

    inline popup_menu *make_popup_menu(u32 id, const acul::vector<string_view> &items = {},
                                       bool selected_enabled = false)
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<popup_menu>(id, items, widget_flags, selected_enabled);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream menu_bar;
        extern AUIK_EXPORT const umbf::registry::block_stream popup_menu;
    } // namespace streams
} // namespace auik
