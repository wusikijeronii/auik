#include <acul/io/fs/cstdio.hpp>
#include <auik/auik.hpp>
#include <auik/pipelines.hpp>
#include <auik/widgets/text.hpp>

namespace
{
    acul::vector<bool> live;
    u32 retired = 0;
    struct glyphs : auik::text
    {
        glyphs() : text(9400, "unchanged", {40.f, 20.f}, auik::widget_flags::visible)
        {
            _style.id = auik::get_theme()->get_resolved_style(AUIK_TAG_TEXT, id(), 0);
            set_clip_id(0);
            _instances.resize(5);
            for (auto &g : _instances) g.rect = {{10.f, 10.f}, {5.f, 10.f}};
        }
        void empty() { _instances.clear(); }
    };
} // namespace
void test_text_rerecord()
{
    auik::detail::context ctx{};
    auik::viewport viewport{};
    auik::theme theme;
    ctx.main_viewport = &viewport;
    ctx.theme = &theme;
    acul::vector<auik::draw_stream *> defaults(auik::get_default_streams_count(), nullptr);
    ctx.streams.default_streams = defaults.data();
    auik::detail::g_context = &ctx;
    auik::draw_stream stream{};
    stream.post_slot_id = 1;
    stream.push_data_batch_to_stream = [](auto *, const void *, u32 count, auik::draw_data_id *ids) {
        for (u32 i = 0; i < count; ++i)
        {
            ids[i].render_id = static_cast<u32>(live.size());
            live.push_back(true);
        }
    };
    stream.invalidate_data_batch_in_stream = [](auto *, const auik::draw_data_id *ids, u32 count) {
        for (u32 i = 0; i < count; ++i)
        {
            if (ids[i].render_id == auik::AUIK_INVALID_DRAW_DATA_ID) continue;
            ACUL_ASSERT(ids[i].render_id < live.size());
            ACUL_ASSERT(live[ids[i].render_id]);
            live[ids[i].render_id] = false;
            ++retired;
        }
    };
    auik::set_primary_textured_quads_stream(&stream);
    {
        glyphs text;
        for (int n = 0; n < 1000; ++n)
        {
            text.update_draw_commands(auik::draw_reason_flags::external | auik::draw_reason_flags::record);
            u32 active = 0;
            for (bool v : live)
                if (v) ++active;
            ACUL_ASSERT(active == 5); // re-recording is deliberately retained.
            ACUL_ASSERT(retired == static_cast<u32>(n) * 5);
        }
        text.empty();
        text.update_draw_commands(auik::draw_reason_flags::record);
        for (bool v : live) ACUL_ASSERT(!v);
    }
    auik::detail::g_context = nullptr;
    acul::puts("PASS: 1000 forced text re-records leave only current glyphs live; empty replacement retires all");
}
