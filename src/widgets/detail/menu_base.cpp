#include <acul/utility.hpp>
#include <auik/widgets/detail/menu_base.hpp>

namespace auik::detail
{
    static acul::vector<string_view> make_string_views(const acul::vector<acul::string> &items)
    {
        acul::vector<string_view> out;
        out.reserve(items.size());
        for (const auto &item : items) out.push_back(string_view{item});
        return out;
    }

    static acul::vector<string_view> make_string_views(acul::initializer_list<const char *> items)
    {
        acul::vector<string_view> out;
        out.reserve(items.size());
        for (const char *item : items) out.push_back(string_view{item});
        return out;
    }

    menu_item::menu_item(menu_base *owner, u32 element_id, string_view text, widget *parent, u32 style_tag_id,
                         u32 selected_style_tag_id)
        : widget(owner ? owner->owner_widid() : 0u, widget_flags::visible, event_flags::none,
                 {{0.0f, 0.0f}, {0.0f, 0.0f}}, style_tag_id),
          _owner(owner)
    {
        (void)selected_style_tag_id;
        rect().id = make_element_id(owner ? owner->owner_widid() : 0u, style_tag_id, element_id);
        set_parent(parent);
        set_focus_parent(owner ? owner->owner_widget() : nullptr);
        set_source_text(text);
    }

    menu_item::~menu_item()
    {
        if (_group_layer) acul::release(_group_layer);
        _group_layer = nullptr;
    }

    menu_item &menu_item::set_shortcut(acul::string shortcut)
    {
        _shortcut = acul::move(shortcut);
        _shortcut_translated = false;
        return *this;
    }

    menu_item &menu_item::set_shortcut(string_view shortcut)
    {
        _shortcut = shortcut.str ? shortcut.str : "";
        _shortcut_translated = shortcut.translated;
        return *this;
    }

    void menu_item::set_source_text(string_view text)
    {
        _text = text.str ? text.str : "";
        _translated = text.translated;
    }

    menu_group_layer *menu_item::add_group_layer(u32 group_count)
    {
        if (!_group_layer) _group_layer = acul::alloc<menu_group_layer>(_owner, this);
        for (u32 i = 0u; i < group_count; ++i) _group_layer->add_group();
        return _group_layer;
    }

    bool menu_item::has_group_layer() const { return _group_layer && !_group_layer->empty(); }

    menu_group::~menu_group() { _items.clear(); }

    menu_item *menu_group::add_item(string_view text)
    {
        auto *item = _owner ? _owner->create_item(text) : nullptr;
        _items.push_back(item);
        return item;
    }

    void menu_group::add_items(u32 count)
    {
        for (u32 i = 0u; i < count; ++i) add_item({});
    }

    void menu_group::add_items(const acul::vector<acul::string> &items) { add_items(make_string_views(items)); }

    void menu_group::add_items(const acul::vector<string_view> &items)
    {
        for (auto text : items) add_item(text);
    }

    void menu_group::add_items(acul::initializer_list<const char *> items) { add_items(make_string_views(items)); }

    menu_group_layer::~menu_group_layer() { clear(); }

    menu_group *menu_group_layer::add_group()
    {
        auto *group = acul::alloc<menu_group>(_owner);
        _groups.push_back(group);
        return group;
    }

    void menu_group_layer::add_groups(u32 count)
    {
        while (_groups.size() < count) add_group();
    }

    void menu_group_layer::clear()
    {
        for (auto *group : _groups) acul::release(group);
        _groups.clear();
    }

    menu_base::~menu_base() { reset(); }

    void menu_base::configure(widget *owner, u32 item_style_tag, u32 selected_item_style_tag)
    {
        _owner = owner;
        _item_style_tag = item_style_tag;
        _selected_item_style_tag = selected_item_style_tag;
        _root_layer.set_owner(this);
    }

    void menu_base::reset()
    {
        _root_layer.clear();
        for (auto *item : _owned_items) acul::release(item);
        _owned_items.clear();
        _next_element_id = 1u;
    }

    menu_item *menu_base::create_item(string_view text, widget *parent)
    {
        const u32 element_id = _next_element_id++;
        auto *item = acul::alloc<menu_item>(this, element_id, text, parent, _item_style_tag, _selected_item_style_tag);
        _owned_items.push_back(item);
        return item;
    }

    menu_item *menu_base::find_item(u32 element_id)
    {
        for (auto *item : _owned_items)
            if (item && item->element_id() == element_id) return item;
        return nullptr;
    }

    const menu_item *menu_base::find_item(u32 element_id) const
    {
        for (auto *item : _owned_items)
            if (item && item->element_id() == element_id) return item;
        return nullptr;
    }

    void menu_base::add_existing_item(menu_group *group, menu_item *item)
    {
        if (group) group->_items.push_back(item);
    }

    void menu_base::release_group_items(menu_group *group)
    {
        if (!group) return;
        for (auto *item : group->_items)
        {
            if (!item) continue;
            for (auto it = _owned_items.begin(); it != _owned_items.end(); ++it)
            {
                if (*it != item) continue;
                _owned_items.erase(it);
                break;
            }
            acul::release(item);
        }
        group->_items.clear();
    }

    void menu_base::set_item_style_tags(u32 item_style_tag, u32 selected_item_style_tag)
    {
        _item_style_tag = item_style_tag;
        _selected_item_style_tag = selected_item_style_tag;
        for (auto *item : _owned_items)
        {
            if (!item) continue;
            item->set_rect_tag_id(item_style_tag);
        }
    }

    void menu_base::set_next_element_id(u32 value) { _next_element_id = value; }

    void menu_base::reserve_next_element_id(u32 used_id)
    {
        _next_element_id = amal::max(_next_element_id, used_id + 1u);
    }
} // namespace auik::detail
