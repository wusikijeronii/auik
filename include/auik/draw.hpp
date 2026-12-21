#pragma once

#include <acul/enum.hpp>
#include <acul/scalars.hpp>
#include <acul/type_traits.hpp>
#include "detail/context.hpp"

namespace auik
{
    using PFN_post_effect_record = draw_data_id (*)(void *effect_data, draw_stream *, const void *draw_data,
                                                    const void *post_data);
    using PFN_post_effect_update = void (*)(void *effect_data, draw_stream *, draw_data_id draw_id,
                                            const void *draw_data, const void *post_data);
    using PFN_post_effect_record_batch = void (*)(void *effect_data, draw_stream *, draw_data_id *draw_ids,
                                                  const void *draw_data, u32 count, const void *post_data);
    using PFN_post_effect_update_batch = void (*)(void *effect_data, draw_stream *, draw_data_id *draw_ids,
                                                  const void *draw_data, u32 count, const void *post_data);
    using PFN_post_effect_destroy = void (*)(void *effect_data);
    using PFN_post_effect_runtime_clear = void (*)(void *runtime_data);
    using PFN_post_effect_runtime_destroy = void (*)(void *runtime_data);
    using PFN_post_effect_push_instance = u32 (*)(post_effect *, widget *, const void *);
    using PFN_post_effect_update_instance = void (*)(post_effect *, u32, widget *, const void *);
    using PFN_post_effect_retain_instance = void (*)(post_effect *, u32);
    using PFN_post_effect_release_instance = void (*)(post_effect *, u32);
    using PFN_post_effect_is_instance_valid = bool (*)(const post_effect *, u32);

    struct post_effect_node
    {
        void *data = nullptr;
        PFN_post_effect_record record = nullptr;
        PFN_post_effect_update update = nullptr;
        PFN_post_effect_record_batch record_batch = nullptr;
        PFN_post_effect_update_batch update_batch = nullptr;
        PFN_post_effect_destroy destroy = nullptr;
        // Mutable instances or vertices borrowed for this draw call.
        void (*apply)(void *effect_data, void *items, u32 count, const void *post_data) = nullptr;
    };

    struct post_effect
    {
        post_effect_node **slots = nullptr;
        u32 slot_count = 0;
        void *runtime_data = nullptr;
        PFN_post_effect_runtime_clear clear_runtime = nullptr;
        PFN_post_effect_runtime_destroy destroy_runtime = nullptr;
        PFN_post_effect_push_instance push_instance = nullptr;
        PFN_post_effect_update_instance update_instance = nullptr;
        PFN_post_effect_retain_instance retain_instance = nullptr;
        PFN_post_effect_release_instance release_instance = nullptr;
        PFN_post_effect_is_instance_valid is_instance_valid = nullptr;
    };

    struct post_fx_chain
    {
        struct post_effect *post_effect = nullptr;
        const void *post_data = nullptr;
        u32 id = 0xFFFFFFFFu;
        post_fx_chain *next = nullptr;
    };

    struct draw_reason_flags_scope
    {
        enum enum_type : u16
        {
            none = 0x0,
            layout = 0x1,
            full_redraw = 0x2,
            external = 0x4,
            transient = 0x8,
            record = 0x10,
            invalidate = 0x20
        };
    };
    ACUL_ENUM_FLAGS(draw_reason_flags);

    struct stream_flags_scope
    {
        enum enum_type : u8
        {
            none = 0x0,
            invalidate = 0x1
        };
    };
    ACUL_ENUM_FLAGS(stream_flags);

    struct draw_stream
    {
        draw_data_id (*push_data_to_stream)(draw_stream *, const void *) = nullptr;
        void (*push_data_batch_to_stream)(draw_stream *, const void *, u32, draw_data_id *) = nullptr;
        void (*update_data_in_stream)(draw_stream *, draw_data_id, const void *) = nullptr;
        void (*update_data_batch_in_stream)(draw_stream *, const draw_data_id *, const void *, u32) = nullptr;
        void (*invalidate_data_in_stream)(draw_stream *, draw_data_id) = nullptr;
        void (*invalidate_data_batch_in_stream)(draw_stream *, const draw_data_id *, u32) = nullptr;
        void (*clear)(draw_stream *, u32) = nullptr;
        void (*render)(draw_stream *, void *, detail::gpu_context *) = nullptr;
        void (*sync_stream)(draw_stream *, u32) = nullptr;
        void (*destroy)(draw_stream *) = nullptr;

        void *stream_instances = nullptr;
        void *runtime_data = nullptr;
        draw_pipeline *pipeline = nullptr;
        u32 *draw_sizes = nullptr;
        u8 flags = stream_flags::none;
        u16 post_slot_id = 0xFFFFu;
    };

    inline draw_data_id push_data_to_stream(draw_stream *stream, void *data)
    {
        ACUL_ASSERT(stream && stream->push_data_to_stream && data);
        return stream->push_data_to_stream(stream, data);
    }

    inline void push_data_batch_to_stream(draw_stream *stream, const void *data, u32 count,
                                          draw_data_id *out_draw_ids = nullptr)
    {
        if (count == 0) return;
        ACUL_ASSERT(stream && "stream is null");
        ACUL_ASSERT(stream->push_data_batch_to_stream && "batch push is not configured for this stream");
        stream->push_data_batch_to_stream(stream, data, count, out_draw_ids);
    }

    inline void update_data_in_stream(draw_stream *stream, draw_data_id draw_data_id, void *data)
    {
        ACUL_ASSERT(stream && stream->update_data_in_stream && data);
        stream->update_data_in_stream(stream, draw_data_id, data);
    }

    inline void update_data_batch_in_stream(draw_stream *stream, const draw_data_id *draw_data_ids, const void *data,
                                            u32 count)
    {
        if (count == 0) return;
        ACUL_ASSERT(stream && "stream is null");
        ACUL_ASSERT(draw_data_ids && "draw_data_ids is null");
        ACUL_ASSERT(data && "data is null");
        ACUL_ASSERT(stream->update_data_batch_in_stream && "batch update is not configured for this stream");
        stream->update_data_batch_in_stream(stream, draw_data_ids, data, count);
    }

    inline void invalidate_data_batch_in_stream(draw_stream *stream, const draw_data_id *draw_data_ids, u32 count)
    {
        if (count == 0) return;
        ACUL_ASSERT(stream && "stream is null");
        ACUL_ASSERT(draw_data_ids && "draw_data_ids is null");
        ACUL_ASSERT(stream->invalidate_data_batch_in_stream && "batch invalidate is not configured for this stream");
        stream->invalidate_data_batch_in_stream(stream, draw_data_ids, count);
    }

    inline void render_stream(draw_stream &stream, void *render_ctx)
    {
        ACUL_ASSERT(stream.render);
        stream.render(&stream, render_ctx, detail::get_context().gpu_ctx);
    }

    inline void clear_draw_stream(draw_stream *stream, u32 frame_id)
    {
        ACUL_ASSERT(stream && stream->clear);
        stream->clear(stream, frame_id);
    }

    inline void destroy_draw_stream(draw_stream *stream)
    {
        ACUL_ASSERT(stream && stream->destroy);
        stream->destroy(stream);
    }

    struct draw_ctx
    {
        draw_reason_flags reason = draw_reason_flags::none;
        bool hit_allowed = true;
        struct post_fx_chain *post_fx_chain = nullptr;
    };

    AUIK_EXPORT draw_data_id emit_context_draw(draw_ctx &ctx, draw_stream *stream, draw_data_id &draw_id,
                                               const void *data, const detail::rect_data &rect, bool emit_hit_rect);
    AUIK_EXPORT void emit_context_draw_batch(draw_ctx &ctx, draw_stream *stream, draw_data_id *draw_ids,
                                             const void *data, u32 count, const detail::rect_data *rects = nullptr,
                                             bool emit_hit_rects = false);
    AUIK_EXPORT void invalidate_render_draw(draw_stream *stream, draw_data_id &draw_id);

    inline void update_hit_rect(u32 &hit_id, const detail::rect_data &rect, bool force_update)
    {
        auto &ctx = detail::get_context();
        auto *gpu = ctx.gpu_ctx;
        ACUL_ASSERT(gpu && gpu->push_hit_rect && "GPU hover rect dispatch is not initialized");
        detail::rect_data snapped_rect = rect;
        snapped_rect.bounds = detail::snap_rect_to_pixel_grid(rect.bounds);
        const bool force_draw_recreate = ctx.dirty_flags & dirty_flags::hit_rect_draw;
        if (hit_id == AUIK_INVALID_DRAW_DATA_ID || force_draw_recreate)
        {
            hit_id = detail::push_hit_rect(gpu, snapped_rect);
            detail::mark_hit_rects_mutation();
        }
        else if (force_update)
        {
            detail::update_hit_rect(gpu, hit_id, snapped_rect);
            detail::mark_hit_rects_mutation();
        }
    }

    inline bool invalidate_hit_rect_no_mark(u32 &hit_id)
    {
        if (hit_id == AUIK_INVALID_DRAW_DATA_ID) return false;
        auto &ctx = detail::get_context();
        auto *gpu = ctx.gpu_ctx;
        ACUL_ASSERT(gpu && gpu->push_hit_rect && "GPU hover rect dispatch is not initialized");
        detail::rect_data hidden_rect{};
        const bool force_draw_recreate = ctx.dirty_flags & dirty_flags::hit_rect_draw;
        if (force_draw_recreate) hit_id = detail::push_hit_rect(gpu, hidden_rect);
        else detail::update_hit_rect(gpu, hit_id, hidden_rect);
        return true;
    }

    inline void invalidate_hit_rect(u32 &hit_id)
    {
        if (!invalidate_hit_rect_no_mark(hit_id)) return;
        detail::mark_hit_rects_mutation();
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
    }

    inline void invalidate_hit_rect(draw_data_id &draw_id) { invalidate_hit_rect(draw_id.hit_id); }

    inline void invalidate_hit_rect_batch(u32 **hit_ids, u32 count)
    {
        bool changed = false;
        for (u32 i = 0; i < count; ++i)
        {
            u32 *hit_id = hit_ids[i];
            if (!hit_id) continue;
            changed |= invalidate_hit_rect_no_mark(*hit_id);
        }
        if (!changed) return;
        detail::mark_hit_rects_mutation();
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
    }

    inline void invalidate_hit_rect_batch(draw_data_id **draw_ids, u32 count)
    {
        bool changed = false;
        for (u32 i = 0; i < count; ++i)
        {
            draw_data_id *draw_id = draw_ids[i];
            if (!draw_id) continue;
            changed |= invalidate_hit_rect_no_mark(draw_id->hit_id);
        }
        if (!changed) return;
        detail::mark_hit_rects_mutation();
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
    }

    AUIK_EXPORT bool is_post_effect_supported(const draw_stream *stream, const post_effect *effect);
    AUIK_EXPORT void destroy_post_effect(post_effect *effect);
} // namespace auik
