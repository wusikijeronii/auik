#pragma once

#include <auik/pipelines.hpp>

namespace auik::detail
{
    struct gradient_rect_vertex_data
    {
        acul::vector<vertex_stream_vertex> vertices;
        acul::vector<vertex_stream_index> indices;
        vertex_stream_batch_data batch{};
        bool offset_dirty = false;

        void clear()
        {
            vertices.clear();
            indices.clear();
            batch = {};
            offset_dirty = false;
        }

        void sync_batch()
        {
            batch.vertices = vertices.empty() ? nullptr : vertices.data();
            batch.indices = indices.empty() ? nullptr : indices.data();
            batch.vertex_count = static_cast<u32>(vertices.size());
            batch.index_count = static_cast<u32>(indices.size());
        }

        void translate(const amal::vec2 &delta)
        {
            if (delta.x == 0.0f && delta.y == 0.0f) return;
            batch.offset += delta;
            offset_dirty = true;
        }
    };

    inline amal::vec4 sample_gradient_color(const amal::vec4 *colors, u32 count, f32 t)
    {
        if (count == 0u) return amal::vec4{1.0f};
        ACUL_ASSERT(colors && "colors is null");
        if (count == 1u) return colors[0];

        const f32 clamped_t = amal::clamp(t, 0.0f, 1.0f);
        const f32 scaled = clamped_t * static_cast<f32>(count - 1u);
        const u32 left_index = static_cast<u32>(scaled);
        if (left_index >= count - 1u) return colors[count - 1u];

        const u32 right_index = left_index + 1u;
        const f32 local_t = scaled - static_cast<f32>(left_index);
        const amal::vec4 &a = colors[left_index];
        const amal::vec4 &b = colors[right_index];
        return {a.x + (b.x - a.x) * local_t, a.y + (b.y - a.y) * local_t, a.z + (b.z - a.z) * local_t,
                a.w + (b.w - a.w) * local_t};
    }

    bool build_gradient_rect_vertex_data(gradient_rect_vertex_data &vertex_data, const amal::rect &rect, f32 z_order,
                                         u16 clip_id, const amal::vec4 *colors, u32 color_count, f32 rounding = 0.0f,
                                         u32 corner_mask = 0xFu, f32 fringe_width = 1.0f);
} // namespace auik::detail
