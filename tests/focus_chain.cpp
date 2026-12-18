#include <auik/auik.hpp>
#include <auik/model.hpp>
#include <auik/widgets/modal_window.hpp>
#include "focus_helpers.hpp"

namespace
{
    struct focus_node : auik::widget
    {
        int gains = 0, losses = 0;
        bool accepts_press = true;
        bool editing = false;
        bool editing_text() const override { return editing; }
        explicit focus_node(u32 id)
            : widget(id, auik::widget_flags::visible | auik::widget_flags::hittable, auik::event_flags::focus)
        {
        }
        auik::style_update_flags update_style() override { return {}; }
        void draw(auik::draw_ctx &) override {}
        bool accepts_focus_on_mouse_press(auik::element_id) const override { return accepts_press; }
        void on_focus(bool value) override
        {
            if (value) ++gains;
            else ++losses;
        }
    };
} // namespace

void test_focus_chain()
{
    using namespace auik;
    detail::context ctx{};
    detail::window_context window{};
    viewport viewport{};
    theme theme;
    ctx.window_ctx = &window;
    ctx.main_viewport = &viewport;
    ctx.theme = &theme;
    detail::g_context = &ctx;
    {
        focus_node root(9900), combo(9901), popup(9902), scroll(9903), thumb(9904), item(9905), outside(9906),
            outside_scroll(9907), textbox(9908), nested(9909);
        combo.set_focus_parent(&root);
        popup.set_focus_parent(&combo);
        scroll.set_focus_parent(&popup);
        thumb.set_focus_parent(&scroll);
        item.set_focus_parent(&popup);
        outside.set_focus_parent(&root);
        outside_scroll.set_focus_parent(&root);
        textbox.set_focus_parent(&root);
        nested.set_focus_parent(&popup);
        scroll.accepts_press = thumb.accepts_press = outside_scroll.accepts_press = false;
        for (widget *node :
             {&root, &combo, &popup, &scroll, &thumb, &item, &outside, &outside_scroll, &textbox, &nested})
            ctx.id_map[node->id()] = node;
        auto press = [&](widget *target) {
            window.time += 1.0;
            ctx.hover_id = target ? target->rect().id : element_id{};
            detail::on_mouse_click_event(mouse_key::left, key_press_state::press);
            detail::on_mouse_click_event(mouse_key::left, key_press_state::release);
            ctx.disposal_queue.discard();
        };
        focus_widget(&combo);
        ACUL_ASSERT(root.gains == 1 && combo.gains == 1 && combo.losses == 0);
        focus_widget(&item);
        ACUL_ASSERT(combo.losses == 0 && combo.gains == 1);
        ACUL_ASSERT(popup.gains == 1 && item.gains == 1);
        ACUL_ASSERT(is_widget_focused(&combo, true) && is_widget_focused(&popup, true));
        ACUL_ASSERT(is_widget_focused(&item) && !is_widget_focused(&combo));
        focus_widget(&thumb);
        ACUL_ASSERT(item.losses == 1 && popup.losses == 0 && combo.losses == 0);
        ACUL_ASSERT(scroll.gains == 1 && thumb.gains == 1);
        press(&thumb);
        ACUL_ASSERT(ctx.focus_id == thumb.id() && combo.losses == 0);
        press(&scroll);
        ACUL_ASSERT(ctx.focus_id == thumb.id() && popup.losses == 0 && combo.losses == 0);
        focus_widget(&combo);
        ACUL_ASSERT(combo.losses == 0 && combo.gains == 1 && popup.losses == 1);
        press(&outside);
        ACUL_ASSERT(combo.losses == 1 && root.losses == 0 && ctx.focus_id == outside.id());

        // technical hits preserve keyboard focus, for popups as well as text editing.
        focus_widget(&combo);
        press(&outside_scroll);
        ACUL_ASSERT(combo.losses == 1 && ctx.focus_id == combo.id());
        focus_widget(&textbox);
        press(&outside_scroll);
        ACUL_ASSERT(ctx.focus_id == textbox.id() && textbox.losses == 0);

        focus_widget(&nested);
        const int combo_losses = combo.losses;
        press(&scroll);
        ACUL_ASSERT(nested.losses == 0 && combo.losses == combo_losses && ctx.focus_id == nested.id());
        focus_widget(&nested);
        press(&outside_scroll);
        ACUL_ASSERT(nested.losses == 0 && combo.losses == combo_losses && ctx.focus_id == nested.id());
        focus_widget(&combo);
        press(nullptr);
        ACUL_ASSERT(ctx.focus_id == 0 && !test::is_in_focus_chain(&combo));
        model_db shortcuts;
        ACUL_ASSERT(setup_shortcut_model(&shortcuts));
        const shortcut stroke{.keys = make_shortcut_keys(key::s)};
        int handled = 0;
        auto check_shortcut = [&](int expected) {
            handled = 0;
            detail::on_key_event(key::s, key_press_state::press, {});
            detail::on_key_event(key::s, key_press_state::release, {});
            ACUL_ASSERT(handled == expected);
        };
        register_shortcut(stroke, [&] { handled += 1; });
        register_shortcut(&outside, stroke, [&] { handled += 2; });
        register_shortcut(&combo, stroke, [&] { handled += 4; });
        set_active_shortcut_context(outside.id());

        // Clicking an application toolbar keeps keyboard shortcuts in the active editor.
        auto *bar = make_viewport_window(9910);
        bar->window_flags = window_flags::none;
        outside_scroll.set_focus_parent(bar);
        focus_widget(&outside_scroll);
        check_shortcut(2);
        focus_widget(nullptr);
        outside_scroll.set_focus_parent(&root);
        acul::release(bar);

        focus_widget(&item);
        check_shortcut(4);
        focus_widget(&textbox);
        check_shortcut(2);
        textbox.add_event_flags(event_flags::key_input);
        textbox.editing = true;
        check_shortcut(0);
        textbox.editing = false;
        check_shortcut(2);
        auto *floating = acul::alloc<auik::window>(9911, "", amal::rect{}, get_popup_window_flags(),
                                                  widget_flags::visible);
        textbox.set_focus_parent(floating);
        check_shortcut(1);
        focus_widget(nullptr);
        textbox.set_focus_parent(&root);
        acul::release(floating);

        modal_queue modal(9912, widget_flags::visible);
        textbox.set_focus_parent(&modal);
        focus_widget(&textbox);
        check_shortcut(0);
        set_active_shortcut_context(0);
        check_shortcut(0);
        focus_widget(nullptr);
        textbox.set_focus_parent(&root);
        set_active_shortcut_context(outside.id());
        focus_widget(&outside);
        check_shortcut(2);
        focus_widget(&root);
        set_active_shortcut_context(9999);
        check_shortcut(1);
        set_active_shortcut_context(0);
        check_shortcut(1);
        focus_widget(nullptr);
        ctx.io.shortcut_model_db = nullptr;
        ctx.id_map.clear();
        ctx.disposal_queue.discard();
    }
    detail::g_context = nullptr;
}
