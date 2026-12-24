#include <acul/io/fs/cstdio.hpp>
#include <auik/auik.hpp>
#include <auik/pipelines.hpp>
#include <auik/widgets/combobox.hpp>
#include <auik/widgets/text.hpp>
#include <auik/widgets/detail/scrollbar.hpp>
#include <auik/widgets/menu.hpp>
#include <auik/widgets/titlebar.hpp>
#include <auik/widgets/window.hpp>
#include "focus_helpers.hpp"

namespace
{
    constexpr u32 normal_color = 0u, hover_color = 0xff654321u;
    acul::vector<auik::quads_instance_data> records;
    acul::vector<auik::detail::rect_data> hits;
    acul::vector<amal::vec4> clips;
    struct root : auik::widget
    {
        root() : widget(9400, auik::widget_flags::visible | auik::widget_flags::attachable) {}
        auik::widget *owner = nullptr;
        auik::style_update_flags update_style() override { return {}; }
        void reset_draw_records() override
        {
            widget::reset_draw_records();
            if (owner) owner->reset_draw_records();
        }
        void reset_clip_rect_records() override
        {
            widget::reset_clip_rect_records();
            if (owner) owner->reset_clip_rect_records();
        }
        void rebuild_clip_rects() override
        {
            ensure_own_clip_rect({0, 0, 800, 600});
            if (owner)
            {
                owner->set_clip_id(clip_id());
                owner->rebuild_clip_rects();
            }
        }
        void draw(auik::draw_ctx &ctx) override
        {
            if (owner) owner->draw_local(ctx);
        }
    };
    struct panel : auik::widget
    {
        auik::draw_data_id draw_id;
        panel()
            : widget(9450, auik::widget_flags::visible | auik::widget_flags::hittable | auik::widget_flags::attachable)
        {
        }
        auik::style_update_flags update_style() override { return {}; }
        void inject_parent(auik::widget *widget) { _parent = widget; }
        void draw(auik::draw_ctx &ctx) override
        {
            auik::quads_instance_data data{};
            data.rect = bounds();
            data.z_order = z_order();
            data.background_color = 0xff999999u;
            data.mask = clip_id();
            auik::emit_quads_instance(ctx, auik::get_primary_quads_stream(), draw_id, data, rect(), true, true);
        }
    };
    struct context_window : auik::window
    {
        u32 opens = 0;
        context_window()
            : window(9490, "", {{0, 0}, {300, 200}}, auik::window_flags::none,
                     auik::widget_flags::visible | auik::widget_flags::hittable | auik::widget_flags::attachable)
        {
        }

        bool open_context_menu(const amal::vec2 &) override
        {
            ++opens;
            return true;
        }

        void on_click(auik::mouse_key, auik::key_press_state, u32) override {}
        void on_drag(const amal::vec2 &, auik::key_press_state) override {}
    };
    bool covers(const auik::quads_instance_data &data, amal::vec2 point)
    {
        return point.x >= data.rect.offset.x && point.y >= data.rect.offset.y &&
               point.x < data.rect.offset.x + data.rect.size.x && point.y < data.rect.offset.y + data.rect.size.y;
    }
    void flush(auik::detail::context &ctx)
    {
        for (int wave = 0; wave < 10 && !ctx.disposal_queue.is_main_queue_empty(); ++wave)
            ctx.disposal_queue.flush_main_queue();
        ACUL_ASSERT(ctx.disposal_queue.is_main_queue_empty());
    }
} // namespace

// both suites use the same GPU stub; each runs independently.
static void run_popup_tests(bool comboboxes, bool fractional = false)
{
    using namespace auik;
    detail::context ctx{};
    detail::window_context window_context{};
    window_context.set_cursor = [](cursor, detail::window_context *) {};
    ctx.window_ctx = &window_context;
    detail::gpu_context gpu{};
    viewport viewport{};
    viewport.rect = {{0, 0}, {800, 600}};
    theme theme;
    theme.add_style(AUIK_STYLE_TAG_GLOBAL, make_style().min_width(80.f).min_height(20.f));
    auto menu_popup_style = make_style(style::extra_storage_size(sizeof(style_extra_overflow)));
    menu_popup_style.margin({7, 0, 9, 0})
        .padding({4, fractional ? 4.5f : 4.f, 4, 4})
        .border_thickness(fractional ? 1.25f : 1.f)
        .border_mask(AUIK_BORDER_LEFT_BIT | AUIK_BORDER_TOP_BIT | AUIK_BORDER_RIGHT_BIT | AUIK_BORDER_BOTTOM_BIT)
        .background_color(0xff191919u)
        .overflow_extra({overflow_mode::auto_, overflow_mode::auto_});
    theme.add_style(AUIK_STYLE_TAG_MENU_POPUP, menu_popup_style);
    menu_popup_style.destroy_extra();
    theme.add_style(AUIK_STYLE_TAG_SCROLLBAR_TRACK, make_style().width(10.f));
    for (u32 tag : {AUIK_STYLE_TAG_COMBO_BOX_ITEM, AUIK_STYLE_TAG_COMBO_BOX_ITEM_MULTI})
    {
        theme.add_style(tag, make_style().padding({4, 3, 4, 3}).background_color(normal_color));
        theme.add_style(tag, make_style().background_color(hover_color), style_state::hover);
    }
    ctx.main_viewport = &viewport;
    ctx.gpu_ctx = &gpu;
    ctx.theme = &theme;
    ctx.frames_in_flight = 1;
    u32 versions[2]{};
    ctx.shared_sync_state[0].buffer_versions = &versions[0];
    ctx.shared_sync_state[1].buffer_versions = &versions[1];
    gpu.push_clip_rect = [](auto *, const amal::vec4 &rect) -> u16 {
        clips.push_back(rect);
        return clips.size() - 1;
    };
    gpu.reset_clip_rects = [](auto *) { clips.clear(); };
    gpu.clear_hit_rects = [](auto *) { hits.clear(); };
    gpu.copy_clip_rects_frame = [](auto *, u32, u32) {};
    gpu.copy_hit_rects_frame = [](auto *, u32, u32) {};
    gpu.update_clip_rect = [](auto *, u16 id, const amal::vec4 &rect) { clips.at(id) = rect; };
    gpu.get_clip_rect = [](auto *, u16 id) { return &clips.at(id); };
    gpu.push_hit_rect = [](auto *, const detail::rect_data &rect) -> u32 {
        hits.push_back(rect);
        return hits.size() - 1;
    };
    gpu.update_hit_rect = [](auto *, u32 id, const detail::rect_data &rect) { hits.at(id) = rect; };
    draw_stream stream{};
    stream.clear = [](draw_stream *, u32) { records.clear(); };
    ctx.streams.attached_streams = &stream;
    ctx.streams.stream_count = 1;
    stream.push_data_to_stream = [](draw_stream *, const void *data) {
        records.push_back(*static_cast<const quads_instance_data *>(data));
        return draw_data_id{static_cast<u32>(records.size() - 1), AUIK_INVALID_DRAW_DATA_ID};
    };
    stream.update_data_in_stream = [](draw_stream *, draw_data_id id, const void *data) {
        records.at(id.render_id) = *static_cast<const quads_instance_data *>(data);
    };
    stream.invalidate_data_in_stream = [](draw_stream *, draw_data_id id) {
        records.at(id.render_id).rect.size = {0, 0};
    };
    draw_stream unused{};
    unused.push_data_to_stream = [](draw_stream *, const void *) { return draw_data_id{}; };
    unused.update_data_in_stream = [](draw_stream *, draw_data_id, const void *) {};
    unused.invalidate_data_in_stream = [](draw_stream *, draw_data_id) {};
    acul::vector<draw_stream *> streams(get_default_streams_count(), &unused);
    streams[AUIK_PRIMARY_QUAD_STREAM] = &stream;
    ctx.streams.default_streams = streams.data();
    detail::g_context = &ctx;
    {
        root root;
        add_widget_to_root(&root);
        root.ensure_own_clip_rect({0, 0, 800, 600});
        if (comboboxes)
        {
            auto popup_style = make_style(style::extra_storage_size(sizeof(style_extra_overflow)));
            popup_style.min_height(30.f).max_height(100.f).overflow_extra(
                {overflow_mode::hidden, overflow_mode::auto_});
            theme.add_style(AUIK_STYLE_TAG_COMBO_BOX_POPUP, popup_style);
            popup_style.destroy_extra();
            context_window outside;
            add_widget_to_root(&outside);
            auto check_combo = [&](auto &combo) {
                root.owner = &combo;
                combo.set_parent(&root);
                combo.set_focus_parent(&root);
                combo.set_position({100, 50});
                combo.set_layout_size({160, 24});
                combo.set_clip_id(root.clip_id());
                combo.on_attach();
                combo.update_style_invalidated();
                combo.update_layout(false);
                auto press = [&](element_id target, amal::vec2 point) {
                    window_context.time += 1;
                    ctx.hover_id = target;
                    ctx.io.mouse_pos = point;
                    detail::on_mouse_click_event(mouse_key::left, key_press_state::press);
                };
                auto release = [&] {
                    detail::on_mouse_click_event(mouse_key::left, key_press_state::release);
                    flush(ctx);
                };
                press({combo.id(), AUIK_TAG_COMBO_BOX, 0}, {110, 60});
                release();
                ACUL_ASSERT(combo.is_open() && test::is_in_focus_chain(&combo));
                root.update_draw_commands(draw_reason_flags::record);
                auto first_row_y = [&] {
                    f32 y = 0;
                    bool found = false;
                    for (const auto &hit : hits)
                        if (hit.id == element_id{combo.id(), AUIK_TAG_COMBO_BOX_ITEM, 0} && hit.bounds.size.y > 0)
                        {
                            y = hit.bounds.offset.y;
                            found = true;
                        }
                    ACUL_ASSERT(found);
                    return y;
                };
                const f32 initial_row_y = first_row_y();
                element_id thumb{};
                amal::vec2 center{};
                for (const auto &hit : hits)
                    if (hit.id.widget_id == combo.id() && hit.id.tag_id == AUIK_TAG_SCROLLBAR_THUMB_Y &&
                        hit.bounds.size.x > 0 && hit.bounds.size.y > 0)
                    {
                        thumb = hit.id;
                        center = hit.bounds.offset + hit.bounds.size * 0.5f;
                    }
                ACUL_ASSERT(thumb && "the real combo popup must emit a scrollbar thumb");
                press(thumb, center);
                ctx.io.mouse_pos += amal::vec2{0, 200};
                detail::on_mouse_move({0, 200});
                release();
                ACUL_ASSERT(combo.is_open() && test::is_in_focus_chain(&combo));
                root.update_draw_commands(draw_reason_flags::record);
                ACUL_ASSERT(first_row_y() < initial_row_y && "thumb dragging must actually scroll the popup content");
                // preserve the pre-existing policy: an outside scrollbar does not
                // steal keyboard focus, so the combo remains open.
                press({outside.id(), AUIK_TAG_SCROLLBAR_THUMB_Y, 0}, {500, 300});
                release();
                ACUL_ASSERT(combo.is_open());
                combo.open();
                flush(ctx);
                ACUL_ASSERT(combo.is_open() && test::is_in_focus_chain(&combo));
                press({}, {700, 550});
                release();
                ACUL_ASSERT(!combo.is_open());
                // wheel scrolling uses the same routed owner and retains focus.
                combo.open();
                flush(ctx);
                root.update_draw_commands(draw_reason_flags::record);
                const f32 before_wheel = first_row_y();
                combo.on_scroll({0, -1});
                flush(ctx);
                root.update_draw_commands(draw_reason_flags::record);
                ACUL_ASSERT(combo.is_open() && first_row_y() < before_wheel);
                press({combo.id(), AUIK_TAG_COMBO_BOX_ITEM, 3}, {110, initial_row_y + 5});
                release();
                if constexpr (requires { combo.selected_index(); })
                    ACUL_ASSERT(!combo.is_open() && combo.selected_index() == 3);
                else
                {
                    ACUL_ASSERT(combo.is_open() && combo.is_selected(3));
                    combo.close();
                }
                // A queued blur cannot close a popup which has regained focus.
                combo.open();
                focus_widget(&outside);
                focus_widget(&combo);
                flush(ctx);
                ACUL_ASSERT(combo.is_open());
                focus_widget(&outside);
                flush(ctx);
                ACUL_ASSERT(!combo.is_open());
                const auto pending = ctx.delayed_tasks.size();
                combo.unset_visible();
                combo.sync_widget_flags();
                combo.reset_clip_rect_records();
                ACUL_ASSERT(ctx.delayed_tasks.size() + 1 == pending);
                combo.on_detach();
                flush(ctx);
                root.owner = nullptr;
                ctx.hover_id = {};
                detail::reset_style_selector();
            };
            // The titlebar measures its compact selector while the tabs are still active.
            {
                ex_combobox selector(9465, 1, [](block *content, u32) {
                    auto *item = make_block(9466);
                    item->set_size({100, 30});
                    push_widget_to_ex_combobox(item, content);
                }, 0, AUIK_SIZE_FIT);
                selector.set_parent(&root);
                selector.on_attach();
                selector.remove_state_flags_inherit(widget_state_flags::visible);
                selector.update_style_invalidated();
                selector.update_layout_min_size_force();
                ACUL_ASSERT(selector.required_size().x >= 100 && selector.required_size().y >= 30);
                selector.on_detach();
            }
            {
                ex_multiple_combobox selector(9470, 2, [](block *, u32) {}, AUIK_SIZE_FIT);
                selector.set_parent(&root);
                selector.on_attach();
                selector.set_multiple_placeholder(make_text(9471, "", {120, 40}));
                auto height = [&]() {
                    selector.update_style_invalidated();
                    selector.update_layout_min_size_force();
                    return selector.required_size().y;
                };
                selector.set_selected_indices({0, 1});
                ACUL_ASSERT(height() >= 40);
                selector.set_selected_indices({0});
                ACUL_ASSERT(height() < 40);
                selector.set_selected_indices({0, 1});
                ACUL_ASSERT(height() >= 40);
                selector.set_multiple_placeholder(nullptr);
                ACUL_ASSERT(height() < 40);
                selector.on_detach();
            }
            acul::vector<string_view> items(40, string_view{""});
            auto check_reopen = [&](auto &combo, auto replace_items) {
                root.owner = &combo;
                combo.set_parent(&root);
                combo.set_focus_parent(&root);
                combo.set_position({100, 50});
                combo.set_layout_size({160, 24});
                combo.set_clip_id(root.clip_id());
                combo.on_attach();
                combo.update_style_invalidated();
                combo.update_layout(false);
                focus_widget(&combo);
                flush(ctx);
                const auto before = ctx.delayed_tasks.size();
                combo.open();
                const auto opened = ctx.delayed_tasks.size();
                ACUL_ASSERT(opened == before + 2); // Arrow animation and outside-click timer.
                replace_items();
                ACUL_ASSERT(combo.is_open() && ctx.delayed_tasks.size() == opened);
                combo.close();
                combo.open();
                ACUL_ASSERT(ctx.delayed_tasks.size() == opened);

                // Reopen after the timer fires but before its deferred UI command runs.
                dispatch_delayed_tasks(window_context.time + 1.0);
                combo.close();
                combo.open();
                flush(ctx);
                ACUL_ASSERT(combo.is_open() && ctx.delayed_tasks.size() == opened);
                combo.close();
                focus_widget(&outside);
                combo.on_detach();
                flush(ctx);
                root.owner = nullptr;
                detail::reset_style_selector();
            };
            {
                combobox control(9466, items, 0, {160, 24}, detail::get_combobox_widget_flags());
                check_reopen(control, [&]() { control.set_items(items); });
            }
            combobox single(9460, items, 0, {160, 24}, detail::get_combobox_widget_flags());
            check_combo(single);
            multiple_combobox multiple(9461, items, "", {160, 24}, detail::get_combobox_widget_flags());
            ACUL_ASSERT(!multiple.placeholder());
            ctx.string_locale = [](const char *) { return "Selected"; };
            multiple.set_placeholder(tr("combo:selected"));
            ACUL_ASSERT(multiple.placeholder() && multiple.placeholder()->str() == "Selected");
            acul::bin_stream snapshot;
            auik::streams::multiple_combobox.write(snapshot, &multiple);
            ctx.string_locale = [](const char *) { return "Auswahl"; };
            multiple.update_locale();
            ACUL_ASSERT(multiple.placeholder()->str() == "Auswahl");
            auto *copy = static_cast<multiple_combobox *>(auik::streams::multiple_combobox.read(snapshot));
            ACUL_ASSERT(copy->placeholder() && copy->placeholder()->translated_text());
            ACUL_ASSERT(copy->placeholder()->str() == "Auswahl");
            ACUL_ASSERT(acul::string(copy->placeholder()->source_text().str) == "combo:selected");
            acul::release(copy);
            ctx.string_locale = nullptr;
            multiple.set_placeholder(string_view{});
            ACUL_ASSERT(!multiple.placeholder());
            check_combo(multiple);
            auto factory = +[](block *content, u32 index) {
                push_widget_to_ex_combobox(make_text(9600 + index, "", AUIK_SIZE_FIT), content);
                if (index % 2) push_widget_to_ex_combobox(make_text(9700 + index, "", AUIK_SIZE_FIT), content);
            };
            {
                ex_combobox control(9467, 40, factory, 1, {160, 24});
                check_reopen(control, [&]() { control.set_items(40, factory); });
            }
            ex_combobox custom(9462, 40, factory, 1, {160, 24});
            check_combo(custom);
            custom.set_items(2, factory);
            ACUL_ASSERT(custom.item_count() == 2 && custom.selected_index() == 1);
            custom.set_items(0, {});
            ACUL_ASSERT(custom.item_count() == 0 && custom.selected_index() == 0);
            u32 rows = 0;
            ex_multiple_combobox custom_multi(9463, 40, [&](block *content, u32 index) {
                ++rows;
                factory(content, index);
            }, {160, 24});
            custom_multi.set_multiple_placeholder(make_text(9800, "", AUIK_SIZE_FIT));
            custom_multi.set_selected_indices({1, 2, 1, 42});
            ACUL_ASSERT(custom_multi.selected_indices().size() == 2);
            ACUL_ASSERT(rows == 40);
            check_combo(custom_multi);
            ACUL_ASSERT(rows == 40);
            custom_multi.set_selected_indices({1, 2});
            ACUL_ASSERT(rows == 40);
            custom_multi.set_multiple_placeholder(nullptr);
            custom_multi.set_multiple_placeholder(make_text(9801, "", AUIK_SIZE_FIT));
            custom_multi.set_selected_indices({2});
            custom_multi.set_selected_indices({1, 2});
            custom_multi.set_selected_indices({});
            ACUL_ASSERT(rows == 41);
            custom_multi.set_items(2, factory);
            ACUL_ASSERT(custom_multi.selected_indices().empty());
            remove_widget_from_root_unsync(&outside);
            flush(ctx);
        }
        if (!comboboxes)
        {
            // both a bare service menu (attributes) and one appended to custom items (object manager).
            for (u32 own_count : {0u, 2u})
            {
                acul::vector<string_view> own_items(own_count, string_view{""});
                popup_menu owner(9410 + own_count, own_items, detail::get_tabbar_widget_flags(), true);
                root.owner = &owner;
                owner.set_parent(&root);
                owner.set_focus_parent(&root);
                owner.set_position({100, 50});
                owner.set_layout_size({20, 20});
                owner.set_clip_id(root.clip_id());
                owner.on_attach();
                owner.update_style_invalidated();
                owner.update_layout(false);
                auto *menu = owner.menu_model();
                u32 clicked = 0;
                auto &groups = menu->menu_base()->root_layer();
                groups.add_groups(2);
                u32 command_ids[3];
                for (u32 i = 0; i < 3; ++i)
                {
                    auto *command = groups[1]->add_item("");
                    command->bind().on_click([&clicked, i](click_event &) { clicked = i + 1; });
                    command_ids[i] = command->element_id();
                }
                // the pointer menu reuses panel commands and omits all service commands.
                ACUL_ASSERT(owner.open_context_at({310, 170}) == (own_count != 0u));
                if (own_count)
                {
                    root.update_draw_commands(draw_reason_flags::record);
                    bool found = false;
                    for (const auto &hit : hits)
                    {
                        if (hit.id.widget_id != menu->id() || hit.id.tag_id != AUIK_TAG_COMBO_BOX_ITEM ||
                            hit.bounds.size.x <= 0 || hit.bounds.size.y <= 0)
                            continue;
                        for (auto command_id : command_ids) ACUL_ASSERT(hit.id.element_id != command_id);
                        if (hit.id.element_id == (*menu)[0]->element_id())
                        {
                            ACUL_ASSERT(hit.bounds.offset.x >= 310 && hit.bounds.offset.y >= 170);
                            found = true;
                        }
                    }
                    ACUL_ASSERT(found);
                    owner.set_open(false);
                    flush(ctx);
                }
                for (u32 index = 0; index < 3; ++index)
                {
                    owner.set_open(true);
                    root.update_draw_commands(draw_reason_flags::record);
                    element_id target{menu->id(), AUIK_TAG_COMBO_BOX_ITEM, command_ids[index]};
                    amal::vec2 center{};
                    bool found = false;
                    for (const auto &hit : hits)
                        if (hit.id == target && hit.bounds.size.x > 0 && hit.bounds.size.y > 0)
                        {
                            center = hit.bounds.offset + hit.bounds.size * 0.5f;
                            found = true;
                        }
                    ACUL_ASSERT(found);
                    const auto previous = ctx.hover_id;
                    ctx.hover_id = target;
                    detail::on_hover_id_updated(previous, target);
                    flush(ctx);
                    bool hovered = false;
                    for (const auto &record : records)
                        if (record.background_color == hover_color && covers(record, center)) hovered = true;
                    ACUL_ASSERT(hovered &&
                                "service item hover must update retained GPU records without a full root redraw");
                    const size_t recorded = records.size();
                    menu->update_draw_commands(draw_reason_flags::external);
                    ACUL_ASSERT(records.size() ==
                                recorded); // targeted refresh updates IDs, it must not duplicate records.
                    menu->on_click(mouse_key::left, key_press_state::press, 1);
                    flush(ctx);
                    ACUL_ASSERT(clicked == index + 1);
                    owner.set_open(false);
                    ctx.hover_id = {};
                    detail::reset_style_selector();
                    flush(ctx);
                }
                owner.on_detach();
                flush(ctx);
                root.owner = nullptr;
            }
            {
                // A main menu owned by an earlier root must emit higher quad/hit depths than a later toolbar.
                panel panel;
                panel.set_position({0, 30});
                panel.set_layout_size({300, 200});
                panel.set_clip_id(root.clip_id());
                add_widget_to_root(&panel);
                auto *menu = make_titlebar_menubar(9460, {string_view{""}});
                root.owner = menu;
                menu->set_parent(&root);
                menu->set_focus_parent(&root);
                menu->set_popup_parent(&root);
                menu->set_clip_id(root.clip_id());
                menu->set_layout_size({300, 20});
                menu->on_attach();
                auto *group = (*(*menu)[0]->add_group_layer(1u))[0];
                group->add_items({string_view{""}, string_view{""}, string_view{""}});
                menu->update_style_invalidated();
                menu->update_layout(false);
                ACUL_ASSERT(menu->open_root_at((*menu)[0]->element_id(), {{10, 10}, {80, 20}}));
                root.update_draw_commands(draw_reason_flags::record);
                panel.update_draw_commands(draw_reason_flags::record);
                const element_id target{menu->id(), AUIK_TAG_COMBO_BOX_ITEM, (*group)[1]->element_id()};
                amal::vec2 center{};
                bool found = false;
                for (const auto &hit : hits)
                    if (hit.id == target && hit.bounds.size.x > 0 && hit.bounds.size.y > 0)
                    {
                        center = hit.bounds.offset + hit.bounds.size * 0.5f;
                        found = true;
                    }
                ACUL_ASSERT(found);
                element_id picked{};
                float top_depth = -1;
                for (const auto &hit : hits)
                    if (center.x >= hit.bounds.offset.x && center.y >= hit.bounds.offset.y &&
                        center.x < hit.bounds.offset.x + hit.bounds.size.x &&
                        center.y < hit.bounds.offset.y + hit.bounds.size.y && hit.hit_depth >= top_depth)
                    {
                        picked = hit.id;
                        top_depth = hit.hit_depth;
                    }
                ACUL_ASSERT(picked == target && "emitted menu hit rectangles must be above a later root toolbar");
                ctx.hover_id = picked;
                detail::on_hover_id_updated({}, picked);
                flush(ctx);
                const quads_instance_data *front = nullptr;
                for (const auto &record : records)
                    if (covers(record, center) && (!front || record.z_order >= front->z_order)) front = &record;
                ACUL_ASSERT(front && front->background_color == hover_color);
                for (u32 cycle = 0; cycle < 5; ++cycle)
                {
                    menu_bar::menu_group_layer commands(menu->menu_base());
                    auto *context_group = commands.add_group();
                    for (auto *item : group->items()) menu->menu_base()->add_existing_item(context_group, item);
                    ACUL_ASSERT(menu->open_root_items_at({{320.f + cycle * 10.f, 220.f}, {0, 0}}, &commands));
                    flush(ctx);
                    bool reopened = false;
                    for (const auto &hit : hits)
                        if (hit.id == target && hit.bounds.size.x > 0 && hit.bounds.size.y > 0 &&
                            hit.bounds.offset.x >= 320.f)
                            reopened = true;
                    ACUL_ASSERT(reopened &&
                                "A viewport context menu must remain visible when reopened at another position");
                }
                menu->close_all();
                menu->on_detach();
                acul::release(menu);
                root.owner = nullptr;
                ctx.hover_id = {};
                detail::reset_style_selector();
                remove_widget_from_root_unsync(&panel);
                ctx.disposal_queue.discard();
            }
            {
                // A context menu uses sentinel 0 for its root path. reusing a popup
                // containing separators must not make a separator its own owner.
                popup_menu owner(9470, acul::vector<string_view>{string_view{""}, string_view{""}},
                                 detail::get_tabbar_widget_flags(), false);
                root.owner = &owner;
                owner.set_parent(&root);
                owner.set_focus_parent(&root);
                owner.set_clip_id(root.clip_id());
                owner.set_position({100, 50});
                owner.set_layout_size({20, 20});
                owner.on_attach();
                auto *menu = owner.menu_model();
                auto *geometry = (*menu)[0];
                auto *create = (*menu)[1];
                auto *geometry_groups = geometry->add_group_layer(2);
                (*geometry_groups)[0]->add_items({string_view{""}, string_view{""}});
                auto *nested = (*geometry_groups)[1]->add_item("");
                auto *nested_leaf = (*nested->add_group_layer())[0]->add_item("");
                auto *create_leaf = (*create->add_group_layer())[0]->add_item("");
                owner.update_style_invalidated();
                owner.update_layout(false);
                auto hover = [&](menu_bar::menu_item *item, menu_bar::menu_item *expected) {
                    ctx.hover_id = make_element_id(menu->id(), AUIK_TAG_COMBO_BOX_ITEM, item->element_id());
                    menu->on_hover(hover_state::enter);
                    flush(ctx);
                    root.update_draw_commands(draw_reason_flags::record);
                    bool found = false;
                    for (const auto &hit : hits)
                        if (hit.id == make_element_id(menu->id(), AUIK_TAG_COMBO_BOX_ITEM, expected->element_id()) &&
                            hit.bounds.size.x > 0 && hit.bounds.size.y > 0)
                            found = true;
                    ACUL_ASSERT(found && "switching a context submenu must retain a valid visible popup");
                };
                for (int cycle = 0; cycle < 20; ++cycle)
                {
                    ACUL_ASSERT(owner.open_context_at({310, cycle % 2 ? 590.25f : 170.25f}));
                    root.update_draw_commands(draw_reason_flags::record);
                    hover(geometry, nested);
                    hover(nested, nested_leaf);
                    hover(create, create_leaf);
                    for (const auto &hit : hits)
                    {
                        ACUL_ASSERT((!detail::is_scrollbar_tag(hit.id.tag_id) || hit.bounds.size.x <= 0 ||
                                     hit.bounds.size.y <= 0) &&
                                    "A fitting menu must not emit scrollbar hit targets");
                        if (hit.id == make_element_id(menu->id(), AUIK_TAG_COMBO_BOX_ITEM, create_leaf->element_id()) &&
                            hit.bounds.size.y > 0)
                        {
                            const auto &clip = clips.at(hit.clip_id);
                            ACUL_ASSERT(hit.bounds.offset.y + hit.bounds.size.y <= clip.y + clip.w &&
                                        "A fitting submenu must not clip its only row");
                        }
                    }
                    hover(geometry, nested);
                    owner.set_open(false);
                    flush(ctx);
                }
                auto row_bounds = [&](menu_bar::menu_item *item) {
                    amal::rect result{};
                    for (const auto &hit : hits)
                        if (hit.id == make_element_id(menu->id(), AUIK_TAG_COMBO_BOX_ITEM, item->element_id()) &&
                            hit.bounds.size.x > 0 && hit.bounds.size.y > 0)
                            result = hit.bounds;
                    ACUL_ASSERT(result.size.x > 0);
                    return result;
                };
                for (const f32 x : {10.0f, 350.0f, 780.0f})
                {
                    ACUL_ASSERT(owner.open_context_at({x, 170}));
                    root.update_draw_commands(draw_reason_flags::record);
                    hover(geometry, nested);
                    const auto parent = row_bounds(nested);
                    hover(nested, nested_leaf);
                    const auto child = row_bounds(nested_leaf);
                    if (x > 700.0f)
                        ACUL_ASSERT(child.offset.x + child.size.x <= parent.offset.x + 2.0f &&
                                    "A left-opening cascade must continue left instead of covering its root");
                    else
                        ACUL_ASSERT(child.offset.x >= parent.offset.x + parent.size.x - 2.0f &&
                                    "A right-opening cascade must continue right while space is available");
                    ACUL_ASSERT(child.offset.x >= 0 && child.offset.x + child.size.x <= 800);
                    owner.set_open(false);
                    flush(ctx);
                }
                ACUL_ASSERT(owner.open_context_at({310, 590}));
                root.update_draw_commands(draw_reason_flags::record);
                const auto anchor = row_bounds(geometry);
                hover(geometry, nested);
                ctx.hover_id = {};
                menu->on_hover(hover_state::leave);
                flush(ctx);
                root.update_draw_commands(draw_reason_flags::record);
                const auto first = row_bounds((*(*geometry_groups)[0])[0]);
                const auto last = row_bounds(nested);
                ACUL_ASSERT(first.offset.x >= anchor.offset.x + anchor.size.x + 7.f ||
                            first.offset.x + first.size.x + 9.f <= anchor.offset.x);
                ACUL_ASSERT(first.offset.y < anchor.offset.y && "move a fitting submenu up instead of shortening it");
                ACUL_ASSERT(first.offset.y >= 0 && last.offset.y + last.size.y <= 600);
                owner.set_open(false);
                flush(ctx);
                owner.on_detach();
                flush(ctx);
                root.owner = nullptr;
                ctx.hover_id = {};
                detail::reset_style_selector();
            }
            {
                panel orphan, first, second;
                window overlay(9480, "", {{0, 0}, {80, 40}}, window_flags::none, widget_flags::visible);
                add_overlay_window(&overlay, &orphan);
                ACUL_ASSERT(!is_overlay_window(&overlay));
                first.inject_parent(&second);
                second.inject_parent(&first);
                add_overlay_window(&overlay, &first);
                ACUL_ASSERT(!is_overlay_window(&overlay));
                first.inject_parent(nullptr);
                second.inject_parent(nullptr);
                first.set_focus_parent(&second);
                second.set_focus_parent(&first);
                add_overlay_window(&overlay, &first);
                ACUL_ASSERT(!is_overlay_window(&overlay));
                first.set_focus_parent(nullptr);
                second.set_focus_parent(nullptr);
                add_overlay_window(&overlay, &root);
                ACUL_ASSERT(is_overlay_window(&overlay));
                remove_overlay_window(&overlay);
            }
            {
                context_window target;
                add_widget_to_root(&target);
                target.add_event_flags(event_flags::click | event_flags::drag);
                ctx.hover_id = {target.id(), AUIK_TAG_WINDOW, 0u};
                auto click = [&](key_mode mods, f32 movement) {
                    ctx.io.active_mods = mods;
                    ctx.io.mouse_pos = {100, 100};
                    detail::on_mouse_click_event(mouse_key::right, key_press_state::press);
                    if (movement != 0.f)
                    {
                        ctx.io.mouse_pos.x += movement;
                        detail::on_mouse_move({movement, 0});
                    }
                    detail::on_mouse_click_event(mouse_key::right, key_press_state::release);
                };
                click({}, 0);
                ACUL_ASSERT(target.opens == 1);
                click(key_mode::num_lock | key_mode::caps_lock, 0);
                ACUL_ASSERT(target.opens == 2 && "lock keys must not suppress a context menu");
                click({}, 2);
                ACUL_ASSERT(target.opens == 3 && "pointer jitter must not turn a context click into a drag");
                click({}, 20);
                ACUL_ASSERT(target.opens == 3 && "A real right-button drag must not open a context menu");
                for (auto mod :
                     {key_mode::shift, key_mode::control, key_mode::alt, key_mode::super})
                    click(mod, 0);
                ACUL_ASSERT(target.opens == 3 && "modified gestures must not open a context menu");
                panel child;
                child.inject_parent(&target);
                ctx.id_map.emplace(child.id(), &child);
                ctx.hover_id = child.rect().id;
                unsigned releases = 0;
                child.bind().on_click([&](click_event &event) {
                    if (event.state != key_press_state::release) return;
                    ++releases;
                    if (releases == 3) ctx.id_map.erase(child.id());
                });
                click({}, 0);
                ACUL_ASSERT(releases == 1 && target.opens == 4);
                child.forward_to_parent &= ~event_flags::click;
                click({}, 0);
                ACUL_ASSERT(releases == 2 && target.opens == 4);
                child.forward_to_parent |= event_flags::click;
                click({}, 0);
                ACUL_ASSERT(releases == 3 && target.opens == 4);
                child.inject_parent(nullptr);
                ctx.io.active_mods = {};
                ctx.hover_id = {};
                remove_widget_from_root_unsync(&target);
                flush(ctx);
            }
        }
        remove_widget_from_root_unsync(&root);
        ctx.disposal_queue.discard();
    }
    detail::g_context = nullptr;
    acul::puts(comboboxes
                   ? "PASS: combo routing, scroll, focus and outside dismissal"
                   : "PASS: service menu hover/click; titlebar popup emits quad/hit depths above a later root panel");
}

void test_menu_hover()
{
    run_popup_tests(false);
    run_popup_tests(false, true);
}
void test_combobox_focus() { run_popup_tests(true); }
