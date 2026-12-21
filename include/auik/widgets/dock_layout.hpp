#pragma once

#include <acul/iterator.hpp>
#include <acul/scalars.hpp>
#include <acul/type_traits.hpp>
#include <amal/geometric.hpp>
#include "detail/dock_tree.hpp"
#include "widget.hpp"

#define AUIK_TAG_DOCK_LAYOUT 0xD8A1014Au

namespace auik
{
    struct dock_layout_stream_access;
    using dock_layout_node_id = u32;

    struct dock_layout_node_settings
    {
        u32 style_tag = 0u;
        amal::vec2 size = AUIK_SIZE_FIT;
        amal::vec2 min_size{0.0f, 0.0f};

        dock_layout_node_settings() = default;
        dock_layout_node_settings(const amal::vec2 &node_size, const amal::vec2 &node_min_size = {0.0f, 0.0f})
        {
            size = node_size;
            min_size = node_min_size;
        }
    };

    class dock_layout final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT explicit dock_layout(u32 id, const amal::vec2 &inline_size, struct widget_flags widget_flags);
        AUIK_EXPORT ~dock_layout() override;

        dock_layout_node_id root_node() const { return _tree.root_node(); }
        AUIK_EXPORT dock_layout_node_id create_split(dock_layout_node_id parent, amal::axis axis,
                                                     dock_layout_node_settings settings = {});
        AUIK_EXPORT dock_layout_node_id create_leaf(dock_layout_node_id parent,
                                                    dock_layout_node_settings settings = {});
        AUIK_EXPORT void set_split_axis(dock_layout_node_id node, amal::axis axis);
        AUIK_EXPORT void set_node_settings(dock_layout_node_id node, dock_layout_node_settings settings);
        AUIK_EXPORT void add_child(dock_layout_node_id node, widget *child,
                                   child_layout_flags layout = default_child_layout_flags());
        // detach operations keep widgets alive; the caller takes ownership.
        AUIK_EXPORT bool remove_child(dock_layout_node_id node, widget *child);
        AUIK_EXPORT void clear_node(dock_layout_node_id node);
        AUIK_EXPORT void clear();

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
        AUIK_EXPORT u32 depth_requirement() const override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_attach() override;
        AUIK_EXPORT void on_detach() override;
        u16 content_clip_id() const override { return clip_id(); }
        amal::vec4 content_clip_rect() const override { return clip_rect(clip_id()); }
        u32 signature() const noexcept override { return AUIK_TAG_DOCK_LAYOUT; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        struct item
        {
            class widget *widget = nullptr;
            child_layout_flags layout = default_child_layout_flags();
        };

        struct node
        {
            dock_layout_node_settings settings{};
            amal::axis axis = amal::axis::x;
            dock_layout_node_id parent = 0xFFFFFFFFu;
            acul::vector<dock_layout_node_id> children;
            acul::vector<item> items;
            amal::rect bounds{};
            amal::vec2 required_size{0.0f, 0.0f};
            amal::vec2 style_size{AUIK_SIZE_X_FIT, AUIK_SIZE_Y_FIT};
            amal::vec2 min_size{0.0f, 0.0f};
        };

        template <bool C>
        class basic_item_iterator
        {
            using dock_pointer = acul::conditional_t<C, const dock_layout *, dock_layout *>;

        public:
            using iterator_category = acul::forward_iterator_tag;
            using value_type = item;
            using difference_type = ptrdiff_t;
            using pointer = acul::conditional_t<C, const item *, item *>;
            using reference = acul::conditional_t<C, const item &, item &>;

            basic_item_iterator() = default;
            basic_item_iterator(dock_pointer dock, size_t node_index, size_t item_index)
                : _dock(dock), _node_index(node_index), _item_index(item_index)
            {
                skip_empty_nodes();
            }

            reference operator*() const { return _dock->_tree.nodes()[_node_index].items[_item_index]; }
            pointer operator->() const { return &_dock->_tree.nodes()[_node_index].items[_item_index]; }

            basic_item_iterator &operator++()
            {
                ++_item_index;
                skip_empty_nodes();
                return *this;
            }

            basic_item_iterator operator++(int)
            {
                basic_item_iterator copy = *this;
                ++(*this);
                return copy;
            }

            bool operator==(const basic_item_iterator &other) const
            {
                return _dock == other._dock && _node_index == other._node_index && _item_index == other._item_index;
            }

            bool operator!=(const basic_item_iterator &other) const { return !(*this == other); }

        private:
            void skip_empty_nodes()
            {
                if (!_dock) return;
                while (_node_index < _dock->_tree.nodes().size() &&
                       _item_index >= _dock->_tree.nodes()[_node_index].items.size())
                {
                    ++_node_index;
                    _item_index = 0u;
                }
                if (_node_index >= _dock->_tree.nodes().size()) _item_index = 0u;
            }

            dock_pointer _dock = nullptr;
            size_t _node_index = 0u;
            size_t _item_index = 0u;
        };

        using item_iterator = basic_item_iterator<false>;
        using const_item_iterator = basic_item_iterator<true>;

        template <bool C>
        class basic_item_range
        {
            using dock_pointer = acul::conditional_t<C, const dock_layout *, dock_layout *>;
            using iterator = basic_item_iterator<C>;

        public:
            explicit basic_item_range(dock_pointer dock) : _dock(dock) {}

            iterator begin() const { return iterator{_dock, 0u, 0u}; }
            iterator end() const { return iterator{_dock, _dock ? _dock->_tree.nodes().size() : 0u, 0u}; }

        private:
            dock_pointer _dock = nullptr;
        };

        using item_range = basic_item_range<false>;
        using const_item_range = basic_item_range<true>;

        item_range items() { return item_range{this}; }
        const_item_range items() const { return const_item_range{this}; }
        item_iterator item_begin() { return item_iterator{this, 0u, 0u}; }
        item_iterator item_end() { return item_iterator{this, _tree.nodes().size(), 0u}; }
        const_item_iterator item_begin() const { return const_item_iterator{this, 0u, 0u}; }
        const_item_iterator item_end() const { return const_item_iterator{this, _tree.nodes().size(), 0u}; }

        node *get_node(dock_layout_node_id id);
        const node *get_node(dock_layout_node_id id) const;
        dock_layout_node_id create_node(dock_layout_node_id parent, bool split, dock_layout_node_settings settings);
        void update_node_style_cache(struct node &node);
        amal::vec2 measure_node(dock_layout_node_id id);
        void layout_node(dock_layout_node_id id, const amal::rect &bounds);
        void attach_item(item &item);
        void detach_item(item &item);
        void layout_item(const amal::rect &bounds, item &item);
        detail::dock_tree<node> _tree;

        friend struct dock_layout_stream_access;
    };

    inline dock_layout *make_dock_layout(u32 id, const amal::vec2 &inline_size = AUIK_SIZE_INHERIT)
    {
        return acul::alloc<dock_layout>(
            id, inline_size, widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream dock_layout;
    }
} // namespace auik
