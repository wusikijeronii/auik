#include <auik/animation.hpp>
#include <auik/auik.hpp>

namespace
{
    struct animation_widget : auik::widget
    {
        animation_widget() : widget(9700, auik::widget_flags::visible) {}
        auik::style_update_flags update_style() override { return auik::style_update_flags::none; }
        void draw(auik::draw_ctx &) override {}
    };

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
        animation_widget widget;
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
