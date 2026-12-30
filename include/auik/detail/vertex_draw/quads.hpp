#pragma once
#include <amal/trigonometric.hpp>
#include "lines.hpp"

namespace auik::detail
{
    // The border grows outwards from the content quad. Adjacent edges share their corner vertices.
    inline void append_bordered_quad(acul::vector<vertex_stream_vertex> &vertices, acul::vector<u32> &indices,
                                     amal::vec2 center, amal::vec2 half, amal::vec2 axis, f32 width, f32 depth,
                                     u32 fill, u32 stroke, u16 clip)
    {
        constexpr amal::vec2 signs[] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
        const amal::vec2 normal{-axis.y, axis.x};
        const u32 base = u32(vertices.size());
        for (const auto sign : signs)
        {
            const auto corner = center + axis * (sign.x * half.x) + normal * (sign.y * half.y);
            const auto outward = axis * sign.x + normal * sign.y;
            append_vertex(vertices, corner, depth, fill, clip);
            append_vertex(vertices, corner, depth, stroke, clip);
            append_vertex(vertices, corner + outward * width, depth, stroke, clip);
            append_vertex(vertices, corner + outward * (width + 1.f), depth, stroke & 0x00ffffffu, clip);
        }
        for (u32 i : {0u, 4u, 8u, 0u, 8u, 12u}) indices.push_back(base + i);
        for (u32 i = 0; i < 4; ++i)
        {
            const u32 a = base + 4 * i, b = base + 4 * ((i + 1) % 4);
            for (u32 j : {1u, 2u})
                for (u32 index : {a, a + 1, b, a + 1, b + 1, b}) indices.push_back(index + j);
        }
    }

    // Local X axis is a unit vector. Each perimeter sample has an opaque and a transparent vertex.
    inline void append_rounded_quad(acul::vector<vertex_stream_vertex> &vertices, acul::vector<u32> &indices,
                                    amal::vec2 center, amal::vec2 half, amal::vec2 axis, f32 radius, f32 depth,
                                    u32 color, u16 clip)
    {
        const auto rotate = [axis](amal::vec2 p) { return axis * p.x + amal::vec2{-axis.y, axis.x} * p.y; };
        radius = amal::clamp(radius, 0.f, amal::min(half.x, half.y));
        constexpr u32 steps = 5, count = 4 * (steps + 1);
        const u32 base = static_cast<u32>(vertices.size());
        append_vertex(vertices, center, depth, color, clip);
        for (u32 i = 0; i < count; ++i)
        {
            const u32 corner = i / (steps + 1);
            const f32 angle = (corner + f32(i % (steps + 1)) / steps) * amal::pi<f32>() * .5f;
            const amal::vec2 dir = rotate({amal::cos(angle), amal::sin(angle)});
            const amal::vec2 sign{corner == 0 || corner == 3 ? 1.f : -1.f, corner < 2 ? 1.f : -1.f};
            const auto p = center + rotate(sign * (half - amal::vec2{radius})) + dir * radius;
            append_vertex(vertices, p, depth, color, clip);
            append_vertex(vertices, p + dir, depth, color & 0x00ffffffu, clip);
            const u32 a = base + 1 + i * 2, b = base + 1 + ((i + 1) % count) * 2;
            for (u32 index : {base, a, b, a, a + 1, b, b, a + 1, b + 1}) indices.push_back(index);
        }
    }
} // namespace auik::detail
