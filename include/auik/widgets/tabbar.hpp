#pragma once

#include <acul/string/string.hpp>
#include <acul/type_traits.hpp>
#include "../model.hpp"
#include "../theme.hpp"
#include "combobox.hpp"
#include "detail/popup_trigger.hpp"
#include "detail/selectable.hpp"
#include "image_button.hpp"
#include "scroll.hpp"
#include "widget.hpp"

#define AUIK_TAG_TABBAR             0xECA5E393u
#define AUIK_TAG_TABBAR_ITEM        0x6F421EACu
#define AUIK_TAG_TABBAR_POPUP_BTN   0x9041AD68u
#define AUIK_TAG_TABBAR_OVERFLOW    AUIK_TAG_TABBAR_POPUP_BTN
#define AUIK_TAG_TABBAR_POPUP       0x2E443728u
#define AUIK_TAG_TABBAR_CHANGE_ICON 0xC9B40563u
#define AUIK_TAG_CLOSE_BUTTON       0x5B258693u

namespace auik
{
    class window;

    struct tabbar_flags_scope
    {
        enum enum_type
        {
            none = 0x0,
            popup = 0x1,
            scroll = 0x2,
            multiple = 0x4,
            movable = 0x8,
            closable = 0x10
        };
    };
    ACUL_ENUM_FLAGS(tabbar_flags);

    enum class tabbar_change_reason : u8
    {
        none = 0,
        selection,
        close,
        reorder
    };

    namespace detail
    {
        constexpr inline tabbar_flags get_tabbar_visual_mask() { return tabbar_flags::popup | tabbar_flags::scroll; }
        constexpr inline widget_flags get_tabbar_widget_flags()
        {
            return widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot |
                   widget_flags::hittable;
        }
    } // namespace detail

    class AUIK_CLASS_EXPORT tabbar : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT tabbar(u32 id, struct tabbar_flags tabbar_flags, struct widget_flags widget_flags,
                           amal::vec2 inline_size);
        AUIK_EXPORT tabbar(u32 id, acul::vector<acul::string> items, struct tabbar_flags tabbar_flags,
                           struct widget_flags widget_flags, amal::vec2 inline_size);
        AUIK_EXPORT tabbar(u32 id, const acul::vector<string_view> &items, struct tabbar_flags tabbar_flags,
                           struct widget_flags widget_flags, amal::vec2 inline_size);
        AUIK_EXPORT ~tabbar() override;

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void reset_clip_rect_records() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void invalidate_style() override;
        AUIK_EXPORT bool update_locale() override;
        AUIK_EXPORT void add_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT void remove_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT u32 depth_requirement() const override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_focus(bool focused) override;
        AUIK_EXPORT void on_hover(hover_state state) override;
        AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
        AUIK_EXPORT void on_drag(const amal::vec2 &delta, key_press_state state) override;
        AUIK_EXPORT void on_scroll(const amal::vec2 &delta) override;
        AUIK_EXPORT void set_tab_changed(u32 element_id);
        AUIK_EXPORT void set_tab_unchanged(u32 element_id);

        u16 content_clip_id() const override { return _content_clip_id != 0xFFFFu ? _content_clip_id : clip_id(); }
        using PFN_on_changed_icon_create = widget *(*)(u32 id);
        using value_type = detail::selectable *;
        struct item
        {
            u32 element_id = 0u;
            detail::selectable *tab = nullptr;
            widget *change_icon = nullptr;
            image_button *close_button = nullptr;
            void *user_data = nullptr;
            bool changed = false;
        };
        class iterator
        {
        public:
            explicit iterator(item *ptr = nullptr) : _ptr(ptr) {}
            value_type operator*() const { return _ptr ? _ptr->tab : nullptr; }
            iterator &operator++()
            {
                ++_ptr;
                return *this;
            }
            bool operator!=(const iterator &rhs) const { return _ptr != rhs._ptr; }

        private:
            item *_ptr = nullptr;
        };
        
        class const_iterator
        {
        public:
            explicit const_iterator(const item *ptr = nullptr) : _ptr(ptr) {}
            value_type operator*() const { return _ptr ? _ptr->tab : nullptr; }
            const_iterator &operator++()
            {
                ++_ptr;
                return *this;
            }
            bool operator!=(const const_iterator &rhs) const { return _ptr != rhs._ptr; }

        private:
            const item *_ptr = nullptr;
        };

        AUIK_EXPORT void set_model_binding(struct model_binding *binding);
        AUIK_EXPORT void set_items(acul::vector<acul::string> items);
        AUIK_EXPORT void set_items(const acul::vector<string_view> &items);
        AUIK_EXPORT void insert_item(u32 index, string_view item);
        AUIK_EXPORT void remove_item(u32 index);
        AUIK_EXPORT void set_style_tag(u32 tag_id);
        void set_item_style_tag(u32 tag_id) { _item_style_tag = tag_id; }
        void set_selected_item_style_tag(u32 tag_id) { _selected_item_style_tag = tag_id; }
        void set_popup_item_style_tag(u32 tag_id) { _popup_item_style_tag = tag_id; }
        void set_close_button_style_tag(u32 tag_id) { _close_button_style_tag = tag_id; }
        AUIK_EXPORT void set_changed_icon_create_cb(PFN_on_changed_icon_create cb);
        AUIK_EXPORT widget *change_icon(u32 element_id);
        AUIK_EXPORT const widget *change_icon(u32 element_id) const;
        AUIK_EXPORT void update_item_tags();
        AUIK_EXPORT void sync_tags();
        u32 style_tag() const { return _style.tag_id; }
        acul::vector<acul::string> item_texts() const
        {
            acul::vector<acul::string> out;
            out.reserve(_items.size());
            for (const auto &item : _items) out.push_back(item.tab ? item.tab->str() : acul::string{});
            return out;
        }

        iterator begin() { return iterator(_items.empty() ? nullptr : &_items[0]); }
        iterator end() { return iterator(_items.empty() ? nullptr : &_items[0] + _items.size()); }
        const_iterator begin() const { return const_iterator(_items.empty() ? nullptr : &_items[0]); }
        const_iterator end() const { return const_iterator(_items.empty() ? nullptr : &_items[0] + _items.size()); }
        const_iterator cbegin() const { return begin(); }
        const_iterator cend() const { return end(); }
        bool empty() const { return _items.empty(); }
        size_t child_size() const { return _items.size(); }
        value_type front() { return _items.empty() ? nullptr : _items.front().tab; }
        value_type back() { return _items.empty() ? nullptr : _items.back().tab; }
        const value_type front() const { return _items.empty() ? nullptr : _items.front().tab; }
        const value_type back() const { return _items.empty() ? nullptr : _items.back().tab; }
        AUIK_EXPORT value_type *data();
        AUIK_EXPORT const value_type *data() const;
        value_type item_at(u32 index) { return index < _items.size() ? _items[index].tab : nullptr; }
        const value_type item_at(u32 index) const { return index < _items.size() ? _items[index].tab : nullptr; }
        u32 item_element_id(u32 index) const { return index < _items.size() ? _items[index].element_id : 0u; }
        void set_item_user_data(u32 index, void *data)
        {
            if (index < _items.size()) _items[index].user_data = data;
        }
        void *item_user_data(u32 index) const { return index < _items.size() ? _items[index].user_data : nullptr; }
        AUIK_EXPORT void *item_user_data_by_element_id(u32 element_id) const;

        auik::tabbar_flags tabbar_flags() const { return _tabbar_flags; }
        bool content_width_fit() const { return size_fit(style_size().x); }
        bool clipped() const { return !(_tabbar_flags & detail::get_tabbar_visual_mask()) && !content_width_fit(); }
        bool popup() const { return _tabbar_flags & tabbar_flags::popup; }
        bool scrollable() const { return _tabbar_flags & tabbar_flags::scroll; }
        bool multiple() const { return _tabbar_flags & tabbar_flags::multiple; }
        bool movable() const { return _tabbar_flags & tabbar_flags::movable; }
        bool closable() const { return _tabbar_flags & tabbar_flags::closable; }

        AUIK_EXPORT acul::vector<u32> selected_ids() const;
        AUIK_EXPORT void set_selected(u32 element_id);
        AUIK_EXPORT void set_selected(const acul::vector<u32> &element_ids);
        AUIK_EXPORT bool is_selected(u32 element_id) const;
        AUIK_EXPORT bool is_changed(u32 element_id) const;
        AUIK_EXPORT bool scroll_to_tab(u32 element_id);
        AUIK_EXPORT bool tab_scroll_offset(u32 element_id, f32 &offset) const;
        scroll_data *get_scroll_data() { return &_scroll; }
        const scroll_data *get_scroll_data() const { return &_scroll; }
        AUIK_EXPORT void close_item(u32 element_id);
        tabbar_change_reason change_reason() const { return _change_reason; }
        u32 change_element_id() const { return _change_element_id; }
        bool mark_changed(tabbar_change_reason reason, u32 element_id = 0u)
        {
            _change_reason = reason;
            _change_element_id = element_id;
            const bool prevented = widget::mark_changed();
            if (prevented) _change_reason = tabbar_change_reason::none;
            return prevented;
        }
        bool mark_changed() { return mark_changed(tabbar_change_reason::selection); }
        AUIK_EXPORT u32 insertion_index_at(const amal::vec2 &point) const;
        const amal::vec2 &drag_grab_offset() const { return _drag_grab_offset; }
        u32 item_style_tag() const { return _item_style_tag; }
        u32 selected_item_style_tag() const { return _selected_item_style_tag; }
        u32 popup_item_style_tag() const { return _popup_item_style_tag; }
        u32 close_button_style_tag() const { return _close_button_style_tag; }
        f32 scroll_offset() const { return _scroll.content_offset.x; }
        void set_scroll_offset(f32 value) { _scroll.content_offset.x = amal::max(value, 0.0f); }
        virtual u32 signature() const noexcept override { return AUIK_TAG_TABBAR; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    protected:
        friend class dockspace;
        AUIK_EXPORT u32 drag_element_id() const;
        bool dragging() const { return drag_element_id() != 0u; }
        AUIK_EXPORT void adopt_drag();
        // dockspace owns this constraint. store it relative to the tabbar so translation keeps it aligned.
        void set_drag_bounds(const amal::rect &bounds) { _drag_bounds = {bounds.offset - position(), bounds.size}; }
        amal::rect drag_bounds() const
        {
            if (_drag_bounds.size.x > 0.0f) return {position() + _drag_bounds.offset, _drag_bounds.size};
            return parent() ? parent()->bounds() : amal::rect{};
        }
        AUIK_NO_EXPORT amal::vec2 resolve_drag_visual_position(const amal::vec2 &base, const amal::vec2 &candidate,
                                                const amal::vec2 &size) const;
        AUIK_NO_EXPORT bool draw_transition_targets(draw_ctx &ctx);
        AUIK_NO_EXPORT void rebuild_items();
        AUIK_NO_EXPORT void update_popup_layout();
        AUIK_EXPORT void open_popup();
        AUIK_EXPORT void close_popup(bool refresh_style = true);
        void toggle_popup()
        {
            if (_open) close_popup();
            else open_popup();
        }
        AUIK_NO_EXPORT void update_overflow_button_style();
        AUIK_NO_EXPORT void clamp_scroll_offset();
        AUIK_NO_EXPORT static void scroll_to_callback(scroll_data &data, amal::axis axis);
        AUIK_NO_EXPORT void handle_item_click(u32 element_id);
        AUIK_EXPORT u32 find_index_by_element_id(u32 element_id) const;
        AUIK_NO_EXPORT void reorder_item(u32 from, u32 to);
        AUIK_NO_EXPORT void begin_drag();
        AUIK_EXPORT void end_drag();
        AUIK_EXPORT virtual u16 get_layout_parent_clip_id() const;
        AUIK_EXPORT virtual amal::vec4 get_layout_parent_clip_rect() const;
        AUIK_NO_EXPORT bool update_drag_realtime_order(f32 delta_x);
        AUIK_NO_EXPORT bool swap_drag_with_neighbor(u32 drag_index, u32 neighbor_index);
        AUIK_NO_EXPORT void update_drag_depth();
        AUIK_EXPORT virtual auik::style_state
        resolve_tab_item_state(u32 index, const detail::widget_style_selector_transition &transition) const;
        virtual bool auto_select_first_item() const { return true; }
        AUIK_NO_EXPORT style_update_flags update_item_state(u32 index,
                                                         const detail::widget_style_selector_transition &transition);
        AUIK_NO_EXPORT style_update_flags
        update_tab_item_style(u32 index, const detail::widget_style_selector_transition &transition);
        AUIK_NO_EXPORT style_update_flags
        update_close_button_style(u32 index, const detail::widget_style_selector_transition &transition);
        AUIK_NO_EXPORT style_update_flags
        update_change_icon_style(u32 index, const detail::widget_style_selector_transition &transition);
        AUIK_NO_EXPORT style_update_flags
        update_popup_item_style(u32 index, const detail::widget_style_selector_transition &transition);
        AUIK_NO_EXPORT void update_layout_from_current_bounds(bool min_size_known);
        AUIK_NO_EXPORT amal::vec2 resolve_tab_required_size(u32 index);
        AUIK_NO_EXPORT void ensure_overflow_icon_resources();
        AUIK_NO_EXPORT amal::vec2 measure_overflow_size();
        AUIK_NO_EXPORT void rebuild_from_model_binding();
        AUIK_NO_EXPORT void handle_model_records(const model_records_event &event);
        AUIK_NO_EXPORT void update_item_text(u32 index, string_view text);
        AUIK_NO_EXPORT void sync_selection_from_model_binding();
        AUIK_NO_EXPORT void sync_changed_from_model_binding();
        AUIK_EXPORT virtual item create_tab_item(u32 element_id, string_view text);
        AUIK_NO_EXPORT void release_item(item &item);
        AUIK_NO_EXPORT void sync_items();

        acul::vector<item> _items;
        mutable acul::vector<value_type> _item_data_cache;
        PFN_on_changed_icon_create _on_changed_icon_create = nullptr;
        detail::popup_trigger *_overflow_button = nullptr;
        window *_popup = nullptr;
        const auik::tabbar_flags _tabbar_flags;
        u32 _visible_count = 0u;
        u32 _overflow_start = 0u;
        u32 _next_element_id = 1u;
        u32 _last_selected_element_id = 0u;
        amal::rect _drag_bounds{};
        amal::vec2 _drag_grab_offset{0.0f, 0.0f};
        f32 _drag_position_x = 0.0f;
        bool _drag_moved = false;
        bool _open = false;
        scroll_data _scroll{};
        tabbar_change_reason _change_reason = tabbar_change_reason::none;
        u32 _change_element_id = 0u;
        u32 _item_style_tag = AUIK_STYLE_TAG_TABBAR_ITEM;
        u32 _selected_item_style_tag = AUIK_STYLE_TAG_TABBAR_ITEM_SELECTED;
        u32 _popup_item_style_tag = AUIK_STYLE_TAG_TABBAR_POPUP_ITEM;
        u32 _close_button_style_tag = AUIK_STYLE_TAG_CLOSE_BUTTON;
        u16 _full_clip_id = 0xFFFFu;
        u16 _content_clip_id = 0xFFFFu;
        style_selector _style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_TABBAR};
        model_binding *_model_binding = nullptr;
    };

    AUIK_EXPORT widget *create_tab_changed_icon(u32 id);

    inline tabbar *make_tabbar(u32 id, const acul::vector<string_view> &items,
                               struct tabbar_flags tabbar_flags = tabbar_flags::none,
                               amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<tabbar>(id, items, tabbar_flags, detail::get_tabbar_widget_flags(), inline_size);
    }

    inline tabbar *make_tabbar(u32 id, struct tabbar_flags tabbar_flags = tabbar_flags::none,
                               amal::vec2 inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<tabbar>(id, tabbar_flags, detail::get_tabbar_widget_flags(), inline_size);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream tabbar;
        extern AUIK_EXPORT const umbf::registry::block_stream popup_menu;
    } // namespace streams
} // namespace auik
