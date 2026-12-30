#pragma once

#include <amal/rect.hpp>
#include "draw.hpp"
#include "theme.hpp"

#define AUIK_HAS_BORDER_BIT                  0x1
#define AUIK_HAS_RADIUS_BIT                  0x2
#define AUIK_HAS_CHECKER_BIT                 0x4
#define AUIK_INVERT_RADIUS_BIT               0x8
#define AUIK_TEXTURE_INSTANCE_TINT_BIT       0x1

#define AUIK_BORDER_LEFT_BIT     0x1u
#define AUIK_BORDER_TOP_BIT      0x2u
#define AUIK_BORDER_RIGHT_BIT    0x4u
#define AUIK_BORDER_BOTTOM_BIT   0x8u
#define AUIK_BORDER_ALL_BITS     0xFu
#define AUIK_BORDER_MASK_SHIFT   24u
#define AUIK_BORDER_MASK_SET_BIT (1u << 28u)

namespace auik
{
    struct quads_instance_data
    {
        amal::rect rect;
        u32 background_color = 0;
        u32 border_color = 0;
        f32 border_radius;
        f32 border_thickness;
        f32 z_order;
        u32 mask = 0u;
    };

    static_assert(sizeof(quads_instance_data) == 40, "quads_instance_data must be exactly 40 bytes");

    AUIK_EXPORT void create_quads_stream(draw_stream &stream);

    inline void push_quads_batch_to_stream(draw_stream *stream, const quads_instance_data *data, u32 count,
                                           draw_data_id *out_draw_ids = nullptr)
    {
        push_data_batch_to_stream(stream, data, count, out_draw_ids);
    }

    inline void update_quads_batch_in_stream(draw_stream *stream, const draw_data_id *draw_data_ids,
                                             const quads_instance_data *data, u32 count)
    {
        update_data_batch_in_stream(stream, draw_data_ids, data, count);
    }

    inline void set_quads_border_mask(quads_instance_data &data, u32 border_mask)
    {
        data.mask &= ~(AUIK_BORDER_ALL_BITS << AUIK_BORDER_MASK_SHIFT);
        data.mask |= (border_mask & AUIK_BORDER_ALL_BITS) << AUIK_BORDER_MASK_SHIFT;
        data.mask |= AUIK_BORDER_MASK_SET_BIT;
    }

    inline bool fill_quads_instance_by_style(const class style &style, u16 clip_id, quads_instance_data &data)
    {
        data.mask = static_cast<u32>(clip_id);
        if (!(style.mask() & detail::g_style_visible_draw_mask)) return false;
        data.background_color = style.background_color();
        data.border_color = style.border_color();
        data.border_radius = style.border_radius();
        data.border_thickness = style.border_thickness();
        u32 flags = 0u;
        if (data.border_thickness > 0.0f) flags |= AUIK_HAS_BORDER_BIT;
        if (data.border_radius > 0.0f) flags |= AUIK_HAS_RADIUS_BIT;
        data.mask = static_cast<u32>(clip_id) | ((style.corner_mask() & 0xFu) << 16u) | (flags << 20u);
        set_quads_border_mask(data, style.border_mask());
        return true;
    }

    inline void emit_quads_hit_rect_only(const draw_ctx &ctx, draw_data_id &draw_id, const detail::rect_data &rect,
                                         bool emit_hit_rect)
    {
        emit_hit_rect = emit_hit_rect && ctx.hit_allowed;
        if (!emit_hit_rect) return;
        if (ctx.reason & draw_reason_flags::invalidate)
        {
            if (draw_id.hit_id != AUIK_INVALID_DRAW_DATA_ID)
            {
                detail::rect_data hidden_rect = rect;
                hidden_rect.bounds.size = {0.0f, 0.0f};
                update_hit_rect(draw_id.hit_id, hidden_rect, true);
            }
            return;
        }
        const bool force_update = (ctx.reason & draw_reason_flags::record) ||
                                  (detail::get_context().dirty_flags & dirty_flags::hit_rect_update);
        update_hit_rect(draw_id.hit_id, rect, force_update);
    }

    inline void emit_quads_instance(const draw_ctx &ctx, draw_stream *stream, draw_data_id &draw_id,
                                    const quads_instance_data &data, const detail::rect_data &rect, bool visible,
                                    bool emit_hit_rect)
    {
        if (visible)
        {
            draw_ctx emit_ctx = ctx;
            emit_context_draw(emit_ctx, stream, draw_id, &data, rect, emit_hit_rect);
            return;
        }

        const bool keep_hit_rect = emit_hit_rect && ctx.hit_allowed && !(ctx.reason & draw_reason_flags::invalidate);
        if (draw_id.render_id != AUIK_INVALID_DRAW_DATA_ID)
        {
            if (ctx.reason & draw_reason_flags::record) draw_id.render_id = AUIK_INVALID_DRAW_DATA_ID;
            else invalidate_render_draw(stream, draw_id);
        }
        if (keep_hit_rect) emit_quads_hit_rect_only(ctx, draw_id, rect, true);
        else invalidate_hit_rect(draw_id);
    }

    struct textures_instance_data
    {
        amal::rect rect;
        amal::rect uv_rect;
        u32 tint_color = detail::pack_rgba8(255, 255, 255, 255);
        f32 z_order;
        u16 texture_id;
        u16 clip_id;
        u32 flags = 0u;
    };

    static_assert(sizeof(textures_instance_data) == 48, "textures_instance_data must be exactly 48 bytes");

    AUIK_EXPORT void create_textured_quads_stream(draw_stream &stream);

    inline void push_textured_quads_batch_to_stream(draw_stream *stream, const textures_instance_data *data, u32 count,
                                                    draw_data_id *out_draw_ids = nullptr)
    {
        push_data_batch_to_stream(stream, data, count, out_draw_ids);
    }

    inline void update_textured_quads_batch_in_stream(draw_stream *stream, const draw_data_id *draw_data_ids,
                                                      const textures_instance_data *data, u32 count)
    {
        update_data_batch_in_stream(stream, draw_data_ids, data, count);
    }

    struct vertex_stream_vertex
    {
        amal::vec2 position;
        f32 z_order = 0.0f;
        f32 batch_id = 0.0f;
        u32 color = detail::pack_rgba8(255, 255, 255, 255);
        u32 clip_id = 0;
    };

    static_assert(offsetof(vertex_stream_vertex, position) == 0, "vertex_stream_vertex::position offset mismatch");
    static_assert(offsetof(vertex_stream_vertex, z_order) == 8, "vertex_stream_vertex::z_order offset mismatch");
    static_assert(offsetof(vertex_stream_vertex, color) == 16, "vertex_stream_vertex::color offset mismatch");
    static_assert(offsetof(vertex_stream_vertex, clip_id) == 20, "vertex_stream_vertex::clip_id offset mismatch");
    static_assert(sizeof(vertex_stream_vertex) == 24, "vertex_stream_vertex must be exactly 24 bytes");

    using vertex_stream_index = u32;

    struct vertex_stream_batch_data
    {
        const vertex_stream_vertex *vertices = nullptr;
        const vertex_stream_index *indices = nullptr;
        u32 vertex_count = 0;
        u32 index_count = 0;
        amal::vec2 offset{0.0f, 0.0f};
    };

    AUIK_EXPORT void create_vertex_stream(draw_stream &stream);

    inline draw_data_id push_vertex_stream_batch(draw_stream *stream, const vertex_stream_batch_data &data)
    {
        return push_data_to_stream(stream, const_cast<vertex_stream_batch_data *>(&data));
    }

    inline void push_vertex_stream_batch_list(draw_stream *stream, const vertex_stream_batch_data *data, u32 count,
                                              draw_data_id *out_draw_ids = nullptr)
    {
        push_data_batch_to_stream(stream, data, count, out_draw_ids);
    }

    inline void update_vertex_stream_batch(draw_stream *stream, draw_data_id draw_data_id,
                                           const vertex_stream_batch_data &data)
    {
        update_data_in_stream(stream, draw_data_id, const_cast<vertex_stream_batch_data *>(&data));
    }

    inline void update_vertex_stream_batch_offset(draw_stream *stream, draw_data_id draw_data_id,
                                                  const amal::vec2 &offset)
    {
        vertex_stream_batch_data data{};
        data.offset = offset;
        update_vertex_stream_batch(stream, draw_data_id, data);
    }

    inline draw_data_id emit_vertex_stream_batch(draw_ctx &ctx, draw_stream *stream, draw_data_id &draw_id,
                                                 const vertex_stream_batch_data &batch, const detail::rect_data &rect,
                                                 bool emit_hit_rect, bool offset_only)
    {
        if (offset_only && !(ctx.reason & (draw_reason_flags::record | draw_reason_flags::invalidate)) &&
            draw_id.render_id != AUIK_INVALID_DRAW_DATA_ID)
        {
            vertex_stream_batch_data data{};
            data.offset = batch.offset;
            return emit_context_draw(ctx, stream, draw_id, &data, rect, emit_hit_rect);
        }
        return emit_context_draw(ctx, stream, draw_id, &batch, rect, emit_hit_rect);
    }

    inline void update_vertex_stream_batch_list(draw_stream *stream, const draw_data_id *draw_data_ids,
                                                const vertex_stream_batch_data *data, u32 count)
    {
        update_data_batch_in_stream(stream, draw_data_ids, data, count);
    }

    struct textured_vertex_stream_vertex
    {
        amal::vec2 position;
        f32 z_order = 0.0f;
        f32 batch_id = 0.0f;
        amal::vec2 uv;
        u32 clip_id = 0;
        u32 tint_color = 0xffffffffu;
    };

    static_assert(offsetof(textured_vertex_stream_vertex, position) == 0,
                  "textured_vertex_stream_vertex::position offset mismatch");
    static_assert(offsetof(textured_vertex_stream_vertex, z_order) == 8,
                  "textured_vertex_stream_vertex::z_order offset mismatch");
    static_assert(offsetof(textured_vertex_stream_vertex, uv) == 16,
                  "textured_vertex_stream_vertex::uv offset mismatch");
    static_assert(offsetof(textured_vertex_stream_vertex, clip_id) == 24,
                  "textured_vertex_stream_vertex::clip_id offset mismatch");
    static_assert(sizeof(textured_vertex_stream_vertex) == 32,
                  "textured_vertex_stream_vertex must be exactly 32 bytes");

    using textured_vertex_stream_index = u32;

    struct textured_vertex_stream_batch_data
    {
        const textured_vertex_stream_vertex *vertices = nullptr;
        const textured_vertex_stream_index *indices = nullptr;
        u32 vertex_count = 0;
        u32 index_count = 0;
        struct texture_id texture_id = AUIK_INVALID_TEXTURE_ID;
        u32 flags = 0u;
        amal::vec2 offset{0.0f, 0.0f};
    };

    AUIK_EXPORT void create_textured_vertex_stream(draw_stream &stream);

    inline draw_data_id push_textured_vertex_stream_batch(draw_stream *stream,
                                                          const textured_vertex_stream_batch_data &data)
    {
        return push_data_to_stream(stream, const_cast<textured_vertex_stream_batch_data *>(&data));
    }

    inline void push_textured_vertex_stream_batch_list(draw_stream *stream,
                                                       const textured_vertex_stream_batch_data *data, u32 count,
                                                       draw_data_id *out_draw_ids = nullptr)
    {
        push_data_batch_to_stream(stream, data, count, out_draw_ids);
    }

    inline void update_textured_vertex_stream_batch(draw_stream *stream, draw_data_id draw_data_id,
                                                    const textured_vertex_stream_batch_data &data)
    {
        update_data_in_stream(stream, draw_data_id, const_cast<textured_vertex_stream_batch_data *>(&data));
    }

    inline void update_textured_vertex_stream_batch_offset(draw_stream *stream, draw_data_id draw_data_id,
                                                           const amal::vec2 &offset)
    {
        textured_vertex_stream_batch_data data{};
        data.offset = offset;
        update_textured_vertex_stream_batch(stream, draw_data_id, data);
    }

    inline draw_data_id emit_textured_vertex_stream_batch(draw_ctx &ctx, draw_stream *stream, draw_data_id &draw_id,
                                                          const textured_vertex_stream_batch_data &batch,
                                                          const detail::rect_data &rect, bool emit_hit_rect,
                                                          bool offset_only)
    {
        if (offset_only && !(ctx.reason & (draw_reason_flags::record | draw_reason_flags::invalidate)) &&
            draw_id.render_id != AUIK_INVALID_DRAW_DATA_ID)
        {
            textured_vertex_stream_batch_data data{};
            data.offset = batch.offset;
            return emit_context_draw(ctx, stream, draw_id, &data, rect, emit_hit_rect);
        }
        return emit_context_draw(ctx, stream, draw_id, &batch, rect, emit_hit_rect);
    }

    inline void update_textured_vertex_stream_batch_list(draw_stream *stream, const draw_data_id *draw_data_ids,
                                                         const textured_vertex_stream_batch_data *data, u32 count)
    {
        update_data_batch_in_stream(stream, draw_data_ids, data, count);
    }
} // namespace auik
