#pragma once

#include <acul/utility.hpp>
#include "selectable.hpp"

namespace auik::detail
{
    class menu_base;
    class menu_group_layer;
    class menu_group;

    class menu_item : public widget
    {
    public:
        AUIK_EXPORT menu_item(menu_base *owner, u32 element_id, string_view text, widget *parent, u32 style_tag_id,
                             u32 selected_style_tag_id);
        AUIK_EXPORT ~menu_item() override;

        menu_item &set_shortcut(const char *shortcut) { return set_shortcut(string_view{shortcut}); }
        AUIK_EXPORT menu_item &set_shortcut(acul::string shortcut);
        AUIK_EXPORT menu_item &set_shortcut(string_view shortcut);
        const acul::string &shortcut() const { return _shortcut; }
        string_view shortcut_source() const { return {_shortcut.c_str(), _shortcut_translated}; }
        string_view source_text() const { return {_text.c_str(), _translated}; }
        bool selected() const { return _selected; }
        void set_selected(bool value) { _selected = value; }
        AUIK_EXPORT menu_group_layer *add_group_layer(u32 group_count = 1u);
        menu_group_layer *group_layer() const { return _group_layer; }
        bool has_group_layer() const;
        u32 element_id() const { return rect().id.element_id; }
        void set_element_id(u32 element_id) { rect().id.element_id = element_id; }
        void on_present(acul::unique_function<void(menu_item &)> callback) { _on_present = acul::move(callback); }
        void prepare_presentation() { if (_on_present) _on_present(*this); }
        menu_base *owner() const { return _owner; }
        style_update_flags update_style() override { return style_update_flags::none; }
        void draw(draw_ctx &) override {}

    private:
        void set_source_text(string_view text);

        acul::unique_function<void(menu_item &)> _on_present;
        menu_base *_owner = nullptr;
        menu_group_layer *_group_layer = nullptr;
        acul::string _text;
        acul::string _shortcut;
        bool _translated = false;
        bool _shortcut_translated = false;
        bool _selected = false;
    };

    class menu_group
    {
        friend class menu_base;

    public:
        menu_group() = default;
        explicit menu_group(menu_base *owner) : _owner(owner) {}
        AUIK_EXPORT ~menu_group();

        AUIK_EXPORT menu_item *add_item(string_view text = {});
        AUIK_EXPORT void add_items(u32 count);
        AUIK_EXPORT void add_items(const acul::vector<acul::string> &items);
        AUIK_EXPORT void add_items(const acul::vector<string_view> &items);
        AUIK_EXPORT void add_items(acul::initializer_list<const char *> items);
        menu_item *operator[](size_t index) const { return _items[index]; }
        size_t size() const { return _items.size(); }
        bool empty() const { return _items.empty(); }
        const acul::vector<menu_item *> &items() const { return _items; }

    private:
        menu_base *_owner = nullptr;
        acul::vector<menu_item *> _items;
    };

    class menu_group_layer
    {
    public:
        menu_group_layer() = default;
        menu_group_layer(menu_base *owner, menu_item *parent_item = nullptr) : _owner(owner), _parent_item(parent_item) {}
        AUIK_EXPORT ~menu_group_layer();

        AUIK_EXPORT menu_group *add_group();
        AUIK_EXPORT void add_groups(u32 count);
        AUIK_EXPORT void clear();
        void set_owner(menu_base *owner) { _owner = owner; }
        menu_group *operator[](size_t index) const { return _groups[index]; }
        size_t size() const { return _groups.size(); }
        bool empty() const { return _groups.empty(); }
        const acul::vector<menu_group *> &groups() const { return _groups; }
        menu_item *parent_item() const { return _parent_item; }

    private:
        menu_base *_owner = nullptr;
        menu_item *_parent_item = nullptr;
        acul::vector<menu_group *> _groups;
    };

    class menu_base
    {
    public:
        menu_base() : _root_layer(this) {}
        menu_base(widget *owner, u32 item_style_tag, u32 selected_item_style_tag)
            : _owner(owner),
              _item_style_tag(item_style_tag),
              _selected_item_style_tag(selected_item_style_tag),
              _root_layer(this)
        {
        }
        AUIK_EXPORT ~menu_base();

        menu_base(const menu_base &) = delete;
        menu_base &operator=(const menu_base &) = delete;

        AUIK_EXPORT void configure(widget *owner, u32 item_style_tag, u32 selected_item_style_tag);
        AUIK_EXPORT void reset();
        AUIK_EXPORT menu_item *create_item(string_view text, widget *parent = nullptr);
        AUIK_EXPORT menu_item *find_item(u32 element_id);
        AUIK_EXPORT const menu_item *find_item(u32 element_id) const;
        AUIK_EXPORT void add_existing_item(menu_group *group, menu_item *item);
        AUIK_EXPORT void release_group_items(menu_group *group);
        AUIK_EXPORT void set_item_style_tags(u32 item_style_tag, u32 selected_item_style_tag);
        AUIK_EXPORT void set_next_element_id(u32 value);
        AUIK_EXPORT void reserve_next_element_id(u32 used_id);

        menu_group_layer &root_layer() { return _root_layer; }
        const menu_group_layer &root_layer() const { return _root_layer; }
        const acul::vector<menu_item *> &owned_items() const { return _owned_items; }
        u32 next_element_id() const { return _next_element_id; }
        widget *owner_widget() const { return _owner; }
        u32 owner_widid() const { return _owner ? _owner->id() : 0u; }
        u32 item_style_tag() const { return _item_style_tag; }
        u32 selected_item_style_tag() const { return _selected_item_style_tag; }

    private:
        friend class menu_group;

        widget *_owner = nullptr;
        u32 _item_style_tag = AUIK_STYLE_TAG_COMBO_BOX_ITEM;
        u32 _selected_item_style_tag = AUIK_STYLE_TAG_COMBO_BOX_ITEM_SELECTED;
        u32 _next_element_id = 1u;
        menu_group_layer _root_layer;
        acul::vector<menu_item *> _owned_items;
    };
} // namespace auik::detail
