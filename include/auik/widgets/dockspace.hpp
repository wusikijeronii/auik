#pragma once

#include <acul/type_traits.hpp>
#include <acul/utility.hpp>
#include "detail/dock_tree.hpp"
#include "tabbar.hpp"
#include "window.hpp"

#define AUIK_TAG_DOCKSPACE                 0xADEAAAECu
#define AUIK_TAG_DOCKSPACE_NODE            0xFC263E77u
#define AUIK_TAG_DOCKSPACE_RESIZE_HELPER_V 0xDA69EE34u
#define AUIK_TAG_DOCKSPACE_RESIZE_HELPER_H 0x9FBF83ACu
#define AUIK_TAG_DOCKSPACE_TAB_PANEL       0x44306332u
#define AUIK_DOCKSPACE_TABBAR_ID_BASE      0x84D64482u
#define AUIK_DOCK_NODE_INVALID             0xFFFFFFFFu

namespace auik
{
    class dockspace;
    struct dockspace_stream_access;

    struct dockspace_context
    {
        acul::vector<class dockspace *> docks;
        window *drag_window = nullptr;
        detail::global_depth_allocation drag_depth;
        bool drag_zones_enabled = false;
        bool drag_zones_dirty = false;
    };

    AUIK_EXPORT dockspace_context *get_dockspace_context();
    AUIK_EXPORT void destroy_dockspace_context();
    AUIK_EXPORT void register_dockspace(dockspace *dockspace);
    AUIK_EXPORT void unregister_dockspace(dockspace *dockspace);
    AUIK_EXPORT void enable_dockspace_drag_zones(window *window);
    AUIK_EXPORT void disable_dockspace_drag_zones(window *window, const char *reason = nullptr);

    struct dockspace_resize_flags_scope
    {
        enum enum_type : u32
        {
            none = 0x0,
            resize_helper_x = 0x2,
            resize_helper_y = 0x4,
            visible_resize_helper_x = 0x8,
            visible_resize_helper_y = 0x10,
            resize_helper = resize_helper_x | resize_helper_y,
            visible_resize_helper = visible_resize_helper_x | visible_resize_helper_y
        };
    };
    ACUL_ENUM_FLAGS(dockspace_resize_flags);

    struct dockspace_flags_scope
    {
        enum enum_type : u32
        {
            none = 0x0,
            docking = 0x1,
            tabpanel = 0x2,
            collapse = 0x4
        };
    };
    ACUL_ENUM_FLAGS(dockspace_flags);

    using dock_node_id = u32;

    struct dock_node_settings
    {
        dockspace_resize_flags flags =
            dockspace_resize_flags::resize_helper | dockspace_resize_flags::visible_resize_helper;
        struct tabbar_flags tabbar_flags = tabbar_flags::movable;
        bool tabpanel = true;
    };

    inline dock_node_settings
    make_dockspace_settings(dockspace_resize_flags flags = dockspace_resize_flags::resize_helper |
                                                           dockspace_resize_flags::visible_resize_helper,
                            struct tabbar_flags tabbar_flags = tabbar_flags::movable, bool tabpanel = true)
    {
        dock_node_settings settings{};
        settings.flags = flags;
        settings.tabbar_flags = tabbar_flags;
        settings.tabpanel = tabpanel;
        return settings;
    }

    class AUIK_CLASS_EXPORT dockspace final : public widget, public umbf::block
    {
        friend struct dockspace_stream_access;

    public:
        // the window is attached to the root. the source leaf may already be gone.
        void on_tab_undock(acul::unique_function<void(window *)> callback) { _on_tab_undock = acul::move(callback); }

        using PFN_on_node_attach = acul::unique_function<void(dock_node_id, auik::block &, tabbar &)>;
        using PFN_on_tab_attach = acul::unique_function<void(dock_node_id, window *)>;
        void on_node_attach(PFN_on_node_attach callback) { _on_node_attach = acul::move(callback); }
        void on_tab_attach(PFN_on_tab_attach callback) { _on_tab_attach = acul::move(callback); }
        using PFN_on_tab_switched = acul::unique_function<void(dock_node_id, window *, window *)>;
        void on_tab_switched(PFN_on_tab_switched callback) { _on_tab_switched = acul::move(callback); }

        AUIK_EXPORT explicit dockspace(u32 id, struct widget_flags widget_flags);
        AUIK_EXPORT ~dockspace() override;

        dock_node_id root_node() const { return 0u; }
        AUIK_EXPORT dock_node_id create_split(dock_node_id parent, amal::axis axis,
                                              dock_node_settings settings = dock_node_settings{});
        AUIK_EXPORT dock_node_id create_leaf(dock_node_id parent, dock_node_settings settings = dock_node_settings{});
        AUIK_EXPORT void set_split_axis(dock_node_id node, amal::axis axis);
        AUIK_EXPORT void set_node_settings(dock_node_id node, dock_node_settings settings);
        AUIK_EXPORT void set_new_node_settings(dock_node_settings settings);
        dockspace_flags policy_flags() const { return _policy_flags; }
        AUIK_EXPORT void set_policy_flags(dockspace_flags flags);
        AUIK_EXPORT void set_docking_enabled(bool enabled);
        AUIK_EXPORT void set_tabpanel_enabled(bool enabled);
        AUIK_EXPORT void update_drag_zones();
        AUIK_EXPORT bool activate_window(window *window);
        AUIK_EXPORT void add_window(dock_node_id node, window *window);
        AUIK_EXPORT bool dock_drag_window_to_tab_panel(window *window, dock_node_id node);
        AUIK_EXPORT void undock_window(dock_node_id node, window *window);
        AUIK_EXPORT void close_window(dock_node_id node, window *window);
        AUIK_EXPORT void close_group(dock_node_id node);
        AUIK_EXPORT bool node_collapsed(dock_node_id node) const;
        AUIK_EXPORT void set_node_collapsed(dock_node_id node, bool collapsed);
        AUIK_EXPORT void clear_windows(dock_node_id node);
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
        AUIK_EXPORT u32 depth_requirement() const override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_hover(hover_state state) override;
        AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
        AUIK_EXPORT void on_drag(const amal::vec2 &delta, key_press_state state) override;
        AUIK_EXPORT void on_drop(element_id drag_id, element_id drop_id) override;
        AUIK_EXPORT void on_attach() override;
        AUIK_EXPORT void on_detach() override;
        bool accepts_event(struct event_flags type, const event_base &event) const override
        {
            if (type != event_flags::drop) return widget::accepts_event(type, event);
            const auto &drop = static_cast<const drop_event &>(event);
            return accepts_drag_hover(drop.drag_id, drop.drop_id);
        }
        AUIK_EXPORT bool accepts_drag_hover(element_id drag_id, element_id hover_id) const override;
        u16 content_clip_id() const override { return clip_id(); }
        amal::vec4 content_clip_rect() const override { return clip_rect(clip_id()); }
        virtual u32 signature() const noexcept override { return AUIK_TAG_DOCKSPACE; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        acul::unique_function<void(window *)> _on_tab_undock;
        PFN_on_node_attach _on_node_attach;
        PFN_on_tab_attach _on_tab_attach;
        PFN_on_tab_switched _on_tab_switched;

        struct node
        {
            dock_node_settings settings{};
            amal::axis axis = amal::axis::x;
            dock_node_id parent = AUIK_DOCK_NODE_INVALID;
            acul::vector<dock_node_id> children;
            acul::vector<window *> windows;
            acul::vector<amal::rect> undocked_bounds;
            auik::tabbar *tabbar = nullptr;
            auik::block *header = nullptr;
            detail::rect_data tab_panel_rect{};
            draw_data_id tab_panel_draw{};
            draw_data_id rounded_mask_draw{};
            amal::rect bounds{};
            amal::rect content_bounds{};
            amal::vec2 requested_size{0.0f, 0.0f};
            amal::vec2 required_size{0.0f, 0.0f};
            amal::vec2 resize_min_size{0.0f, 0.0f};
            size_t active_window_index = static_cast<size_t>(-1);
            bool record_active_window = false;
            bool content_collapsed = false;
            f32 expanded_height = 0.0f;
        };

        struct resize_helper_visual
        {
            detail::rect_data rect{};
            detail::rect_data hit_rect{};
            draw_data_id draw{};
            draw_data_id hit_draw{};
            dock_node_id parent = AUIK_DOCK_NODE_INVALID;
            u32 before_child = 0;
            u32 after_child = 0;
            amal::axis axis = amal::axis::x;
            bool visible = false;
            bool interactive = false;
            bool drop_zone = false;
            bool draw_in_overlay = false;
        };

        AUIK_NO_EXPORT struct node *node(dock_node_id node);
        AUIK_NO_EXPORT const struct node *node(dock_node_id node) const;
        AUIK_NO_EXPORT dock_node_id create_node(dock_node_id parent, bool split, dock_node_settings settings,
                                                size_t position = static_cast<size_t>(-1));
        AUIK_NO_EXPORT void clear_node_windows(struct node &node, window *retained = nullptr);
        AUIK_NO_EXPORT void clear_node_chrome(struct node &node);
        AUIK_NO_EXPORT void attach_window(window *window);
        AUIK_NO_EXPORT void detach_window(window *window, const amal::rect *undocked_bounds = nullptr);
        AUIK_NO_EXPORT window *active_window(struct node &node);
        AUIK_NO_EXPORT f32 preserved_node_size(const struct node &node, amal::axis axis) const;
        AUIK_NO_EXPORT window *extract_window(struct node &node, window *window,
                                              amal::rect *out_undocked_bounds = nullptr);
        AUIK_NO_EXPORT void remove_empty_node(dock_node_id node);
        AUIK_NO_EXPORT void notify_tab_switched(dock_node_id id, struct node &node, window *previous);
        AUIK_NO_EXPORT bool needs_node_tab_panel(const struct node &node) const;
        AUIK_NO_EXPORT amal::vec2 measure_node(dock_node_id node);
        AUIK_NO_EXPORT void layout_node(dock_node_id node, const amal::rect &bounds);
        AUIK_NO_EXPORT void layout_leaf_window(struct node &node, window *window);
        AUIK_NO_EXPORT void layout_leaf_window_fast(struct node &node, window *window);
        AUIK_NO_EXPORT void sync_node_window_visibility(struct node &node);
        AUIK_NO_EXPORT bool prepare_active_window(struct node &node, bool force_record, bool record_pass);
        AUIK_NO_EXPORT bool sync_active_windows(dock_node_id node, bool record_pass);
        AUIK_NO_EXPORT void sync_node_tabbar(dock_node_id node_id, struct node &node);
        AUIK_NO_EXPORT bool initialize_node_width(dock_node_id node);
        AUIK_NO_EXPORT bool tabbar_drag_escaped(tabbar *tabbar, u32 element_id) const;
        AUIK_NO_EXPORT void handle_tabbar_changed(dock_node_id node_id, tabbar_change_reason reason);
        AUIK_NO_EXPORT void handle_tabbar_click(dock_node_id node_id, click_event &event);
        AUIK_NO_EXPORT bool handle_tabbar_drag_escape(dock_node_id node_id, u32 element_id);
        AUIK_NO_EXPORT size_t selected_window_index(const struct node &node) const;
        AUIK_NO_EXPORT bool resize_helper_accepts_drop(const resize_helper_visual &helper) const;
        AUIK_NO_EXPORT bool docking_enabled() const { return _policy_flags & dockspace_flags::docking; }
        AUIK_NO_EXPORT bool tabpanel_enabled() const { return _policy_flags & dockspace_flags::tabpanel; }
        AUIK_NO_EXPORT size_t begin_resize_helpers();
        AUIK_NO_EXPORT amal::rect add_resize_helper(dock_node_id parent, size_t before_child, size_t after_child,
                                                    amal::axis axis, const amal::rect &bounds, bool visible,
                                                    bool interactive, bool drop_zone = false,
                                                    const amal::rect *hit_bounds = nullptr);
        AUIK_NO_EXPORT void sync_drag_zone_helpers(bool enabled, bool dirty);
        AUIK_NO_EXPORT void add_root_drop_helpers();
        AUIK_NO_EXPORT void add_vertical_drop_helpers(dock_node_id node);
        AUIK_NO_EXPORT void draw_resize_helpers(draw_ctx &ctx);
        AUIK_NO_EXPORT void draw_node_tab_panel(draw_ctx &ctx, dock_node_id node_id, struct node &node);
        AUIK_NO_EXPORT void draw_node(draw_ctx &ctx, dock_node_id node);
        AUIK_NO_EXPORT void draw_surfaces(draw_ctx &ctx);
        AUIK_NO_EXPORT void draw_node_mask(draw_ctx &ctx, struct node &node);
        AUIK_NO_EXPORT void clear_node_mask(struct node &node);
        AUIK_NO_EXPORT resize_helper_visual *resize_helper_from_element(u32 element_id);
        AUIK_NO_EXPORT const resize_helper_visual *resize_helper_from_element(u32 element_id) const;
        AUIK_NO_EXPORT void update_layout_sync(bool force_record = false, bool min_size_known = false);
        AUIK_NO_EXPORT void restore_node_height(struct node &node);

        detail::dock_tree<struct node> _tree;
        acul::vector<resize_helper_visual> _resize_helpers;
        acul::vector<f32> _resize_basis;
        size_t _resize_helper_count = 0u;
        size_t _resizing_helper = static_cast<size_t>(-1);
        amal::vec2 _resize_drag_accum{0.0f, 0.0f};
        f32 _resize_helper_depth = 0.0f;
        f32 _tab_panel_depth = 0.0f;
        amal::vec2 _tabbar_depth_range{0.0f, 0.0f};
        bool _drag_zones_dirty = true;
        dockspace_flags _policy_flags{dockspace_flags::docking | dockspace_flags::tabpanel};
        acul::vector<draw_data_id> _surface_draws;
        style_selector _surface_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_DOCKSPACE};
        style_selector _leaf_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_DOCKSPACE_NODE};
        style_selector _resize_helper_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_DOCKSPACE_RESIZE_HELPER};
        style_selector _resize_helper_drag_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_DOCKSPACE_RESIZE_HELPER_DRAG};
        style_selector _tab_panel_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_DOCK_NODE_TAB_PANEL};
        dock_node_settings _new_node_settings{};
    };

    inline dockspace *make_dockspace(u32 id)
    {
        return acul::alloc<dockspace>(id, widget_flags::visible | widget_flags::attachable | widget_flags::hittable |
                                              widget_flags::cache_snapshot);
    }

    inline window *make_dock_window(u32 id, string_view title = "", const amal::rect &bounds = {})
    {
        auto *window = make_decorated_window(id, title, bounds);
        window->window_flags |= window_flags::docked;
        return window;
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream dockspace;
    }
} // namespace auik
