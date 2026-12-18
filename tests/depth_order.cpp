#include <acul/exception/exception.hpp>
#include <acul/io/fs/cstdio.hpp>
#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/detail/depth.hpp>
#include <auik/widgets/dockspace.hpp>
#include <auik/widgets/window.hpp>

namespace
{
    int theme_epoch = 0, locale_epoch = 0;
    acul::vector<amal::vec4> clips;

    struct probe : auik::widget
    {
        int depths = 0;
        bool require_allocated_depth_on_layout = false;
        acul::unique_function<void()> during_depth;
        int theme_stamp = -1, locale_stamp = -1;
        probe(u32 id) : widget(id, auik::widget_flags::visible | auik::widget_flags::attachable) {}
        auik::style_update_flags update_style() override
        {
            if (style_invalidated()) theme_stamp = theme_epoch;
            return {};
        }
        bool update_locale() override
        {
            const bool changed = locale_stamp != locale_epoch;
            locale_stamp = locale_epoch;
            return changed;
        }
        bool recorded = false;
        void draw(auik::draw_ctx &ctx) override
        {
            recorded = !(ctx.reason & auik::draw_reason_flags::invalidate);
        }
        void update_depth(const amal::vec2 &range) override
        {
            ++depths;
            widget::update_depth(range);
            if (during_depth)
            {
                auto callback = acul::move(during_depth);
                callback();
            }
        }
        void update_layout(bool measured) override
        {
            if (require_allocated_depth_on_layout)
            {
                const auto index = auik::get_global_depth_index(this);
                ACUL_ASSERT(index < auik::global_depth_slot_count);
                ACUL_ASSERT(depth_range() == auik::detail::global_depth_range(index));
            }
            widget::update_layout(measured);
        }
        void open(auik::widget *owner) { auik::add_overlay_window(this, owner, auik::depth_zone::foreground); }
    };
    struct block_probe : auik::block
    {
        int layouts = 0;
        block_probe(u32 id) : block(id, auik::widget_flags::visible | auik::widget_flags::attachable, 0u) {}
        void update_layout(bool) override { ++layouts; }
        void draw(auik::draw_ctx &) override {}
    };
    struct window_probe : auik::window
    {
        int depths = 0;
        window_probe(u32 id)
            : window(id, "", {{0, 0}, {100, 100}}, auik::window_flags::none,
                     auik::widget_flags::visible | auik::widget_flags::attachable)
        {
        }
        auik::style_update_flags update_style() override { return {}; }
        void rebuild_clip_rects() override {}
        void draw(auik::draw_ctx &) override {}
        void update_depth(const amal::vec2 &range) override
        {
            ++depths;
            window::update_depth(range);
        }
    };
    struct clipped_probe : probe
    {
        using probe::probe;
        void rebuild_clip_rects() override { ensure_own_clip_rect({0, 0, 100, 100}); }
    };
} // namespace

void test_depth_order()
{
    using namespace auik;
    detail::context ctx{};
    viewport viewport{};
    viewport.rect = {{0, 0}, {800, 600}};
    ctx.main_viewport = &viewport;
    detail::gpu_context gpu{};
    ctx.gpu_ctx = &gpu;
    ctx.frames_in_flight = 1;
    u32 versions[2]{};
    ctx.shared_sync_state[0].buffer_versions = &versions[0];
    ctx.shared_sync_state[1].buffer_versions = &versions[1];
    gpu.push_clip_rect = [](auto *, const amal::vec4 &rect) -> u16 {
        clips.push_back(rect);
        return static_cast<u16>(clips.size() - 1);
    };
    gpu.update_clip_rect = [](auto *, u16 id, const amal::vec4 &rect) { clips.at(id) = rect; };
    gpu.get_clip_rect = [](auto *, u16 id) { return &clips.at(id); };
    gpu.reset_clip_rects = [](auto *) { clips.clear(); };
    gpu.clear_hit_rects = [](auto *) {};
    gpu.copy_hit_rects_frame = [](auto *, u32, u32) {};
    detail::g_context = &ctx;
    {
        probe root(8100), background(8101), foreground(8102), menu(8103), a(8104), b(8105), tip(8106);
        auto *custom = root.emplace_user_data<int>(42);
        add_widget_to_root(&root);
        ACUL_ASSERT(root.depths == 1);
        ACUL_ASSERT(root.user_data<int>() == custom && *custom == 42);
        add_widget_to_root(&foreground, depth_zone::foreground);
        add_widget_to_root(&background, depth_zone::background);
        ACUL_ASSERT(ctx.widget_tree.size() == 3);
        // an implementation widget can be connected to its owner by focus ancestry alone.
        menu.set_focus_parent(&root);
        a.open(&menu);
        b.open(&a);
        tip.open(&b);
        ACUL_ASSERT(ctx.widget_tree.size() == 3);
        push_widget_to_transient_cache(&tip);
        const int root_depths_before_popup = root.depths;
        probe extra_popup(8107);
        extra_popup.open(&menu);
        remove_overlay_window(&extra_popup);
        ACUL_ASSERT(root.depths == root_depths_before_popup);
        ACUL_ASSERT(get_global_depth_index(&a) == 3);
        ACUL_ASSERT(get_global_depth_index(&b) == 4);
        ACUL_ASSERT(get_global_depth_index(&tip) == 5);
        ACUL_ASSERT(a.depth_range() == detail::global_depth_range(3));
        ACUL_ASSERT(b.depth_range() == detail::global_depth_range(4));
        ACUL_ASSERT(a.z_order() < tip.z_order());
        raise_global_depth(&foreground);
        ACUL_ASSERT(a.z_order() < tip.z_order() && tip.z_order() < foreground.z_order());
        a.unset_visible();
        a.sync_widget_flags(); // closing a parent also dismisses its popup and tooltip descendants.
        ACUL_ASSERT(!is_overlay_window(&a) && !is_overlay_window(&b) && !is_overlay_window(&tip));
        ACUL_ASSERT(ctx.transient_cache.empty());
        ACUL_ASSERT(ctx.widget_tree.size() == 3);
        background.unset_visible();
        background.sync_widget_flags();
        ACUL_ASSERT(get_global_depth_index(&background) == global_depth_slot_count);
        a.open(&menu);
        background.set_visible();
        background.sync_widget_flags();
        ACUL_ASSERT(background.z_order() > a.z_order()); // showing an existing root is a new presentation.
        remove_overlay_window(&a);
        {
            const auto root_count = ctx.root_window_count;
            window_probe popup(8700);
            add_overlay_window(&popup, &root);
            ACUL_ASSERT(ctx.root_window_count == root_count);
            remove_overlay_window(&popup);
            ACUL_ASSERT(ctx.root_window_count == root_count);
            probe embedded(root.id());
            embedded.unset_widget_flag(widget_flags::attachable);
            embedded.open(&root);
            ACUL_ASSERT(is_overlay_window(&embedded));
            ACUL_ASSERT(ctx.id_map.find(root.id())->second == &root);
            remove_overlay_window(&embedded);
            ACUL_ASSERT(ctx.id_map.find(root.id())->second == &root);
        }
        // raising one popup preserves the ranges of other live windows.
        a.open(&menu);
        b.open(&root);
        const auto b_range = b.depth_range();
        raise_global_depth(&a);
        ACUL_ASSERT(a.z_order() > b.z_order() && b.depth_range() == b_range);
        remove_overlay_window(&a);
        remove_overlay_window(&b);
        {
            probe first(8110), middle(8111), last(8112);
            first.open(&root);
            middle.open(&root);
            last.open(&root);
            const auto middle_index = get_global_depth_index(&middle);
            remove_overlay_window(&middle);
            remove_overlay_window(&last);
            last.open(&root);
            ACUL_ASSERT(get_global_depth_index(&last) == middle_index); // release tail through adjacent holes.
            remove_overlay_window(&last);
            remove_overlay_window(&first);
        }
        // alternating tooltip/popup lifetimes accumulate interior holes; compaction must preserve show order.
        a.open(&menu);
        b.open(&root);
        for (u32 cycle = 0; cycle < 2000; ++cycle)
        {
            remove_overlay_window(&a);
            a.open(&menu);
            ACUL_ASSERT(a.z_order() > b.z_order());
            remove_overlay_window(&b);
            b.open(&root);
            ACUL_ASSERT(b.z_order() > a.z_order());
        }
        remove_overlay_window(&a);
        remove_overlay_window(&b);
        // each concurrently open global window gets its own slot, without joining the root tree.
        acul::vector<probe *> grouped;
        for (u32 i = 0; i < 3; ++i)
        {
            auto *popup = acul::alloc<probe>(8200 + i);
            popup->open(&menu);
            grouped.push_back(popup);
        }
        ACUL_ASSERT(ctx.widget_tree.size() == 3);
        for (size_t i = 1; i < grouped.size(); ++i) ACUL_ASSERT(grouped[i - 1]->z_order() < grouped[i]->z_order());
        menu.on_detach();
        for (auto *popup : grouped)
        {
            ACUL_ASSERT(!is_overlay_window(popup));
            acul::release(popup);
        }
        ACUL_ASSERT(ctx.widget_tree.size() == 3);
        // hiding an intermediate container must dismiss a popup even while the layout root stays visible.
        probe container(8300), trigger(8301), nested(8302);
        container.set_parent(&root);
        container.on_attach();
        trigger.set_parent(&container);
        nested.open(&trigger);
        container.unset_visible();
        container.sync_widget_flags();
        ACUL_ASSERT(!is_overlay_window(&nested) && root.visible());
        container.on_detach();
        ctx.disposal_queue.discard();
        // A hidden popup is absent from active traversal but must refresh before its next measurement.
        ++theme_epoch;
        ++locale_epoch;
        prepare_overlay_window(&a);
        ACUL_ASSERT(a.theme_stamp == theme_epoch && a.locale_stamp == locale_epoch);
        {
            clipped_probe clipped(8400);
            clipped.open(&root);
            ACUL_ASSERT(clipped.clip_id() != 0xFFFFu);
            remove_overlay_window(&clipped);
            ACUL_ASSERT(clipped.clip_id() == 0xFFFFu);
            clips.clear(); // replace the common pool while the popup is excluded from all active passes.
            clipped.ensure_own_clip_rect({0, 0, 200, 100}); // owner measures it before registering it again.
            clipped.open(&root);
            ACUL_ASSERT(clipped.clip_id() < clips.size());
            remove_overlay_window(&clipped);
        }
        // fragmented indices compact only at capacity, keeping every live window in opening order.
        acul::vector<probe *> contexts;
        for (u32 i = 0; i < global_depth_slot_count - ctx.widget_tree.size(); ++i)
        {
            auto *popup = acul::alloc<probe>(8500 + i);
            popup->open(&root);
            contexts.push_back(popup);
        }
        ACUL_ASSERT(ctx.global_depth_end == global_depth_slot_count);
        for (size_t i = 1; i < contexts.size(); ++i) ACUL_ASSERT(contexts[i - 1]->z_order() < contexts[i]->z_order());
        detail::global_depth_allocation overflow;
        overflow.update_depth = [](void *, const amal::vec2 &) {};
        bool rejected = false;
        try
        {
            detail::acquire_global_depth(overflow);
        }
        catch (const acul::std_exception &)
        {
            rejected = true;
        }
        ACUL_ASSERT(rejected && overflow.index == global_depth_slot_count);
        const auto later = contexts[2]->depth_range();
        ctx.dirty_flags &= ~dirty_flags::layout;
        remove_overlay_window(contexts[1]); // an interior hole cannot move a window displayed later.
        ACUL_ASSERT(contexts[2]->depth_range() == later);
        ACUL_ASSERT(!(ctx.dirty_flags & dirty_flags::layout));
        contexts[3]->during_depth = [&contexts] {
            remove_overlay_window(contexts[4]);
            acul::release(contexts[4]);
            contexts[4] = nullptr;
        };
        probe after_hole(8599);
        after_hole.open(&root);                             // reclaims the hole by compacting at the exhausted tail.
        ACUL_ASSERT(ctx.dirty_flags & dirty_flags::layout); // moved retained GPU records must be refreshed.
        ACUL_ASSERT(after_hole.z_order() > contexts.back()->z_order());
        for (auto *popup : contexts)
            if (popup)
            {
                remove_overlay_window(popup);
                acul::release(popup);
            }
        remove_overlay_window(&after_hole);
        // docking drag helpers share chronological allocation with ordinary popup windows.
        window_probe drag(8598);
        const auto drag_slot = ctx.global_depth_end;
        ACUL_ASSERT(drag_slot + 1u < global_depth_slot_count);
        enable_dockspace_drag_zones(&drag);
        ACUL_ASSERT(ctx.global_depth_end == drag_slot + 1u);
        after_hole.open(&root);
        ACUL_ASSERT(get_global_depth_index(&after_hole) == drag_slot + 1u);
        ACUL_ASSERT(after_hole.depth_range().x >= detail::global_depth_range(drag_slot).y);
        remove_overlay_window(&after_hole);
        disable_dockspace_drag_zones(&drag);
        ACUL_ASSERT(ctx.global_depth_end == drag_slot);
        destroy_dockspace_context();
        ctx.disposal_queue.discard();
        int callbacks = 0;
        auto *child = acul::alloc<probe>(8600);
        child->set_parent(&root);
        child->on_attach();
        add_render_command<detail::focus_event_traits>(child, [&] { ++callbacks; });
        child->on_detach();
        acul::release(child);
        ctx.disposal_queue.flush_main_queue();
        ACUL_ASSERT(callbacks == 0);
        a.open(&root);
        add_render_command<detail::focus_event_traits>(&a, [&] { ++callbacks; });
        remove_overlay_window(&a);
        a.open(&root);
        add_render_command<detail::focus_event_traits>(&a, [&] { callbacks += 10; });
        ctx.disposal_queue.flush_main_queue();
        ACUL_ASSERT(callbacks == 10); // the callback from the previous registration must stay cancelled.
        remove_overlay_window(&a);
        add_render_command<detail::focus_event_traits>(&root, [&] { ++callbacks; });
        remove_widget_from_root_unsync(&root);
        add_widget_to_root(&root);
        ctx.disposal_queue.flush_main_queue();
        ACUL_ASSERT(callbacks == 10);
        a.open(&menu);
        ACUL_ASSERT(a.attached());
        root.on_detach();
        ACUL_ASSERT(!is_overlay_window(&a) && !a.attached());
        remove_widget_from_root_unsync(&background);

        remove_widget_from_root_unsync(&root);

        remove_widget_from_root_unsync(&foreground);
        ACUL_ASSERT(ctx.widget_tree.empty());
        ctx.disposal_queue.discard();
    }
    {
        ctx.dirty_flags = {};
        ctx.io.display_size = {800, 600};
        ctx.viewports.push_back(&viewport);
        // the public root preparation path must arrange the widget with its allocated depth already set.
        probe root(8800);
        root.require_allocated_depth_on_layout = true;
        add_widget_to_root(&root);
        mark_widget_attached_to_tree(&root);
        ctx.dirty_flags |= dirty_flags::layout;
        record_layout_commands();
        remove_widget_from_root_unsync(&root);
        ctx.viewports.clear();
        ctx.disposal_queue.discard();
    }
    {
        // A window may create its content from an attach callback. its global
        // depth slot already exists when that callback runs.
        window_probe window(8900);
        window.set_viewport(&viewport);
        probe *child = nullptr;
        set_widget_attach_callback(window.id(), [&](widget *widget) {
            ACUL_ASSERT(widget->depth_range() == detail::global_depth_range(get_global_depth_index(widget)));
            child = acul::alloc<probe>(8901);
            static_cast<window_probe *>(widget)->add_child(child);
        });
        add_widget_to_root(&window, depth_zone::foreground);
        ACUL_ASSERT(window.depths == 1);
        ACUL_ASSERT(window.depth_range() == detail::global_depth_range(get_global_depth_index(&window)));
        ACUL_ASSERT(child && child->z_order() > window.z_order());
        window_probe popup(8902);
        popup.set_viewport(&viewport);
        probe *popup_child = nullptr;
        set_widget_attach_callback(popup.id(), [&](widget *widget) {
            ACUL_ASSERT(widget->depth_range() == detail::global_depth_range(get_global_depth_index(widget)));
            popup_child = acul::alloc<probe>(8903);
            static_cast<window_probe *>(widget)->add_child(popup_child);
        });
        add_overlay_window(&popup, &window);
        ACUL_ASSERT(popup.depths == 1);
        ACUL_ASSERT(popup.depth_range() == detail::global_depth_range(get_global_depth_index(&popup)));
        ACUL_ASSERT(popup_child && popup_child->z_order() > popup.z_order());
        remove_overlay_window(&popup);
        set_widget_attach_callback(popup.id(), nullptr);
        remove_widget_from_root_unsync(&window);
        set_widget_attach_callback(window.id(), nullptr);
        ctx.disposal_queue.discard();
    }
    {
        // A full layout may be pending when a panel attaches new controls.
        // deferring layout must still assign their depth before the first draw.
        block_probe panel(8910);
        panel.set_viewport(&viewport);
        add_widget_to_root(&panel);
        ctx.dirty_flags |= dirty_flags::layout;
        panel.set_clip_id(0xFFFFu);
        auto *control = acul::alloc<probe>(8911);
        panel.add_child(control);
        ctx.disposal_queue.flush_main_queue();
        ACUL_ASSERT(control->depths > 0);
        ACUL_ASSERT(control->depth_range().x >= panel.depth_range().x);
        ACUL_ASSERT(control->depth_range().y <= panel.depth_range().y);
        ACUL_ASSERT(panel.layouts == 0);
        remove_widget_from_root_unsync(&panel);
        ctx.disposal_queue.discard();
    }
    {
        widget_stack stack;
        auto *first = acul::alloc<probe>(8920);
        auto *second = acul::alloc<probe>(8921);
        stack.add_child(first);
        stack.add_child(second);
        stack.set_active_index(2);
        ACUL_ASSERT(stack.active_index() == 0 && stack.child_count() == 2);
        stack.on_attach();
        detail::mark_fast_update_dirty();
        for (size_t index : {0u, 1u, 0u})
        {
            stack.set_active_index(index);
            auto *active = index ? second : first;
            stack.remove_state_flags_inherit(widget_state_flags::visible);
            stack.add_state_flags_inherit(widget_state_flags::visible);
            ACUL_ASSERT(stack.accepts_child_style_update(active));
            ACUL_ASSERT(!stack.accepts_child_style_update(index ? first : second));
            ACUL_ASSERT(first->visible() == (index == 0) && second->visible() == (index == 1));
            active->set_clip_id(0);
            active->update_draw_commands(draw_reason_flags::layout);
            ACUL_ASSERT(first->recorded == (index == 0) && second->recorded == (index == 1));
        }
        stack.on_detach();
    }
    detail::g_context = nullptr;
    acul::puts("PASS: chronological depth allocation, compaction, popup ownership and deferred callback lifetime");
}
