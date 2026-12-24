#include <acul/assert.hpp>
#include <acul/cstring.hpp>
#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/detail/depth.hpp>
#include <auik/pipelines.hpp>
#include <auik/widgets/detail/popup_trigger.hpp>
#include <auik/widgets/detail/selectable.hpp>
#include <auik/widgets/detail/table_base.hpp>
#include <auik/widgets/dockspace.hpp>
#include <auik/widgets/menu.hpp>
#include "../core/session_stream_utils.hpp"

#define AUIK_DOCKSPACE_VERTICAL_DROP_HIT_SIZE      50.0f
#define AUIK_DOCKSPACE_VERTICAL_DROP_BAND_FRACTION (1.0f / 3.0f)

namespace auik
{
    dockspace_context *get_dockspace_context()
    {
        auto &ctx = detail::get_context();
        if (!ctx.dockspace_context) ctx.dockspace_context = acul::alloc<dockspace_context>();
        return ctx.dockspace_context;
    }

    void destroy_dockspace_context()
    {
        if (!detail::g_context || !detail::g_context->dockspace_context) return;
        detail::release_global_depth(detail::g_context->dockspace_context->drag_depth);
        acul::release(detail::g_context->dockspace_context);
        detail::g_context->dockspace_context = nullptr;
    }

    void register_dockspace(dockspace *dockspace)
    {
        if (!dockspace) return;
        auto *ctx = get_dockspace_context();
        for (auto *item : ctx->docks)
            if (item == dockspace) return;
        ctx->docks.push_back(dockspace);
    }

    void unregister_dockspace(dockspace *dockspace)
    {
        if (!detail::g_context || !detail::g_context->dockspace_context || !dockspace) return;
        auto &docks = detail::g_context->dockspace_context->docks;
        for (u32 i = 0; i < docks.size(); ++i)
        {
            if (docks[i] != dockspace) continue;
            docks.erase(docks.begin() + i);
            break;
        }
    }

    void enable_dockspace_drag_zones(window *window)
    {
        if (!window) return;
        auto *ctx = get_dockspace_context();
        ctx->drag_depth.owner = ctx;
        ctx->drag_depth.update_depth = [](void *owner, const amal::vec2 &) {
            auto *dock_ctx = static_cast<dockspace_context *>(owner);
            dock_ctx->drag_zones_dirty = true;
            if (dock_ctx->drag_zones_enabled)
                for (auto *dock : dock_ctx->docks)
                    if (dock) dock->update_drag_zones();
        };
        detail::acquire_global_depth(ctx->drag_depth);
        ctx->drag_window = window;
        ctx->drag_zones_enabled = true;
        ctx->drag_zones_dirty = true;
        detail::get_context().dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        for (auto *dock : ctx->docks)
            if (dock) dock->update_drag_zones();
        ctx->drag_zones_dirty = false;
        mark_host_refresh_request();
    }

    void disable_dockspace_drag_zones(window *window, const char *reason)
    {
        (void)reason;
        if (!detail::g_context || !detail::g_context->dockspace_context) return;
        auto *ctx = detail::g_context->dockspace_context;
        if (window && ctx->drag_window != window) return;
        ctx->drag_window = nullptr;
        ctx->drag_zones_enabled = false;
        detail::release_global_depth(ctx->drag_depth);
        ctx->drag_zones_dirty = true;
        detail::get_context().dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        for (auto *dock : ctx->docks)
            if (dock) dock->update_drag_zones();
        ctx->drag_zones_dirty = false;
        mark_host_refresh_request();
    }

    static inline amal::vec2 get_dock_overlay_depth_range()
    {
        const auto *dock = detail::get_context().dockspace_context;
        return dock && dock->drag_depth.index < global_depth_slot_count
                   ? detail::global_depth_range(dock->drag_depth.index)
                   : amal::vec2{0, 0};
    }

    static f32 get_dock_drop_zone_visual_depth() { return detail::next_depth(get_dock_overlay_depth_range()); }

    static f32 get_dock_tab_panel_hit_depth()
    {
        const amal::vec2 range = get_dock_overlay_depth_range();
        return (range.x + range.y) * 0.5f;
    }

    static f32 get_dock_helper_hit_depth() { return detail::next_depth(get_dock_overlay_depth_range()); }

    static amal::vec2 get_tabbar_drag_grab_offset(tabbar *tabbar, const amal::vec2 &fallback)
    {
        if (!tabbar) return fallback;
        return tabbar->drag_grab_offset();
    }

    bool dockspace::tabbar_drag_escaped(tabbar *tabbar, u32 element_id) const
    {
        if (!tabbar || element_id == 0u) return false;
        u32 index = static_cast<u32>(-1);
        for (u32 i = 0u; i < tabbar->child_size(); ++i)
        {
            if (tabbar->item_element_id(i) != element_id) continue;
            index = i;
            break;
        }
        if (index >= tabbar->child_size()) return false;

        const auto own_bounds = tabbar->bounds();
        const auto *tab = tabbar->item_at(index);
        const f32 tab_width = tab ? amal::max(tab->size().x, 1.0f) : own_bounds.size.y;
        const auto panel = tabbar->drag_bounds();
        const f32 grab_x = tabbar->drag_grab_offset().x;
        const f32 min_x = panel.offset.x;
        const f32 max_x = amal::max(min_x, panel.offset.x + panel.size.x - tab_width);
        const f32 escape_x = tab_width * 0.5f;
        const f32 escape_y = amal::max(own_bounds.size.y, 1.0f);
        const auto mouse = detail::get_io().mouse_pos;
        // compare the unconstrained position: the visual tab stays at the panel edge.
        const f32 logical_x = mouse.x - grab_x;
        return logical_x < min_x - escape_x || logical_x > max_x + escape_x ||
               mouse.y < own_bounds.offset.y - escape_y || mouse.y > own_bounds.offset.y + own_bounds.size.y + escape_y;
    }

    static f32 axis_size(const amal::vec2 &value, amal::axis axis) { return axis == amal::axis::x ? value.x : value.y; }

    static f32 cross_size(const amal::vec2 &value, amal::axis axis)
    {
        return axis == amal::axis::x ? value.y : value.x;
    }

    static amal::vec2 make_axis_size(amal::axis axis, f32 main, f32 cross)
    {
        return axis == amal::axis::x ? amal::vec2{main, cross} : amal::vec2{cross, main};
    }

    static void set_axis_size(amal::vec2 &value, amal::axis axis, f32 size)
    {
        if (axis == amal::axis::x) value.x = size;
        else value.y = size;
    }

    static amal::rect snap_layout_rect(const amal::rect &rect)
    {
        const f32 x0 = amal::ceil(rect.offset.x);
        const f32 y0 = amal::ceil(rect.offset.y);
        const f32 x1 = amal::floor(rect.offset.x + rect.size.x);
        const f32 y1 = amal::floor(rect.offset.y + rect.size.y);
        return {{x0, y0}, {amal::max(x1 - x0, 0.0f), amal::max(y1 - y0, 0.0f)}};
    }

    static bool has_resize_helper_flag(const dockspace_resize_flags &flags, amal::axis axis)
    {
        return axis == amal::axis::x ? (flags & dockspace_resize_flags::resize_helper_x)
                                     : (flags & dockspace_resize_flags::resize_helper_y);
    }

    static bool has_visible_resize_helper_flag(const dockspace_resize_flags &flags, amal::axis axis)
    {
        return axis == amal::axis::x ? (flags & dockspace_resize_flags::visible_resize_helper_x)
                                     : (flags & dockspace_resize_flags::visible_resize_helper_y);
    }

    static style_state resolve_resize_helper_state(const detail::rect_data &rect, const detail::rect_data &hit_rect)
    {
        const auto &ctx = detail::get_context();
        if (ctx.io.drag_id == rect.id) return style_state::active;
        const auto mouse = ctx.io.mouse_pos;
        const auto &bounds = hit_rect.bounds;
        const bool inside_hitbox = mouse.x >= bounds.offset.x && mouse.y >= bounds.offset.y &&
                                   mouse.x < bounds.offset.x + bounds.size.x &&
                                   mouse.y < bounds.offset.y + bounds.size.y;
        if (ctx.hover_id == rect.id && inside_hitbox) return style_state::hover;
        return style_state::normal;
    }

    static u32 resize_helper_tag_for_axis(amal::axis axis)
    {
        return axis == amal::axis::x ? AUIK_TAG_DOCKSPACE_RESIZE_HELPER_V : AUIK_TAG_DOCKSPACE_RESIZE_HELPER_H;
    }

    static bool is_resize_helper_tag(u32 tag_id)
    {
        return tag_id == AUIK_TAG_DOCKSPACE_RESIZE_HELPER_V || tag_id == AUIK_TAG_DOCKSPACE_RESIZE_HELPER_H;
    }

    static void update_existing_resize_helper_hit(draw_data_id &draw_id, const detail::rect_data &rect)
    {
        if (draw_id.hit_id == AUIK_INVALID_DRAW_DATA_ID) return;
        update_hit_rect(draw_id.hit_id, rect, true);
    }

    static u32 make_dockspace_tabbar_id(u32 dockspace_id, dock_node_id node_id)
    {
        return dockspace_id + AUIK_DOCKSPACE_TABBAR_ID_BASE + node_id;
    }

    static amal::vec2 make_dockspace_tabbar_depth_range(const amal::vec2 &dock_depth_range)
    {
        amal::vec2 tabbar_range{};
        detail::assign_next_depth(detail::depth_work_range(dock_depth_range), tabbar_range);
        return tabbar_range;
    }

    static bool is_valid_depth_range(const amal::vec2 &range) { return range.y > range.x; }

    static amal::rect make_resize_helper_hit_bounds(amal::axis axis, const amal::rect &bounds, const amal::vec4 &margin)
    {
        amal::rect hit_bounds = bounds;
        if (axis == amal::axis::x)
        {
            hit_bounds.offset.x -= margin.x;
            hit_bounds.size.x += margin.x + margin.z;
        }
        else
        {
            hit_bounds.offset.y -= margin.y;
            hit_bounds.size.y += margin.y + margin.w;
        }
        return snap_layout_rect(hit_bounds);
    }

    static bool can_invalidate_dock_chrome()
    {
        auto &ctx = detail::get_context();
        const auto *stream = get_primary_quads_stream();
        return ctx.gpu_ctx && stream && stream->runtime_data;
    }

    static void invalidate_window_draw_records(window *window)
    {
        if (!window || !can_invalidate_dock_chrome()) return;
        window->invalidate_draw_commands(draw_reason_flags::layout);
    }

    static bool remove_root_widget(class widget *widget) { return remove_widget_from_root_unsync(widget); }

    static void update_dock_root_depths(widget *dock)
    {
        // A nested dock changes its ancestors' requirements too. redistribute only that tree.
        auto *root = dock;
        while (root->parent()) root = root->parent();
        root->update_depth(root->depth_range());
    }

    static void rerecord_root_widgets_after(widget *anchor)
    {
        if (!anchor || anchor->parent()) return;
        auto &ctx = detail::get_context();
        bool after_anchor = false;
        for (auto *widget : ctx.widget_tree)
        {
            if (!after_anchor)
            {
                after_anchor = widget == anchor;
                continue;
            }
            if (!widget) continue;
            widget->invalidate_draw_commands(draw_reason_flags::layout);
            widget->reset_draw_records();
            widget->update_draw_commands(draw_reason_flags::full_redraw | draw_reason_flags::record);
        }
        ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
    }

    dockspace::dockspace(u32 id, struct widget_flags widget_flags)
        : widget(id, widget_flags, event_flags::click | event_flags::hover | event_flags::drag | event_flags::drop,
                 {{0.0f, 0.0f}, {0.0f, 0.0f}}, AUIK_TAG_DOCKSPACE)
    {
        set_size(AUIK_SIZE_FILL);
    }

    dockspace::~dockspace()
    {
        for (auto &node : _tree.nodes()) clear_node_windows(node);
    }

    struct dockspace::node *dockspace::node(dock_node_id node) { return _tree.get(node); }
    const struct dockspace::node *dockspace::node(dock_node_id node) const { return _tree.get(node); }

    dock_node_id dockspace::create_node(dock_node_id parent, bool split, dock_node_settings settings, size_t position)
    {
        ACUL_REQUIRE(parent < _tree.nodes().size() && "parent dock node is invalid");
        dock_node_id id = static_cast<dock_node_id>(_tree.nodes().size());
        struct node node{};
        node.parent = parent;
        node.settings = settings;
        _tree.append(parent, acul::move(node), position);
        if (split) _tree.nodes()[id].axis = _tree.nodes()[parent].axis;
        return id;
    }

    dock_node_id dockspace::create_split(dock_node_id parent, amal::axis axis, dock_node_settings settings)
    {
        dock_node_id id = create_node(parent, true, settings);
        _tree.nodes()[id].axis = axis;
        return id;
    }

    dock_node_id dockspace::create_leaf(dock_node_id parent, dock_node_settings settings)
    {
        return create_node(parent, false, settings);
    }

    void dockspace::set_split_axis(dock_node_id node, amal::axis axis)
    {
        if (auto *n = this->node(node)) n->axis = axis;
    }

    void dockspace::set_node_settings(dock_node_id node, dock_node_settings settings)
    {
        if (auto *n = this->node(node))
        {
            const bool recreate_tabbar = n->tabbar && (n->settings.tabbar_flags != settings.tabbar_flags ||
                                                       n->settings.tabpanel != settings.tabpanel);
            n->settings = settings;
            if (recreate_tabbar) clear_node_chrome(*n);
        }
    }

    void dockspace::set_new_node_settings(dock_node_settings settings) { _new_node_settings = settings; }

    void dockspace::set_policy_flags(dockspace_flags flags)
    {
        if (_policy_flags == flags) return;
        if (!(flags & dockspace_flags::collapse) || !(flags & dockspace_flags::tabpanel))
        {
            for (auto &node : _tree.nodes())
            {
                if (!node.content_collapsed) continue;
                restore_node_height(node);
                sync_node_window_visibility(node);
            }
        }
        _policy_flags = flags;
        _drag_zones_dirty = true;
        if (!attached()) return;
        auto &ctx = detail::get_context();
        ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        update_layout_sync(true);
        mark_host_refresh_request();
    }

    void dockspace::set_docking_enabled(bool enabled)
    {
        dockspace_flags flags = _policy_flags;
        if (enabled) flags |= dockspace_flags::docking;
        else flags &= ~dockspace_flags::docking;
        set_policy_flags(flags);
    }

    void dockspace::set_tabpanel_enabled(bool enabled)
    {
        dockspace_flags flags = _policy_flags;
        if (enabled) flags |= dockspace_flags::tabpanel;
        else flags &= ~dockspace_flags::tabpanel;
        set_policy_flags(flags);
    }

    bool dockspace::needs_node_tab_panel(const struct node &node) const
    {
        return tabpanel_enabled() && node.settings.tabpanel && !node.windows.empty();
    }

    void dockspace::attach_window(window *window)
    {
        if (!window) return;
        window->set_parent(this);
        window->set_focus_parent(this);
        window->window_flags |= window_flags::docked;
        window->window_flags &= ~(window_flags::movable | window_flags::resizable);
        window->sync_window_flags();
        window->reset_clip_rect_records();
        window->update_style_invalidated();
        if (window->preserves_dock_size())
        {
            // Keep the floating request in inline_size, including across UI snapshots.
            window->set_requested_size(AUIK_SIZE_FIT);
            window->invalidate_layout_measure();
        }
        auto &map = detail::get_context().id_map;
        const bool dockspace_attached = map.find(id()) != map.end();
        if (dockspace_attached && (window->widget_flags & widget_flags::attachable))
            static_cast<class widget *>(window)->on_attach();
    }

    void dockspace::detach_window(window *window, const amal::rect *undocked_bounds)
    {
        if (!window) return;
        auto &map = detail::get_context().id_map;
        const bool window_attached = map.find(window->id()) != map.end();
        if (window_attached && (window->widget_flags & widget_flags::attachable))
            static_cast<class widget *>(window)->on_detach();
        if (undocked_bounds) window->rect().bounds = *undocked_bounds;
        window->window_flags &= ~window_flags::docked;
        window->set_parent(nullptr);
        window->set_focus_parent(nullptr);
        window->update_style_invalidated();
        const auto request = window->resolve_style_size_from_inline(window->inline_size(), window->size());
        window->set_requested_size(request);
        window->_auto_size = {size_fit(request.x), size_fit(request.y)};
        window->invalidate_layout_measure();
    }

    window *dockspace::active_window(struct node &node)
    {
        if (node.windows.empty()) return nullptr;
        const size_t index = selected_window_index(node);
        return index < node.windows.size() ? node.windows[index] : nullptr;
    }

    f32 dockspace::preserved_node_size(const struct node &node, amal::axis axis) const
    {
        if (node.windows.empty()) return 0.0f;
        const size_t index = selected_window_index(node);
        const auto *window = index < node.windows.size() ? node.windows[index] : nullptr;
        if (!window || !window->preserves_dock_size()) return 0.0f;
        return amal::ceil(amal::max(axis_size(node.required_size, axis), axis_size(node.resize_min_size, axis)));
    }

    window *dockspace::extract_window(struct node &node, window *window, amal::rect *out_undocked_bounds)
    {
        if (!window) return nullptr;
        const size_t selected = selected_window_index(node);
        for (size_t i = 0; i < node.windows.size(); ++i)
        {
            if (node.windows[i] != window) continue;
            if (out_undocked_bounds)
                *out_undocked_bounds = i < node.undocked_bounds.size() ? node.undocked_bounds[i] : window->bounds();
            node.windows.erase(node.windows.begin() + i);
            if (i < node.undocked_bounds.size()) node.undocked_bounds.erase(node.undocked_bounds.begin() + i);
            node.active_window_index = node.windows.empty()
                                           ? static_cast<size_t>(-1)
                                           : amal::min(selected - (i < selected ? 1u : 0u), node.windows.size() - 1u);
            node.record_active_window = true;

            return window;
        }
        return nullptr;
    }

    void dockspace::remove_empty_node(dock_node_id node_id)
    {
        auto *node = this->node(node_id);
        if (!node || !node->children.empty() || !node->windows.empty()) return;
        clear_node_chrome(*node);
        clear_node_mask(*node);
        _tree.detach(node_id);
        node->settings.flags = dockspace_resize_flags::none;
    }

    void dockspace::undock_window(dock_node_id node_id, window *window)
    {
        auto *node = this->node(node_id);
        if (!node || !window)
        {
            return;
        }

        auto *previous = active_window(*node);
        amal::rect undocked_bounds{};
        invalidate_window_draw_records(window);
        class window *extracted = extract_window(*node, window, &undocked_bounds);
        if (!extracted) return;
        detach_window(extracted, &undocked_bounds);
        extracted->window_flags |= window_flags::decorated | window_flags::movable | window_flags::resizable;
        extracted->window_flags &= ~window_flags::docked;
        extracted->sync_window_flags();
        extracted->reset_draw_records();
        extracted->set_auto_position(false, false);
        if (node->windows.empty()) remove_empty_node(node_id);
        else if (needs_node_tab_panel(*node)) sync_node_tabbar(node_id, *node);
        notify_tab_switched(node_id, *node, previous);
        update_layout_sync(true);
        add_widget_to_root(extracted);
        if (_on_tab_undock) _on_tab_undock(extracted);
        const auto viewport = get_widget_viewport_rect(extracted);
        extracted->set_root_viewport_origin({viewport.x, viewport.y});
        extracted->update_style_invalidated();
        extracted->update_layout(false);
        extracted->rebuild_clip_rects();
        focus_widget(extracted);
        extracted->update_draw_commands(draw_reason_flags::record);
        auto &ctx = detail::get_context();
        ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        mark_host_refresh_request();
    }

    void dockspace::close_window(dock_node_id node_id, window *window)
    {
        auto *node = this->node(node_id);
        if (!node || !window) return;
        auto *previous = active_window(*node);
        if (node->tabbar && node->tabbar->child_size() == node->windows.size())
        {
            for (size_t i = 0; i < node->windows.size(); ++i)
            {
                if (node->windows[i] != window) continue;
                const u32 element_id = node->tabbar->item_element_id(static_cast<u32>(i));
                invalidate_window_draw_records(window);
                detach_window(window, i < node->undocked_bounds.size() ? &node->undocked_bounds[i] : nullptr);
                node->windows.erase(node->windows.begin() + i);
                if (i < node->undocked_bounds.size()) node->undocked_bounds.erase(node->undocked_bounds.begin() + i);
                node->active_window_index = static_cast<size_t>(-1);
                node->record_active_window = true;
                node->tabbar->close_item(element_id);
                if (node->windows.empty()) remove_empty_node(node_id);
                else node->active_window_index = selected_window_index(*node);
                notify_tab_switched(node_id, *node, previous);
                acul::release(window);
                update_layout_sync(true);
                mark_host_refresh_request();
                return;
            }
        }

        amal::rect undocked_bounds{};
        invalidate_window_draw_records(window);
        class window *extracted = extract_window(*node, window, &undocked_bounds);
        if (!extracted) return;
        detach_window(extracted, &undocked_bounds);
        if (node->windows.empty()) remove_empty_node(node_id);
        else if (needs_node_tab_panel(*node)) sync_node_tabbar(node_id, *node);
        notify_tab_switched(node_id, *node, previous);
        acul::release(extracted);
        update_layout_sync(true);
    }

    void dockspace::close_group(dock_node_id node_id)
    {
        auto *node = this->node(node_id);
        if (!node) return;
        clear_windows(node_id);
        remove_empty_node(node_id);
        update_layout_sync(true);
    }

    void dockspace::notify_tab_switched(dock_node_id id, struct node &node, window *previous)
    {
        auto *current = active_window(node);
        if (current != previous && _on_tab_switched && attached()) _on_tab_switched(id, previous, current);
    }

    bool dockspace::activate_window(window *window)
    {
        for (dock_node_id id = 0; id < _tree.nodes().size(); ++id)
        {
            auto &node = _tree.nodes()[id];
            for (u32 index = 0; index < node.windows.size(); ++index)
            {
                if (node.windows[index] != window) continue;
                set_node_collapsed(id, false);
                if (node.tabbar && node.active_window_index != index)
                {
                    node.tabbar->set_selected(node.tabbar->item_element_id(index));
                    handle_tabbar_changed(id, tabbar_change_reason::selection);
                }
                return true;
            }
        }
        return false;
    }

    void dockspace::add_window(dock_node_id node, window *window)
    {
        auto *n = this->node(node);
        ACUL_ENSURE(n && "dock node is invalid");
        ACUL_ASSERT(window && "window is null");
        auto *previous = active_window(*n);
        n->undocked_bounds.push_back(window->bounds());
        attach_window(window);
        n->windows.push_back(window);
        n->active_window_index = n->windows.size() - 1u;
        n->record_active_window = true;
        if (attached() && needs_node_tab_panel(*n))
        {
            sync_node_tabbar(node, *n);
        }
        if (_on_tab_attach && attached()) _on_tab_attach(node, window);
        notify_tab_switched(node, *n, previous);
        auto &map = detail::get_context().id_map;
        if (map.find(id()) != map.end()) update_dock_root_depths(this);
    }

    bool dockspace::dock_drag_window_to_tab_panel(window *window, dock_node_id node_id)
    {
        auto *node = this->node(node_id);
        if (!node || !window) return false;
        if (!docking_enabled()) return false;
        if (!node->tabbar || window->parent() || (window->window_flags & window_flags::docked)) return false;

        auto *previous = active_window(*node);
        const u32 insert_index = amal::min<u32>(node->tabbar->insertion_index_at(detail::get_io().mouse_pos),
                                                static_cast<u32>(node->windows.size()));
        window->restore_hit_depth();
        disable_dockspace_drag_zones(window, "tab-panel");

        invalidate_window_draw_records(window);
        window->reset_draw_records();
        if (!remove_root_widget(window)) return false;

        node = this->node(node_id);
        if (!node) return false;
        node->undocked_bounds.insert(node->undocked_bounds.begin() + insert_index, window->bounds());
        attach_window(window);
        node->windows.insert(node->windows.begin() + insert_index, window);
        node->active_window_index = insert_index;
        node->record_active_window = true;

        sync_node_tabbar(node_id, *node);
        if (_on_tab_attach) _on_tab_attach(node_id, window);
        notify_tab_switched(node_id, *node, previous);
        if (!node->tabbar || insert_index >= node->tabbar->child_size()) return true;
        const u32 element_id = node->tabbar->item_element_id(insert_index);
        if (element_id == 0u) return true;
        node->tabbar->set_selected(element_id);
        node->tabbar->update_style_invalidated();
        // transfer drag ownership before layout. tabbar derives the dragged tab from the shared
        // context, so the inserted window cannot reinitialize the existing dock allocation.
        auto &ctx = detail::get_context();
        ctx.io.drag_id = make_element_id(node->tabbar->id(), node->tabbar->item_style_tag(), element_id);
        ctx.io.clicked_id = ctx.io.drag_id;
        ctx.io.last_drag_pos = ctx.io.mouse_pos;
        ctx.io.drag_key_flags = ctx.io.active_mouse_buttons;
        ctx.frame_cache.drag_widget_id = node->tabbar->id();
        update_dock_root_depths(this);
        update_layout_sync(true);

        node = this->node(node_id);
        if (!node || !node->tabbar) return true;
        node->tabbar->adopt_drag();
        node->tabbar->invalidate_draw_commands(draw_reason_flags::layout);
        node->tabbar->reset_draw_records();
        node->tabbar->update_draw_commands(draw_reason_flags::layout | draw_reason_flags::record);
        // root removal/slot compaction may invalidate retained draw records outside this dock.
        redraw_all_commands();
        ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        mark_host_refresh_request();
        return true;
    }

    void dockspace::clear_node_windows(struct node &node, window *retained)
    {
        clear_node_mask(node);
        for (size_t i = 0; i < node.windows.size(); ++i)
        {
            auto *window = node.windows[i];
            if (!window) continue;
            invalidate_window_draw_records(window);
            // this window is being destroyed, not converted into a floating window.
            // detach its lifetime hooks without resolving styles or rebuilding its presentation.
            const auto &map = detail::get_context().id_map;
            if (map.find(window->id()) != map.end() && (window->widget_flags & widget_flags::attachable))
                static_cast<class widget *>(window)->on_detach();
            window->set_parent(nullptr);
            window->set_focus_parent(nullptr);
            if (window != retained) acul::release(window);
        }
        node.windows.clear();
        node.undocked_bounds.clear();
        node.active_window_index = static_cast<size_t>(-1);
        node.record_active_window = false;
        clear_node_chrome(node);
    }

    void dockspace::clear_node_chrome(struct node &node)
    {
        if (node.header)
        {
            if (node.header->attached()) node.header->on_detach();
            if (can_invalidate_dock_chrome()) node.header->invalidate_draw_commands(draw_reason_flags::layout);
            acul::release(node.header);
            node.header = nullptr;
            node.tabbar = nullptr;
        }
        if ((node.tab_panel_draw.render_id != AUIK_INVALID_DRAW_DATA_ID ||
             node.tab_panel_draw.hit_id != AUIK_INVALID_DRAW_DATA_ID) &&
            can_invalidate_dock_chrome())
        {
            auto *quads_stream = get_primary_quads_stream();
            draw_ctx ctx{draw_reason_flags::layout | draw_reason_flags::invalidate};
            ctx.hit_allowed = false;
            if (node.tab_panel_draw.render_id != AUIK_INVALID_DRAW_DATA_ID)
                emit_quads_instance(ctx, quads_stream, node.tab_panel_draw, {}, node.tab_panel_rect, false, false);
            if (node.tab_panel_draw.hit_id != AUIK_INVALID_DRAW_DATA_ID)
            {
                detail::rect_data hidden_hit = node.tab_panel_rect;
                hidden_hit.bounds.size = {0.0f, 0.0f};
                update_hit_rect(node.tab_panel_draw.hit_id, hidden_hit, true);
            }
        }
        detail::get_context().dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        node.tab_panel_rect.bounds = {};
        node.tab_panel_draw = {};
    }

    void dockspace::clear_windows(dock_node_id node)
    {
        if (auto *n = this->node(node))
        {
            auto *previous = active_window(*n);
            clear_node_windows(*n, previous);
            notify_tab_switched(node, *n, previous);
            if (previous) acul::release(previous);
        }
    }

    void dockspace::clear()
    {
        for (dock_node_id id = 0; id < _tree.nodes().size(); ++id) clear_windows(id);
        _tree.reset();
    }

    style_update_flags dockspace::update_style()
    {
        style_update_flags out = style_update_flags::none;
        out |= resolve_style_selector(_surface_style, id(), parent() ? parent()->id() : 0u, style_state());
        out |= resolve_style_selector(_leaf_style, id(), parent() ? parent()->id() : 0u, style_state());
        out |= resolve_style_selector(_resize_helper_style, id(), parent() ? parent()->id() : 0u, style_state());
        out |= resolve_style_selector(_resize_helper_drag_style, id(), parent() ? parent()->id() : 0u, style_state());
        out |= resolve_style_selector(_tab_panel_style, id(), parent() ? parent()->id() : 0u, style_state());
        const auto transition = detail::get_widget_style_selector_transition(id());
        if (is_resize_helper_tag(transition.prev_id.tag_id) || is_resize_helper_tag(transition.current_id.tag_id))
        {
            out |= style_update_flags::redraw;
            auto &ctx = detail::get_context();
            if (ctx.hover_id.widget_id == id() && is_resize_helper_tag(ctx.hover_id.tag_id))
            {
                if (const auto *helper = resize_helper_from_element(ctx.hover_id.element_id);
                    helper && helper->interactive)
                {
                    detail::set_window_cursor(helper->axis == amal::axis::x ? detail::cursor::resize_ew
                                                                            : detail::cursor::resize_ns,
                                              ctx.window_ctx);
                }
            }
        }
        for (dock_node_id node_id = 0u; node_id < _tree.nodes().size(); ++node_id)
        {
            auto &node = _tree.nodes()[node_id];
            if (node.header) out |= node.header->update_style_invalidated();
            for (auto *window : node.windows)
                if (window) out |= window->update_style_invalidated();
        }
        return out;
    }

    void dockspace::sync_node_tabbar(dock_node_id node_id, struct node &node)
    {
        if (!needs_node_tab_panel(node))
        {
            clear_node_chrome(node);
            return;
        }

        if (!node.tabbar)
        {
            node.tabbar = acul::alloc<tabbar>(make_dockspace_tabbar_id(id(), node_id), acul::vector<acul::string>{},
                                              node.settings.tabbar_flags, detail::get_tabbar_widget_flags(),
                                              amal::vec2{AUIK_SIZE_X_FILL, AUIK_SIZE_Y_FIT});
            node.header = make_block(make_dockspace_tabbar_id(id(), node_id) ^ AUIK_TAG_DOCKSPACE_TAB_PANEL);
            node.header->set_parent(this);
            if (_on_node_attach) _on_node_attach(node_id, *node.header, *node.tabbar);
            node.header->add_child(
                node.tabbar, make_layout_flags(child_layout::inline_, horizontal_align::left, vertical_align::center));
            node.tabbar->set_style_tag(AUIK_STYLE_TAG_DOCK_TABBAR);
            node.tabbar->set_item_style_tag(AUIK_STYLE_TAG_DOCK_TAB_ITEM);
            node.tabbar->set_selected_item_style_tag(AUIK_STYLE_TAG_DOCK_TAB_ITEM_SELECTED);
            node.tabbar->set_focus_parent(this);
            node.tabbar->bind()
                .on_click([this, node_id](click_event &event) { handle_tabbar_click(node_id, event); })
                .on_change([this, node_id](change_event &) {
                    auto *node = this->node(node_id);
                    if (!node || !node->tabbar) return;
                    handle_tabbar_changed(node_id, node->tabbar->change_reason());
                })
                .on_drag([this, node_id](drag_event &e) {
                    if (e.state != key_press_state::repeat) return;
                    auto *node = this->node(node_id);
                    if (!node || !node->tabbar) return;
                    const auto drag_id = detail::get_context().io.drag_id;
                    if (drag_id.widget_id != node->tabbar->id() || drag_id.tag_id != node->tabbar->item_style_tag())
                        return;
                    if (!tabbar_drag_escaped(node->tabbar, drag_id.element_id)) return;
                    if (handle_tabbar_drag_escape(node_id, drag_id.element_id)) e.prevent_default();
                });
            node.tabbar->update_style_invalidated();
            node.header->update_depth(is_valid_depth_range(_tabbar_depth_range)
                                          ? _tabbar_depth_range
                                          : make_dockspace_tabbar_depth_range(this->depth_range()));
            auto &map = detail::get_context().id_map;
            if (map.find(id()) != map.end() && (node.tabbar->widget_flags & widget_flags::attachable))
                node.header->on_attach();
        }

        bool same_titles = node.tabbar->child_size() == node.windows.size();
        if (same_titles)
        {
            for (size_t i = 0; i < node.windows.size(); ++i)
            {
                const auto title = node.windows[i]->get_title();
                const auto current = node.tabbar->item_at(static_cast<u32>(i))->source_text();
                if (current.translated != title.translated ||
                    acul::strcmp(current.str ? current.str : "", title.str ? title.str : "") != 0)
                {
                    same_titles = false;
                    break;
                }
            }
        }
        if (same_titles)
        {
            for (size_t i = 0; i < node.windows.size() && i < node.tabbar->child_size(); ++i)
                node.tabbar->set_item_user_data(static_cast<u32>(i), node.windows[i]);
            if (node.record_active_window && node.active_window_index < node.tabbar->child_size())
            {
                node.tabbar->set_selected(node.tabbar->item_element_id(static_cast<u32>(node.active_window_index)));
                node.tabbar->update_style_invalidated();
            }
            return;
        }

        acul::vector<string_view> title_views;
        title_views.reserve(node.windows.size());
        for (auto *window : node.windows) title_views.push_back(window->get_title());
        node.tabbar->set_items(title_views);
        for (size_t i = 0; i < node.windows.size() && i < node.tabbar->child_size(); ++i)
            node.tabbar->set_item_user_data(static_cast<u32>(i), node.windows[i]);
        if (node.record_active_window && node.active_window_index < node.tabbar->child_size())
            node.tabbar->set_selected(node.tabbar->item_element_id(static_cast<u32>(node.active_window_index)));
        node.tabbar->update_style_invalidated();
        node.header->update_depth(is_valid_depth_range(_tabbar_depth_range)
                                      ? _tabbar_depth_range
                                      : make_dockspace_tabbar_depth_range(this->depth_range()));
    }

    bool dockspace::initialize_node_width(dock_node_id node_id)
    {
        measure_node(root_node());

        dock_node_id current_id = node_id;
        while (current_id != AUIK_DOCK_NODE_INVALID)
        {
            auto *current = this->node(current_id);
            if (!current || current->parent == AUIK_DOCK_NODE_INVALID) return false;
            auto *parent = this->node(current->parent);
            if (!parent) return false;

            if (parent->axis == amal::axis::x)
            {
                // A direct child is still uninitialized; its parent must distribute it according to FILL.
                // only an existing ancestor needs cross-axis expansion for the new leaf minimum.
                if (current_id == node_id) return false;
                const f32 initial_width = amal::max(amal::ceil(current->resize_min_size.x), current->bounds.size.x);
                if (initial_width <= 0.0f) return false;
                if (current->bounds.size.x == initial_width) return false;
                current->bounds.size.x = initial_width;
                return true;
            }

            current_id = current->parent;
        }
        return false;
    }

    void dockspace::update_drag_zones()
    {
        if (auto *parent_widget = parent(); parent_widget && parent_widget->signature() == AUIK_TAG_WIDGET_STACK &&
                                            !static_cast<widget_stack *>(parent_widget)->is_active_child(this))
            return;

        const auto *dock_ctx = detail::g_context ? detail::g_context->dockspace_context : nullptr;
        const bool enabled = dock_ctx && dock_ctx->drag_zones_enabled && dock_ctx->drag_window;
        const bool dirty = _drag_zones_dirty || (dock_ctx && dock_ctx->drag_zones_dirty);
        sync_drag_zone_helpers(enabled, dirty);
        update_draw_commands(draw_reason_flags::layout);
    }

    void dockspace::sync_drag_zone_helpers(bool enabled, bool dirty)
    {
        auto *overlay_stream = get_overlay_quads_stream();
        if (dirty || !enabled)
        {
            while (_resize_helper_count > 0u && _resize_helpers[_resize_helper_count - 1u].drop_zone)
            {
                --_resize_helper_count;
                auto &helper = _resize_helpers[_resize_helper_count];
                if (helper.draw_in_overlay && helper.draw.render_id != AUIK_INVALID_DRAW_DATA_ID && overlay_stream &&
                    overlay_stream->invalidate_data_in_stream)
                {
                    overlay_stream->invalidate_data_in_stream(overlay_stream, helper.draw);
                    helper.draw.render_id = AUIK_INVALID_DRAW_DATA_ID;
                }
                helper.visible = false;
                helper.interactive = false;
                helper.drop_zone = false;
                helper.draw_in_overlay = false;
                helper.rect.bounds.size = {0.0f, 0.0f};
                helper.hit_rect.bounds.size = {0.0f, 0.0f};
                update_existing_resize_helper_hit(helper.hit_draw, helper.hit_rect);
            }
        }
        if (enabled)
        {
            if (dirty)
            {
                add_root_drop_helpers();
                add_vertical_drop_helpers(root_node());
            }
            _drag_zones_dirty = false;
        }
        else _drag_zones_dirty = true;

        for (size_t i = 0; i < _resize_helper_count; ++i)
        {
            auto &helper = _resize_helpers[i];
            if (!helper.drop_zone) continue;
            helper.interactive = enabled;
        }
    }

    size_t dockspace::selected_window_index(const struct node &node) const
    {
        if (!node.tabbar || node.windows.empty()) return 0u;
        const auto selected_ids = node.tabbar->selected_ids();
        if (selected_ids.empty()) return 0u;
        for (u32 index = 0u; index < node.tabbar->child_size(); ++index)
            if (node.tabbar->item_element_id(index) == selected_ids[0])
                return amal::min(static_cast<size_t>(index), node.windows.size() - 1u);
        return 0u;
    }

    amal::vec2 dockspace::measure_node(dock_node_id node_id)
    {
        auto *node = this->node(node_id);
        if (!node) return {0.0f, 0.0f};

        amal::vec2 required = node_id == root_node() ? amal::vec2{0.0f} : amal::vec2{80.0f};
        amal::vec2 minimum = required;
        if (!node->children.empty())
        {
            f32 main = 0.0f;
            f32 cross = 0.0f;
            f32 min_main = 0.0f;
            f32 min_cross = 0.0f;
            f32 requested_main = 0.0f;
            f32 requested_cross = 0.0f;
            for (dock_node_id child_id : node->children)
            {
                const auto *child = this->node(child_id);
                const amal::vec2 child_required = measure_node(child_id);
                main += axis_size(child_required, node->axis);
                cross = amal::max(cross, cross_size(child_required, node->axis));
                if (child)
                {
                    min_main += axis_size(child->resize_min_size, node->axis);
                    min_cross = amal::max(min_cross, cross_size(child->resize_min_size, node->axis));
                    const f32 child_main = axis_size(child->requested_size, node->axis);
                    requested_main += size_concrete(child_main) ? child_main : axis_size(child_required, node->axis);
                    // A floating window's bounds are retained for a later undock, not used as the
                    // cross-axis initializer of its dock branch. dock width is seeded by the style minimum.
                    requested_cross = amal::max(requested_cross, cross_size(child->resize_min_size, node->axis));
                }
            }
            if (_resize_helper_style.id == theme::STYLE_ID_INVALID) update_style();
            const amal::vec4 helper_padding = get_theme()->get_style(_resize_helper_style.id).padding();
            const f32 helper_main_size = node->axis == amal::axis::x
                                             ? amal::max(helper_padding.x + helper_padding.z, 1.0f)
                                             : amal::max(helper_padding.y + helper_padding.w, 1.0f);
            const f32 spacing = amal::max(get_theme()->get_style(_surface_style.id).inline_spacing(), 0.0f);
            for (size_t i = 1; i < node->children.size(); ++i)
            {
                const auto *before = this->node(node->children[i - 1]);
                const auto *after = this->node(node->children[i]);
                const bool visible = before && after &&
                                     has_visible_resize_helper_flag(before->settings.flags, node->axis) &&
                                     has_visible_resize_helper_flag(after->settings.flags, node->axis);
                const f32 gap = amal::max(spacing, visible ? helper_main_size : 0.0f);
                main += gap;
                min_main += gap;
                requested_main += gap;
            }
            required = amal::max(required, make_axis_size(node->axis, main, cross));
            minimum = amal::max(minimum, make_axis_size(node->axis, min_main, min_cross));
            node->requested_size = make_axis_size(node->axis, requested_main, requested_cross);
        }
        else
        {
            if (needs_node_tab_panel(*node)) sync_node_tabbar(node_id, *node);
            // selection changes must reach the subtree before measuring: hidden children
            // do not contribute to container measurements.
            sync_node_window_visibility(*node);
            const size_t selected_index = selected_window_index(*node);
            node->requested_size = {AUIK_SIZE_X_FILL, AUIK_SIZE_Y_FILL};
            if (!node->content_collapsed)
                for (size_t i = 0; i < node->windows.size(); ++i)
                {
                    auto *window = node->windows[i];
                    if (!window) continue;
                    window->update_style_invalidated();
                    if (i != selected_index) continue;
                    minimum = amal::max(minimum, window->min_size());
                    node->requested_size = window->requested_size();
                    window->update_layout_min_size();
                    required = amal::max(required, window->required_size());
                }
            if (needs_node_tab_panel(*node) && node->tabbar)
            {
                if (_tab_panel_style.id == theme::STYLE_ID_INVALID) update_style();
                node->header->update_layout_min_size();
                const auto padding = get_theme()->get_style(_tab_panel_style.id).padding();
                const auto chrome = node->header->required_size();
                const f32 chrome_height = chrome.y + padding.y + padding.w;
                required.x = amal::max(required.x, chrome.x + padding.x + padding.z);
                minimum.x = amal::max(minimum.x, chrome.x + padding.x + padding.z);
                if (node->content_collapsed)
                {
                    required.y = chrome_height;
                    minimum.y = chrome_height;
                }
                else
                {
                    required.y += chrome_height;
                    minimum.y += chrome_height;
                }
            }
        }

        required = amal::max(required, minimum);
        node->resize_min_size = minimum;
        node->required_size = required;
        return required;
    }

    void dockspace::update_layout_min_size_force()
    {
        if (_surface_style.id == theme::STYLE_ID_INVALID) update_style();
        const amal::vec2 root_required = measure_node(root_node());
        const auto padding = get_theme()->get_style(_surface_style.id).padding();
        set_required_size(root_required + amal::vec2{padding.x + padding.z, padding.y + padding.w});
    }

    void dockspace::layout_leaf_window(struct node &node, window *window)
    {
        if (!window) return;
        window->set_position(node.content_bounds.offset);
        window->set_layout_size(node.content_bounds.size);
        window->update_layout(false);
        window->rebuild_clip_rects();
    }

    void dockspace::layout_leaf_window_fast(struct node &node, window *window)
    {
        if (!window) return;
        window->set_position(node.content_bounds.offset);
        window->set_layout_size(node.content_bounds.size);
        window->update_layout(true);
        window->rebuild_clip_rects();
    }

    void dockspace::sync_node_window_visibility(struct node &node)
    {
        const size_t selected_index = selected_window_index(node);
        for (size_t i = 0; i < node.windows.size(); ++i)
        {
            auto *window = node.windows[i];
            if (!window) continue;
            const bool visible = !node.content_collapsed && i == selected_index;
            if (window->visible() == visible) continue;
            if (visible) window->set_visible();
            else window->unset_visible();
            window->sync_widget_flags();
        }
    }

    bool dockspace::prepare_active_window(struct node &node, bool force_record, bool record_pass)
    {
        if (node.windows.empty())
        {
            node.active_window_index = static_cast<size_t>(-1);
            node.record_active_window = false;
            return false;
        }
        const size_t selected_index = selected_window_index(node);
        sync_node_window_visibility(node);
        bool changed = false;

        if (node.active_window_index != selected_index)
        {
            if (!record_pass && node.active_window_index < node.windows.size())
            {
                if (auto *prev_window = node.windows[node.active_window_index])
                    prev_window->invalidate_draw_commands(draw_reason_flags::layout);
            }
            node.active_window_index = selected_index;
            if (!record_pass)
            {
                force_record = true;
                node.record_active_window = true;
            }
            changed = true;
        }

        for (size_t i = 0; i < node.windows.size(); ++i)
        {
            auto *window = node.windows[i];
            if (!window) continue;
            const bool active = i == selected_index;
            if (!active) continue;

            if (!node.content_collapsed) layout_leaf_window(node, window);
            if (force_record)
            {
                window->invalidate_draw_commands(draw_reason_flags::layout);
                window->reset_draw_records();
                node.record_active_window = true;
                changed = true;
            }
        }
        return changed;
    }

    bool dockspace::sync_active_windows(dock_node_id node_id, bool record_pass)
    {
        auto *node = this->node(node_id);
        if (!node) return false;
        bool changed = false;
        for (dock_node_id child_id : node->children) changed |= sync_active_windows(child_id, record_pass);
        if (!node->children.empty()) return changed;
        return changed | prepare_active_window(*node, false, record_pass);
    }

    size_t dockspace::begin_resize_helpers()
    {
        const size_t previous_count = _resize_helper_count;
        _resize_helper_count = 0u;
        auto *overlay_stream = get_overlay_quads_stream();
        for (auto &helper : _resize_helpers)
        {
            if (helper.draw_in_overlay && helper.draw.render_id != AUIK_INVALID_DRAW_DATA_ID && overlay_stream &&
                overlay_stream->invalidate_data_in_stream)
            {
                overlay_stream->invalidate_data_in_stream(overlay_stream, helper.draw);
                helper.draw.render_id = AUIK_INVALID_DRAW_DATA_ID;
            }
            helper.visible = false;
            helper.interactive = false;
            helper.drop_zone = false;
            helper.draw_in_overlay = false;
            helper.rect.bounds = {};
        }
        return previous_count;
    }

    amal::rect dockspace::add_resize_helper(dock_node_id parent, size_t before_child, size_t after_child,
                                            amal::axis axis, const amal::rect &bounds, bool visible, bool interactive,
                                            bool drop_zone, const amal::rect *hit_bounds)
    {
        const amal::rect snapped_bounds = snap_layout_rect(bounds);
        if (!visible && !interactive && !drop_zone) return snapped_bounds;
        if (_resize_helper_count >= _resize_helpers.size()) _resize_helpers.push_back({});
        auto &helper = _resize_helpers[_resize_helper_count];
        helper.parent = parent;
        helper.before_child = static_cast<u32>(before_child);
        helper.after_child = static_cast<u32>(after_child);
        helper.axis = axis;
        helper.visible = visible;
        helper.interactive = interactive;
        helper.drop_zone = drop_zone;
        const bool next_draw_in_overlay = drop_zone;
        if (helper.draw_in_overlay != next_draw_in_overlay && helper.draw.render_id != AUIK_INVALID_DRAW_DATA_ID)
        {
            auto *previous_stream = helper.draw_in_overlay ? get_overlay_quads_stream() : get_primary_quads_stream();
            if (previous_stream && previous_stream->invalidate_data_in_stream)
                previous_stream->invalidate_data_in_stream(previous_stream, helper.draw);
            helper.draw.render_id = AUIK_INVALID_DRAW_DATA_ID;
        }
        helper.draw_in_overlay = drop_zone;
        helper.rect = detail::make_rect_data(id(), resize_helper_tag_for_axis(axis), snapped_bounds, clip_id(),
                                             _resize_helper_depth, 0, static_cast<u32>(_resize_helper_count));
        if (drop_zone)
        {
            helper.rect.depth = get_dock_drop_zone_visual_depth();
            helper.rect.hit_depth = get_dock_helper_hit_depth();
        }
        if (_resize_helper_style.id == theme::STYLE_ID_INVALID) update_style();
        const amal::vec4 hit_margin = get_theme()->get_style(_resize_helper_style.id).margin();
        helper.hit_rect = helper.rect;
        helper.hit_rect.bounds = hit_bounds ? snap_layout_rect(*hit_bounds)
                                            : make_resize_helper_hit_bounds(axis, snapped_bounds, hit_margin);
        if (drop_zone)
        {
            helper.hit_rect.depth = helper.rect.depth;
            helper.hit_rect.hit_depth = helper.rect.hit_depth;
        }
        if (helper.interactive) update_existing_resize_helper_hit(helper.hit_draw, helper.hit_rect);
        else
        {
            detail::rect_data hidden_hit = helper.hit_rect;
            hidden_hit.bounds.size = {0.0f, 0.0f};
            update_existing_resize_helper_hit(helper.hit_draw, hidden_hit);
        }
        ++_resize_helper_count;
        return snapped_bounds;
    }

    bool dockspace::resize_helper_accepts_drop(const resize_helper_visual &helper) const
    {
        if (!docking_enabled()) return false;
        return helper.drop_zone || helper.axis == amal::axis::x;
    }

    void dockspace::add_root_drop_helpers()
    {
        const auto *dock_ctx = detail::g_context ? detail::g_context->dockspace_context : nullptr;
        const bool enabled = dock_ctx && dock_ctx->drag_zones_enabled && dock_ctx->drag_window;
        if (!enabled || !docking_enabled()) return;
        auto *root = this->node(root_node());
        if (!root || root->axis != amal::axis::x || root->children.empty()) return;
        if (_resize_helper_style.id == theme::STYLE_ID_INVALID) update_style();
        const amal::vec4 helper_padding = get_theme()->get_style(_resize_helper_style.id).padding();
        const f32 helper_w = amal::max(helper_padding.x + helper_padding.z, 1.0f);
        const amal::rect root_bounds = root->bounds;
        if (root_bounds.size.x <= 0.0f || root_bounds.size.y <= 0.0f) return;

        const amal::rect left_helper_bounds{{root_bounds.offset.x, root_bounds.offset.y},
                                            {helper_w, root_bounds.size.y}};
        add_resize_helper(root_node(), 0u, 0u, amal::axis::x, left_helper_bounds, false, enabled, true);

        const amal::rect right_helper_bounds{
            {root_bounds.offset.x + root_bounds.size.x - helper_w, root_bounds.offset.y},
            {helper_w, root_bounds.size.y}};
        add_resize_helper(root_node(), root->children.size() - 1u, root->children.size(), amal::axis::x,
                          right_helper_bounds, false, enabled, true);
    }

    void dockspace::add_vertical_drop_helpers(dock_node_id node_id)
    {
        auto *node = this->node(node_id);
        if (!node) return;
        for (dock_node_id child_id : node->children) add_vertical_drop_helpers(child_id);
        const auto *dock_ctx = detail::g_context ? detail::g_context->dockspace_context : nullptr;
        const bool enabled = dock_ctx && dock_ctx->drag_zones_enabled && dock_ctx->drag_window;
        if (!enabled || !docking_enabled() || node->axis != amal::axis::y || node->children.empty()) return;

        bool top_zone_added = false;
        for (size_t i = 0; i < node->children.size(); ++i)
        {
            auto *child = this->node(node->children[i]);
            if (!child) continue;
            const amal::rect child_bounds = child->content_bounds;
            if (child_bounds.size.x <= 0.0f || child_bounds.size.y <= 0.0f) continue;

            const f32 band_h =
                amal::max(amal::floor(child_bounds.size.y * AUIK_DOCKSPACE_VERTICAL_DROP_BAND_FRACTION), 1.0f);
            const f32 hit_h = amal::min(AUIK_DOCKSPACE_VERTICAL_DROP_HIT_SIZE, child_bounds.size.y);
            if (!top_zone_added)
            {
                const amal::rect band{{child_bounds.offset.x, child_bounds.offset.y}, {child_bounds.size.x, band_h}};
                const amal::rect hit{{child_bounds.offset.x, child_bounds.offset.y}, {child_bounds.size.x, hit_h}};
                add_resize_helper(node_id, i, i, amal::axis::y, band, false, true, true, &hit);
                top_zone_added = true;
            }

            const amal::rect band{{child_bounds.offset.x, child_bounds.offset.y + child_bounds.size.y - band_h},
                                  {child_bounds.size.x, band_h}};
            const amal::rect hit{{child_bounds.offset.x, child_bounds.offset.y + child_bounds.size.y - hit_h},
                                 {child_bounds.size.x, hit_h}};
            add_resize_helper(node_id, i, i + 1u, amal::axis::y, band, false, true, true, &hit);
        }
    }

    void dockspace::layout_node(dock_node_id node_id, const amal::rect &bounds)
    {
        auto *node = this->node(node_id);
        if (!node) return;
        const bool fast_update = detail::get_context().dirty_flags & dirty_flags::fast_update;

        node->bounds = snap_layout_rect(bounds);
        node->content_bounds = node->bounds;
        if (node->children.empty())
        {
            const bool needs_tab_panel = needs_node_tab_panel(*node);
            if (needs_tab_panel)
            {
                if (!fast_update || !node->header) sync_node_tabbar(node_id, *node);
                if (_tab_panel_style.id == theme::STYLE_ID_INVALID) update_style();
                const auto padding = get_theme()->get_style(_tab_panel_style.id).padding();
                node->header->update_layout_min_size();
                const f32 height =
                    amal::min(node->bounds.size.y, node->header->required_size().y + padding.y + padding.w);
                const amal::rect panel{node->bounds.offset, {node->bounds.size.x, height}};
                node->tab_panel_rect = detail::make_rect_data(id(), AUIK_TAG_DOCKSPACE_TAB_PANEL, panel, clip_id(),
                                                              _tab_panel_depth, 0, node_id);
                node->header->set_position({panel.offset.x + padding.x, panel.offset.y + padding.y});
                node->header->set_layout_size({amal::max(panel.size.x - padding.x - padding.z, 0.0f),
                                               amal::max(height - padding.y - padding.w, 0.0f)});
                node->header->set_clip_id(clip_id());
                for (auto *child : node->header->children) child->set_clip_id(clip_id());
                node->tabbar->set_drag_bounds(panel);
                node->header->update_layout(true);
                node->content_bounds.offset.y += height;
                node->content_bounds.size.y -= height;
            }
            else clear_node_chrome(*node);

            if (node->content_collapsed) node->content_bounds.size.y = 0.0f;
            const size_t selected_index = selected_window_index(*node);
            if (!node->content_collapsed)
                for (size_t i = 0; i < node->windows.size(); ++i)
                {
                    auto *window = node->windows[i];
                    if (!window) continue;
                    const bool active = i == selected_index;
                    if (active)
                    {
                        if (fast_update) layout_leaf_window_fast(*node, window);
                        else layout_leaf_window(*node, window);
                    }
                }
            if (!node->windows.empty() && node->active_window_index == static_cast<size_t>(-1))
                node->active_window_index = selected_index;
            return;
        }

        const f32 main_available = amal::max(axis_size(node->bounds.size, node->axis), 0.0f);
        const f32 cross_available = amal::max(cross_size(node->bounds.size, node->axis), 0.0f);
        if (_resize_helper_style.id == theme::STYLE_ID_INVALID) update_style();
        const auto &helper_style = get_theme()->get_style(_resize_helper_style.id);
        const amal::vec4 helper_padding = helper_style.padding();
        const f32 helper_main_size = node->axis == amal::axis::x ? amal::max(helper_padding.x + helper_padding.z, 1.0f)
                                                                 : amal::max(helper_padding.y + helper_padding.w, 1.0f);
        auto helper_traits = [&](size_t before_child, size_t after_child, bool leading, bool &visible,
                                 bool &interactive) {
            visible = false;
            interactive = false;
            auto *before = before_child < node->children.size() ? this->node(node->children[before_child]) : nullptr;
            auto *after = after_child < node->children.size() ? this->node(node->children[after_child]) : nullptr;
            if (leading)
            {
                return;
            }
            visible = before && after && has_visible_resize_helper_flag(before->settings.flags, node->axis) &&
                      has_visible_resize_helper_flag(after->settings.flags, node->axis);
            interactive = before && after && has_resize_helper_flag(before->settings.flags, node->axis) &&
                          has_resize_helper_flag(after->settings.flags, node->axis);
            if (interactive &&
                (preserved_node_size(*before, node->axis) > 0.0f || preserved_node_size(*after, node->axis) > 0.0f))
                interactive = false;
        };
        const f32 spacing = amal::max(get_theme()->get_style(_surface_style.id).inline_spacing(), 0.0f);
        auto helper_slot_size = [&](size_t before_child, size_t after_child, bool leading) {
            if (leading) return 0.0f;
            bool visible = false;
            bool interactive = false;
            helper_traits(before_child, after_child, leading, visible, interactive);
            return amal::max(spacing, visible ? helper_main_size : 0.0f);
        };
        auto emit_helper_slot = [&](f32 slot_cursor, f32 slot_size, size_t before_child, size_t after_child,
                                    bool leading) {
            bool visible = false;
            bool interactive = false;
            helper_traits(before_child, after_child, leading, visible, interactive);
            const f32 slot_end = amal::round(slot_cursor + slot_size);
            if (!visible && !interactive) return slot_end;
            const f32 helper_cursor = slot_cursor + (slot_size - helper_main_size) * 0.5f;
            amal::rect helper_bounds{};
            if (node->axis == amal::axis::x)
                helper_bounds = {{helper_cursor, node->bounds.offset.y}, {helper_main_size, cross_available}};
            else helper_bounds = {{node->bounds.offset.x, helper_cursor}, {cross_available, helper_main_size}};
            add_resize_helper(node_id, before_child, after_child, node->axis, helper_bounds, visible, interactive);
            return slot_end;
        };

        f32 helpers_sum = 0.0f;
        for (size_t i = 0; i < node->children.size(); ++i)
        {
            if (node->axis == amal::axis::y) helpers_sum += helper_slot_size(i == 0u ? i : i - 1u, i, i == 0u);
            else if (i + 1u < node->children.size()) helpers_sum += helper_slot_size(i, i + 1u, false);
        }
        auto child_axis_min_size = [axis = node->axis](const struct node &child) {
            return amal::ceil(axis_size(child.resize_min_size, axis));
        };
        const f32 children_available = amal::max(main_available - helpers_sum, 0.0f);
        acul::vector<f32> child_main_sizes;
        child_main_sizes.resize(node->children.size());
        acul::vector<f32> child_min_sizes;
        child_min_sizes.resize(node->children.size());
        acul::vector<f32> child_basis_sizes;
        child_basis_sizes.resize(node->children.size());
        acul::vector<bool> child_fill;
        child_fill.resize(node->children.size());

        f32 fixed_size = 0.0f;
        u32 fill_count = 0u;
        bool has_uninitialized_fill = false;
        bool has_reopened_child = false;
        const auto is_reopened_child = [axis = node->axis](const struct node &child) {
            return axis == amal::axis::y && !child.content_collapsed && child.expanded_height > 0.0f;
        };
        for (size_t i = 0; i < node->children.size(); ++i)
        {
            auto *child = this->node(node->children[i]);
            if (!child) continue;
            has_reopened_child |= is_reopened_child(*child);
            const f32 allocated_size = axis_size(child->bounds.size, node->axis);
            const bool initialized = allocated_size > 0.0f;
            const f32 measured_minimum = child_axis_min_size(*child);
            // an initialized node keeps its allocated size when a tab with a larger minimum becomes active.
            // the new minimum still constrains subsequent user resize, but does not reinitialize the node.
            const f32 minimum = initialized ? amal::min(measured_minimum, allocated_size) : measured_minimum;
            const f32 requested_size =
                child->children.empty() ? AUIK_SIZE_X_FILL : axis_size(child->requested_size, node->axis);
            const f32 preserved_size = preserved_node_size(*child, node->axis);
            if (child->content_collapsed && node->axis == amal::axis::y) child_basis_sizes[i] = minimum;
            else if (preserved_size > 0.0f && !(child->tabbar && child->tabbar->dragging() && initialized))
                child_basis_sizes[i] = preserved_size;
            else if (initialized) child_basis_sizes[i] = allocated_size;
            else if (size_concrete(requested_size)) child_basis_sizes[i] = requested_size;
            else if (size_fit(requested_size)) child_basis_sizes[i] = axis_size(child->required_size, node->axis);
            else child_basis_sizes[i] = minimum;

            child_min_sizes[i] = minimum;
            child_fill[i] = !(child->content_collapsed && node->axis == amal::axis::y) && preserved_size <= 0.0f &&
                            size_fill(requested_size);
            child_main_sizes[i] = amal::ceil(amal::max(child_basis_sizes[i], minimum));
            if (child_fill[i])
            {
                ++fill_count;
                has_uninitialized_fill |= !initialized;
            }
            else fixed_size += child_main_sizes[i];
        }

        const auto distribute_fill_equally = [&] {
            f32 fill_available = amal::max(children_available - fixed_size, 0.0f);
            u32 unresolved_fill_count = fill_count;
            acul::vector<bool> constrained_fill(node->children.size(), false);
            while (unresolved_fill_count > 0u)
            {
                const f32 fill_share = fill_available / static_cast<f32>(unresolved_fill_count);
                bool constrained = false;
                for (size_t i = 0; i < node->children.size(); ++i)
                {
                    if (!child_fill[i] || constrained_fill[i] || child_min_sizes[i] <= fill_share) continue;
                    child_main_sizes[i] = child_min_sizes[i];
                    fill_available = amal::max(fill_available - child_main_sizes[i], 0.0f);
                    constrained_fill[i] = true;
                    --unresolved_fill_count;
                    constrained = true;
                }
                if (constrained) continue;

                for (size_t i = 0; i < node->children.size(); ++i)
                    if (child_fill[i] && !constrained_fill[i]) child_main_sizes[i] = fill_share;
                break;
            }
        };
        if (has_uninitialized_fill) distribute_fill_equally();

        const auto total_size = [&] {
            f32 total = 0.0f;
            for (f32 size : child_main_sizes) total += amal::max(size, 0.0f);
            return total;
        };
        f32 allocated_total = total_size();
        const auto shrink_group = [&](bool fill, bool keep_reopened) {
            f32 overflow = allocated_total - children_available;
            if (overflow <= 0.0f) return;

            const auto can_shrink = [&](size_t i) {
                if (child_fill[i] != fill) return false;
                if (!keep_reopened) return true;
                const auto *child = this->node(node->children[i]);
                return child && !is_reopened_child(*child);
            };
            f32 slack_sum = 0.0f;
            for (size_t i = 0; i < node->children.size(); ++i)
                if (can_shrink(i)) slack_sum += amal::max(child_main_sizes[i] - child_min_sizes[i], 0.0f);
            if (slack_sum <= 0.0f) return;

            for (size_t i = 0; i < node->children.size(); ++i)
            {
                if (!can_shrink(i)) continue;
                const f32 slack = amal::max(child_main_sizes[i] - child_min_sizes[i], 0.0f);
                if (slack <= 0.0f) continue;
                const f32 shrink = amal::min(slack, overflow * slack / slack_sum);
                child_main_sizes[i] -= shrink;
            }
            allocated_total = total_size();
        };

        if (allocated_total > children_available)
        {
            if (has_reopened_child)
            {
                // siblings give back the space gained during collapse before the restored height is reduced.
                shrink_group(true, true);
                shrink_group(false, true);
            }
            // stretch nodes absorb pressure before fixed and preserved nodes.
            shrink_group(true, false);
            shrink_group(false, false);
        }
        else if (fill_count > 0u && !has_uninitialized_fill)
        {
            const f32 extra = children_available - allocated_total;
            const f32 extra_share = extra / static_cast<f32>(fill_count);
            for (size_t i = 0; i < node->children.size(); ++i)
                if (child_fill[i]) child_main_sizes[i] += extra_share;
            allocated_total = total_size();
        }

        // round shared boundaries, not each child's extent independently: fractional fill
        // shares must not lose pixels before a fixed/preserved trailing node.
        f32 cumulative_size = 0.f;
        f32 previous_boundary = 0.f;
        for (auto &child_size : child_main_sizes)
        {
            cumulative_size += child_size;
            const f32 boundary = amal::round(cumulative_size);
            child_size = boundary - previous_boundary;
            previous_boundary = boundary;
        }

        f32 cursor = axis_size(node->bounds.offset, node->axis);
        for (size_t i = 0; i < node->children.size(); ++i)
        {
            auto *child = this->node(node->children[i]);
            if (!child) continue;
            if (node->axis == amal::axis::y)
            {
                const f32 helper_size = helper_slot_size(i == 0u ? i : i - 1u, i, i == 0u);
                cursor = emit_helper_slot(cursor, helper_size, i == 0u ? i : i - 1u, i, i == 0u);
            }

            f32 child_main = child_main_sizes[i];
            if (i + 1u == node->children.size() && !(child->content_collapsed && node->axis == amal::axis::y))
            {
                const f32 remaining_to_edge = axis_size(node->bounds.offset, node->axis) + main_available - cursor;
                if (remaining_to_edge >= 0.0f)
                {
                    if (child_fill[i] || allocated_total > children_available) child_main = remaining_to_edge;
                }
            }

            amal::rect child_bounds{};
            if (node->axis == amal::axis::x)
                child_bounds = {{cursor, node->bounds.offset.y}, {child_main, cross_available}};
            else child_bounds = {{node->bounds.offset.x, cursor}, {cross_available, child_main}};
            if (is_reopened_child(*child)) child->expanded_height = 0.0f;
            layout_node(node->children[i], child_bounds);
            cursor = axis_size(_tree.nodes()[node->children[i]].bounds.offset, node->axis) +
                     axis_size(_tree.nodes()[node->children[i]].bounds.size, node->axis);

            if (node->axis == amal::axis::x)
            {
                if (i + 1u < node->children.size())
                {
                    const f32 helper_size = helper_slot_size(i, i + 1u, false);
                    cursor = emit_helper_slot(cursor, helper_size, i, i + 1u, false);
                }
                continue;
            }
        }
    }

    void dockspace::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();

        if (parent())
        {
            set_layout_size(amal::max(size(), required_size()));
        }
        widget::update_layout(true);
        ensure_own_clip_rect({position().x, position().y, size().x, size().y});

        if (_surface_style.id == theme::STYLE_ID_INVALID) update_style();
        const auto padding = get_theme()->get_style(_surface_style.id).padding();
        const amal::rect content_bounds{
            position() + amal::vec2{padding.x, padding.y},
            {amal::max(size().x - padding.x - padding.z, 0.0f), amal::max(size().y - padding.y - padding.w, 0.0f)}};
        const size_t previous_resize_helper_count = begin_resize_helpers();
        layout_node(root_node(), content_bounds);
        _drag_zones_dirty = true;
        const auto *dock_ctx = detail::g_context ? detail::g_context->dockspace_context : nullptr;
        if (dock_ctx && dock_ctx->drag_zones_enabled && dock_ctx->drag_window) sync_drag_zone_helpers(true, true);
        const size_t inactive_end = amal::min(previous_resize_helper_count, _resize_helpers.size());
        for (size_t i = _resize_helper_count; i < inactive_end; ++i)
        {
            detail::rect_data hidden_hit = _resize_helpers[i].hit_rect;
            hidden_hit.bounds.size = {0.0f, 0.0f};
            update_existing_resize_helper_hit(_resize_helpers[i].hit_draw, hidden_hit);
        }
    }

    void dockspace::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        for (auto &node : _tree.nodes())
        {
            if (node.tabbar) node.header->translate(delta);
            node.tab_panel_rect.bounds.offset += delta;
            node.bounds.offset += delta;
            node.content_bounds.offset += delta;
            for (auto *window : node.windows)
                if (window) window->translate(delta);
        }
        for (size_t i = 0; i < _resize_helper_count && i < _resize_helpers.size(); ++i)
        {
            auto &helper = _resize_helpers[i];
            helper.rect.bounds.offset += delta;
            helper.hit_rect.bounds.offset += delta;
            if (helper.interactive) update_existing_resize_helper_hit(helper.hit_draw, helper.hit_rect);
        }
        if (clip_id() != 0xFFFFu) update_clip_rect(clip_id(), {position().x, position().y, size().x, size().y});
    }

    void dockspace::reset_clip_rect_records()
    {
        widget::reset_clip_rect_records();
        for (auto &node : _tree.nodes())
        {
            if (node.tabbar) node.header->reset_clip_rect_records();
            for (auto *window : node.windows)
                if (window) window->reset_clip_rect_records();
        }
    }

    void dockspace::rebuild_clip_rects()
    {
        ensure_own_clip_rect({position().x, position().y, size().x, size().y});
        for (size_t i = 0; i < _resize_helper_count; ++i)
        {
            auto &helper = _resize_helpers[i];
            helper.rect.clip_id = clip_id();
            helper.hit_rect.clip_id = clip_id();
            if (helper.interactive) update_existing_resize_helper_hit(helper.hit_draw, helper.hit_rect);
        }
        for (auto &node : _tree.nodes())
        {
            node.tab_panel_rect.clip_id = clip_id();
            if (node.header)
            {
                node.header->set_clip_id(clip_id());
                for (auto *child : node.header->children) child->set_clip_id(clip_id());
                node.header->rebuild_clip_rects();
            }
            for (auto *window : node.windows)
                if (window) window->rebuild_clip_rects();
        }
    }

    void dockspace::reset_draw_records()
    {
        _surface_draws.clear();
        for (auto &node : _tree.nodes())
        {
            if (node.tabbar) node.header->reset_draw_records();
            node.tab_panel_draw = {};
            node.rounded_mask_draw = {};
            for (auto *window : node.windows)
                if (window) window->reset_draw_records();
        }
        for (auto &helper : _resize_helpers) helper.draw = {};
        for (auto &helper : _resize_helpers) helper.hit_draw = {};
    }

    void dockspace::invalidate_style()
    {
        widget::invalidate_style();
        for (auto &node : _tree.nodes())
        {
            if (node.tabbar) node.header->invalidate_style();
            for (auto *window : node.windows)
                if (window) window->invalidate_style();
        }
    }

    bool dockspace::update_locale()
    {
        bool changed = widget::update_locale();
        for (auto &node : _tree.nodes())
        {
            if (node.tabbar) changed |= node.header->update_locale();
            for (auto *window : node.windows)
                if (window) changed |= window->update_locale();
        }
        return changed;
    }

    void dockspace::handle_tabbar_changed(dock_node_id node_id, tabbar_change_reason reason)
    {
        auto *node_ptr = this->node(node_id);
        if (!node_ptr || !node_ptr->tabbar) return;
        auto &node = *node_ptr;
        window *prev_active_window =
            node.active_window_index < node.windows.size() ? node.windows[node.active_window_index] : nullptr;

        if (node.tabbar->child_size() == node.windows.size())
        {
            bool order_valid = true;
            bool order_changed = false;
            acul::vector<window *> windows;
            acul::vector<amal::rect> undocked_bounds;
            windows.reserve(node.windows.size());
            undocked_bounds.reserve(node.undocked_bounds.size());

            for (u32 i = 0u; i < node.tabbar->child_size(); ++i)
            {
                auto *window = static_cast<class window *>(node.tabbar->item_user_data(i));
                size_t old_index = static_cast<size_t>(-1);
                for (size_t window_i = 0; window_i < node.windows.size(); ++window_i)
                {
                    if (node.windows[window_i] != window) continue;
                    old_index = window_i;
                    break;
                }
                if (old_index >= node.windows.size())
                {
                    order_valid = false;
                    break;
                }
                if (old_index != i) order_changed = true;
                windows.push_back(node.windows[old_index]);
                if (old_index < node.undocked_bounds.size()) undocked_bounds.push_back(node.undocked_bounds[old_index]);
            }

            if (order_valid && order_changed)
            {
                node.windows = acul::move(windows);
                node.undocked_bounds = acul::move(undocked_bounds);
                for (size_t i = 0; i < node.windows.size(); ++i)
                    node.tabbar->set_item_user_data(static_cast<u32>(i), node.windows[i]);
            }

            if (reason == tabbar_change_reason::selection)
            {
                node.active_window_index = selected_window_index(node);
                node.record_active_window = true;
            }
            else
            {
                node.active_window_index = static_cast<size_t>(-1);
                if (prev_active_window)
                {
                    for (size_t i = 0; i < node.windows.size(); ++i)
                    {
                        if (node.windows[i] != prev_active_window) continue;
                        node.active_window_index = i;
                        break;
                    }
                }
            }
        }
        else
        {
            node.active_window_index = static_cast<size_t>(-1);
            if (prev_active_window)
            {
                for (size_t i = 0; i < node.windows.size(); ++i)
                {
                    if (node.windows[i] != prev_active_window) continue;
                    node.active_window_index = i;
                    break;
                }
            }
        }

        notify_tab_switched(node_id, node, prev_active_window);
        auto &ctx = detail::get_context();
        ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        update_layout(false);
        invalidate_draw_commands(draw_reason_flags::layout);
        update_draw_commands(draw_reason_flags::layout | draw_reason_flags::record);
        rerecord_root_widgets_after(this);
        if (ctx.dirty_flags & dirty_flags::clip_rect) sync_clip_rect_cache();
    }

    void dockspace::handle_tabbar_click(dock_node_id node_id, click_event &event)
    {
        if (event.key != mouse_key::left || event.state != key_press_state::press) return;
        auto *node = this->node(node_id);
        if (!node || !node->tabbar || event.target.widget_id != node->tabbar->id() ||
            event.target.tag_id != node->tabbar->item_style_tag())
            return;

        set_node_collapsed(node_id, event.click_count >= 2u);
    }

    bool dockspace::node_collapsed(dock_node_id node_id) const
    {
        const auto *node = this->node(node_id);
        return node && node->content_collapsed;
    }

    void dockspace::restore_node_height(struct node &node)
    {
        node.content_collapsed = false;
        node.record_active_window = true;
        const auto *parent = this->node(node.parent);
        if (parent && parent->axis == amal::axis::y) node.bounds.size.y = node.expanded_height;
        else node.expanded_height = 0.0f;
    }

    void dockspace::set_node_collapsed(dock_node_id node_id, bool collapsed)
    {
        auto *node = this->node(node_id);
        if (!(_policy_flags & dockspace_flags::collapse) || !node || !node->children.empty() ||
            !needs_node_tab_panel(*node) || node->content_collapsed == collapsed)
            return;
        if (collapsed && attached())
        {
            const size_t selected = selected_window_index(*node);
            if (selected < node->windows.size() && node->windows[selected])
                node->windows[selected]->invalidate_draw_commands(draw_reason_flags::layout);
        }
        if (collapsed)
        {
            node->expanded_height = node->bounds.size.y;
            node->content_collapsed = true;
        }
        else restore_node_height(*node);
        sync_node_window_visibility(*node);
        if (!attached()) return;

        const u32 dockspace_id = id();
        add_render_command<detail::click_event_traits>(this, [dockspace_id]() {
            auto *widget = get_widget_by_id(dockspace_id);
            if (!widget || widget->signature() != AUIK_TAG_DOCKSPACE) return;
            auto *dockspace = static_cast<class dockspace *>(widget);
            dockspace->update_layout_sync(true, false);
            rerecord_root_widgets_after(dockspace);
        });
        mark_host_refresh_request();
    }

    bool dockspace::handle_tabbar_drag_escape(dock_node_id node_id, u32 element_id)
    {
        if (element_id == 0u) return false;
        auto *node_ptr = this->node(node_id);
        if (!node_ptr) return false;
        auto &node = *node_ptr;
        auto *window =
            node.tabbar ? static_cast<class window *>(node.tabbar->item_user_data_by_element_id(element_id)) : nullptr;

        size_t window_index = static_cast<size_t>(-1);
        for (size_t i = 0; i < node.windows.size(); ++i)
        {
            if (node.windows[i] != window) continue;
            window_index = i;
            break;
        }
        if (window_index >= node.windows.size()) return false;

        if (!window) return false;

        tabbar *tabbar = node.tabbar;
        const amal::vec2 mouse = detail::get_io().mouse_pos;
        const auto drag_grab = get_tabbar_drag_grab_offset(tabbar, {amal::min(window->size().x * 0.5f, 80.0f), 12.0f});
        if (tabbar) tabbar->end_drag();
        auto *previous = active_window(node);
        amal::rect previous_undocked_bounds{};
        invalidate_window_draw_records(window);
        class window *extracted = extract_window(node, window, &previous_undocked_bounds);
        if (!extracted) return false;

        amal::rect drag_bounds = extracted->bounds();
        drag_bounds.size = amal::max(previous_undocked_bounds.size, extracted->min_size());
        drag_bounds.offset = {mouse.x - amal::clamp(drag_grab.x, 0.0f, drag_bounds.size.x),
                              mouse.y - amal::clamp(drag_grab.y, 0.0f, drag_bounds.size.y)};

        detach_window(extracted, &drag_bounds);
        extracted->window_flags |= window_flags::decorated | window_flags::movable | window_flags::resizable;
        extracted->window_flags &= ~window_flags::docked;
        extracted->sync_window_flags();
        extracted->set_auto_position(false, false);
        extracted->set_position(drag_bounds.offset);
        extracted->reset_draw_records();
        if (node.windows.empty()) remove_empty_node(node_id);
        else if (needs_node_tab_panel(node)) sync_node_tabbar(node_id, node);
        notify_tab_switched(node_id, node, previous);
        update_layout_sync(true);
        add_widget_to_root(extracted);
        if (_on_tab_undock) _on_tab_undock(extracted);
        const auto viewport = get_widget_viewport_rect(extracted);
        extracted->set_root_viewport_origin({viewport.x, viewport.y});
        extracted->set_position(drag_bounds.offset);

        auto &ctx = detail::get_context();
        const auto header_id = make_element_id(extracted->id(), AUIK_TAG_WINDOW_HEADER);
        ctx.io.clicked_id = header_id;
        ctx.io.drag_id = header_id;
        if (!ctx.io.drag_key_flags) ctx.io.drag_key_flags = ctx.io.active_mouse_buttons;
        ctx.io.last_drag_pos = mouse;
        const bool was_already_focused = ctx.focus_id == extracted->id();
        focus_widget(extracted);
        if (was_already_focused) extracted->set_style_state(style_state::focus);
        ctx.active_id = extracted->id();
        detail::set_style_selector(header_id, style_state::active);
        ctx.frame_cache.drag_widget_id = extracted->id();
        extracted->begin_external_move_drag();
        extracted->update_style_invalidated();
        extracted->update_layout(false);
        extracted->rebuild_clip_rects();
        extracted->back_hit_depth();
        extracted->update_draw_commands(draw_reason_flags::record);
        enable_dockspace_drag_zones(extracted);
        ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        mark_host_refresh_request();
        return true;
    }

    void dockspace::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        const amal::vec2 dock_work_range = detail::depth_work_range(this->depth_range());
        u32 content_requirement = 1u;
        u32 chrome_requirement = 1u;
        for (const auto &node : _tree.nodes())
        {
            for (auto *window : node.windows)
                if (window) content_requirement = amal::max(content_requirement, window->depth_requirement());
            if (node.tabbar) chrome_requirement = amal::max(chrome_requirement, node.header->depth_requirement());
        }
        detail::depth_cursor cursor(dock_work_range, content_requirement + chrome_requirement);
        const amal::vec2 content_range = cursor.next(content_requirement);
        _tabbar_depth_range = cursor.next(chrome_requirement);
        for (auto &node : _tree.nodes())
        {
            for (auto *window : node.windows)
            {
                if (!window) continue;
                window->update_depth(content_range);
            }
        }
        detail::depth_cursor backgrounds(detail::depth_background_range(this->depth_range()), 2u);
        rect().depth = detail::next_depth(backgrounds.next());
        rect().hit_depth = rect().depth;
        _tab_panel_depth = detail::next_depth(backgrounds.next());
        const amal::vec2 dock_fg_range = detail::depth_foreground_range(this->depth_range());
        const amal::vec2 helper_range = detail::depth_foreground_range(dock_fg_range);
        _resize_helper_depth = detail::next_depth(helper_range);
        for (auto &node : _tree.nodes())
        {
            node.tab_panel_rect.depth = _tab_panel_depth;
            node.tab_panel_rect.hit_depth = node.tab_panel_rect.depth;
            if (node.tabbar) node.header->update_depth(_tabbar_depth_range);
        }
        for (size_t i = 0; i < _resize_helper_count; ++i)
        {
            const f32 helper_depth =
                _resize_helpers[i].drop_zone ? get_dock_drop_zone_visual_depth() : _resize_helper_depth;
            _resize_helpers[i].rect.depth = helper_depth;
            _resize_helpers[i].rect.hit_depth =
                _resize_helpers[i].drop_zone ? get_dock_helper_hit_depth() : _resize_helpers[i].rect.depth;
            _resize_helpers[i].hit_rect.depth = helper_depth;
            _resize_helpers[i].hit_rect.hit_depth = _resize_helpers[i].hit_rect.depth;
            if (_resize_helpers[i].drop_zone) _resize_helpers[i].hit_rect.hit_depth = _resize_helpers[i].rect.hit_depth;
            if (_resize_helpers[i].interactive)
                update_existing_resize_helper_hit(_resize_helpers[i].hit_draw, _resize_helpers[i].hit_rect);
        }
    }

    u32 dockspace::depth_requirement() const
    {
        u32 content_requirement = 1u;
        u32 chrome_requirement = 1u;
        for (const auto &node : _tree.nodes())
        {
            for (auto *window : node.windows)
                if (window) content_requirement = amal::max(content_requirement, window->depth_requirement());
            if (node.tabbar) chrome_requirement = amal::max(chrome_requirement, node.header->depth_requirement());
        }
        return content_requirement + chrome_requirement;
    }

    void dockspace::back_hit_depth()
    {
        widget::back_hit_depth();
        for (auto &node : _tree.nodes())
        {
            node.tab_panel_rect.hit_depth = rect().hit_depth;
            if (node.tabbar) node.header->back_hit_depth();
            for (auto *window : node.windows)
                if (window) window->back_hit_depth();
        }
        for (size_t i = 0; i < _resize_helper_count; ++i)
        {
            _resize_helpers[i].rect.hit_depth = rect().hit_depth;
            _resize_helpers[i].hit_rect.hit_depth = rect().hit_depth;
        }
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
    }

    void dockspace::restore_hit_depth()
    {
        widget::restore_hit_depth();
        for (auto &node : _tree.nodes())
        {
            node.tab_panel_rect.hit_depth = node.tab_panel_rect.depth;
            if (node.tabbar) node.header->restore_hit_depth();
            for (auto *window : node.windows)
                if (window) window->restore_hit_depth();
        }
        for (size_t i = 0; i < _resize_helper_count; ++i)
        {
            _resize_helpers[i].rect.hit_depth = _resize_helpers[i].rect.depth;
            _resize_helpers[i].hit_rect.hit_depth = _resize_helpers[i].hit_rect.depth;
        }
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
    }

    void dockspace::draw_node_tab_panel(draw_ctx &ctx, dock_node_id node_id, struct node &node)
    {
        auto *quads_stream = get_primary_quads_stream();
        if (!quads_stream) return;
        const bool has_panel =
            node.tabbar && node.tab_panel_rect.bounds.size.x > 0.0f && node.tab_panel_rect.bounds.size.y > 0.0f;
        if (!has_panel)
        {
            emit_quads_instance(ctx, quads_stream, node.tab_panel_draw, {}, node.tab_panel_rect, false, false);
            if (node.tab_panel_draw.hit_id != AUIK_INVALID_DRAW_DATA_ID)
            {
                detail::rect_data hidden_hit = node.tab_panel_rect;
                hidden_hit.bounds.size = {0.0f, 0.0f};
                update_hit_rect(node.tab_panel_draw.hit_id, hidden_hit, true);
            }
            return;
        }

        const auto &style = get_theme()->get_style(_tab_panel_style.id);
        quads_instance_data data{};
        data.rect = node.tab_panel_rect.bounds;
        data.z_order = node.tab_panel_rect.depth;
        const bool visible = fill_quads_instance_by_style(style, clip_id(), data);
        const auto *dock_ctx = detail::g_context ? detail::g_context->dockspace_context : nullptr;
        const bool panel_drop_target =
            dock_ctx && dock_ctx->drag_zones_enabled && dock_ctx->drag_window && docking_enabled();
        detail::rect_data panel_hit = node.tab_panel_rect;
        if (panel_drop_target) panel_hit.hit_depth = get_dock_tab_panel_hit_depth();
        else if ((_policy_flags & dockspace_flags::collapse) && !node.windows.empty())
            panel_hit.hit_depth = _tabbar_depth_range.x;
        else panel_hit.bounds.size = {0.0f, 0.0f};
        emit_quads_instance(ctx, quads_stream, node.tab_panel_draw, data, panel_hit, visible, can_emit_hit(ctx));

        draw_ctx tab_ctx = ctx;
        node.header->draw_local(tab_ctx);
    }

    void dockspace::draw_resize_helpers(draw_ctx &ctx)
    {
        auto *quads_stream = get_primary_quads_stream();
        auto *overlay_quads_stream = get_overlay_quads_stream();
        if (!quads_stream) return;
        auto *theme = get_theme();
        const auto *dock_ctx = detail::g_context ? detail::g_context->dockspace_context : nullptr;
        const bool drag_zones_enabled = dock_ctx && dock_ctx->drag_zones_enabled && dock_ctx->drag_window;
        auto hide_helper = [&](resize_helper_visual &helper, draw_stream *helper_stream) {
            helper.rect.bounds.size = {0.0f, 0.0f};
            helper.hit_rect.bounds.size = {0.0f, 0.0f};
            emit_quads_instance(ctx, helper_stream, helper.draw, {}, helper.rect, false, false);
            emit_quads_hit_rect_only(ctx, helper.hit_draw, helper.hit_rect, can_emit_hit(ctx));
        };
        for (size_t i = 0; i < _resize_helpers.size(); ++i)
        {
            auto &helper = _resize_helpers[i];
            auto *helper_stream = helper.draw_in_overlay && overlay_quads_stream ? overlay_quads_stream : quads_stream;
            if (i >= _resize_helper_count)
            {
                hide_helper(helper, helper_stream);
                continue;
            }
            if (!helper.visible && !helper.interactive)
            {
                if (!helper.drop_zone)
                {
                    hide_helper(helper, helper_stream);
                    continue;
                }
                quads_instance_data hidden_data{};
                hidden_data.rect = {};
                hidden_data.z_order = helper.rect.depth;
                emit_quads_instance(ctx, helper_stream, helper.draw, hidden_data, helper.rect, true, false);
                detail::rect_data hidden_hit = helper.hit_rect;
                hidden_hit.bounds.size = {0.0f, 0.0f};
                emit_quads_hit_rect_only(ctx, helper.hit_draw, hidden_hit, can_emit_hit(ctx));
                continue;
            }

            enum style_state state =
                helper.interactive ? resolve_resize_helper_state(helper.rect, helper.hit_rect) : style_state::normal;
            u32 style_tag = _resize_helper_style.tag_id;
            if (helper.drop_zone && helper.axis == amal::axis::y) style_tag = AUIK_STYLE_TAG_DOCKSPACE_DROP_ZONE;
            else if (drag_zones_enabled && helper.axis == amal::axis::x) style_tag = _resize_helper_drag_style.tag_id;
            const u32 widget_id = style_tag;
            const style_id style_id = theme->get_resolved_style(style_tag, widget_id, id(), state);
            const class style &style = theme->get_style(style_id);
            quads_instance_data data{};
            data.rect = helper.rect.bounds;
            data.z_order = helper.rect.depth;
            const bool drag_zone_helper = drag_zones_enabled && (helper.drop_zone || helper.axis == amal::axis::x);
            bool visible =
                helper.visible || state == style_state::active || (drag_zone_helper && state == style_state::hover);
            const bool style_visible = fill_quads_instance_by_style(style, clip_id(), data);
            visible = style_visible && visible;
            emit_quads_instance(ctx, helper_stream, helper.draw, data, helper.rect, visible, false);
            if (helper.interactive)
            {
                detail::rect_data helper_hit = helper.hit_rect;
                if (drag_zone_helper) helper_hit.hit_depth = get_dock_helper_hit_depth();
                emit_quads_hit_rect_only(ctx, helper.hit_draw, helper_hit, can_emit_hit(ctx));
            }
        }
    }

    void dockspace::draw_node(draw_ctx &ctx, dock_node_id node_id)
    {
        auto *node = this->node(node_id);
        if (!node) return;
        for (dock_node_id child_id : node->children) draw_node(ctx, child_id);
        if (!node->windows.empty()) draw_node_mask(ctx, *node);
        const size_t selected_index = selected_window_index(*node);
        auto draw_window = [&](size_t i, window *window, bool respect_visibility, bool force_record) {
            if (!window) return;
            if (respect_visibility && !window->visible()) return;
            draw_ctx child_ctx = ctx;
            if (force_record)
            {
                window->invalidate_draw_commands(draw_reason_flags::layout);
                window->reset_draw_records();
                child_ctx.reason |= draw_reason_flags::record;
                window->draw_local(child_ctx);
                return;
            }
            window->draw_local(child_ctx);
        };
        if (ctx.reason & draw_reason_flags::invalidate)
        {
            for (size_t i = 0; i < node->windows.size(); ++i) draw_window(i, node->windows[i], false, false);
            if (needs_node_tab_panel(*node)) draw_node_tab_panel(ctx, node_id, *node);
            return;
        }
        if (!node->content_collapsed && selected_index < node->windows.size())
        {
            const bool force_record = node->record_active_window && !(ctx.reason & draw_reason_flags::invalidate);
            draw_window(selected_index, node->windows[selected_index], false, force_record);
            if (force_record) node->record_active_window = false;
        }
        if (needs_node_tab_panel(*node)) draw_node_tab_panel(ctx, node_id, *node);
    }

    void dockspace::clear_node_mask(struct node &node)
    {
        if (node.rounded_mask_draw.render_id != AUIK_INVALID_DRAW_DATA_ID && can_invalidate_dock_chrome())
            invalidate_render_draw(get_primary_quads_stream(), node.rounded_mask_draw);
        node.rounded_mask_draw = {};
    }

    void dockspace::draw_node_mask(draw_ctx &ctx, struct node &node)
    {
        auto *stream = get_primary_quads_stream();
        if (!stream || !stream->push_data_to_stream) return;
        if (ctx.reason & draw_reason_flags::invalidate)
        {
            clear_node_mask(node);
            return;
        }

        const auto *theme = get_theme();
        const auto &surface = theme->get_style(_surface_style.id);
        const auto &leaf_style = theme->get_style(_leaf_style.id);
        quads_instance_data mask{};
        const u32 corners = leaf_style.corner_mask() & 0xFu;
        const f32 radius = leaf_style.border_radius();
        if (radius > 0.0f && corners != 0u)
        {
            mask.rect = node.content_collapsed ? node.tab_panel_rect.bounds : node.bounds;
            mask.z_order = detail::next_depth(detail::depth_foreground_range(depth_range()));
            mask.border_radius = radius;
            if (surface.mask() & detail::style_property_flags::background_color)
                mask.background_color = surface.background_color();
            mask.mask = static_cast<u32>(clip_id()) | (corners << 16u) |
                        (static_cast<u32>(AUIK_HAS_RADIUS_BIT | AUIK_INVERT_RADIUS_BIT) << 20u);
        }

        // keep this slot ahead of the node's quads, even when rounding is temporarily off.
        draw_ctx mask_ctx(ctx);
        if (node.rounded_mask_draw.render_id != AUIK_INVALID_DRAW_DATA_ID)
            mask_ctx.reason &= ~draw_reason_flags::record;
        emit_quads_instance(mask_ctx, stream, node.rounded_mask_draw, mask, rect(), true, false);
    }

    void dockspace::draw_surfaces(draw_ctx &ctx)
    {
        auto *stream = get_primary_quads_stream();
        if (!stream) return;
        auto *theme = get_theme();
        const auto &surface = theme->get_style(_surface_style.id);
        const auto *root = this->node(root_node());
        size_t count = 0;
        auto emit = [&](const quads_instance_data &data) {
            if (data.rect.size.x <= 0.0f || data.rect.size.y <= 0.0f) return;
            if (count == _surface_draws.size()) _surface_draws.push_back({});
            emit_quads_instance(ctx, stream, _surface_draws[count++], data, rect(), true, false);
        };
        auto emit_background = [&](const amal::rect &rect) {
            quads_instance_data data{};
            data.rect = rect;
            data.z_order = this->rect().depth;
            data.background_color = surface.background_color();
            data.mask = clip_id();
            emit(data);
        };
        if (root && (surface.mask() & detail::style_property_flags::background_color) &&
            !(ctx.reason & draw_reason_flags::invalidate))
        {
            const auto outer = bounds();
            const auto inner = root->bounds;
            const auto outer_end = outer.offset + outer.size;
            const auto inner_end = inner.offset + inner.size;
            emit_background({outer.offset, {outer.size.x, inner.offset.y - outer.offset.y}});
            emit_background({{outer.offset.x, inner_end.y}, {outer.size.x, outer_end.y - inner_end.y}});
            emit_background({{outer.offset.x, inner.offset.y}, {inner.offset.x - outer.offset.x, inner.size.y}});
            emit_background({{inner_end.x, inner.offset.y}, {outer_end.x - inner_end.x, inner.size.y}});

            auto draw_node_surfaces = [&](auto &self, const struct node &node) -> void {
                if (!node.children.empty())
                {
                    const auto axis = node.axis;
                    const f32 cross_origin = cross_size(node.bounds.offset, axis);
                    const f32 cross_extent = cross_size(node.bounds.size, axis);
                    f32 cursor = axis_size(node.bounds.offset, axis);
                    for (const auto child_id : node.children)
                    {
                        const auto *child = this->node(child_id);
                        if (!child) continue;
                        const f32 next = axis_size(child->bounds.offset, axis);
                        emit_background({make_axis_size(axis, cursor, cross_origin),
                                         make_axis_size(axis, next - cursor, cross_extent)});
                        self(self, *child);
                        cursor = next + axis_size(child->bounds.size, axis);
                    }
                    emit_background(
                        {make_axis_size(axis, cursor, cross_origin),
                         make_axis_size(axis, axis_size(node.bounds.offset + node.bounds.size, axis) - cursor,
                                        cross_extent)});
                    return;
                }
                if (node.windows.empty()) emit_background(node.bounds);
            };
            draw_node_surfaces(draw_node_surfaces, *root);
        }
        for (size_t i = count; i < _surface_draws.size(); ++i)
            emit_quads_instance(ctx, stream, _surface_draws[i], {}, rect(), false, false);
        _surface_draws.resize(count);
    }

    void dockspace::draw(draw_ctx &ctx)
    {
        if (!visible() && !(ctx.reason & draw_reason_flags::invalidate)) return;
        const bool fast_update = detail::get_context().dirty_flags & dirty_flags::fast_update;
        if (!fast_update && sync_active_windows(root_node(), (ctx.reason & draw_reason_flags::record)))
            sync_clip_rect_cache();
        draw_surfaces(ctx);
        draw_node(ctx, root_node());
        draw_resize_helpers(ctx);
    }

    dockspace::resize_helper_visual *dockspace::resize_helper_from_element(u32 element_id)
    {
        if (element_id >= _resize_helper_count) return nullptr;
        return &_resize_helpers[element_id];
    }

    const dockspace::resize_helper_visual *dockspace::resize_helper_from_element(u32 element_id) const
    {
        if (element_id >= _resize_helper_count) return nullptr;
        return &_resize_helpers[element_id];
    }

    void dockspace::on_hover(hover_state state)
    {
        auto &ctx = detail::get_context();
        detail::cursor cursor = detail::cursor::arrow;
        bool helper_state = state == hover_state::leave;
        if (state != hover_state::leave && ctx.hover_id.widget_id == id() && is_resize_helper_tag(ctx.hover_id.tag_id))
        {
            if (const auto *helper = resize_helper_from_element(ctx.hover_id.element_id); helper && helper->interactive)
            {
                if (!helper->drop_zone)
                    cursor = helper->axis == amal::axis::x ? detail::cursor::resize_ew : detail::cursor::resize_ns;
                helper_state = true;
            }
        }
        detail::set_window_cursor(cursor, ctx.window_ctx);
        if (helper_state)
        {
            // helper hover is per element; the dockspace's own style may remain unchanged.
            // refresh its visual records on both enter and leave in the deferred hover callback.
            draw_ctx draw_ctx{draw_reason_flags::none};
            draw_resize_helpers(draw_ctx);
            ctx.dirty_flags |= dirty_flags::redraw;
            mark_host_refresh_request();
        }
    }

    void dockspace::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        if (key != mouse_key::left || state != key_press_state::press || click_count != 2u) return;
        const auto target = detail::get_context().io.clicked_id;
        if (target.widget_id == id() && target.tag_id == AUIK_TAG_DOCKSPACE_TAB_PANEL)
            set_node_collapsed(target.element_id, !node_collapsed(target.element_id));
    }

    void dockspace::update_layout_sync(bool force_record, bool min_size_known)
    {
        auto &ctx = detail::get_context();
        ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        update_layout(min_size_known);
        if (force_record)
        {
            invalidate_draw_commands(draw_reason_flags::layout);
            reset_draw_records();
            update_draw_commands(draw_reason_flags::layout | draw_reason_flags::record);
        }
        else update_draw_commands(draw_reason_flags::layout);
        mark_host_refresh_request();
    }

    void dockspace::on_drag(const amal::vec2 &delta, key_press_state state)
    {
        auto &ctx = detail::get_context();
        const auto drag_id = ctx.io.drag_id;
        if (state == key_press_state::press)
        {
            _resizing_helper = static_cast<size_t>(-1);
            _resize_drag_accum = {0.0f, 0.0f};
            _resize_basis.clear();
            if (drag_id.widget_id != id() || !is_resize_helper_tag(drag_id.tag_id)) return;
            auto *helper = resize_helper_from_element(drag_id.element_id);
            if (!helper || !helper->interactive || helper->drop_zone) return;
            auto *parent_node = this->node(helper->parent);
            if (!parent_node) return;
            _resizing_helper = drag_id.element_id;
            _resize_basis.resize(parent_node->children.size());
            for (size_t i = 0; i < parent_node->children.size(); ++i)
            {
                const auto *child = this->node(parent_node->children[i]);
                _resize_basis[i] = child ? axis_size(child->bounds.size, parent_node->axis) : 0.0f;
            }
            detail::set_window_cursor(
                helper->axis == amal::axis::x ? detail::cursor::resize_ew : detail::cursor::resize_ns, ctx.window_ctx);
        }

        if (state == key_press_state::release)
        {
            const bool was_resizing = _resizing_helper != static_cast<size_t>(-1);
            _resizing_helper = static_cast<size_t>(-1);
            _resize_drag_accum = {0.0f, 0.0f};
            _resize_basis.clear();
            detail::set_window_cursor(detail::cursor::arrow, ctx.window_ctx);
            if (was_resizing) update_layout_sync(false, false);
            return;
        }

        auto *helper = resize_helper_from_element(static_cast<u32>(_resizing_helper));
        if (!helper || !helper->interactive) return;
        auto *parent_node = this->node(helper->parent);
        if (!parent_node || helper->after_child >= parent_node->children.size() ||
            helper->before_child >= parent_node->children.size())
            return;
        if (_resize_basis.size() != parent_node->children.size()) return;

        _resize_drag_accum += delta;
        const f32 requested_delta = helper->axis == amal::axis::x ? _resize_drag_accum.x : _resize_drag_accum.y;
        if (requested_delta == 0.0f) return;

        auto child_min_size = [&](size_t index) {
            const auto *child = this->node(parent_node->children[index]);
            if (!child) return 0.0f;
            const f32 measured = amal::ceil(axis_size(child->resize_min_size, helper->axis));
            const f32 allocated = axis_size(child->bounds.size, helper->axis);
            return allocated > 0.0f ? amal::min(measured, allocated) : measured;
        };

        acul::vector<f32> next_sizes;
        next_sizes.resize(parent_node->children.size());
        for (size_t i = 0; i < parent_node->children.size(); ++i) next_sizes[i] = _resize_basis[i];

        const size_t grow_before = helper->before_child;
        const size_t grow_after = helper->after_child;

        auto shrink_child = [&](size_t index, f32 amount) {
            if (index >= parent_node->children.size()) return 0.0f;
            auto *child = this->node(parent_node->children[index]);
            if (!child) return 0.0f;
            const f32 slack = next_sizes[index] - child_min_size(index);
            if (slack <= 0.0f) return 0.0f;
            const f32 consumed = amal::min(amount, slack);
            next_sizes[index] -= consumed;
            return consumed;
        };

        if (requested_delta > 0.0f)
        {
            const f32 applied = shrink_child(grow_after, requested_delta);
            if (applied <= 0.0f) return;
            next_sizes[grow_before] += applied;
        }
        else
        {
            const f32 applied = shrink_child(grow_before, -requested_delta);
            if (applied <= 0.0f) return;
            next_sizes[grow_after] += applied;
        }

        bool changed = false;
        for (size_t i = 0; i < parent_node->children.size(); ++i)
        {
            auto *child = this->node(parent_node->children[i]);
            if (!child) continue;
            if (next_sizes[i] == _resize_basis[i]) continue;
            f32 next_size = amal::max(next_sizes[i], child_min_size(i));
            next_size = amal::max(next_size, 0.0001f);

            if (axis_size(child->bounds.size, helper->axis) == next_size) continue;
            set_axis_size(child->bounds.size, helper->axis, next_size);
            changed = true;
        }
        if (!changed) return;
        detail::mark_fast_update_dirty();
        update_layout_sync(false, true);
    }

    void dockspace::on_drop(element_id drag_id, element_id drop_id)
    {
        if (drag_id.tag_id != AUIK_TAG_WINDOW_HEADER) return;
        if (drop_id.widget_id != id() || !is_resize_helper_tag(drop_id.tag_id)) return;

        auto *dock_ctx = detail::g_context ? detail::g_context->dockspace_context : nullptr;
        window *window = dock_ctx ? dock_ctx->drag_window : nullptr;
        if (!window || window->parent() || (window->window_flags & window_flags::docked)) return;

        const auto *helper = resize_helper_from_element(drop_id.element_id);
        if (!helper || !helper->interactive) return;
        if (!resize_helper_accepts_drop(*helper)) return;

        const dock_node_id parent_id = helper->parent;
        const amal::axis axis = helper->axis;
        const bool drop_zone = helper->drop_zone;
        const size_t after_child = helper->after_child;

        auto *parent = this->node(parent_id);
        if (!parent || parent->axis != axis) return;
        if (!drop_zone && axis != amal::axis::x) return;
        if (after_child > parent->children.size()) return;

        window->restore_hit_depth();
        disable_dockspace_drag_zones(window, "helper-drop");

        invalidate_window_draw_records(window);
        window->reset_draw_records();
        if (!remove_root_widget(window)) return;

        const size_t insert_index = amal::min<size_t>(after_child, parent->children.size());
        const dock_node_id leaf_id = create_node(parent_id, false, _new_node_settings, insert_index);

        add_window(leaf_id, window);
        initialize_node_width(leaf_id);
        // add_window already redistributes depths for an attached dock hierarchy.
        if (!attached()) update_dock_root_depths(this);
        update_layout_sync(true);
        // root removal/slot compaction may invalidate retained draw records outside this dock.
        redraw_all_commands();
    }

    void dockspace::on_attach()
    {
        widget::on_attach();
        register_dockspace(this);
        for (dock_node_id id = 0; id < _tree.nodes().size(); ++id)
        {
            auto &node = _tree.nodes()[id];
            if (node.header && !node.header->attached()) node.header->on_attach();
            for (auto *window : node.windows)
                if (window && (window->widget_flags & widget_flags::attachable))
                    static_cast<class widget *>(window)->on_attach();
            if (needs_node_tab_panel(node)) sync_node_tabbar(id, node);
            if (_on_tab_attach)
                for (auto *window : node.windows) _on_tab_attach(id, window);
            notify_tab_switched(id, node, nullptr);
        }
    }

    void dockspace::on_detach()
    {
        unregister_dockspace(this);
        for (auto &node : _tree.nodes())
        {
            if (node.tabbar && (node.tabbar->widget_flags & widget_flags::attachable)) node.header->on_detach();
            for (auto *window : node.windows)
                if (window && (window->widget_flags & widget_flags::attachable))
                    static_cast<class widget *>(window)->on_detach();
        }
        widget::on_detach();
    }

    bool dockspace::accepts_drag_hover(element_id drag_id, element_id hover_id) const
    {
        const auto *dock_ctx = detail::g_context ? detail::g_context->dockspace_context : nullptr;
        if (!dock_ctx || !dock_ctx->drag_zones_enabled || !dock_ctx->drag_window) return false;
        if (drag_id.tag_id != AUIK_TAG_WINDOW_HEADER) return false;

        if (hover_id.widget_id == id() && hover_id.tag_id == AUIK_TAG_DOCKSPACE_TAB_PANEL)
        {
            const auto *node = this->node(hover_id.element_id);
            return docking_enabled() && node && node->tabbar;
        }

        if (hover_id.widget_id != id() || !is_resize_helper_tag(hover_id.tag_id)) return false;
        const auto *helper = resize_helper_from_element(hover_id.element_id);
        if (!helper || !helper->interactive) return false;
        return resize_helper_accepts_drop(*helper);
    }

    struct dockspace_stream_access
    {
        // older snapshots stored only the axis in this byte.
        static constexpr u8 collapsed_bit = 0x80u;

        static void write_node_settings(acul::bin_stream &stream, const dock_node_settings &settings)
        {
            stream.write(static_cast<u32>(settings.flags))
                .write(static_cast<u32>(settings.tabbar_flags))
                .write(settings.tabpanel);
        }

        static dock_node_settings read_node_settings(acul::bin_stream &stream)
        {
            dock_node_settings settings{};
            u32 flags = 0u;
            u32 tabbar_flags_mask = 0u;
            stream.read(flags).read(tabbar_flags_mask).read(settings.tabpanel);
            settings.flags = dockspace_resize_flags(flags);
            settings.tabbar_flags = tabbar_flags(tabbar_flags_mask);
            return settings;
        }

        static void write_node(acul::bin_stream &stream, const struct dockspace::node &node)
        {
            write_node_settings(stream, node.settings);
            const u8 axis_and_state = static_cast<u8>(node.axis) | (node.content_collapsed ? collapsed_bit : 0u);
            stream.write(axis_and_state).write(node.parent).write(static_cast<u32>(node.children.size()));
            if (!node.children.empty()) stream.write(node.children.data(), node.children.size());

            auto bounds = node.bounds;
            if (node.content_collapsed && node.expanded_height > 0.0f) bounds.size.y = node.expanded_height;
            stream.write(bounds)
                .write(node.content_bounds)
                .write(node.required_size)
                .write(static_cast<u64>(node.active_window_index))
                .write(node.record_active_window);

            acul::vector<class widget *> windows;
            acul::vector<amal::rect> undocked_bounds;
            windows.reserve(node.windows.size());
            undocked_bounds.reserve(node.windows.size());
            for (size_t window_i = 0u; window_i < node.windows.size(); ++window_i)
            {
                auto *window = node.windows[window_i];
                if (!window || !(window->widget_flags & widget_flags::cache_snapshot)) continue;
                windows.push_back(window);
                undocked_bounds.push_back(window_i < node.undocked_bounds.size() ? node.undocked_bounds[window_i]
                                                                                 : window->bounds());
            }

            stream.write(static_cast<u32>(undocked_bounds.size()));
            if (!undocked_bounds.empty()) stream.write(undocked_bounds.data(), undocked_bounds.size());
            stream.write(windows);
        }

        static void read_node(acul::bin_stream &stream, struct dockspace::node &node)
        {
            node.settings = read_node_settings(stream);
            u8 axis_and_state = 0u;
            stream.read(axis_and_state).read(node.parent);
            node.axis = static_cast<amal::axis>(axis_and_state & ~collapsed_bit);

            u32 child_count = 0u;
            stream.read(child_count);
            node.children.resize(child_count);
            if (!node.children.empty()) stream.read(node.children.data(), node.children.size());

            u64 active_window_index = static_cast<u64>(-1);
            stream.read(node.bounds)
                .read(node.content_bounds)
                .read(node.required_size)
                .read(active_window_index)
                .read(node.record_active_window);
            node.active_window_index = static_cast<size_t>(active_window_index);

            u32 bounds_count = 0u;
            stream.read(bounds_count);
            node.undocked_bounds.resize(bounds_count);
            if (!node.undocked_bounds.empty()) stream.read(node.undocked_bounds.data(), node.undocked_bounds.size());

            acul::vector<class widget *> windows;
            stream.read(windows);
            if (windows.size() != node.undocked_bounds.size())
            {
                for (auto *window : windows)
                    if (window) acul::release(window);
                throw acul::runtime_error("invalid dockspace window count");
            }

            auto serialized_bounds = acul::move(node.undocked_bounds);
            node.undocked_bounds.clear();
            node.windows.reserve(windows.size());
            node.undocked_bounds.reserve(windows.size());
            const size_t serialized_active_index = node.active_window_index;
            node.active_window_index = static_cast<size_t>(-1);
            for (size_t window_i = 0u; window_i < windows.size(); ++window_i)
            {
                auto *window = dynamic_cast<class window *>(windows[window_i]);
                if (!window)
                {
                    if (windows[window_i]) acul::release(windows[window_i]);
                    continue;
                }
                if (window_i == serialized_active_index) node.active_window_index = node.windows.size();
                node.windows.push_back(window);
                node.undocked_bounds.push_back(serialized_bounds[window_i]);
            }
            node.record_active_window = node.active_window_index < node.windows.size();
            node.content_collapsed = (axis_and_state & collapsed_bit) && !node.windows.empty();
            if (node.content_collapsed) node.expanded_height = node.bounds.size.y;
        }

        static void write(acul::bin_stream &stream, umbf::block *block)
        {
            auto *dockspace = static_cast<class dockspace *>(block);
            detail::write_widget_common_data(stream, *dockspace);
            stream.write(static_cast<u32>(dockspace->_policy_flags));
            write_node_settings(stream, dockspace->_new_node_settings);

            stream.write(static_cast<u32>(dockspace->_tree.nodes().size()));
            for (const auto &node : dockspace->_tree.nodes()) write_node(stream, node);
        }

        static umbf::block *read(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            u32 policy_flags = 0u;
            stream.read(policy_flags);
            auto new_node_settings = read_node_settings(stream);

            auto *dockspace = acul::alloc<class dockspace>(common.id, widget_flags(common.widget_flags));
            detail::apply_widget_common_data(dockspace, common);
            dockspace->_policy_flags = dockspace_flags(policy_flags);
            dockspace->_new_node_settings = new_node_settings;

            for (auto &node : dockspace->_tree.nodes()) dockspace->clear_node_chrome(node);
            dockspace->_tree.nodes().clear();

            u32 node_count = 0u;
            stream.read(node_count);
            dockspace->_tree.nodes().resize(node_count);
            for (u32 node_i = 0u; node_i < node_count; ++node_i)
            {
                read_node(stream, dockspace->_tree.nodes()[node_i]);
                for (auto *window : dockspace->_tree.nodes()[node_i].windows) dockspace->attach_window(window);
            }

            if (dockspace->_tree.nodes().empty()) dockspace->_tree.nodes().push_back({});
            return dockspace;
        }
    };

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream dockspace{dockspace_stream_access::read,
                                                                        dockspace_stream_access::write};
    } // namespace streams
} // namespace auik
