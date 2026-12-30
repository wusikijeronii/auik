#include <acul/io/fs/cstdio.hpp>
#include <acul/scalars.hpp>
#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/pipelines.hpp>
#include <auik/drag_drop.hpp>
#include <auik/widgets/detail/dock_tree.hpp>
#include <auik/widgets/dock_layout.hpp>
#include <auik/widgets/dockspace.hpp>
#include <auik/widgets/drag.hpp>
#include <auik/widgets/grid_layout.hpp>
#include "umbf/umbf.hpp"

struct test_node
{
    u32 parent = 0xFFFFFFFFu;
    acul::vector<u32> children;
    int payload = 0;
};

struct counted_widget : auik::widget
{
    static inline int live = 0;
    explicit counted_widget(unsigned id) : widget(id, {}, {}, {{0.f, 0.f}, {1.f, 1.f}}, 0) { ++live; }
    ~counted_widget() override { --live; }
    auik::style_update_flags update_style() override { return {}; }
    void draw(auik::draw_ctx &) override {}
};

struct counted_window : auik::window
{
    static inline int live = 0;
    explicit counted_window(unsigned id) : window(id, "", {}, {}, {}) { ++live; }
    ~counted_window() override { --live; }
};

struct sized_window : counted_window
{
    using counted_window::counted_window;
    void draw(auik::draw_ctx &) override {}
    void update_layout_min_size_force() override { set_required_size({280.f, 40.f}); }
    void update_layout(bool) override {}
    void rebuild_clip_rects() override {}
};
struct depth_draw_probe : counted_widget
{
    using counted_widget::counted_widget;
    f32 drawn_depth = -1.f;
    int depth_updates = 0;
    void update_depth(const amal::vec2 &range) override
    {
        ++depth_updates;
        widget::update_depth(range);
    }
    void draw(auik::draw_ctx &) override { drawn_depth = z_order(); }
};
struct tall_window : sized_window
{
    using sized_window::sized_window;
    void update_layout_min_size_force() override { set_required_size({280.f, 220.f}); }
};
struct deep_window : sized_window
{
    using sized_window::sized_window;
    u32 depth_requirement() const override { return 24u; }
};
struct layout_window : counted_window
{
    using counted_window::counted_window;
    void draw(auik::draw_ctx &) override {}
};
static acul::vector<amal::vec4> clips;
static acul::vector<auik::detail::rect_data> hits;
static auik::quads_instance_data captured_window_quad{};
static bool capture_window_quad = false;

struct value_probe : auik::detail::draggable<float>
{
    value_probe() : draggable(8001, AUIK_TAG_DRAG_FLOAT, 1.f, 0.f, 100.f, 1.f, {100.f, 20.f}, {}) {}
    // exercise the presentation step used by measure/layout without a font renderer.
    using draggable::set_value_internal;
    using draggable::sync_text_presentation_from_value;
};

struct geometry_tabbar : auik::tabbar
{
    using tabbar::adopt_drag;
    using tabbar::end_drag;
    using tabbar::set_drag_bounds;
    auik::style_state resolve_tab_item_state(unsigned,
                                             const auik::detail::widget_style_selector_transition &) const override
    {
        return auik::style_state::normal;
    }
    geometry_tabbar()
        : tabbar(99, acul::vector<acul::string>{"", ""}, auik::tabbar_flags::movable,
                 auik::detail::get_tabbar_widget_flags(), {200.f, 30.f})
    {
    }
    void draw(auik::draw_ctx &) override {}
};

struct deferred_removing_drag : counted_widget
{
    mutable int boundary_checks = 0;
    deferred_removing_drag() : counted_widget(8101) { add_event_flags(auik::event_flags::drag); }
    void on_drag(const amal::vec2 &, auik::key_press_state) override
    {
        // keep the widget registered for the entire input dispatch.
        auik::add_render_command([widget_id = id()]() { auik::detail::get_context().id_map.erase(widget_id); }, true);
    }
    bool allows_unbounded_drag() const override
    {
        ++boundary_checks;
        return false;
    }
};

void test_dock_tree()
{
    {
        auik::theme theme;
        theme.add_style(AUIK_STYLE_TAG_GLOBAL,
                        auik::make_style(auik::style::extra_storage_size(sizeof(auik::style_extra_align)))
                            .width(10.f)
                            .text_size(13.f)
                            .align_extra(auik::style_extra_align{}));
        theme.add_style(0x8203u, auik::make_style().width(20.f).disable(auik::detail::style_property_flags::extra));
        const auto resolved = theme.get_resolved_style(0x8203u, 0u, 0u);
        ACUL_ASSERT(theme.get_style(resolved).width() == 20.f);
        ACUL_ASSERT(theme.get_style(resolved).text_size() == 13.f);
        ACUL_ASSERT(theme.get_style(resolved).extra(AUIK_STYLE_EXTRA_ALIGN) == nullptr);
        theme.add_style(0x8205u,
                        auik::make_style(auik::style::extra_storage_size(sizeof(auik::style_extra_aspect_ratio)))
                            .background_color(0xffffffffu)
                            .aspect_ratio_extra(auik::style_extra_aspect_ratio{auik::aspect_ratio_mode::preserve}));
        theme.add_style(0x8205u,
                        auik::make_style()
                            .disable(auik::detail::style_property_flags::background_color)
                            .disable(auik::detail::style_property_flags::extra),
                        auik::style_state::active);
        const auto active = theme.get_resolved_style(0x8205u, 0u, 0u, auik::style_state::active);
        ACUL_ASSERT(theme.get_style(active).background_color() == 0u);
        ACUL_ASSERT(theme.get_style(active).extra(AUIK_STYLE_EXTRA_ASPECT_RATIO) == nullptr);
        const auto fallback = theme.get_resolved_style(0x8204u, 0u, 0u, auik::style_state::hover);
        ACUL_ASSERT(theme.get_style(fallback).width() == 10.f);
        ACUL_ASSERT(theme.get_style(fallback).text_size() == 13.f);
        ACUL_ASSERT(theme.get_style(fallback).extra(AUIK_STYLE_EXTRA_ALIGN) != nullptr);
    }
    auik::detail::dock_tree<test_node> tree;
    const auto first = tree.append(0, {});
    const auto second = tree.append(0, {});
    test_node middle_node{};
    middle_node.payload = 42;
    const auto middle = tree.append(0, acul::move(middle_node), 1);
    ACUL_ASSERT(tree.get(0)->children[0] == first);
    ACUL_ASSERT(tree.get(0)->children[1] == middle);
    ACUL_ASSERT(tree.get(0)->children[2] == second);
    const auto nested = tree.append(middle, {});
    // force storage growth, checking that IDs and links survive reallocations.
    for (int i = 0; i < 1000; ++i) tree.append(0, {});
    tree.detach(nested);
    tree.detach(nested);
    ACUL_ASSERT(tree.get(middle)->children.empty());
    ACUL_ASSERT(!tree.attached(nested));
    tree.detach(middle);
    ACUL_ASSERT(tree.get(middle)->payload == 42);
    ACUL_ASSERT(tree.get(0)->children[1] == second);
    ACUL_ASSERT(!tree.get(tree.invalid_node));
    tree.detach(0);
    ACUL_ASSERT(tree.attached(0));
    tree.reset();
    tree.reset();
    ACUL_ASSERT(tree.nodes().size() == 1 && tree.get(0)->children.empty());

    auik::detail::context ctx{};
    auik::viewport viewport{};
    auik::theme theme;
    acul::vector<auik::draw_stream *> streams;
    streams.resize(auik::get_default_streams_count());
    for (auto &stream : streams) stream = nullptr;
    ctx.streams.default_streams = streams.data();
    ctx.theme = &theme;
    ctx.main_viewport = &viewport;
    ctx.dirty_flags |= auik::dirty_flags::destroying;
    auik::detail::g_context = &ctx;
    auik::detail::gpu_context gpu{};
    gpu.push_clip_rect = [](auto *, const amal::vec4 &rect) -> u16 {
        clips.push_back(rect);
        return static_cast<u16>(clips.size() - 1);
    };
    gpu.update_clip_rect = [](auto *, u16 id, const amal::vec4 &rect) { clips[id] = rect; };
    gpu.get_clip_rect = [](auto *, u16 id) { return id < clips.size() ? &clips[id] : nullptr; };
    gpu.push_hit_rect = [](auto *, const auik::detail::rect_data &rect) -> u32 {
        hits.push_back(rect);
        return static_cast<u32>(hits.size() - 1);
    };
    gpu.update_hit_rect = [](auto *, u32 id, const auik::detail::rect_data &rect) { hits[id] = rect; };
    ctx.gpu_ctx = &gpu;
    u32 versions[2]{};
    ctx.frames_in_flight = 1;
    ctx.shared_sync_state[0].buffer_versions = &versions[0];
    ctx.shared_sync_state[1].buffer_versions = &versions[1];
    {
        counted_widget root(8680);
        auto *panel = auik::make_block(8681);
        panel->set_parent(&root);
        panel->set_size({300.f, 200.f});
        counted_widget leaf(8682);
        leaf.set_parent(panel);
        panel->update_layout_min_size();
        root.update_layout_min_size();

        // Committing a measurement only updates the widget's own cache.
        leaf.set_required_size({-1.f, 24.f});
        ACUL_ASSERT(leaf.required_size().x == 0.f && leaf.required_size().y == 24.f);
        ACUL_ASSERT(!leaf.update_layout_min_size());
        ACUL_ASSERT(!panel->update_layout_min_size());

        // A descendant only invalidates the fixed panel. Changing the panel
        // itself must still reach its parent.
        ACUL_ASSERT(auik::resolve_parent_layout_update_target(&leaf) == panel);
        auto *target = leaf.invalidate_layout_measure();
        ACUL_ASSERT(target == panel);
        ACUL_ASSERT(panel->update_layout_min_size());
        ACUL_ASSERT(!root.update_layout_min_size());
        target = panel->invalidate_layout_measure();
        ACUL_ASSERT(target == &root);
        ACUL_ASSERT(root.update_layout_min_size());

        panel->set_size({300.f, AUIK_SIZE_Y_FIT});
        target = leaf.invalidate_layout_measure();
        ACUL_ASSERT(target == &root);
        ACUL_ASSERT(root.update_layout_min_size());

        // Overlay placement is local even when a parent still needs measuring.
        leaf.set_depth_zone(auik::depth_zone::foreground);
        target = leaf.invalidate_layout_measure();
        ACUL_ASSERT(target == &leaf);
        ACUL_ASSERT(auik::resolve_parent_layout_update_target(&leaf) == target);
        ACUL_ASSERT(root.update_layout_min_size());
        leaf.set_position(AUIK_POS_UNDEFINED);
        ACUL_ASSERT(auik::resolve_parent_layout_update_target(&leaf, true) == panel);
        ACUL_ASSERT(auik::resolve_parent_layout_update_target(&leaf) == &leaf);
        ACUL_ASSERT(!root.update_layout_min_size());
        leaf.set_parent(nullptr);
        acul::release(panel);
    }
    {
        // restored preference panels can drop their children before the first clip layout.
        auik::draw_stream invalidation_stream{};
        for (auto *&stream : streams) stream = &invalidation_stream;
        auto *layout = auik::make_dock_layout(8695);
        auto *panel = auik::make_block(8696);
        panel->set_parent(layout);
        panel->add_child(auik::make_collapse_header(8697, "options"));
        panel->on_attach();
        panel->clear_children();
        panel->on_detach();
        acul::release(panel);
        acul::release(layout);
        for (auto *&stream : streams) stream = nullptr;
    }
    {
        counted_widget parent(8698);
        auik::window window(8699, "preferences", {}, auik::window_flags::decorated, auik::widget_flags::visible);
        window.set_parent(&parent);
        auto &widget = static_cast<auik::widget &>(window);
        widget.on_attach();
        window.set_header(nullptr);
        ACUL_ASSERT(!window.header());
        window.sync_window_flags();
        ACUL_ASSERT(window.header());
        widget.on_detach();
    }
    {
        auik::draw_stream invalidation_stream{};
        for (auto *&stream : streams) stream = &invalidation_stream;
        umbf::registry::hashmap_resolver resolver;
        auik::insert_umbf_streams(resolver);
        umbf::registry::resolver = &resolver;
        acul::bin_stream snapshot;
        {
            auto *stack = auik::make_widget_stack();
            for (u32 id : {8691u, 8692u, 8693u})
            {
                auto *page = auik::make_block(id);
                if (id != 8692u) page->set_cache_snapshot();
                stack->add_child(page);
            }
            stack->children()[0]->set_size({120.f, 40.f});
            stack->children()[2]->set_size({160.f, 60.f});
            stack->update_layout_min_size();
            ACUL_ASSERT(stack->required_size().x == 120.f);
            stack->set_active_index(2);
            stack->update_layout_min_size();
            ACUL_ASSERT(stack->required_size().x == 160.f);
            acul::bin_stream pages;
            auik::streams::widget_stack.write(pages, stack);
            acul::release(stack);
            auto *copy = static_cast<auik::widget_stack *>(auik::streams::widget_stack.read(pages));
            ACUL_ASSERT(copy->child_count() == 2 && copy->active_index() == 1);
            ACUL_ASSERT(copy->children()[0]->id() == 8691u && copy->children()[1]->id() == 8693u);
            acul::release(copy);
        }
        auto *original = auik::make_dockspace(8700);
        original->forward_to_parent = auik::event_flags::drag | auik::event_flags::drop;
        auto *panel = auik::make_dock_window(8701, "inspector");
        panel->set_menu_bar(auik::make_menu_bar(8702));
        original->add_window(original->root_node(), panel);
        auik::streams::dockspace.write(snapshot, original);
        acul::release(original);
        auto *restored = static_cast<auik::dockspace *>(auik::streams::dockspace.read(snapshot));
        ACUL_ASSERT(restored->forward_to_parent == (auik::event_flags::drag | auik::event_flags::drop));
        unsigned headers = 0, attachments = 0;
        auik::window *selected = nullptr;
        unsigned switches = 0;
        restored->on_node_attach([&](auik::dock_node_id, auik::block &, auik::tabbar &tabs) {
            ACUL_ASSERT(tabs.empty());
            ++headers;
        });
        restored->on_tab_attach([&](auik::dock_node_id, auik::window *window) {
            if (window->id() == 8701) ACUL_ASSERT(window->menu_bar() && window->menu_bar()->id() == 8702);
            ++attachments;
        });
        restored->on_tab_switched([&](auik::dock_node_id node, auik::window *previous, auik::window *window) {
            ACUL_ASSERT(previous == selected);
            if (previous) ACUL_ASSERT(previous->id() == (switches == 1 ? 8701u : 8704u));
            ACUL_ASSERT(node == restored->root_node());
            selected = window;
            ++switches;
        });
        restored->on_attach();
        ACUL_ASSERT(headers == 1 && attachments == 1 && switches == 1 && selected && selected->id() == 8701);
        auto *second = auik::make_dock_window(8704, "second");
        restored->add_window(restored->root_node(), second);
        ACUL_ASSERT(attachments == 2 && switches == 2 && selected == second);
        restored->clear_windows(restored->root_node());
        ACUL_ASSERT(switches == 3 && !selected);
        restored->on_detach();
        acul::release(restored);
        ctx.disposal_queue.discard();
        umbf::registry::resolver = nullptr;
        for (auto *&stream : streams) stream = nullptr;
    }
    {
        umbf::registry::hashmap_resolver resolver;
        auik::insert_umbf_streams(resolver);
        umbf::registry::resolver = &resolver;

        auto *original = auik::make_dockspace(8710);
        original->set_policy_flags(original->policy_flags() | auik::dockspace_flags::collapse);
        original->set_split_axis(original->root_node(), amal::axis::y);
        const auto top = original->create_leaf(original->root_node());
        const auto bottom = original->create_leaf(original->root_node());
        auto *inspector = auik::make_dock_window(8711, "inspector");
        auto *attributes = auik::make_dock_window(8712, "attributes");
        original->add_window(top, inspector);
        original->add_window(bottom, attributes);
        original->set_layout_size({640.0f, 480.0f});
        original->update_layout(false);
        const f32 expanded_boundary = attributes->position().y;
        original->set_node_collapsed(top, true);
        original->update_layout(false);
        const f32 collapsed_boundary = attributes->position().y;
        ACUL_ASSERT(collapsed_boundary < expanded_boundary);

        acul::bin_stream snapshot;
        auik::streams::dockspace.write(snapshot, original);
        original->set_node_collapsed(top, false);
        original->update_layout(false);
        ACUL_ASSERT(amal::abs(attributes->position().y - expanded_boundary) < 1.0f);
        acul::release(original);
        auto *restored = static_cast<auik::dockspace *>(auik::streams::dockspace.read(snapshot));
        ACUL_ASSERT(restored->node_collapsed(top) && !restored->node_collapsed(bottom));
        restored->on_attach();
        restored->set_layout_size({640.0f, 480.0f});
        restored->update_layout(false);
        auto *restored_inspector = auik::get_widget_by_id(8711);
        auto *restored_attributes = auik::get_widget_by_id(8712);
        ACUL_ASSERT(restored_inspector && !restored_inspector->visible());
        ACUL_ASSERT(restored_attributes && restored_attributes->visible());
        ACUL_ASSERT(amal::abs(restored_attributes->position().y - collapsed_boundary) < 1.0f);

        restored->set_node_collapsed(top, false);
        restored->update_layout(false);
        ACUL_ASSERT(restored_inspector->visible());
        ACUL_ASSERT(amal::abs(restored_attributes->position().y - expanded_boundary) < 1.0f);

        for (int cycle = 0; cycle < 4; ++cycle)
        {
            restored->set_node_collapsed(top, true);
            restored->update_layout(false);
            ACUL_ASSERT(amal::abs(restored_attributes->position().y - collapsed_boundary) < 1.0f);
            restored->set_node_collapsed(top, false);
            restored->update_layout(false);
            ACUL_ASSERT(amal::abs(restored_attributes->position().y - expanded_boundary) < 1.0f);
        }

        restored->on_detach();
        acul::release(restored);
        ctx.disposal_queue.discard();
        umbf::registry::resolver = nullptr;
    }
    {
        // A full command rewrite after dismissing a popup rebuilds clip IDs without running layout.
        theme.add_style(AUIK_STYLE_TAG_DOCK_TABBAR_MENU, auik::make_style().background_color(0xffffffffu));
        auto *space = auik::make_dockspace(8900);
        space->set_layout_size({600.f, 400.f});
        auik::widget *button = nullptr;
        space->on_node_attach([&](auik::dock_node_id, auik::block &row, auik::tabbar &tabs) {
            ACUL_ASSERT(tabs.empty());
            button = auik::make_popup_menu(8902);
            row.add_child(button, auik::make_layout_flags(auik::child_layout::inline_, auik::horizontal_align::right));
        });
        space->on_attach();
        space->add_window(0, acul::alloc<sized_window>(8901));
        space->update_layout(false);
        ACUL_ASSERT(button && button->clip_id() != 0xFFFFu);
        auik::quads_instance_data button_record{};
        auik::draw_stream button_stream{};
        // GPU records remain separate from their clipping metadata.
        button_stream.runtime_data = &button_record;
        button_stream.push_data_to_stream = [](auik::draw_stream *stream, const void *data) {
            *static_cast<auik::quads_instance_data *>(stream->runtime_data) =
                *static_cast<const auik::quads_instance_data *>(data);
            return auik::draw_data_id{17u, auik::AUIK_INVALID_DRAW_DATA_ID};
        };
        streams[AUIK_PRIMARY_QUAD_STREAM] = &button_stream;
        button->update_draw_commands(auik::draw_reason_flags::record);
        ACUL_ASSERT((button_record.mask & 0xFFFFu) == space->clip_id());
        space->reset_clip_rect_records();
        space->reset_draw_records();
        clips.clear();
        gpu.push_clip_rect(&gpu, {0, 0, 1, 1}); // force a different parent clip ID in the new pool.
        space->rebuild_clip_rects();
        button->update_draw_commands(auik::draw_reason_flags::record);
        ACUL_ASSERT((button_record.mask & 0xFFFFu) != 0xFFFFu);
        ACUL_ASSERT((button_record.mask & 0xFFFFu) == space->clip_id());
        space->on_detach();
        streams[AUIK_PRIMARY_QUAD_STREAM] = nullptr;
        acul::release(space);
        ctx.disposal_queue.discard();
    }
    {
        // parent layout repeatedly supplies its inherited clip before the child
        // rebuilds its own bounds. neither allocation nor parent data may leak.
        counted_widget parent(8390), child(8391);
        const amal::vec4 parent_bounds{0.f, 0.f, 800.f, 600.f};
        parent.ensure_own_clip_rect(parent_bounds);
        child.set_parent(&parent);
        child.set_clip_id(parent.clip_id());
        child.ensure_own_clip_rect({10.f, 10.f, 100.f, 30.f});
        const auto child_clip = child.clip_id();
        const auto allocated = clips.size();
        ACUL_ASSERT(child_clip != parent.clip_id());
        for (int i = 0; i < 100000; ++i)
        {
            child.set_clip_id(parent.clip_id());
            // column also clears the active inherited ID before rebuilding.
            if (i % 2) child.set_clip_id(0xFFFFu);
            const amal::vec4 bounds{float(i % 100), 10.f, 100.f, 30.f};
            child.ensure_own_clip_rect(bounds);
            ACUL_ASSERT(child.clip_id() == child_clip);
            ACUL_ASSERT(clips.size() == allocated);
            ACUL_ASSERT(clips[parent.clip_id()] == parent_bounds);
            ACUL_ASSERT(clips[child_clip] == bounds);
        }
        child.reset_clip_rect_records();
        child.set_clip_id(parent.clip_id());
        child.ensure_own_clip_rect({20.f, 20.f, 100.f, 30.f});
        ACUL_ASSERT(clips.size() == allocated + 1);
        ACUL_ASSERT(child.clip_id() != child_clip && child.clip_id() != parent.clip_id());
        child.set_parent(nullptr);
    }
    {
        // A tool cursor lives only in the transient cache. toggling its flag
        // must also remove and restore its recorded graphics.
        struct transient_probe : counted_widget
        {
            using counted_widget::counted_widget;
            int invalidations = 0, draws = 0;
            void draw(auik::draw_ctx &draw_ctx) override
            {
                if (draw_ctx.reason & auik::draw_reason_flags::invalidate) ++invalidations;
                else ++draws;
            }
            void update_layout(bool) override {}
        };
        ctx.disposal_queue.discard();
        ctx.dirty_flags &= ~auik::dirty_flags::destroying;
        auto *cursor = acul::alloc<transient_probe>(8301);
        cursor->widget_flags = auik::widget_flags::visible | auik::widget_flags::attachable;
        cursor->sync_widget_flags();
        auik::push_widget_to_transient_cache(cursor);
        ACUL_ASSERT(ctx.id_map.find(cursor->id()) == ctx.id_map.end());
        cursor->unset_visible();
        cursor->sync_widget_flags();
        ctx.disposal_queue.flush_main_queue();
        ACUL_ASSERT(!cursor->visible() && cursor->invalidations == 1);
        cursor->set_visible();
        cursor->sync_widget_flags();
        ctx.disposal_queue.flush_main_queue();
        ACUL_ASSERT(cursor->visible() && cursor->draws == 1);
        const auto saved_flags = ctx.dirty_flags;
        ctx.dirty_flags = {};
        auik::sync_frame();
        ACUL_ASSERT(cursor->draws == 2 && !(ctx.dirty_flags & auik::dirty_flags::redraw));
        ctx.dirty_flags |= auik::dirty_flags::redraw;
        auik::sync_frame();
        ACUL_ASSERT(cursor->draws == 3 && (ctx.dirty_flags & auik::dirty_flags::redraw));
        ctx.dirty_flags = saved_flags;
        cursor->unset_visible();
        cursor->sync_widget_flags();
        ctx.disposal_queue.flush_main_queue();
        auik::erase_widget_from_transient_cache(cursor);
        acul::release(cursor);
        ctx.dirty_flags |= auik::dirty_flags::destroying;
    }
    {
        // A fill section must propagate fixed content to its scrolling parent.
        auto style = auik::make_style(auik::style::extra_storage_size(sizeof(auik::style_extra_overflow)));
        style.overflow_extra({auik::overflow_mode::auto_, auik::overflow_mode::hidden});
        theme.add_style(7100, style);
        style.destroy_extra();
        auto *panel = auik::make_draw_block(8700);
        counted_widget parent(8702);
        parent.set_visible();
        parent.set_clip_id(auik::push_clip_rect({0.f, 0.f, 640.f, 480.f}));
        panel->set_parent(&parent);
        panel->set_clip_id(parent.clip_id());
        panel->set_style_tag(7100);
        panel->set_size({280.f, 100.f});
        auto *section = auik::make_block(8701);
        section->set_size({AUIK_SIZE_X_FILL, AUIK_SIZE_Y_FIT});
        auto *wide = auik::make_dummy({320.f, 20.f});
        section->add_child(wide);
        panel->add_child(section);
        auto *sibling = auik::make_block(8703);
        sibling->set_size({AUIK_SIZE_X_FILL, AUIK_SIZE_Y_FIT});
        sibling->add_child(auik::make_dummy({100.f, 20.f}));
        panel->add_child(sibling);
        panel->on_attach();
        panel->update_style();
        panel->update_layout(false);
        auto *scroll = panel->get_scroll_data();
        ACUL_ASSERT(scroll->max_offset.x == 40.f);
        ACUL_ASSERT(section->size().x == 320.f);
        ACUL_ASSERT(sibling->size().x == 280.f);
        ACUL_ASSERT(scroll->scroll_to(20.f, amal::axis::x));
        panel->update_layout(false);
        ACUL_ASSERT(scroll->content_offset.x == 20.f);
        ACUL_ASSERT(section->size().x == 320.f);
        wide->unset_visible();
        wide->invalidate_layout_measure();
        panel->update_layout(false);
        ACUL_ASSERT(scroll->max_offset.x == 0.f && scroll->content_offset.x == 0.f);
        ACUL_ASSERT(section->size().x == 280.f);
        panel->on_detach();
        acul::release(panel);
    }
    {
        theme.add_style(7101, auik::make_style().min_width(300.f));
        const auto resolved = theme.get_resolved_style(7101, 0, 0);
        ACUL_ASSERT(theme.get_style(resolved).min_width() == 300.f);
        ACUL_ASSERT(theme.get_resolved_style(7101, 0, 0) == resolved);

        auto overflow_style = auik::make_style(auik::style::extra_storage_size(sizeof(auik::style_extra_overflow)));
        overflow_style.overflow_extra(
            auik::style_extra_overflow{auik::overflow_mode::auto_, auik::overflow_mode::scroll});
        theme.add_style(7102, overflow_style);
        overflow_style.destroy_extra();
        theme.add_style(7103,
                        auik::make_style(auik::style::extra_storage_size(sizeof(auik::style_extra_aspect_ratio)))
                            .aspect_ratio_extra(auik::style_extra_aspect_ratio{auik::aspect_ratio_mode::preserve}));
        const auto composed = theme.get_resolved_style(7102, 7103, 0);
        const auto &composed_style = theme.get_style(composed);
        ACUL_ASSERT(composed_style.overflow_settings() == nullptr);
        ACUL_ASSERT(composed_style.aspect_ratio_settings());
        ACUL_ASSERT(composed_style.aspect_ratio_settings()->mode == auik::aspect_ratio_mode::preserve);
    }
    {
        auik::theme window_theme;
        window_theme.add_style(AUIK_STYLE_TAG_WINDOW, auik::make_style()
                                                          .min_width(160.f)
                                                          .min_height(120.f)
                                                          .background_color(0xffffffffu)
                                                          .border_thickness(2.f)
                                                          .border_color(0xffccccccu)
                                                          .border_radius(6.f));
        window_theme.add_style(AUIK_STYLE_TAG_DOCKED_WINDOW, auik::make_style()
                                                                 .min_width(220.f)
                                                                 .min_height(120.f)
                                                                 .padding({10.f, 8.f, 10.f, 8.f})
                                                                 .background_color(0xff778899u)
                                                                 .border_thickness(0.f)
                                                                 .border_color(0u)
                                                                 .border_radius(0.f));
        window_theme.add_style(7110, auik::make_style()
                                         .padding({0.f, 0.f, 0.f, 0.f})
                                         .background_color(0xff336699u)
                                         .border_thickness(3.f)
                                         .border_color(0xffffffffu)
                                         .border_radius(9.f));
        window_theme.add_style(7114, auik::make_style().background_color(0xff112233u));
        ctx.theme = &window_theme;
        auik::draw_stream quad_stream{};
        quad_stream.push_data_to_stream = [](auik::draw_stream *, const void *data) {
            if (capture_window_quad) captured_window_quad = *static_cast<const auik::quads_instance_data *>(data);
            capture_window_quad = false;
            return auik::draw_data_id{0u, auik::AUIK_INVALID_DRAW_DATA_ID};
        };
        streams[AUIK_PRIMARY_QUAD_STREAM] = &quad_stream;
        auto *bar =
            acul::alloc<auik::window>(7111, "", amal::rect{}, auik::window_flags::none, auik::widget_flags::visible);
        bar->set_window_style_tag(7110);
        bar->update_style_invalidated();
        ACUL_ASSERT(bar->min_size() == amal::vec2(0.f));
        capture_window_quad = true;
        auik::draw_ctx draw_ctx{auik::draw_reason_flags::record};
        bar->draw(draw_ctx);
        ACUL_ASSERT(captured_window_quad.background_color == 0xff336699u);
        ACUL_ASSERT(captured_window_quad.border_thickness == 3.f);
        ACUL_ASSERT(captured_window_quad.border_radius == 9.f);
        ACUL_ASSERT(captured_window_quad.mask & (AUIK_HAS_BORDER_BIT << 20u));
        ACUL_ASSERT(captured_window_quad.mask & (AUIK_HAS_RADIUS_BIT << 20u));
        acul::release(bar);
        auto *viewport_window =
            acul::alloc<auik::window>(7112, "", amal::rect{}, auik::window_flags::docked, auik::widget_flags::visible);
        viewport_window->set_window_style_tag(7110);
        viewport_window->update_style_invalidated();
        ACUL_ASSERT(viewport_window->min_size() == amal::vec2(220.f, 120.f));
        capture_window_quad = true;
        viewport_window->draw(draw_ctx);
        ACUL_ASSERT(captured_window_quad.background_color == 0xff778899u);
        ACUL_ASSERT(captured_window_quad.border_thickness == 0.f);
        ACUL_ASSERT(captured_window_quad.border_radius == 0.f);
        ACUL_ASSERT(!(captured_window_quad.mask & (AUIK_HAS_BORDER_BIT << 20u)));
        ACUL_ASSERT(!(captured_window_quad.mask & (AUIK_HAS_RADIUS_BIT << 20u)));
        acul::release(viewport_window);
        auto *detached_window = acul::alloc<auik::window>(7114, "", amal::rect{},
                                                          auik::window_flags::decorated | auik::window_flags::docked,
                                                          auik::widget_flags::visible);
        detached_window->update_style_invalidated();
        capture_window_quad = true;
        detached_window->draw(draw_ctx);
        ACUL_ASSERT(captured_window_quad.background_color == 0xff112233u);
        ACUL_ASSERT(captured_window_quad.border_thickness == 0.f);
        ACUL_ASSERT(captured_window_quad.border_radius == 0.f);
        detached_window->window_flags &= ~auik::window_flags::docked;
        detached_window->reset_draw_records();
        capture_window_quad = true;
        detached_window->draw(draw_ctx);
        ACUL_ASSERT(captured_window_quad.background_color == 0xff112233u);
        ACUL_ASSERT(captured_window_quad.border_thickness == 2.f);
        ACUL_ASSERT(captured_window_quad.border_radius == 6.f);
        ACUL_ASSERT(captured_window_quad.mask & (AUIK_HAS_BORDER_BIT << 20u));
        ACUL_ASSERT(captured_window_quad.mask & (AUIK_HAS_RADIUS_BIT << 20u));
        acul::release(detached_window);
        streams[AUIK_PRIMARY_QUAD_STREAM] = nullptr;
        ctx.theme = &theme;
    }
    theme.add_style(7001, auik::make_style().size(AUIK_SIZE_FILL));
    theme.add_style(7002, auik::make_style().size(AUIK_SIZE_FIT));
    theme.add_style(7003, auik::make_style().min_width(180.f).min_height(60.f));
    theme.add_style(7004, auik::make_style().min_width(240.f).min_height(90.f));
    {
        // removing the active tab must measure the newly visible window's children.
        auto *space = auik::make_dockspace(96);
        space->set_layout_size({1000.f, 400.f});
        auik::dock_node_settings settings{};
        settings.tabpanel = false;
        settings.flags = {};
        space->create_leaf(0, settings);
        const auto node = space->create_leaf(0, settings);
        auto *remaining = acul::alloc<layout_window>(97);
        remaining->set_window_style_tag(7003);
        auto *content = acul::alloc<counted_widget>(98);
        content->set_visible();
        content->set_size({320.f, 40.f});
        remaining->add_child(content);
        space->add_window(node, remaining);
        auto *active = acul::alloc<layout_window>(99);
        space->add_window(node, active);
        remaining->unset_visible();
        space->update_layout(false);
        space->close_window(node, active);
        ACUL_ASSERT(remaining->size().x >= 320.f);

        // A fixed window absorbs content changes even when the child becomes
        // wider than its dock node. A window resize still reaches the dock.
        remaining->set_size({340.f, 180.f});
        remaining->invalidate_layout_measure();
        space->update_layout(false);
        const auto bounds = remaining->size();
        const auto required = remaining->required_size();
        ACUL_ASSERT(required == remaining->requested_size());
        content->set_size({800.f, 40.f});
        content->invalidate_layout_measure();
        const bool measured = remaining->update_layout_min_size();
        ACUL_ASSERT(measured && remaining->required_size() == required);
        ACUL_ASSERT(!space->update_layout_min_size());
        space->update_layout(true);
        ACUL_ASSERT(remaining->size() == bounds);
        remaining->set_size({360.f, 200.f});
        remaining->invalidate_layout_measure();
        ACUL_ASSERT(space->update_layout_min_size());
        ACUL_ASSERT(remaining->required_size() == remaining->requested_size());
        acul::release(space);
    }
    {
        // requested window sizes seed new dock nodes, but sibling FILL leaves share the available height equally.
        // adding a larger tab must not turn the existing leaf height into a new request.
        auto *space = auik::make_dockspace(107);
        auik::draw_stream invalidation_stream{};
        for (auto *&stream : streams) stream = &invalidation_stream;
        space->set_layout_size({400.f, 1000.f});
        space->set_split_axis(space->root_node(), amal::axis::y);
        auik::dock_node_settings settings{};
        settings.flags = {};
        const auto object_node = space->create_leaf(space->root_node(), settings);
        const auto attributes_node = space->create_leaf(space->root_node(), settings);
        auto *object = acul::alloc<sized_window>(108);
        object->set_size({280.f, 420.f});
        auto *attributes = acul::alloc<sized_window>(109);
        attributes->set_size({280.f, 320.f});
        space->add_window(object_node, object);
        space->add_window(attributes_node, attributes);
        space->update_layout(false);
        ACUL_ASSERT(object->size().y == attributes->size().y);

        const f32 object_height = object->size().y;
        const f32 attributes_height = attributes->size().y;
        space->set_layout_size({400.f, 1200.f});
        space->update_layout(false);
        ACUL_ASSERT(object->size().y == object_height + 100.f);
        ACUL_ASSERT(attributes->size().y == attributes_height + 100.f);
        space->set_layout_size({400.f, 1000.f});
        space->update_layout(false);
        ACUL_ASSERT(object->size().y == object_height);
        ACUL_ASSERT(attributes->size().y == attributes_height);

        auto *large_tab = acul::alloc<sized_window>(110);
        large_tab->set_size({280.f, 700.f});
        space->add_window(attributes_node, large_tab);
        space->update_layout(false);
        ACUL_ASSERT(object->size().y == object_height);
        ACUL_ASSERT(large_tab->size().y == attributes_height);
        acul::release(space);
        for (auto *&stream : streams) stream = nullptr;
    }
    {
        // A preserved dock size follows the active window and remains soft when space is insufficient.
        theme.add_style(7012,
                        auik::make_style(auik::style::extra_storage_size(sizeof(auik::style_extra_aspect_ratio)))
                            .aspect_ratio_extra(auik::style_extra_aspect_ratio{auik::aspect_ratio_mode::preserve}));
        {
            auto *dock = auik::make_dockspace(112);
            dock->set_layout_size({600.f, 600.f});
            dock->set_split_axis(dock->root_node(), amal::axis::y);
            auik::dock_node_settings leaf{};
            leaf.tabpanel = false;
            leaf.flags = {};
            dock->create_leaf(dock->root_node(), leaf);
            const auto node = dock->create_leaf(dock->root_node(), leaf);
            auto *panel = acul::alloc<layout_window>(113);
            panel->set_size({280.f, 220.f});
            panel->set_dock_style_tag(7012);
            auto *content = acul::alloc<counted_widget>(114);
            content->set_visible();
            content->set_size({200.f, 80.f});
            panel->add_child(content);
            dock->add_window(node, panel);
            dock->update_layout(false);
            const auto height = panel->size().y;
            ACUL_ASSERT(height >= 80.f && height < 220.f);
            content->set_size({200.f, 140.f});
            content->invalidate_layout_measure();
            ACUL_ASSERT(dock->update_layout_min_size());
            dock->update_layout(true);
            ACUL_ASSERT(panel->size().y > height && auik::size_fit(panel->requested_size().y));
            acul::release(dock);
        }
        auto *space = auik::make_dockspace(112);
        auik::draw_stream invalidation_stream{};
        for (auto *&stream : streams) stream = &invalidation_stream;
        space->on_attach();
        space->set_layout_size({600.f, 600.f});
        space->set_split_axis(space->root_node(), amal::axis::y);
        auik::dock_node_settings settings{};
        settings.flags = {};
        settings.tabpanel = false;
        space->create_leaf(space->root_node(), settings);
        settings.tabpanel = true;
        const auto tabs_node = space->create_leaf(space->root_node(), settings);

        auto *preserved = acul::alloc<tall_window>(113);
        preserved->set_size({280.f, 220.f});
        preserved->set_dock_style_tag(7012);
        space->add_window(tabs_node, preserved);
        space->update_layout(false);
        const f32 origin_height = preserved->size().y;
        ACUL_ASSERT(origin_height == 220.f);

        auto *regular = acul::alloc<sized_window>(114);
        space->add_window(tabs_node, regular);
        space->update_layout(false);
        const f32 regular_height = regular->size().y;
        ACUL_ASSERT(regular_height == origin_height);

        auik::tabbar *tabbar = nullptr;
        for (const auto &entry : ctx.id_map)
            if (entry.second->signature() == AUIK_TAG_TABBAR && entry.second->parent() &&
                entry.second->parent()->parent() == space)
                tabbar = static_cast<auik::tabbar *>(entry.second);
        ACUL_ASSERT(tabbar && tabbar->child_size() == 2u);
        auto select_tab = [&](u32 index) {
            const u32 element_id = tabbar->item_element_id(index);
            tabbar->set_selected(element_id);
            tabbar->mark_changed(auik::tabbar_change_reason::selection, element_id);
        };
        select_tab(0u);
        ACUL_ASSERT(preserved->size().y == origin_height);
        select_tab(1u);
        ACUL_ASSERT(regular->size().y == regular_height);

        select_tab(0u);
        space->set_layout_size({600.f, 250.f});
        space->update_layout(false);
        ACUL_ASSERT(preserved->size().y < origin_height);
        space->set_layout_size({600.f, 600.f});
        space->update_layout(false);
        ACUL_ASSERT(preserved->size().y == origin_height);
        ACUL_ASSERT(auik::size_fit(preserved->requested_size().y));
        ACUL_ASSERT(preserved->inline_size().y == 220.f);

        // Undocking restores the original floating request on both axes.
        unsigned undocked = 0;
        space->on_tab_undock([&](auik::window *floating) {
            ACUL_ASSERT(floating == preserved && floating->parent() == nullptr);
            ACUL_ASSERT(!(floating->window_flags & auik::window_flags::docked));
            ++undocked;
        });
        space->undock_window(tabs_node, preserved);
        ACUL_ASSERT(undocked == 1);
        ACUL_ASSERT(preserved->requested_size() == amal::vec2(280.f, 220.f));
        ACUL_ASSERT(preserved->parent() == nullptr);
        ACUL_ASSERT(auik::remove_widget_from_root_unsync(preserved));

        // Moving to another leaf must preserve a mixed floating request too.
        preserved->set_size({320.f, AUIK_SIZE_Y_FIT});
        const auto other = space->create_leaf(space->root_node(), settings);
        space->add_window(other, preserved);
        space->update_layout(false);
        ACUL_ASSERT(auik::size_fit(preserved->requested_size().x));
        space->undock_window(other, preserved);
        ACUL_ASSERT(undocked == 2);
        ACUL_ASSERT(preserved->requested_size() == amal::vec2(320.f, AUIK_SIZE_Y_FIT));
        ACUL_ASSERT(auik::remove_widget_from_root_unsync(preserved));
        acul::release(preserved);
        space->on_detach();
        acul::release(space);
        for (auto *&stream : streams) stream = nullptr;
    }
    {
        // removing a window cannot shrink an initialized dock branch. A newly selected tab with a larger
        // content minimum also fits into that allocation instead of reinitializing the branch width.
        theme.add_style(7013, auik::make_style().min_width(600.f));
        theme.add_style(7014, auik::make_style().min_width(280.f));
        auto *space = auik::make_dockspace(115);
        auik::draw_stream invalidation_stream{};
        for (auto *&stream : streams) stream = &invalidation_stream;
        space->set_layout_size({1000.f, 500.f});
        space->set_split_axis(space->root_node(), amal::axis::x);
        auik::dock_node_settings settings{};
        settings.flags = {};
        settings.tabpanel = false;
        space->create_leaf(space->root_node(), settings);
        const auto side = space->create_split(space->root_node(), amal::axis::y, settings);
        const auto attributes_node = space->create_leaf(side, settings);
        settings.tabpanel = true;
        const auto transform_node = space->create_leaf(side, settings);

        auto *attributes = acul::alloc<sized_window>(116);
        attributes->set_size({420.f, 200.f});
        auto *transform = acul::alloc<sized_window>(117);
        transform->set_size({360.f, 200.f});
        transform->set_dock_style_tag(7014);
        space->add_window(attributes_node, attributes);
        space->add_window(transform_node, transform);
        space->update_layout(false);
        const f32 initialized_width = transform->size().x;
        ACUL_ASSERT(initialized_width == 280.f);

        space->close_window(attributes_node, attributes);
        ACUL_ASSERT(transform->size().x == initialized_width);

        auto *wide_tab = acul::alloc<sized_window>(118);
        wide_tab->set_window_style_tag(7013);
        space->add_window(transform_node, wide_tab);
        space->update_layout(false);
        ACUL_ASSERT(wide_tab->size().x == initialized_width);
        acul::release(space);
        for (auto *&stream : streams) stream = nullptr;
    }
    {
        // adding a new FILL leaf rebalances all FILL siblings and leaves a preserved sibling untouched.
        auto *space = auik::make_dockspace(124);
        auik::draw_stream invalidation_stream{};
        for (auto *&stream : streams) stream = &invalidation_stream;
        space->set_layout_size({400.f, 1000.f});
        space->set_split_axis(space->root_node(), amal::axis::y);
        auik::dock_node_settings settings{};
        settings.flags = {};
        settings.tabpanel = false;
        const auto object_node = space->create_leaf(space->root_node(), settings);
        const auto transform_node = space->create_leaf(space->root_node(), settings);
        auto *object = acul::alloc<sized_window>(125);
        auto *transform = acul::alloc<tall_window>(126);
        transform->set_dock_style_tag(7012);
        space->add_window(object_node, object);
        space->add_window(transform_node, transform);
        space->update_layout(false);
        const auto transform_bounds = transform->bounds();

        const auto attributes_node = space->create_leaf(space->root_node(), settings);
        auto *attributes = acul::alloc<sized_window>(127);
        space->add_window(attributes_node, attributes);
        space->update_layout(false);
        ACUL_ASSERT(object->size().y == attributes->size().y);
        ACUL_ASSERT(transform->size() == transform_bounds.size);
        acul::release(space);
        for (auto *&stream : streams) stream = nullptr;
    }
    {
        // A preserved trailing leaf stays pinned to the same bottom edge when a sibling disappears,
        // and removing that trailing leaf does not resize the remaining dock branch.
        theme.add_style(7015,
                        auik::make_style(auik::style::extra_storage_size(sizeof(auik::style_extra_aspect_ratio)))
                            .min_width(280.f)
                            .aspect_ratio_extra(auik::style_extra_aspect_ratio{auik::aspect_ratio_mode::preserve}));
        auto *space = auik::make_dockspace(119);
        auik::draw_stream invalidation_stream{};
        for (auto *&stream : streams) stream = &invalidation_stream;
        space->set_layout_size({1000.f, 601.f});
        space->set_split_axis(space->root_node(), amal::axis::x);
        auik::dock_node_settings settings{};
        settings.flags = {};
        settings.tabpanel = false;
        const auto viewport_node = space->create_leaf(space->root_node(), settings);
        const auto side = space->create_split(space->root_node(), amal::axis::y, settings);
        const auto object_node = space->create_leaf(side, settings);
        const auto attributes_node = space->create_leaf(side, settings);
        const auto transform_node = space->create_leaf(side, settings);
        auto *viewport = acul::alloc<sized_window>(120);
        auto *object = acul::alloc<sized_window>(121);
        auto *attributes = acul::alloc<sized_window>(122);
        auto *transform = acul::alloc<tall_window>(123);
        transform->set_dock_style_tag(7015);
        space->add_window(viewport_node, viewport);
        space->add_window(object_node, object);
        space->add_window(attributes_node, attributes);
        space->add_window(transform_node, transform);
        space->update_layout(false);
        const auto transform_bounds = transform->bounds();
        const f32 branch_width = object->size().x;

        space->close_window(attributes_node, attributes);
        ACUL_ASSERT(transform->position() == transform_bounds.offset);
        ACUL_ASSERT(transform->size() == transform_bounds.size);
        ACUL_ASSERT(object->position().y + object->size().y == transform->position().y);
        space->close_window(transform_node, transform);
        ACUL_ASSERT(object->size().x == branch_width);
        acul::release(space);
        for (auto *&stream : streams) stream = nullptr;
    }
    {
        // shared tree storage must retain both siblings used to build the resize helper.
        auto *space = auik::make_dockspace(103);
        space->set_layout_size({600.f, 400.f});
        auik::dock_node_settings settings{};
        settings.flags =
            auik::dockspace_resize_flags::resize_helper_x | auik::dockspace_resize_flags::visible_resize_helper_x;
        settings.tabpanel = false;
        const auto first_node = space->create_leaf(space->root_node(), settings);
        const auto second_node = space->create_leaf(space->root_node(), settings);
        auto *first_window = acul::alloc<sized_window>(104);
        auto *second_window = acul::alloc<sized_window>(105);
        space->add_window(first_node, first_window);
        space->add_window(second_node, second_window);
        space->update_layout(false);
        ACUL_ASSERT(first_window->size().x + second_window->size().x < space->size().x);
        acul::release(space);
    }
    {
        // A nested dock must redistribute its root's range when its depth requirement grows.
        auto *root = auik::make_dock_layout(110);
        auto *space = auik::make_dockspace(111);
        auik::dock_node_settings settings{};
        settings.tabpanel = false;
        settings.flags = {};
        const auto leaf = space->create_leaf(0, settings);
        auto *sibling = acul::alloc<depth_draw_probe>(112);
        sibling->set_visible();
        sibling->sync_widget_flags();
        root->add_child(0, space);
        root->add_child(0, sibling);
        auik::add_widget_to_root(root);
        const auto sibling_range = sibling->depth_range();
        const auto root_range = root->depth_range();
        const int updates = sibling->depth_updates;
        auto *window = acul::alloc<deep_window>(113);
        space->add_window(leaf, window);
        ACUL_ASSERT(root->depth_range() == root_range);
        ACUL_ASSERT(sibling->depth_updates == updates + 1);
        ACUL_ASSERT(sibling->depth_range() != sibling_range);
        ACUL_ASSERT(window->depth_range().y <= space->depth_range().y);
        ACUL_ASSERT(space->depth_range().y <= sibling->depth_range().x);
        auik::remove_widget_from_root_unsync(root);
        acul::release(root);
        ctx.disposal_queue.discard();
    }
    {
        // A dropped leaf must use its style on the very first layout, just like a created leaf.
        theme.add_style(7005, auik::make_style().size(AUIK_SIZE_FILL).min_width(400.f));
        auto *space = auik::make_dockspace(94);
        space->set_policy_flags(auik::dockspace_flags::docking);
        space->set_layout_size({1000.f, 400.f});
        auik::dock_node_settings settings{};
        settings.tabpanel = false;
        settings.flags = {};
        space->create_leaf(0, settings);
        space->set_new_node_settings(settings);
        auto *window = acul::alloc<sized_window>(95);
        window->set_dock_style_tag(7005);
        ctx.widget_tree.push_back(window);
        auto *toolbar = acul::alloc<depth_draw_probe>(106);
        toolbar->set_visible();
        toolbar->sync_widget_flags();
        auik::add_widget_to_root(toolbar);
        const int toolbar_depth_updates = toolbar->depth_updates;
        toolbar->update_draw_commands();
        auik::enable_dockspace_drag_zones(window);
        space->update_layout(false);
        // with one leaf and no split handles, the first helper is the left root drop zone.
        space->on_drop({window->id(), AUIK_TAG_WINDOW_HEADER, 0u},
                       {space->id(), AUIK_TAG_DOCKSPACE_RESIZE_HELPER_V, 0u});
        ACUL_ASSERT(window->parent() == space);
        ACUL_ASSERT(toolbar->drawn_depth == toolbar->z_order());
        ACUL_ASSERT(toolbar->depth_updates == toolbar_depth_updates);
        auik::remove_widget_from_root_unsync(toolbar);
        ctx.widget_tree.clear();
        acul::release(toolbar);
        const auto docked_size = window->size();
        ACUL_ASSERT(docked_size.x == 500.f);
        space->invalidate_style();
        space->update_style_invalidated();
        space->update_layout(false);
        ACUL_ASSERT(window->size() == docked_size);
        acul::release(space);
        auik::destroy_dockspace_context();
    }
    {
        theme.add_style(7010, auik::make_style().width(80.f).height(20.f));
        auto *space = auik::make_dockspace(96);
        space->on_attach();
        space->add_window(0, acul::alloc<counted_window>(97));
        auto find_tabbar = [&]() -> auik::tabbar * {
            for (const auto &entry : ctx.id_map)
                if (entry.second->signature() == AUIK_TAG_TABBAR && entry.second->parent() &&
                    entry.second->parent()->parent() == space)
                    return static_cast<auik::tabbar *>(entry.second);
            return nullptr;
        };
        ACUL_ASSERT(find_tabbar() && find_tabbar()->movable());
        auto *tabs = acul::alloc<geometry_tabbar>();
        tabs->set_parent(space);
        tabs->set_item_style_tag(7010);
        tabs->set_selected_item_style_tag(7010);
        space->set_layout_size({1000.f, 400.f});
        space->rebuild_clip_rects();
        tabs->set_position({100.f, 0.f});
        tabs->set_layout_size({200.f, 30.f});
        // the menu adds 40 pixels to the panel beyond the tabbar's own layout area.
        tabs->set_drag_bounds({{100.f, 0.f}, {240.f, 30.f}});
        tabs->update_style_invalidated();
        tabs->update_layout(false);
        auto *item = tabs->item_at(0);
        ctx.io.mouse_pos = item->position() + amal::vec2{10.f, 10.f};
        ctx.io.drag_id = auik::make_element_id(tabs->id(), tabs->item_style_tag(), tabs->item_element_id(0));
        tabs->adopt_drag();
        ctx.io.mouse_pos = {1000.f, 10.f};
        tabs->on_drag({800.f, 0.f}, auik::key_press_state::repeat);
        tabs->update_layout(true);
        ACUL_ASSERT(item->position().x + item->size().x == 340.f);
        ACUL_ASSERT(tabs->item_at(1) == item);
        ctx.io.mouse_pos = {0.f, 10.f};
        tabs->on_drag({-1000.f, 0.f}, auik::key_press_state::repeat);
        tabs->update_layout(true);
        ACUL_ASSERT(item->position().x == 100.f);
        ACUL_ASSERT(tabs->item_at(0) == item);
        tabs->end_drag();
        ACUL_ASSERT(!ctx.io.drag_id);
        acul::release(tabs);

        space->on_detach();
        acul::release(space);
        auik::destroy_dockspace_context();
    }
    {
        auik::model_db shortcuts;
        ACUL_ASSERT(auik::setup_shortcut_model(&shortcuts));
        auto *drag = acul::alloc<value_probe>();
        int changes = 0;
        drag->bind().on_change([&](auik::change_event &) { ++changes; });
        const auto text_before = drag->textbox::value();
        ctx.dirty_flags = {};
        drag->set_value(15.f);
        ACUL_ASSERT(drag->value() == 15.f && drag->last_value() == 1.f);
        ACUL_ASSERT(changes == 0 && !ctx.dirty_flags);
        ACUL_ASSERT(drag->textbox::value() == text_before);
        drag->mark_changed();
        ACUL_ASSERT(drag->textbox::value() == "15");
        ACUL_ASSERT(changes == 1);
        changes = 0;
        drag->set_value(150.f);
        ACUL_ASSERT(drag->value() == 100.f && changes == 0);
        drag->set_value_internal(-5.f, true);
        ACUL_ASSERT(drag->value() == 0.f && drag->last_value() == 100.f && changes == 1);
        ACUL_ASSERT(drag->textbox::value() == "0");
        drag->set_value_internal(0.f, false);
        ACUL_ASSERT(changes == 1);
        bool refresh = false;
        ctx.host_refresh_request = &refresh;
        ctx.dirty_flags = {};
        drag->on_drag({}, auik::key_press_state::press);
        drag->on_drag({3.f, 0.f}, auik::key_press_state::repeat);
        ACUL_ASSERT(drag->value() == 3.f && refresh);
        ACUL_ASSERT(!(ctx.dirty_flags & auik::detail::layout_update_dirty_mask));
        drag->on_drag({}, auik::key_press_state::release);

        auik::model_db values;
        auto *model = auik::make_value_model<float>(&values, 9001, 1, 10.f);
        auto *binding = auik::make_model_binding(9001, model->records[0].id, 1);
        ACUL_ASSERT(values.register_binding(binding));
        ctx.dirty_flags = {};
        refresh = false;
        drag->set_model_binding(binding);
        ACUL_ASSERT(drag->value() == 10.f && !refresh);
        ACUL_ASSERT(!(ctx.dirty_flags & auik::detail::layout_update_dirty_mask));
        drag->on_attach();
        ctx.dirty_flags = {};
        refresh = false;
        ACUL_ASSERT(auik::set_model_binding_value<float>(*binding, 25.f));
        ACUL_ASSERT(drag->value() == 25.f && refresh);
        ACUL_ASSERT(!(ctx.dirty_flags & auik::detail::layout_update_dirty_mask));
        drag->on_detach();
        drag->set_model_binding(nullptr);
        ACUL_ASSERT(values.unregister_binding(binding));
        acul::release(drag);
        ctx.host_refresh_request = nullptr;
        ctx.io.shortcut_model_db = nullptr;
        ctx.dirty_flags |= auik::dirty_flags::destroying;
    }
    {
        ctx.dirty_flags &= ~auik::dirty_flags::destroying;
        ctx.disposal_queue.discard();
        deferred_removing_drag widget;
        ctx.io.mouse_down = true;
        ctx.io.clicked_id.widget_id = widget.id();
        ctx.io.active_mouse_buttons = auik::mouse_key::left;
        ctx.id_map.emplace(widget.id(), &widget);
        auik::detail::on_mouse_move({1.f, 0.f});
        ACUL_ASSERT(ctx.id_map.find(widget.id()) != ctx.id_map.end() && widget.boundary_checks == 1);
        ctx.disposal_queue.flush_main_queue();
        ACUL_ASSERT(ctx.id_map.find(widget.id()) == ctx.id_map.end());
        ctx.id_map.emplace(widget.id(), &widget);
        ctx.frame_cache.drag_widget_id = widget.id();
        ctx.frame_cache.drag_delta = {1.f, 0.f};
        ctx.frame_cache.changes = auik::detail::frame_change_flags::drag_delta;
        auik::detail::flush_frame_change_flags();
        ACUL_ASSERT(ctx.id_map.find(widget.id()) != ctx.id_map.end() && widget.boundary_checks == 2);
        ctx.disposal_queue.flush_main_queue();
        ACUL_ASSERT(ctx.id_map.find(widget.id()) == ctx.id_map.end());
        ctx.io.mouse_down = false;
        ctx.io.clicked_id = {};
        ctx.io.drag_id = {};
        ctx.io.active_mouse_buttons = {};
        ctx.dirty_flags |= auik::dirty_flags::destroying;
    }
    {
        ctx.dirty_flags &= ~auik::dirty_flags::destroying;
        auik::detail::window_context window{};
        window.update_time = [](auik::detail::window_context *) {};
        auto *previous_window = ctx.window_ctx;
        ctx.window_ctx = &window;
        struct drop_label : counted_widget
        {
            using counted_widget::counted_widget;
            bool accept = true;
            bool accepts_event(auik::event_flags type, const auik::event_base &event) const override
            {
                if (type != auik::event_flags::drop) return widget::accepts_event(type, event);
                const auto &drop = static_cast<const auik::drop_event &>(event);
                if (drop.drag_id == auik::AUIK_DROP_ID_EXTERNAL) return accept;
                ACUL_ASSERT(drop.drag_id.widget_id == 8102 && drop.drop_id.widget_id == id());
                return accept;
            }
        };
        counted_widget source(8102), handle(8103), target(8104);
        drop_label label(8105);
        handle.set_parent(&source);
        label.set_parent(&target);
        for (auto *widget : {&source, &handle, &target, static_cast<counted_widget *>(&label)}) ctx.id_map.emplace(widget->id(), widget);
        int drops = 0;
        source.bind().on_drag([](auik::drag_event &) {});
        target.bind().on_drop([&](auik::drop_event &event) {
            ++drops;
            ACUL_ASSERT(event.drag_id.widget_id == source.id());
            ACUL_ASSERT(event.drop_id.widget_id == label.id());
        });
        auto gesture = [&](bool cancel = false) {
            ctx.io.mouse_down = true;
            ctx.io.clicked_id = handle.rect().id;
            ctx.io.active_mouse_buttons = auik::mouse_key::left;
            auik::detail::on_mouse_move({1.f, 0.f});
            const auto owner = ctx.io.drag_id.widget_id;
            ctx.hover_id = label.rect().id;
            if (cancel)
            {
                auik::detail::on_key_event(auik::key::escape, auik::key_press_state::press, {});
                auik::detail::on_key_event(auik::key::escape, auik::key_press_state::release, {});
                auik::detail::on_mouse_move({1.f, 0.f});
                ACUL_ASSERT(!ctx.io.drag_id && !ctx.io.clicked_id && ctx.io.mouse_down);
            }
            auik::detail::on_mouse_click_event(auik::mouse_key::left, auik::key_press_state::release);
            return owner;
        };
        ACUL_ASSERT(gesture() == 0 && drops == 0);
        handle.forward_to_parent |= auik::event_flags::drag;
        ACUL_ASSERT(gesture() == source.id() && drops == 0);
        label.forward_to_parent |= auik::event_flags::drop;
        ACUL_ASSERT(gesture() == source.id() && drops == 1);
        int cancellations = 0;
        source.bind().on_drag_cancel([&](auik::element_id origin) {
            ACUL_ASSERT(origin.widget_id == source.id());
            ++cancellations;
            return true;
        });
        ACUL_ASSERT(gesture(true) == source.id() && cancellations == 1 && drops == 1);
        label.bind().on_drop([&](auik::drop_event &) { drops += 10; });
        ACUL_ASSERT(gesture() == source.id() && drops == 11);
        label.accept = false;
        ACUL_ASSERT(gesture() == source.id() && drops == 12);
        label.forward_to_parent &= ~auik::event_flags::drop;
        ACUL_ASSERT(gesture() == source.id() && drops == 12);
        label.rect().bounds = target.bounds();
        window.external_offer = {42};
        ctx.hover_id = label.rect().id;
        ctx.io.mouse_pos = {0.f, 0.f};
        auto filter = [](acul::span<const u64> types) { return types.front(); };
        label.bind().on_drop([&](auik::drop_event &) { drops += 10; }, filter);
        target.bind().on_drop([&](auik::drop_event &) {
            ACUL_ASSERT(auik::external_drop().type == 42);
            ++drops;
        }, filter);
        ACUL_ASSERT(!auik::route_external_drop({}));
        label.forward_to_parent |= auik::event_flags::drop;
        ACUL_ASSERT(auik::route_external_drop({}) == 42 && drops == 12);
        ACUL_ASSERT(!auik::route_external_drop({41, {}}));
        ACUL_ASSERT(auik::route_external_drop({42, {}}) == 42 && drops == 13);
        ACUL_ASSERT(!auik::external_drop().type);
        label.accept = true;
        ACUL_ASSERT(auik::route_external_drop({42, {}}) == 42 && drops == 23);
        target.bind().on_scroll([](auik::scroll_event &) {});
        ACUL_ASSERT(auik::resolve_event_target(&label, auik::scroll_event{}) == &target);
        label.forward_to_parent &= ~auik::event_flags::scroll;
        ACUL_ASSERT(!auik::resolve_event_target(&label, auik::scroll_event{}));
        ctx.hover_id = {};
        ctx.window_ctx = previous_window;
        for (auto *widget : {&source, &handle, &target, static_cast<counted_widget *>(&label)}) ctx.id_map.erase(widget->id());
        ctx.dirty_flags |= auik::dirty_flags::destroying;
    }
    for (int i = 0; i < 100; ++i)
    {
        auto *dock = auik::make_dock_layout(1);
        const auto split = dock->create_split(0, amal::axis::x);
        const auto leaf = dock->create_leaf(split);
        auto *grid = auik::make_grid_layout(2, 1, 1);
        grid->set_cell(0, 0, acul::alloc<counted_widget>(3));
        dock->add_child(leaf, grid);
        acul::release(dock);
        ACUL_ASSERT(counted_widget::live == 0);

        dock = auik::make_dock_layout(4);
        auto *retained = acul::alloc<counted_widget>(5);
        dock->add_child(0, retained);
        dock->clear();
        dock->clear();
        ACUL_ASSERT(counted_widget::live == 1 && retained->parent() == nullptr);
        dock->add_child(dock->create_leaf(0), retained);
        acul::release(dock);
        ACUL_ASSERT(counted_widget::live == 0);

        auto *space = auik::make_dockspace(6);
        auto group = space->create_split(0, amal::axis::y);
        auik::dock_node_settings settings{};
        settings.tabpanel = false;
        const auto window_leaf = space->create_leaf(group, settings);
        space->create_leaf(group, settings);
        space->add_window(window_leaf, acul::alloc<counted_window>(7));
        space->clear();
        ACUL_ASSERT(counted_window::live == 0);
        space->clear();
        ACUL_ASSERT(space->create_leaf(0) == 1);
        acul::release(space);
    }
    {
        // releasing a dock window must not resolve its cached presentation style.
        auto *space = auik::make_dockspace(8200);
        auto *window = acul::alloc<counted_window>(8201);
        space->add_window(space->root_node(), window);
        window->update_style_invalidated();
        theme.set_var(0x8202u, 1.f); // invalidates the resolved style pool.
        acul::release(space);
        ACUL_ASSERT(counted_window::live == 0);
    }
    {
        // padding and the shared gap are present with interactive, hidden resize helpers.
        theme.add_style(AUIK_STYLE_TAG_DOCKSPACE, auik::make_style().padding(amal::vec4{8.0f}).inline_spacing(8.0f));
        auto *space = auik::make_dockspace(8800);
        space->set_layout_size({640.0f, 480.0f});
        auto settings = auik::make_dockspace_settings(auik::dockspace_resize_flags::resize_helper);
        settings.tabpanel = false;
        const auto left = space->create_leaf(space->root_node(), settings);
        const auto right = space->create_split(space->root_node(), amal::axis::y, settings);
        auto *viewport_window = acul::alloc<sized_window>(8801);
        auto *top_window = acul::alloc<sized_window>(8802);
        auto *bottom_window = acul::alloc<sized_window>(8803);
        space->add_window(left, viewport_window);
        space->add_window(space->create_leaf(right, settings), top_window);
        space->add_window(space->create_leaf(right, settings), bottom_window);
        space->update_layout(false);
        ACUL_ASSERT(viewport_window->position() == amal::vec2(8.0f, 8.0f));
        ACUL_ASSERT(top_window->position().x - (viewport_window->position().x + viewport_window->size().x) == 8.0f);
        ACUL_ASSERT(bottom_window->position().y - (top_window->position().y + top_window->size().y) == 8.0f);
        ACUL_ASSERT(bottom_window->position() + bottom_window->size() == amal::vec2(632.0f, 472.0f));
        auik::draw_stream invalidation_stream{};
        for (auto *&stream : streams) stream = &invalidation_stream;
        const auto previous_width = viewport_window->size().x;
        auik::detail::window_context window_context{};
        window_context.set_cursor = [](auto, auto *) {};
        ctx.window_ctx = &window_context;
        ctx.io.drag_id = auik::make_element_id(space->id(), AUIK_TAG_DOCKSPACE_RESIZE_HELPER_V, 0);
        space->on_drag({-20.0f, 0.0f}, auik::key_press_state::press);
        space->on_drag({}, auik::key_press_state::release);
        ctx.io.drag_id = {};
        ctx.window_ctx = nullptr;
        ACUL_ASSERT(viewport_window->size().x == previous_width - 20.0f);
        ACUL_ASSERT(top_window->position().x - (viewport_window->position().x + viewport_window->size().x) == 8.0f);
        acul::release(space);
        for (auto *&stream : streams) stream = nullptr;
    }
    {
        auto *grid = auik::make_grid_layout(8900, 1, 2);
        grid->set_layout_size({640.0f, 480.0f});
        grid->set_column_resizable(true);
        auto *left = acul::alloc<counted_widget>(8901);
        auto *right = acul::alloc<counted_widget>(8902);
        grid->set_cell(0, 0, left);
        grid->set_cell(0, 1, right);
        grid->update_layout(false);
        grid->set_clip_id(auik::push_clip_rect({0.f, 0.f, 640.f, 480.f}));
        grid->rebuild_clip_rects();
        const auto previous_right_x = right->position().x;

        auik::draw_stream invalidation_stream{};
        for (auto *&stream : streams) stream = &invalidation_stream;
        auik::detail::window_context window_context{};
        window_context.set_cursor = [](auto, auto *) {};
        ctx.window_ctx = &window_context;
        ctx.io.drag_id = auik::make_element_id(grid->id(), AUIK_TAG_GRID_LAYOUT_RESIZE_HELPER_V, 0);
        grid->on_drag({20.0f, 0.0f}, auik::key_press_state::press);
        grid->on_drag({}, auik::key_press_state::release);
        ctx.io.drag_id = {};
        ctx.window_ctx = nullptr;

        ACUL_ASSERT(amal::abs(right->position().x - previous_right_x - 20.0f) < 0.01f);
        acul::release(grid);
        for (auto *&stream : streams) stream = nullptr;
    }
    {
        auto *space = auik::make_dockspace(9000);
        const auto node = space->root_node();
        auto *window = acul::alloc<counted_window>(9001);
        window->set_visible();
        space->add_window(node, window);
        space->set_node_collapsed(node, true);
        ACUL_ASSERT(!space->node_collapsed(node) && window->visible());

        const auto flags = space->policy_flags();
        space->set_policy_flags(flags | auik::dockspace_flags::collapse);
        space->set_node_collapsed(node, true);
        ACUL_ASSERT(space->node_collapsed(node) && !window->visible());
        space->set_node_collapsed(node, false);
        ACUL_ASSERT(!space->node_collapsed(node) && window->visible());
        space->set_node_collapsed(node, true);
        space->set_policy_flags(flags);
        ACUL_ASSERT(!space->node_collapsed(node) && window->visible());
        acul::release(space);
    }
    {
        auik::theme rounded_theme;
        rounded_theme.add_style(AUIK_STYLE_TAG_DOCKSPACE_NODE, auik::make_style().border_radius(8.f));
        rounded_theme.add_style(AUIK_STYLE_TAG_DOCKED_WINDOW, auik::make_style().background_color(0xff333333u));
        ctx.theme = &rounded_theme;
        acul::vector<auik::quads_instance_data> records;
        auik::draw_stream stream{};
        stream.runtime_data = &records;
        stream.push_data_to_stream = [](auto *stream, const void *data) {
            auto &quads = *static_cast<decltype(records) *>(stream->runtime_data);
            const auto index = static_cast<u32>(quads.size());
            quads.push_back(*static_cast<const auik::quads_instance_data *>(data));
            return auik::draw_data_id{index, auik::AUIK_INVALID_DRAW_DATA_ID};
        };
        stream.update_data_in_stream = [](auto *stream, auik::draw_data_id id, const void *data) {
            (*static_cast<decltype(records) *>(stream->runtime_data))[id.render_id] =
                *static_cast<const auik::quads_instance_data *>(data);
        };
        stream.invalidate_data_in_stream = [](auto *, auik::draw_data_id) {};
        streams[AUIK_PRIMARY_QUAD_STREAM] = &stream;
        auto *dock = auik::make_dockspace(9010);
        dock->set_policy_flags(auik::dockspace_flags::none);
        dock->set_layout_size({640.f, 480.f});
        dock->add_window(dock->root_node(), acul::alloc<auik::window>(9011, "", amal::rect{}, auik::window_flags::none,
                                                                      auik::widget_flags::visible));
        dock->update_depth({0.f, 1.f});
        dock->update_layout(false);
        auik::draw_ctx draw{auik::draw_reason_flags::record};
        draw.hit_allowed = false;
        dock->draw(draw);
        ACUL_ASSERT(records.size() >= 2u);
        ACUL_ASSERT(records[0].mask & (AUIK_INVERT_RADIUS_BIT << 20u));
        ACUL_ASSERT(records[0].background_color == 0u);
        ACUL_ASSERT(records[1].background_color == 0xff333333u && records[0].z_order > records[1].z_order);
        dock->draw(draw);
        size_t mask_count = 0u;
        for (const auto &record : records)
            if (record.mask & (AUIK_INVERT_RADIUS_BIT << 20u)) ++mask_count;
        ACUL_ASSERT(mask_count == 1u);
        acul::release(dock);

        constexpr u32 dock_color = 0xff414141u;
        constexpr u32 panel_color = 0xff1e1e1eu;
        rounded_theme.add_style(AUIK_STYLE_TAG_DOCKSPACE, auik::make_style().background_color(dock_color));
        rounded_theme.add_style(AUIK_STYLE_TAG_DOCK_NODE_TAB_PANEL,
                                auik::make_style().background_color(panel_color).padding({0.f, 4.f, 0.f, 4.f}));
        // tab panels may invalidate text records even for empty labels.
        auik::draw_stream unused_stream{};
        for (auto *&entry : streams)
            if (!entry) entry = &unused_stream;
        records.clear();
        dock = auik::make_dockspace(9020);
        dock->set_policy_flags(auik::dockspace_flags::tabpanel);
        dock->set_split_axis(dock->root_node(), amal::axis::x);
        dock->set_layout_size({640.f, 480.f});
        const auto viewport =
            dock->create_leaf(dock->root_node(), auik::make_dockspace_settings(auik::dockspace_resize_flags::none,
                                                                               auik::tabbar_flags::none, false));
        const auto panels = dock->create_split(dock->root_node(), amal::axis::y);
        const auto top = dock->create_leaf(panels);
        const auto bottom = dock->create_leaf(panels);
        for (const auto node : {viewport, top, bottom})
            dock->add_window(node, auik::make_dock_window(9021u + node, ""));
        dock->update_depth({0.f, 1.f});
        dock->update_layout(false);
        dock->draw(draw);

        size_t masks = 0u;
        size_t panel_backgrounds = 0u;
        f32 nearest_panel_depth = 0.f;
        for (const auto &record : records)
        {
            if (record.mask & (AUIK_INVERT_RADIUS_BIT << 20u))
            {
                ACUL_ASSERT(record.background_color == dock_color);
                ++masks;
            }
            else if (record.background_color == dock_color)
            {
                // dock background strips stay in the gaps between the occupied leaves.
                for (const auto &mask : records)
                {
                    if (!(mask.mask & (AUIK_INVERT_RADIUS_BIT << 20u))) continue;
                    const auto bounds = mask.rect;
                    const auto end = record.rect.offset + record.rect.size;
                    const auto bounds_end = bounds.offset + bounds.size;
                    ACUL_ASSERT(end.x <= bounds.offset.x || end.y <= bounds.offset.y ||
                                record.rect.offset.x >= bounds_end.x || record.rect.offset.y >= bounds_end.y);
                }
            }
            else if (record.background_color == panel_color)
            {
                ACUL_ASSERT(record.z_order > dock->rect().depth);
                nearest_panel_depth = amal::max(nearest_panel_depth, record.z_order);
                ++panel_backgrounds;
            }
        }
        ACUL_ASSERT(masks == 3u && panel_backgrounds == 2u);
        for (const auto &record : records)
            if (record.mask & (AUIK_INVERT_RADIUS_BIT << 20u)) ACUL_ASSERT(record.z_order > nearest_panel_depth);
        acul::release(dock);
        for (auto *&entry : streams) entry = nullptr;
        ctx.theme = &theme;
    }
    auik::detail::g_context = nullptr;
    acul::puts("PASS: tree order, stable IDs, detach/reset; 100 container lifetime cycles");
}
