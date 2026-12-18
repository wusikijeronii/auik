#include <auik/animation.hpp>
#include <auik/auik.hpp>

namespace
{
    struct animation_widget : auik::widget
    {
        animation_widget() : widget(9700, auik::widget_flags::visible) {}
        auik::style_update_flags update_style() override { return auik::style_update_flags::none; }
        u32 draws = 0;
        void draw(auik::draw_ctx &) override { ++draws; }
    };

    void test_delayed_tasks()
    {
        using namespace auik;
        schedule_delayed_host_task(1, 8.0, []() {});
        const u64 earliest = schedule_delayed_host_task(2, 2.0, []() {});
        ACUL_ASSERT(next_delayed_task_in(1.0) == 1.0);
        cancel_delayed_task(earliest);
        ACUL_ASSERT(next_delayed_task_in(1.0) == 7.0 && !dispatch_delayed_tasks(7.0));
        schedule_delayed_host_task(3, 4.0, []() {
            ACUL_ASSERT(next_delayed_task_in(4.0) == 4.0);
            schedule_delayed_host_task(4, 6.0, []() {});
        });
        dispatch_delayed_tasks(4.0);
        ACUL_ASSERT(next_delayed_task_in(4.0) == 2.0);
        cancel_delayed_tasks(4);
        ACUL_ASSERT(next_delayed_task_in(4.0) == 4.0);
        cancel_all_delayed_tasks();
        ACUL_ASSERT(next_delayed_task_in(4.0) < 0.0);

        // A single recurring task can schedule several successors in any deadline order.
        schedule_delayed_host_task(1, 1.0, []() {
            schedule_delayed_host_task(2, 8.0, []() {});
            schedule_delayed_host_task(3, 3.0, []() {});
        });
        dispatch_delayed_tasks(1.0);
        ACUL_ASSERT(next_delayed_task_in(1.0) == 2.0);
        cancel_all_delayed_tasks();

        // Cancel an earlier task already skipped by dispatch, then append a replacement.
        int order = 0;
        schedule_delayed_host_task(1, 1.0, [&]() { order = 1; });
        const auto previous = schedule_delayed_host_task(2, 2.0, [&]() { order = -1; });
        schedule_delayed_host_task(3, 1.0, [&]() {
            cancel_delayed_task(previous);
            schedule_delayed_host_task(5, 3.0, [&]() { order = order * 10 + 5; });
        });
        schedule_delayed_host_task(4, 4.0, [&]() { order = order * 10 + 4; });
        dispatch_delayed_tasks(1.0);
        ACUL_ASSERT(order == 1 && next_delayed_task_in(1.0) == 2.0);
        dispatch_delayed_tasks(4.0);
        ACUL_ASSERT(order == 145 && !has_delayed_tasks());

        int calls = 0;
        schedule_delayed_host_task(1, 1.0, [&]() {
            cancel_delayed_tasks(2);
            // Grow the vector while dispatching. Already due additions must wait for the next pass.
            for (int i = 0; i < 64; ++i)
                schedule_delayed_host_task(3, 1.0, [&]() { ++calls; });
            ACUL_ASSERT(!dispatch_delayed_tasks(2.0));
        });
        schedule_delayed_host_task(2, 1.0, [&]() { calls = -100; });
        schedule_delayed_host_task(2, 5.0, [&]() { calls = -100; });
        schedule_delayed_host_task(4, 1.0, [&]() { calls += 2; });
        schedule_delayed_host_task(4, 5.0, [&]() { calls += 4; });
        ACUL_ASSERT(next_delayed_task_in(2.0) == 0.0);
        dispatch_delayed_tasks(2.0);
        ACUL_ASSERT(calls == 2 && has_delayed_tasks());
        dispatch_delayed_tasks(2.0);
        ACUL_ASSERT(calls == 66 && next_delayed_task_in(2.0) == 3.0);

        pause_delayed_tasks(2.0);
        ACUL_ASSERT(next_delayed_task_in(6.0) < 0.0 && !dispatch_delayed_tasks(6.0));
        resume_delayed_tasks(6.0);
        ACUL_ASSERT(next_delayed_task_in(6.0) == 3.0);
        dispatch_delayed_tasks(9.0);
        ACUL_ASSERT(calls == 70 && !has_delayed_tasks());

        schedule_delayed_host_task(1, 10.0, []() { cancel_all_delayed_tasks(); });
        schedule_delayed_host_task(2, 10.0, [&]() { ++calls; });
        dispatch_delayed_tasks(10.0);
        ACUL_ASSERT(calls == 70 && !has_delayed_tasks());
    }

    bool close(f32 a, f32 b) { return amal::abs(a - b) < 0.001f; }
} // namespace

void test_bounds_animation()
{
    auik::detail::context ctx{};
    auik::detail::window_context window{};
    auik::viewport viewport{};
    ctx.window_ctx = &window;
    ctx.main_viewport = &viewport;
    auik::detail::g_context = &ctx;
    {
        test_delayed_tasks();
        animation_widget widget;
        // The owner leaves the active layout while the final frame is queued.
        auik::animation_state animation{};
        animation.tick = [](auik::animation_state *, auik::widget *, void *, f64 now) { return now < 0.75; };
        widget.set_clip_id(0);
        auik::start_animation(animation, &widget);
        auik::dispatch_delayed_tasks(window.time = 0.5);
        ACUL_ASSERT(animation.active() && widget.draws == 1);
        animation.cancel(&widget);
        widget.reset_clip_rect_records();
        auik::dispatch_delayed_tasks(window.time = 1.0);
        ACUL_ASSERT(!animation.active() && widget.draws == 1 && ctx.delayed_tasks.empty());
        // Cancelling and restarting from an earlier callback must retire the old due tick.
        widget.set_clip_id(0);
        auik::schedule_delayed_host_task(widget.id(), 1.1, [&]() {
            animation.cancel(&widget);
            auik::start_animation(animation, &widget);
        });
        auik::start_animation(animation, &widget);
        auik::dispatch_delayed_tasks(window.time = 1.5);
        ACUL_ASSERT(widget.draws == 1 && ctx.delayed_tasks.size() == 1);
        auik::dispatch_delayed_tasks(window.time = 2.0);
        ACUL_ASSERT(widget.draws == 2 && ctx.delayed_tasks.empty());
        window.time = 0;
        widget.set_position({10, 20});
        widget.set_layout_size({100, 3});
        auik::animate_move(widget, {110, 20}, 1.0);
        auik::animate_scale_to(widget, {200, 3}, 1.0);
        ACUL_ASSERT(ctx.delayed_tasks.size() == 2);
        window.time = 0.5;
        auik::dispatch_delayed_tasks(window.time);
        ACUL_ASSERT(close(widget.position().x, 85));
        ACUL_ASSERT(close(widget.size().x, 175));
        ACUL_ASSERT(widget.size().y == 3);

        // retarget move from its visible position without cancelling scale.
        auik::animate_move(widget, {185, 20}, 1.0);
        window.time = 1.0;
        auik::dispatch_delayed_tasks(window.time);
        ACUL_ASSERT(close(widget.position().x, 160));
        ACUL_ASSERT(close(widget.size().x, 200));
        window.time = 1.5;
        auik::dispatch_delayed_tasks(window.time);
        ACUL_ASSERT(close(widget.position().x, 185));
        ACUL_ASSERT(ctx.delayed_tasks.empty());

        auik::animate_move(widget, {300, 20}, 1.0);
        auik::animate_scale_to(widget, {400, 3}, 1.0);
        auik::cancel_bounds_animations(widget);
        ACUL_ASSERT(ctx.delayed_tasks.empty());
        ACUL_ASSERT(close(widget.position().x, 185));
        ACUL_ASSERT(close(widget.size().x, 200));
        auik::animate_move(widget, {50, 20}, 0.0);
        auik::animate_scale_to(widget, {70, 3}, 0.0);
        ACUL_ASSERT(widget.position().x == 50 && widget.size().x == 70);

        // destruction owns cancellation of both independent scheduled tasks.
        auik::animate_move(widget, {80, 20}, 1.0);
        auik::animate_scale_to(widget, {90, 3}, 1.0);
    }
    ACUL_ASSERT(ctx.delayed_tasks.empty());
    auik::detail::g_context = nullptr;
}
