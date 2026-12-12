#include <acul/assert.hpp>
#include <acul/utility.hpp>
#include <auik/detail/depth.hpp>
#include <auik/widgets/dock_layout.hpp>
#include "../core/session_stream_utils.hpp"

namespace auik
{
    static inline f32 dock_axis_size(const amal::vec2 &value, amal::axis axis)
    {
        return axis == amal::axis::x ? value.x : value.y;
    }

    static inline f32 dock_cross_size(const amal::vec2 &value, amal::axis axis)
    {
        return axis == amal::axis::x ? value.y : value.x;
    }

    static inline amal::vec2 make_dock_axis_size(amal::axis axis, f32 main, f32 cross)
    {
        return axis == amal::axis::x ? amal::vec2{main, cross} : amal::vec2{cross, main};
    }

    static inline void set_dock_axis_size(amal::vec2 &value, amal::axis axis, f32 size)
    {
        if (axis == amal::axis::x) value.x = size;
        else value.y = size;
    }

    static inline void set_dock_axis_offset(amal::vec2 &value, amal::axis axis, f32 offset)
    {
        if (axis == amal::axis::x) value.x = offset;
        else value.y = offset;
    }

    amal::vec2 dock_layout::measure_node(dock_layout_node_id id)
    {
        auto *node = get_node(id);
        if (!node) return {};
        update_node_style_cache(*node);
        amal::vec2 required = node->min_size;
        if (!node->children.empty())
        {
            f32 main = 0.0f;
            f32 cross = 0.0f;
            for (dock_layout_node_id child_id : node->children)
            {
                const amal::vec2 child_required = measure_node(child_id);
                main += dock_axis_size(child_required, node->axis);
                cross = amal::max(cross, dock_cross_size(child_required, node->axis));
            }
            required = amal::max(required, make_dock_axis_size(node->axis, main, cross));
        }
        else
        {
            for (auto &item : node->items)
            {
                if (item.widget) item.widget->update_layout_min_size();
                required = amal::max(required, (item.widget ? item.widget->required_size() : amal::vec2{0.0f, 0.0f}));
            }
        }

        if (size_concrete(node->style_size.x)) required.x = amal::max(required.x, node->style_size.x);
        if (size_concrete(node->style_size.y)) required.y = amal::max(required.y, node->style_size.y);
        node->required_size = required;
        return required;
    }

    void dock_layout::layout_node(dock_layout_node_id id, const amal::rect &bounds)
    {
        auto *node = get_node(id);
        if (!node) return;
        node->bounds = bounds;
        if (node->children.empty())
        {
            for (auto &item : node->items) layout_item(node->bounds, item);
            return;
        }

        const f32 main_available = amal::max(dock_axis_size(bounds.size, node->axis), 0.0f);
        const f32 cross_available = amal::max(dock_cross_size(bounds.size, node->axis), 0.0f);
        f32 fixed_total = 0.0f;
        size_t fill_count = 0u;

        for (dock_layout_node_id child_id : node->children)
        {
            auto *child = get_node(child_id);
            if (!child) continue;
            update_node_style_cache(*child);
            const f32 style_size = dock_axis_size(child->style_size, node->axis);
            const f32 min_size = dock_axis_size(child->min_size, node->axis);
            if (size_fill(style_size))
            {
                ++fill_count;
                continue;
            }
            if (size_concrete(style_size)) fixed_total += amal::max(style_size, min_size);
            else fixed_total += amal::max(dock_axis_size(child->required_size, node->axis), min_size);
        }

        const f32 fill_size =
            fill_count > 0u ? amal::max(main_available - fixed_total, 0.0f) / static_cast<f32>(fill_count) : 0.0f;
        f32 cursor = dock_axis_size(bounds.offset, node->axis);
        const f32 end = cursor + main_available;

        for (size_t i = 0; i < node->children.size(); ++i)
        {
            auto *child = get_node(node->children[i]);
            if (!child) continue;
            const f32 style_main = dock_axis_size(child->style_size, node->axis);
            const f32 min_main = dock_axis_size(child->min_size, node->axis);
            f32 child_main = 0.0f;
            if (size_fill(style_main)) child_main = fill_size;
            else if (size_concrete(style_main)) child_main = style_main;
            else child_main = dock_axis_size(child->required_size, node->axis);
            child_main = amal::max(child_main, min_main);
            child_main = amal::min(child_main, amal::max(end - cursor, 0.0f));

            amal::rect child_bounds = bounds;
            set_dock_axis_offset(child_bounds.offset, node->axis, cursor);
            set_dock_axis_size(child_bounds.size, node->axis, child_main);
            if (node->axis == amal::axis::x) child_bounds.size.y = cross_available;
            else child_bounds.size.x = cross_available;
            layout_node(node->children[i], child_bounds);
            cursor += child_main;
        }
    }

    dock_layout_node_id dock_layout::create_node(dock_layout_node_id parent, bool split,
                                                 dock_layout_node_settings settings)
    {
        ACUL_REQUIRE(parent < _tree.nodes().size() && "parent dock node is invalid");
        dock_layout_node_id id = static_cast<dock_layout_node_id>(_tree.nodes().size());
        node node{};
        node.parent = parent;
        node.settings = settings;
        update_node_style_cache(node);
        _tree.append(parent, acul::move(node));
        auto &parent_node = _tree.nodes()[parent];
        if (split) _tree.nodes()[id].axis = parent_node.axis;
        return id;
    }

    void dock_layout::update_node_style_cache(struct node &node)
    {
        node.style_size = node.settings.size;
        node.min_size = node.settings.min_size;
        if (node.settings.style_tag == 0u) return;
        const style_id style_id = get_theme()->get_resolved_style(node.settings.style_tag, 0u, 0u, style_state::normal);
        const class style &style = get_theme()->get_style(style_id);
        node.style_size = style.size();
        node.min_size = {amal::max(node.settings.min_size.x, style.min_width()),
                         amal::max(node.settings.min_size.y, style.min_height())};
    }

    static inline amal::vec2 dock_layout_align_pos(const amal::rect &bounds, const amal::vec2 &size,
                                                   child_layout_flags layout)
    {
        amal::vec2 pos = bounds.offset;
        if (layout & child_layout_flags::aright) pos.x += amal::max(bounds.size.x - size.x, 0.0f);
        else if (layout & child_layout_flags::hcenter)
            pos.x += amal::floor(amal::max(bounds.size.x - size.x, 0.0f) * 0.5f);

        if (layout & child_layout_flags::bottom) pos.y += amal::max(bounds.size.y - size.y, 0.0f);
        else if (layout & child_layout_flags::vcenter)
            pos.y += amal::floor(amal::max(bounds.size.y - size.y, 0.0f) * 0.5f);
        return pos;
    }

    dock_layout::dock_layout(u32 id, const amal::vec2 &inline_size, struct widget_flags widget_flags)
        : widget(id, widget_flags, event_flags::none, {{0.0f, 0.0f}, inline_size}, AUIK_TAG_DOCK_LAYOUT)
    {
    }

    dock_layout::~dock_layout()
    {
        acul::vector<class widget *> children;
        for (const auto &node : _tree.nodes())
            for (const auto &item : node.items)
                if (item.widget) children.push_back(item.widget);
        clear();
        for (auto *child : children) acul::release(child);
    }

    dock_layout_node_id dock_layout::create_split(dock_layout_node_id parent, amal::axis axis,
                                                  dock_layout_node_settings settings)
    {
        const auto id = create_node(parent, true, settings);
        get_node(id)->axis = axis;
        return id;
    }

    dock_layout_node_id dock_layout::create_leaf(dock_layout_node_id parent, dock_layout_node_settings settings)
    {
        return create_node(parent, false, settings);
    }

    void dock_layout::set_split_axis(dock_layout_node_id node, amal::axis axis)
    {
        if (auto *n = get_node(node)) n->axis = axis;
    }

    void dock_layout::set_node_settings(dock_layout_node_id node, dock_layout_node_settings settings)
    {
        if (auto *n = get_node(node))
        {
            n->settings = settings;
            update_node_style_cache(*n);
        }
    }

    void dock_layout::add_child(dock_layout_node_id node, widget *child, child_layout_flags layout)
    {
        ACUL_ASSERT(child && "child is null");
        item item{};
        item.widget = child;
        item.layout = layout;
        if (auto *n = get_node(node))
        {
            attach_item(item);
            n->items.push_back(item);
        }
    }

    dock_layout::node *dock_layout::get_node(dock_layout_node_id id)
    {
        return _tree.attached(id) ? _tree.get(id) : nullptr;
    }

    const dock_layout::node *dock_layout::get_node(dock_layout_node_id id) const
    {
        return _tree.attached(id) ? _tree.get(id) : nullptr;
    }

    bool dock_layout::remove_child(dock_layout_node_id id, widget *child)
    {
        auto *node = get_node(id);
        if (!node || !child) return false;
        for (size_t i = 0; i < node->items.size(); ++i)
            if (node->items[i].widget == child)
            {
                detach_item(node->items[i]);
                node->items.erase(node->items.begin() + i);
                return true;
            }
        return false;
    }

    void dock_layout::clear_node(dock_layout_node_id id)
    {
        if (auto *node = get_node(id))
        {
            for (auto &item : node->items) detach_item(item);
            node->items.clear();
        }
    }

    void dock_layout::clear()
    {
        for (auto &node : _tree.nodes())
            for (auto &item : node.items) detach_item(item);
        _tree.reset();
    }

    style_update_flags dock_layout::update_style()
    {
        style_update_flags flags = style_update_flags::none;
        for (item &item : items())
            if (item.widget && item.widget->visible()) flags |= item.widget->update_style_invalidated();
        return flags;
    }

    void dock_layout::update_layout_min_size_force() { set_required_size(measure_node(root_node())); }

    void dock_layout::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();
        set_layout_size(resolve_layout_size_from_required());
        widget::update_layout(true);
        set_clip_id(parent() ? parent()->content_clip_id() : clip_id());
        layout_node(root_node(), bounds());
    }

    void dock_layout::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        for (item &item : items())
            if (item.widget) item.widget->translate(delta);
    }

    void dock_layout::reset_clip_rect_records()
    {
        widget::reset_clip_rect_records();
        for (item &item : items())
            if (item.widget) item.widget->reset_clip_rect_records();
    }

    void dock_layout::rebuild_clip_rects()
    {
        set_clip_id(parent() ? parent()->content_clip_id() : clip_id());
        for (item &item : items())
            if (item.widget && item.widget->visible()) item.widget->rebuild_clip_rects();
    }

    void dock_layout::reset_draw_records()
    {
        for (item &item : items())
            if (item.widget) item.widget->reset_draw_records();
    }

    void dock_layout::invalidate_style()
    {
        widget::invalidate_style();
        for (item &item : items())
            if (item.widget) item.widget->invalidate_style();
    }

    bool dock_layout::update_locale()
    {
        bool changed = widget::update_locale();
        for (item &item : items())
            if (item.widget) changed |= item.widget->update_locale();
        return changed;
    }

    void dock_layout::add_state_flags_inherit(widget_state_flags flags)
    {
        widget::add_state_flags_inherit(flags);
        if ((flags & widget_state_flags::visible) && !visible()) flags &= ~widget_state_flags::visible;
        for (auto &item : items())
            if (item.widget) item.widget->add_state_flags_inherit(flags);
    }

    void dock_layout::remove_state_flags_inherit(widget_state_flags flags)
    {
        widget::remove_state_flags_inherit(flags);
        for (auto &item : items())
            if (item.widget) item.widget->remove_state_flags_inherit(flags);
    }

    u32 dock_layout::depth_requirement() const
    {
        u32 requirement = 1u;
        for (const item &item : items())
            if (item.widget && item.widget->visible()) requirement += amal::max(item.widget->depth_requirement(), 1u);
        return requirement;
    }

    void dock_layout::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        detail::depth_cursor cursor(this->depth_range(), depth_requirement());
        cursor.next(1u);
        for (item &item : items())
            if (item.widget && item.widget->visible())
                item.widget->update_depth(cursor.next(amal::max(item.widget->depth_requirement(), 1u)));
    }

    void dock_layout::draw(draw_ctx &ctx)
    {
        if (!visible() && !(ctx.reason & draw_reason_flags::invalidate)) return;
        for (item &item : items())
            if (item.widget && (item.widget->visible() || (ctx.reason & draw_reason_flags::invalidate)))
                item.widget->draw_local(ctx);
    }

    void dock_layout::on_attach()
    {
        widget::on_attach();
        for (item &item : items())
            if (item.widget && (item.widget->widget_flags & widget_flags::attachable)) item.widget->on_attach();
    }

    void dock_layout::on_detach()
    {
        for (item &item : items())
            if (item.widget && (item.widget->widget_flags & widget_flags::attachable)) item.widget->on_detach();
        widget::on_detach();
    }

    void dock_layout::attach_item(item &item)
    {
        if (!item.widget) return;
        item.widget->set_parent(this);
        item.widget->set_focus_parent(this);
        item.widget->update_style_invalidated();
        if (detail::get_context().id_map.find(id()) != detail::get_context().id_map.end() &&
            (item.widget->widget_flags & widget_flags::attachable))
            item.widget->on_attach();
    }

    void dock_layout::detach_item(item &item)
    {
        if (!item.widget) return;
        if (detail::get_context().id_map.find(item.widget->id()) != detail::get_context().id_map.end() &&
            (item.widget->widget_flags & widget_flags::attachable))
            item.widget->on_detach();
        item.widget->set_parent(nullptr);
        item.widget->set_focus_parent(nullptr);
    }

    void dock_layout::layout_item(const amal::rect &bounds, item &item)
    {
        if (!item.widget) return;
        const amal::vec2 required = item.widget->required_size();
        amal::vec2 layout_size = required;
        if (item.widget->width_fill()) layout_size.x = bounds.size.x;
        if (item.widget->height_fill()) layout_size.y = bounds.size.y;
        layout_size = amal::min(layout_size, bounds.size);
        item.widget->set_position(dock_layout_align_pos(bounds, layout_size, item.layout));
        item.widget->set_layout_size(layout_size);
        item.widget->update_layout(true);
        item.widget->rebuild_clip_rects();
    }

    struct dock_layout_stream_access
    {
        static void write_settings(acul::bin_stream &stream, const dock_layout_node_settings &settings)
        {
            stream.write(settings.style_tag).write(settings.size).write(settings.min_size);
        }

        static dock_layout_node_settings read_settings(acul::bin_stream &stream)
        {
            dock_layout_node_settings settings{};
            stream.read(settings.style_tag).read(settings.size).read(settings.min_size);
            return settings;
        }

        static void write(acul::bin_stream &stream, umbf::block *block)
        {
            const auto *layout = static_cast<dock_layout *>(block);
            detail::write_widget_common_data(stream, *layout);
            const auto &nodes = layout->_tree.nodes();
            stream.write(static_cast<u32>(nodes.size()));
            for (const auto &node : nodes)
            {
                write_settings(stream, node.settings);
                stream.write(static_cast<u8>(node.axis))
                    .write(node.parent)
                    .write(static_cast<u32>(node.children.size()));
                if (!node.children.empty()) stream.write(node.children.data(), node.children.size());

                acul::vector<dock_layout::item> items;
                acul::vector<class widget *> blocks;
                for (const auto &item : node.items)
                {
                    if (!item.widget || !(item.widget->widget_flags & widget_flags::cache_snapshot)) continue;
                    items.push_back(item);
                    blocks.push_back(item.widget);
                }
                stream.write(static_cast<u32>(items.size()));
                for (const auto &item : items) stream.write(static_cast<u32>(item.layout));
                stream.write(blocks);
            }
        }

        static umbf::block *read(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            auto *layout = acul::alloc<dock_layout>(common.id, common.inline_size, widget_flags(common.widget_flags));
            detail::apply_widget_common_data(layout, common);
            layout->_tree.nodes().clear();

            u32 node_count = 0u;
            stream.read(node_count);
            if (node_count == 0u) node_count = 1u;
            layout->_tree.nodes().resize(node_count);
            for (u32 node_i = 0u; node_i < node_count; ++node_i)
            {
                auto &node = layout->_tree.nodes()[node_i];
                const auto settings = read_settings(stream);
                u8 axis = static_cast<u8>(amal::axis::x);
                stream.read(axis).read(node.parent);
                node.axis = static_cast<amal::axis>(axis);
                node.settings = settings;
                layout->set_node_settings(node_i, settings);
                u32 child_count = 0u;
                stream.read(child_count);
                node.children.resize(child_count);
                if (!node.children.empty()) stream.read(node.children.data(), node.children.size());

                u32 item_count = 0u;
                stream.read(item_count);
                acul::vector<child_layout_flags> item_layouts;
                item_layouts.reserve(item_count);
                for (u32 item_i = 0u; item_i < item_count; ++item_i)
                {
                    u32 item_layout = 0u;
                    stream.read(item_layout);
                    item_layouts.push_back(child_layout_flags(item_layout));
                }
                acul::vector<class widget *> blocks;
                stream.read(blocks);
                if (blocks.size() != item_layouts.size())
                {
                    for (auto *item : blocks)
                        if (item) acul::release(item);
                    acul::release(layout);
                    throw acul::runtime_error("invalid dock layout item count");
                }
                for (u32 item_i = 0u; item_i < item_count; ++item_i)
                {
                    auto *widget = blocks[item_i];
                    if (!widget) continue;
                    layout->add_child(node_i, widget, item_layouts[item_i]);
                }
            }
            return layout;
        }
    };

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream dock_layout{dock_layout_stream_access::read,
                                                                          dock_layout_stream_access::write};
    }
} // namespace auik
