#include <auik/draw.hpp>
#include <acul/assert.hpp>
#include <auik/pipelines.hpp>

namespace auik
{
    static post_effect_node *get_effect_handler(const post_fx_chain *chain, const draw_stream *stream)
    {
        if (!chain || !chain->post_effect || !stream) return nullptr;
        if (stream->post_slot_id == 0xFFFFu || stream->post_slot_id >= chain->post_effect->slot_count) return nullptr;
        return chain->post_effect->slots[stream->post_slot_id];
    }

    static u32 infer_stream_item_stride(const draw_stream *stream)
    {
        if (!stream) return 0u;
        switch (stream->post_slot_id)
        {
            case 0u:
                return sizeof(quads_instance_data);
            case 1u:
                return sizeof(textures_instance_data);
            case 2u:
                return sizeof(vertex_stream_batch_data);
            case 4u:
                return sizeof(textured_vertex_stream_batch_data);
            default:
                return 0u;
        }
    }

    struct post_fx_proxy_data
    {
        const draw_ctx *ctx = nullptr;
        draw_stream *stream = nullptr;
        post_fx_chain *next = nullptr;
    };

    static draw_data_id record_post_fx_chain(const draw_ctx &ctx, draw_stream *stream, const void *data,
                                           const post_fx_chain *chain);
    static void update_post_fx_chain(const draw_ctx &ctx, draw_stream *stream, draw_data_id draw_id, const void *data,
                                     post_fx_chain *chain);
    static void record_post_fx_chain_batch(const draw_ctx &ctx, draw_stream *stream, draw_data_id *draw_ids,
                                           const void *data, u32 data_stride, u32 count, const post_fx_chain *chain);
    static void update_post_fx_chain_batch(const draw_ctx &ctx, draw_stream *stream, draw_data_id *draw_ids,
                                           const void *data, u32 data_stride, u32 count, post_fx_chain *chain);

    static draw_data_id post_fx_proxy_push(draw_stream *proxy, const void *data)
    {
        auto *proxy_data = static_cast<post_fx_proxy_data *>(proxy->runtime_data);
        return record_post_fx_chain(*proxy_data->ctx, proxy_data->stream, data, proxy_data->next);
    }

    static void post_fx_proxy_update(draw_stream *proxy, draw_data_id draw_id, const void *data)
    {
        auto *proxy_data = static_cast<post_fx_proxy_data *>(proxy->runtime_data);
        update_post_fx_chain(*proxy_data->ctx, proxy_data->stream, draw_id, data, proxy_data->next);
    }

    static void post_fx_proxy_push_batch(draw_stream *proxy, const void *data, u32 count, draw_data_id *out_draw_ids)
    {
        auto *proxy_data = static_cast<post_fx_proxy_data *>(proxy->runtime_data);
        record_post_fx_chain_batch(*proxy_data->ctx, proxy_data->stream, out_draw_ids, data,
                                   infer_stream_item_stride(proxy_data->stream), count, proxy_data->next);
    }

    static void post_fx_proxy_update_batch(draw_stream *proxy, const draw_data_id *draw_ids, const void *data, u32 count)
    {
        auto *proxy_data = static_cast<post_fx_proxy_data *>(proxy->runtime_data);
        update_post_fx_chain_batch(*proxy_data->ctx, proxy_data->stream, const_cast<draw_data_id *>(draw_ids), data,
                                   infer_stream_item_stride(proxy_data->stream), count, proxy_data->next);
    }

    static draw_stream make_post_fx_proxy(draw_stream *stream, post_fx_proxy_data *proxy_data)
    {
        draw_stream proxy = *stream;
        proxy.runtime_data = proxy_data;
        proxy.push_data_to_stream = &post_fx_proxy_push;
        proxy.update_data_in_stream = &post_fx_proxy_update;
        proxy.push_data_batch_to_stream = &post_fx_proxy_push_batch;
        proxy.update_data_batch_in_stream = &post_fx_proxy_update_batch;
        return proxy;
    }

    template<class Chain>
    static Chain *apply_draw_effects(Chain *chain, draw_stream *stream, void *items, u32 count)
    {
        for (; chain; chain = chain->next)
        {
            const auto *node = get_effect_handler(chain, stream);
            if (!node) continue;
            if (!node->apply) break;
            node->apply(node->data, items, count, chain->post_data);
        }
        return chain;
    }

    template<class T, class Chain, class Submit>
    static auto with_instance_view(draw_stream *stream, Chain *chain, const void *data, u32 count, Submit submit)
    {
        const auto *source = static_cast<const T *>(data);
        if (count == 1)
        {
            T item = *source;
            auto *next = apply_draw_effects(chain, stream, &item, 1);
            return submit(&item, next);
        }
        acul::vector<T> items(source, source + count);
        auto *next = apply_draw_effects(chain, stream, items.data(), count);
        return submit(items.data(), next);
    }

    template<class Batch, class Vertex, class Chain, class Submit>
    static auto with_vertex_view(draw_stream *stream, Chain *chain, const void *data, Submit submit)
    {
        auto batch = *static_cast<const Batch *>(data);
        acul::vector<Vertex> vertices;
        if (batch.vertices && batch.vertex_count)
        {
            vertices.assign(batch.vertices, batch.vertices + batch.vertex_count);
            batch.vertices = vertices.data();
        }
        auto *next = apply_draw_effects(chain, stream, vertices.data(), static_cast<u32>(vertices.size()));
        return submit(&batch, next);
    }

    template<class Chain, class Submit>
    static auto with_draw_view(draw_stream *stream, Chain *chain, const void *data, Submit submit)
    {
        switch (stream->post_slot_id)
        {
            case 0: return with_instance_view<quads_instance_data>(stream, chain, data, 1, submit);
            case 1: return with_instance_view<textures_instance_data>(stream, chain, data, 1, submit);
            case 2: return with_vertex_view<vertex_stream_batch_data, vertex_stream_vertex>(stream, chain, data, submit);
            case 4: return with_vertex_view<textured_vertex_stream_batch_data, textured_vertex_stream_vertex>(stream, chain, data, submit);
            default: ACUL_ASSERT(false); return submit(data, chain->next);
        }
    }

    static draw_data_id record_post_fx_chain(const draw_ctx &ctx, draw_stream *stream, const void *data,
                                           const post_fx_chain *chain)
    {
        if (!chain) return stream->push_data_to_stream(stream, data);
        const auto *handler = get_effect_handler(chain, stream);
        if (handler && handler->apply)
            return with_draw_view(stream, chain, data, [&](const void *view, auto *next) {
                return record_post_fx_chain(ctx, stream, view, next);
            });
        if (!handler || !handler->record) return record_post_fx_chain(ctx, stream, data, chain->next);

        post_fx_proxy_data proxy_data{&ctx, stream, chain->next};
        draw_stream proxy = make_post_fx_proxy(stream, &proxy_data);
        return handler->record(handler->data, &proxy, data, chain->post_data);
    }

    static void update_post_fx_chain(const draw_ctx &ctx, draw_stream *stream, draw_data_id draw_id, const void *data,
                                     post_fx_chain *chain)
    {
        if (!chain)
        {
            stream->update_data_in_stream(stream, draw_id, data);
            return;
        }
        const auto *handler = get_effect_handler(chain, stream);
        if (handler && handler->apply)
            return with_draw_view(stream, chain, data, [&](const void *view, auto *next) {
                return update_post_fx_chain(ctx, stream, draw_id, view, next);
            });
        if (!handler || !handler->update)
        {
            update_post_fx_chain(ctx, stream, draw_id, data, chain->next);
            return;
        }

        post_fx_proxy_data proxy_data{&ctx, stream, chain->next};
        draw_stream proxy = make_post_fx_proxy(stream, &proxy_data);
        handler->update(handler->data, &proxy, draw_id, data, chain->post_data);
    }

    static void record_post_fx_chain_batch(const draw_ctx &ctx, draw_stream *stream, draw_data_id *draw_ids,
                                           const void *data, u32 data_stride, u32 count, const post_fx_chain *chain)
    {
        if (count == 0u) return;
        if (!chain)
        {
            stream->push_data_batch_to_stream(stream, data, count, draw_ids);
            return;
        }
        const auto *handler = get_effect_handler(chain, stream);
        if (!handler) return record_post_fx_chain_batch(ctx, stream, draw_ids, data, data_stride, count, chain->next);

        if (handler->apply)
        {
            auto submit = [&](const void *view, auto *next) {
                record_post_fx_chain_batch(ctx, stream, draw_ids, view, data_stride, count, next);
            };
            if (stream->post_slot_id == 0) return with_instance_view<quads_instance_data>(stream, chain, data, count, submit);
            if (stream->post_slot_id == 1) return with_instance_view<textures_instance_data>(stream, chain, data, count, submit);
            const auto *bytes = static_cast<const u8 *>(data);
            for (u32 i = 0; i < count; ++i)
                draw_ids[i] = record_post_fx_chain(ctx, stream, bytes + static_cast<size_t>(i) * data_stride, chain);
            return;
        }

        post_fx_proxy_data proxy_data{&ctx, stream, chain->next};
        draw_stream proxy = make_post_fx_proxy(stream, &proxy_data);
        if (handler->record_batch)
        {
            handler->record_batch(handler->data, &proxy, draw_ids, data, count, chain->post_data);
            return;
        }

        if (!handler->record)
            return record_post_fx_chain_batch(ctx, stream, draw_ids, data, data_stride, count, chain->next);

        const auto *bytes = static_cast<const u8 *>(data);
        for (u32 i = 0u; i < count; ++i)
        {
            const void *item = data_stride ? bytes + static_cast<size_t>(i) * data_stride : data;
            draw_ids[i] = handler->record(handler->data, &proxy, item, chain->post_data);
        }
    }

    static void update_post_fx_chain_batch(const draw_ctx &ctx, draw_stream *stream, draw_data_id *draw_ids,
                                           const void *data, u32 data_stride, u32 count, post_fx_chain *chain)
    {
        if (count == 0u) return;
        if (!chain)
        {
            stream->update_data_batch_in_stream(stream, draw_ids, data, count);
            return;
        }
        const auto *handler = get_effect_handler(chain, stream);
        if (!handler) return update_post_fx_chain_batch(ctx, stream, draw_ids, data, data_stride, count, chain->next);

        if (handler->apply)
        {
            auto submit = [&](const void *view, auto *next) {
                update_post_fx_chain_batch(ctx, stream, draw_ids, view, data_stride, count, next);
            };
            if (stream->post_slot_id == 0) return with_instance_view<quads_instance_data>(stream, chain, data, count, submit);
            if (stream->post_slot_id == 1) return with_instance_view<textures_instance_data>(stream, chain, data, count, submit);
            const auto *bytes = static_cast<const u8 *>(data);
            for (u32 i = 0; i < count; ++i)
                update_post_fx_chain(ctx, stream, draw_ids[i], bytes + static_cast<size_t>(i) * data_stride, chain);
            return;
        }

        post_fx_proxy_data proxy_data{&ctx, stream, chain->next};
        draw_stream proxy = make_post_fx_proxy(stream, &proxy_data);
        if (handler->update_batch)
        {
            handler->update_batch(handler->data, &proxy, draw_ids, data, count, chain->post_data);
            return;
        }

        if (!handler->update)
            return update_post_fx_chain_batch(ctx, stream, draw_ids, data, data_stride, count, chain->next);

        const auto *bytes = static_cast<const u8 *>(data);
        for (u32 i = 0u; i < count; ++i)
        {
            const void *item = data_stride ? bytes + static_cast<size_t>(i) * data_stride : data;
            handler->update(handler->data, &proxy, draw_ids[i], item, chain->post_data);
        }
    }

    bool is_post_effect_supported(const draw_stream *stream, const post_effect *effect)
    {
        if (!stream || !effect) return true;
        if (stream->post_slot_id == 0xFFFFu) return false;
        return stream->post_slot_id < effect->slot_count;
    }

    void destroy_post_effect(post_effect *effect)
    {
        if (!effect) return;
        for (u32 slot_id = 0; slot_id < effect->slot_count; ++slot_id)
        {
            post_effect_node *node = effect->slots ? effect->slots[slot_id] : nullptr;
            if (!node) continue;
            if (node->destroy) node->destroy(node->data);
            acul::release(node);
        }
        if (effect->slots) acul::release(effect->slots, effect->slot_count);
        if (effect->destroy_runtime) effect->destroy_runtime(effect->runtime_data);
        acul::release(effect);
    }

    static void hide_hit_rect(draw_data_id &draw_id, const detail::rect_data &rect)
    {
        if (draw_id.hit_id == AUIK_INVALID_DRAW_DATA_ID) return;
        detail::rect_data hidden_rect = rect;
        hidden_rect.bounds.size = {0.0f, 0.0f};
        update_hit_rect(draw_id.hit_id, hidden_rect, true);
    }

    static draw_data_id emit_draw_record(const draw_ctx &ctx, draw_stream *stream, draw_data_id &draw_id, const void *data,
                                       const detail::rect_data &rect, bool hit_allowed)
    {
        ACUL_ASSERT(stream);
        if (!hit_allowed) hide_hit_rect(draw_id, rect);
        const draw_data_id stream_id = record_post_fx_chain(ctx, stream, data, ctx.post_fx_chain);
        draw_id.render_id = stream_id.render_id;
        if (hit_allowed) update_hit_rect(draw_id.hit_id, rect, true);
        return draw_id;
    }

    static draw_data_id emit_draw_update(const draw_ctx &ctx, draw_stream *stream, draw_data_id &draw_id, const void *data,
                                       const detail::rect_data &rect, bool hit_allowed)
    {
        ACUL_ASSERT(stream);
        ACUL_ASSERT(draw_id.render_id != AUIK_INVALID_DRAW_DATA_ID && "update called before record");
        update_post_fx_chain(ctx, stream, draw_id, data, ctx.post_fx_chain);

        if (hit_allowed)
        {
            const bool is_dirty_hit_rect_update = detail::get_context().dirty_flags & dirty_flags::hit_rect_update;
            update_hit_rect(draw_id.hit_id, rect, is_dirty_hit_rect_update);
        }
        else hide_hit_rect(draw_id, rect);
        return draw_id;
    }

    void invalidate_render_draw(draw_stream *stream, draw_data_id &draw_id)
    {
        ACUL_ASSERT(stream);
        if (draw_id.render_id != AUIK_INVALID_DRAW_DATA_ID && stream->invalidate_data_in_stream)
            stream->invalidate_data_in_stream(stream, draw_id);
        draw_id.render_id = AUIK_INVALID_DRAW_DATA_ID;
    }

    static draw_data_id emit_draw_invalidate(draw_stream *stream, draw_data_id &draw_id, const detail::rect_data &rect,
                                           bool hit_allowed)
    {
        invalidate_render_draw(stream, draw_id);
        hide_hit_rect(draw_id, rect);
        return draw_id;
    }

    draw_data_id emit_context_draw(draw_ctx &ctx, draw_stream *stream, draw_data_id &draw_id, const void *data,
                                 const detail::rect_data &rect, bool emit_hit_rect)
    {
        const bool need_hit_rect = emit_hit_rect && ctx.hit_allowed;
        if (ctx.reason & draw_reason_flags::invalidate) return emit_draw_invalidate(stream, draw_id, rect, need_hit_rect);
        if ((ctx.reason & draw_reason_flags::record) || draw_id.render_id == AUIK_INVALID_DRAW_DATA_ID)
            return emit_draw_record(ctx, stream, draw_id, data, rect, need_hit_rect);
        return emit_draw_update(ctx, stream, draw_id, data, rect, need_hit_rect);
    }

    void emit_context_draw_batch(draw_ctx &ctx, draw_stream *stream, draw_data_id *draw_ids, const void *data, u32 count,
                                 const detail::rect_data *rects, bool emit_hit_rects)
    {
        if (count == 0u) return;
        ACUL_ASSERT(stream && "stream is null");
        ACUL_ASSERT(draw_ids && "draw_ids is null");

        const bool need_hit_rects = emit_hit_rects && ctx.hit_allowed;
        if (ctx.reason & draw_reason_flags::invalidate)
        {
            if (!need_hit_rects)
            {
                invalidate_data_batch_in_stream(stream, draw_ids, count);
                for (u32 i = 0u; i < count; ++i) draw_ids[i].render_id = AUIK_INVALID_DRAW_DATA_ID;
                return;
            }

            for (u32 i = 0u; i < count; ++i)
            {
                const detail::rect_data rect = rects ? rects[i] : detail::rect_data{};
                emit_draw_invalidate(stream, draw_ids[i], rect, need_hit_rects);
            }
            return;
        }

        ACUL_ASSERT(data && "batch data is null");
        bool has_invalid_draw = false;
        bool has_valid_draw = false;
        for (u32 i = 0u; i < count; ++i)
        {
            if (draw_ids[i].render_id == AUIK_INVALID_DRAW_DATA_ID) has_invalid_draw = true;
            else has_valid_draw = true;
        }

        const bool should_record = (ctx.reason & draw_reason_flags::record) || !has_valid_draw;
        if (!need_hit_rects && (!has_invalid_draw || should_record))
        {
            if (should_record)
                record_post_fx_chain_batch(ctx, stream, draw_ids, data, infer_stream_item_stride(stream), count,
                                           ctx.post_fx_chain);
            else
                update_post_fx_chain_batch(ctx, stream, draw_ids, data, infer_stream_item_stride(stream), count,
                                           ctx.post_fx_chain);
            return;
        }

        const u32 data_stride = infer_stream_item_stride(stream);
        ACUL_ENSURE(data_stride && "cannot resolve stream item stride for mixed batch emit");
        const auto *bytes = static_cast<const u8 *>(data);
        for (u32 i = 0u; i < count; ++i)
        {
            const detail::rect_data rect = rects ? rects[i] : detail::rect_data{};
            emit_context_draw(ctx, stream, draw_ids[i], bytes + static_cast<size_t>(i) * data_stride, rect,
                              need_hit_rects);
        }
    }
} // namespace auik
