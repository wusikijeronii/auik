#include <acul/io/fs/cstdio.hpp>
#include <auik/auik.hpp>
#include <auik/widgets/textbox.hpp>

namespace
{
    acul::vector<amal::vec4> clips;
    struct parent : auik::widget
    {
        parent() : widget(9000, {}, {}, {{0.f, 0.f}, {800.f, 600.f}}, 0) {}
        auik::style_update_flags update_style() override { return {}; }
        void draw(auik::draw_ctx &) override {}
    };
    struct field : auik::textbox
    {
        field() : textbox(9001, "1.25", {100.f, 30.f}, auik::widget_flags::visible, AUIK_TAG_TEXTBOX)
        {
            _content_pos = {10.f, 10.f};
            _content_size = {100.f, 30.f};
        }
        using textbox::cut_selection_to_clipboard;
        u16 content_id() const { return _content_clip_id; }
        void move_content(float x) { _content_pos.x = x; }
    };
} // namespace

void test_textbox_clip()
{
    auik::detail::context ctx{};
    auik::detail::window_context window{};
    window.text_type = 1;
    ctx.window_ctx = &window;
    auik::viewport viewport{};
    ctx.main_viewport = &viewport;
    auik::detail::gpu_context gpu{};
    ctx.gpu_ctx = &gpu;
    ctx.dirty_flags |= auik::dirty_flags::destroying;
    ctx.frames_in_flight = 1;
    u32 versions[2]{};
    ctx.shared_sync_state[0].buffer_versions = &versions[0];
    ctx.shared_sync_state[1].buffer_versions = &versions[1];
    auik::detail::g_context = &ctx;
    auik::model_db shortcuts;
    ACUL_ASSERT(auik::setup_shortcut_model(&shortcuts));
    gpu.push_clip_rect = [](auto *, const amal::vec4 &r) -> u16 {
        ACUL_ASSERT(clips.size() < 0xFFFFu);
        clips.push_back(r);
        return static_cast<u16>(clips.size() - 1);
    };
    gpu.update_clip_rect = [](auto *, u16 id, const amal::vec4 &r) { clips.at(id) = r; };
    gpu.get_clip_rect = [](auto *, u16 id) { return &clips.at(id); };
    {
        auto drop = [&](auik::textbox &field, const acul::string &text) {
            window.external_drop = {window.text_type, {text.data(), text.size()}};
            field.dispatch_drop(auik::AUIK_DROP_ID_EXTERNAL, {});
            window.external_drop = {};
        };
        field single;
        ctx.io.mouse_pos = {-1.f, 0.f};
        drop(single, "path");
        ACUL_ASSERT(single.value() == "path");
        drop(single, "/");
        ACUL_ASSERT(single.value() == "/path");
        single.select_all();
        drop(single, "other");
        ACUL_ASSERT(single.value() == "other");
        single.select_all();
        single.cut_selection_to_clipboard();
        ACUL_ASSERT(single.value() == "other");
        window.write_clipboard = [](auto *, acul::span<const auik::detail::transfer_data>) { return false; };
        single.cut_selection_to_clipboard();
        ACUL_ASSERT(single.value() == "other");
        window.write_clipboard = [](auto *ctx, acul::span<const auik::detail::transfer_data> items) {
            return items.size() == 1 && items[0].type == ctx->text_type && items[0].bytes.size() == 5;
        };
        single.cut_selection_to_clipboard();
        ACUL_ASSERT(single.value().empty());
        window.write_clipboard = nullptr;
        auik::multiline_textbox multi(9002, "line", {100.f, 60.f}, false, auik::widget_flags::visible);
        drop(multi, "first\n");
        ACUL_ASSERT(multi.value() == "first\nline");
        multi.select_all();
        drop(multi, "prefix ");
        ACUL_ASSERT(multi.value() == "prefix first\nline");
        ctx.focus_id = 0;
    }
    {
        parent parent;
        field field;
        const amal::vec4 bounds{0.f, 0.f, 800.f, 600.f};
        parent.ensure_own_clip_rect(bounds);
        field.set_parent(&parent);
        field.rebuild_clip_rects();
        const auto id = field.content_id();
        const auto count = clips.size();
        for (int i = 0; i < 100000; ++i)
        {
            field.move_content(static_cast<float>(i % 100));
            field.rebuild_clip_rects();
            ACUL_ASSERT(field.content_id() == id && clips.size() == count);
            ACUL_ASSERT(clips[parent.clip_id()] == bounds);
            ACUL_ASSERT(clips[id].x == static_cast<float>(i % 100));
        }
        // rebuilding after a global clip reset must allocate fresh IDs.
        parent.reset_clip_rect_records();
        field.reset_clip_rect_records();
        clips.clear();
        parent.ensure_own_clip_rect(bounds);
        field.rebuild_clip_rects();
        ACUL_ASSERT(clips.size() == count);
        ACUL_ASSERT(field.content_id() != parent.clip_id());
        field.set_parent(nullptr);
    }
    ctx.io.shortcut_model_db = nullptr;
    auik::detail::g_context = nullptr;
    acul::puts("PASS: textbox clip stable through 100000 rebuilds and global reset");
}
