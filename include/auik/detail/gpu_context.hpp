#pragma once

#include <amal/vector.hpp>
#include "events.hpp"
#include "fwd.hpp"
#include "ids.hpp"

namespace auik::detail
{
    using PFN_destroy_gpu_context = void (*)(gpu_context *);
    using PFN_push_clip_rect = u16 (*)(gpu_context *, const amal::vec4 &);
    using PFN_reset_clip_rects = void (*)(gpu_context *);
    using PFN_update_clip_rect = void (*)(gpu_context *, u16, const amal::vec4 &);
    using PFN_clip_rect = amal::vec4 *(*)(gpu_context *, u16);
    using PFN_copy_rects_frame = void (*)(gpu_context *, u32, u32);
    using PFN_clear_clip_rects_reallocated = void (*)(gpu_context *, u32);
    using PFN_push_hit_rect = u32 (*)(gpu_context *, const rect_data &);
    using PFN_update_hit_rect = void (*)(gpu_context *, u32, const rect_data &);
    using PFN_clear_hit_rects = void (*)(gpu_context *);
    using PFN_update_hover_id = void (*)(gpu_context *, void *);
    using PFN_create_gpu_resources = bool (*)(gpu_context *);

    struct atlas_texture_resource
    {
        void *handle = nullptr;
        struct texture_id texture_id = AUIK_INVALID_TEXTURE_ID;
        u32 width = 0;
        u32 height = 0;
    };
    struct image_texture_resource
    {
        void *handle = nullptr;
        struct texture_id texture_id = AUIK_INVALID_TEXTURE_ID;
        u32 width = 0;
        u32 height = 0;
    };
    using PFN_create_atlas_texture = bool (*)(gpu_context *, atlas_texture_resource *, const umbf::image2d &);
    using PFN_destroy_atlas_texture = void (*)(gpu_context *, atlas_texture_resource *);
    using PFN_upload_atlas_texture = bool (*)(gpu_context *, atlas_texture_resource *, const umbf::image2d &, u32, u32,
                                              i32, i32);
    using PFN_create_image_texture = bool (*)(gpu_context *, image_texture_resource *, const umbf::image2d &);
    using PFN_destroy_image_texture = void (*)(gpu_context *, image_texture_resource *);

    using PFN_push_data_to_stream = draw_data_id (*)(draw_stream *, const void *, u32);
    using PFN_push_data_batch_to_stream = void (*)(draw_stream *, const void *, u32, draw_data_id *, u32);
    using PFN_update_stream_data = void (*)(draw_stream *, draw_data_id, const void *, u32);
    using PFN_update_stream_data_batch = void (*)(draw_stream *, const draw_data_id *, const void *, u32, u32);
    using PFN_invalidate_stream_data = void (*)(draw_stream *, draw_data_id, u32);
    using PFN_clear_stream = void (*)(draw_stream *, u32);
    using PFN_copy_stream_frame_data = void (*)(draw_stream *, u32, u32);
    using PFN_sync_stream_cache = bool (*)(draw_stream *, void *, gpu_context *, u32);
    using PFN_render_stream = void (*)(draw_stream *, void *, gpu_context *, u32);
    using PFN_create_stream_gpu_data = void *(*)(u32, gpu_context *);
    using PFN_destroy_stream_gpu_data = void (*)(draw_stream *);

    struct stream_gpu_dispatch
    {
        PFN_push_data_to_stream push_data_to_stream = nullptr;
        PFN_push_data_batch_to_stream push_data_batch_to_stream = nullptr;
        PFN_update_stream_data update_stream_data = nullptr;
        PFN_update_stream_data_batch update_stream_data_batch = nullptr;
        PFN_invalidate_stream_data invalidate_stream_data = nullptr;
        PFN_clear_stream clear_stream = nullptr;
        PFN_copy_stream_frame_data copy_stream_frame_data = nullptr;
        PFN_sync_stream_cache sync_stream_cache = nullptr;
        PFN_render_stream render_stream = nullptr;
        PFN_create_stream_gpu_data create_stream_gpu_data = nullptr;
        PFN_destroy_stream_gpu_data destroy_stream_gpu_data = nullptr;
    };

    struct gpu_context
    {
        PFN_create_gpu_resources create_resources = nullptr;
        PFN_destroy_gpu_context destroy_context = nullptr;
        PFN_push_clip_rect push_clip_rect = nullptr;
        PFN_reset_clip_rects reset_clip_rects = nullptr;
        PFN_update_clip_rect update_clip_rect = nullptr;
        PFN_clip_rect get_clip_rect = nullptr;
        PFN_copy_rects_frame copy_clip_rects_frame = nullptr;
        PFN_clear_clip_rects_reallocated clear_clip_rects_reallocated = nullptr;
        PFN_push_hit_rect push_hit_rect = nullptr;
        PFN_update_hit_rect update_hit_rect = nullptr;
        PFN_clear_hit_rects clear_hit_rects = nullptr;
        PFN_copy_rects_frame copy_hit_rects_frame = nullptr;
        PFN_update_hover_id update_hover_id = nullptr;
        PFN_create_atlas_texture create_atlas_texture = nullptr;
        PFN_destroy_atlas_texture destroy_atlas_texture = nullptr;
        PFN_upload_atlas_texture upload_atlas_texture = nullptr;
        PFN_create_image_texture create_image_texture = nullptr;
        PFN_destroy_image_texture destroy_image_texture = nullptr;
        stream_gpu_dispatch quads{};
        stream_gpu_dispatch textures{};
        stream_gpu_dispatch vertex_stream{};
        stream_gpu_dispatch textured_vertex_stream{};
    };

    inline u32 push_hit_rect(struct gpu_context *gpu_context, const rect_data &rect)
    {
        return gpu_context->push_hit_rect(gpu_context, rect);
    }

    inline void update_hit_rect(struct gpu_context *gpu_context, u32 id, const rect_data &rect)
    {
        gpu_context->update_hit_rect(gpu_context, id, rect);
    }

    inline void update_hover_id(struct gpu_context *gpu_context, void *sync_ctx)
    {
        gpu_context->update_hover_id(gpu_context, sync_ctx);
    }

    inline bool create_gpu_resources(struct gpu_context *gpu_context)
    {
        return gpu_context->create_resources(gpu_context);
    }

    inline bool create_atlas_texture(struct gpu_context *gpu_context, atlas_texture_resource *resource,
                                     const umbf::image2d &image)
    {
        ACUL_ASSERT(gpu_context && gpu_context->create_atlas_texture);
        return gpu_context->create_atlas_texture(gpu_context, resource, image);
    }

    inline void destroy_atlas_texture(struct gpu_context *gpu_context, atlas_texture_resource *resource)
    {
        if (!resource || !gpu_context->destroy_atlas_texture) return;
        gpu_context->destroy_atlas_texture(gpu_context, resource);
    }

    inline bool upload_atlas_texture(struct gpu_context *gpu_context, atlas_texture_resource *resource,
                                     const umbf::image2d &image, u32 width, u32 height, i32 x, i32 y)
    {
        ACUL_ASSERT(gpu_context && gpu_context->upload_atlas_texture);
        return gpu_context->upload_atlas_texture(gpu_context, resource, image, width, height, x, y);
    }

    inline bool create_image_texture(struct gpu_context *gpu_context, image_texture_resource *resource,
                                     const umbf::image2d &image)
    {
        ACUL_ASSERT(gpu_context && gpu_context->create_image_texture);
        return gpu_context->create_image_texture(gpu_context, resource, image);
    }

    inline void destroy_image_texture(struct gpu_context *gpu_context, image_texture_resource *resource)
    {
        if (!resource || !gpu_context->destroy_image_texture) return;
        gpu_context->destroy_image_texture(gpu_context, resource);
    }

    inline void destroy_gpu_context(struct gpu_context *gpu_context)
    {
        if (gpu_context) gpu_context->destroy_context(gpu_context);
    }

    inline void copy_clip_rects_frame(struct gpu_context *gpu_context, u32 frame_id, u32 master_id)
    {
        ACUL_ASSERT(gpu_context && gpu_context->copy_clip_rects_frame);
        gpu_context->copy_clip_rects_frame(gpu_context, frame_id, master_id);
    }

    inline void copy_hit_rects_frame(struct gpu_context *gpu_context, u32 frame_id, u32 master_id)
    {
        ACUL_ASSERT(gpu_context && gpu_context->copy_hit_rects_frame);
        gpu_context->copy_hit_rects_frame(gpu_context, frame_id, master_id);
    }
} // namespace auik::detail
