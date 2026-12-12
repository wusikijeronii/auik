#include <auik/pipelines.hpp>

void test_post_fx_chain()
{
    using namespace auik;
    const quads_instance_data source[2]{};
    struct probe
    {
        void *view = nullptr;
        bool submitted = false;
    } check;
    post_effect_node first{}, second{};
    first.data = second.data = &check;
    first.apply = [](void *user, void *items, u32 count, const void *) {
        static_cast<probe *>(user)->view = items;
        for (u32 i = 0; i < count; ++i) static_cast<quads_instance_data *>(items)[i].mask = 7;
    };
    second.apply = [](void *user, void *items, u32 count, const void *) {
        ACUL_ASSERT(static_cast<probe *>(user)->view == items);
        for (u32 i = 0; i < count; ++i) static_cast<quads_instance_data *>(items)[i].mask *= 2;
    };
    post_effect_node *first_slot = &first, *second_slot = &second;
    post_effect a{&first_slot, 1}, b{&second_slot, 1};
    post_fx_chain tail{&b}, head{&a};
    head.next = &tail;
    draw_ctx ctx{};
    ctx.post_fx_chain = &head;
    draw_stream stream{};
    stream.post_slot_id = 0;
    stream.runtime_data = &check;
    stream.push_data_batch_to_stream = [](draw_stream *stream, const void *data, u32 count, draw_data_id *ids) {
        ACUL_ASSERT(count == 2);
        for (u32 i = 0; i < count; ++i)
        {
            ACUL_ASSERT(static_cast<const quads_instance_data *>(data)[i].mask == 14);
            ids[i].render_id = i;
        }
        static_cast<probe *>(stream->runtime_data)->submitted = true;
    };
    draw_data_id ids[2]{};
    emit_context_draw_batch(ctx, &stream, ids, source, 2, nullptr, false);
    ACUL_ASSERT(check.submitted && ids[1].render_id == 1 && source[0].mask == 0 && source[1].mask == 0);

    const vertex_stream_vertex verts[2]{};
    const vertex_stream_index indices[]{0, 1};
    vertex_stream_batch_data batch{verts, indices, 2, 2};
    post_effect_node *vertex_slots[]{nullptr, nullptr, &first};
    post_effect_node *next_slots[]{nullptr, nullptr, &second};
    a = {vertex_slots, 3};
    b = {next_slots, 3};
    first.apply = [](void *user, void *items, u32 count, const void *) {
        static_cast<probe *>(user)->view = items;
        ACUL_ASSERT(count == 2);
        static_cast<vertex_stream_vertex *>(items)[1].position.x = 9.f;
    };
    second.apply = [](void *user, void *items, u32, const void *) {
        ACUL_ASSERT(static_cast<probe *>(user)->view == items);
        static_cast<vertex_stream_vertex *>(items)[1].position.x *= 2.f;
    };
    stream.post_slot_id = 2;
    stream.runtime_data = &batch;
    stream.update_data_in_stream = [](draw_stream *stream, draw_data_id id, const void *data) {
        const auto &original = *static_cast<const vertex_stream_batch_data *>(stream->runtime_data);
        const auto &view = *static_cast<const vertex_stream_batch_data *>(data);
        ACUL_ASSERT(id.render_id == 1 && view.indices == original.indices);
        ACUL_ASSERT(view.vertices != original.vertices && view.vertices[1].position.x == 18.f);
    };
    emit_context_draw(ctx, &stream, ids[1], &batch, {}, false);
    ACUL_ASSERT(verts[1].position.x == 0.f);
}
