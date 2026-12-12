#include <acul/cstring.hpp>
#include <acul/hash/hashset.hpp>
#include <auik/auik.hpp>
#include <auik/pipelines.hpp>
#include <auik/post_effects.hpp>
#include <auik/theme.hpp>
#include <auik/widgets/widget.hpp>

namespace auik
{
    namespace
    {
        struct alpha_handler_data
        {
            f32 alpha = 1.0f;
        };

        struct fade_instance_data
        {
            f32 remaining_time = 0.0f;
            f32 duration = 0.0f;
        };

        struct fade_effect_runtime : post_effect_runtime_state<fade_instance_data>
        {
            acul::vector<u32> owner_ids;
            acul::hashset<u32> seen_owners;
        };
        using rotate_effect_runtime = post_effect_runtime_state<rotate_post_runtime_data>;
        using scale_effect_runtime = post_effect_runtime_state<scale_post_runtime_data>;

        struct fade_handler_data
        {
            fade_effect_runtime *runtime = nullptr;
            bool is_fade_in = true;
        };

        struct rotate_handler_data
        {
            rotate_effect_runtime *runtime = nullptr;
        };

        struct scale_handler_data
        {
            scale_effect_runtime *runtime = nullptr;
        };

        static inline u32 scale_packed_alpha(u32 color, f32 factor)
        {
            factor = amal::clamp(factor, 0.0f, 1.0f);
            const u32 alpha = (color >> 24u) & 0xFFu;
            const u32 scaled = static_cast<u32>(static_cast<f32>(alpha) * factor + 0.5f) & 0xFFu;
            return (color & 0x00FFFFFFu) | (scaled << 24u);
        }

        static void apply_alpha_to_quads(quads_instance_data &data, f32 alpha)
        {
            data.background_color = scale_packed_alpha(data.background_color, alpha);
            data.border_color = scale_packed_alpha(data.border_color, alpha);
        }

        static void apply_alpha_to_textures(textures_instance_data &data, f32 alpha)
        {
            data.tint_color = scale_packed_alpha(data.tint_color, alpha);
        }

        static void apply_scale_to_quads(quads_instance_data &data, const scale_post_runtime_data &scale)
        {
            data.rect.size.x *= scale.scale.x;
            data.rect.size.y *= scale.scale.y;
        }

        static void apply_scale_to_textures(textures_instance_data &data, const scale_post_runtime_data &scale)
        {
            data.rect.size.x *= scale.scale.x;
            data.rect.size.y *= scale.scale.y;
        }

        template <class T>
        static void destroy_typed_effect_data(void *effect_data)
        {
            if (!effect_data) return;
            acul::release(static_cast<T *>(effect_data));
        }

        static u32 resolve_post_slot_count()
        {
            auto &ctx = detail::get_context();
            u32 slot_count = 0u;
            for (u32 i = 0; i < ctx.streams.stream_count; ++i)
            {
                const auto &stream = ctx.streams.attached_streams[i];
                if (stream.post_slot_id == 0xFFFFu) continue;
                slot_count = amal::max(slot_count, static_cast<u32>(stream.post_slot_id) + 1u);
            }
            return slot_count;
        }

        static post_effect *create_post_effect_impl()
        {
            const u32 slot_count = resolve_post_slot_count();
            if (slot_count == 0u) return nullptr;
            auto *effect = acul::alloc<post_effect>();
            effect->slot_count = slot_count;
            effect->slots = acul::alloc_n<post_effect_node *>(effect->slot_count);
            for (u32 i = 0; i < effect->slot_count; ++i) effect->slots[i] = nullptr;
            effect->runtime_data = nullptr;
            effect->clear_runtime = nullptr;
            effect->destroy_runtime = nullptr;
            effect->push_instance = nullptr;
            effect->update_instance = nullptr;
            effect->retain_instance = nullptr;
            effect->release_instance = nullptr;
            effect->is_instance_valid = nullptr;
            return effect;
        }

        static bool set_handler_impl(post_effect *effect, const draw_stream *stream, post_effect_node *node)
        {
            if (!effect || !stream || !node) return false;
            if (stream->post_slot_id == 0xFFFFu || stream->post_slot_id >= effect->slot_count) return false;
            post_effect_node *&slot = effect->slots[stream->post_slot_id];
            if (slot)
            {
                if (slot->destroy) slot->destroy(slot->data);
                acul::release(slot);
            }
            slot = node;
            return true;
        }

        static void invalidate_owner_widget(widget *owner)
        {
            if (!owner) return;
            owner->update_draw_commands(draw_reason_flags::external);
            detail::get_context().dirty_flags |= dirty_flags::redraw;
            mark_host_refresh_request();
        }

        template <class runtime>
        static runtime *as_runtime(post_effect *effect)
        {
            return effect ? static_cast<runtime *>(effect->runtime_data) : nullptr;
        }

        template <class R>
        static const R *as_runtime(const post_effect *effect)
        {
            return effect ? static_cast<const R *>(effect->runtime_data) : nullptr;
        }

        template <class R, class P>
        static u32 push_instance_impl(post_effect *effect, class widget *owner, const void *data)
        {
            auto *runtime = as_runtime<R>(effect);
            if (!runtime) return AUIK_INVALID_POST_EFFECT_DATA_ID;

            post_effect_instance_entry<P> entry{};
            entry.owner_id = owner ? owner->id() : 0u;
            entry.ref_count = 1u;
            entry.valid = true;
            if (data) entry.payload = *static_cast<const P *>(data);

            u32 id = 0;
            while (id < runtime->entries.size() && runtime->entries[id].valid) ++id;
            if (id == runtime->entries.size()) runtime->entries.push_back(entry);
            else runtime->entries[id] = entry;
            ++runtime->active_count;
            return id;
        }

        template <class R, class P>
        static void update_instance_impl(post_effect *effect, u32 id, class widget *owner, const void *data)
        {
            auto *runtime = as_runtime<R>(effect);
            if (!runtime || id >= runtime->entries.size()) return;
            auto &entry = runtime->entries[id];
            if (!entry.valid || entry.ref_count == 0u) return;
            if (owner) entry.owner_id = owner->id();
            if (data) entry.payload = *static_cast<const P *>(data);
        }

        template <class R>
        static void retain_instance_impl(post_effect *effect, u32 id)
        {
            auto *runtime = as_runtime<R>(effect);
            if (!runtime || id >= runtime->entries.size()) return;
            auto &entry = runtime->entries[id];
            if (!entry.valid) return;
            ++entry.ref_count;
        }

        template <class R>
        static void release_instance_impl(post_effect *effect, u32 id)
        {
            auto *runtime = as_runtime<R>(effect);
            if (!runtime || id >= runtime->entries.size()) return;
            auto &entry = runtime->entries[id];
            if (!entry.valid) return;
            if (entry.ref_count > 0u) --entry.ref_count;
            if (entry.ref_count > 0u) return;

            if (runtime->active_count > 0u) --runtime->active_count;
            entry = {};
            if (runtime->active_count == 0u)
            {
                if (effect->clear_runtime) effect->clear_runtime(effect->runtime_data);
            }
        }

        template <class R>
        static bool is_instance_valid_impl(const post_effect *effect, u32 id)
        {
            const auto *runtime = as_runtime<R>(effect);
            if (!runtime || id >= runtime->entries.size()) return false;
            const auto &entry = runtime->entries[id];
            return entry.valid && entry.ref_count > 0u;
        }

        static f32 resolve_fade_alpha(const fade_instance_data &entry, bool is_fade_in)
        {
            const f32 duration = entry.duration > 0.0f ? entry.duration : static_cast<f32>(get_max_animation_delay());
            const f32 progress =
                duration > 0.0f ? (1.0f - amal::clamp(entry.remaining_time / duration, 0.0f, 1.0f)) : 1.0f;
            return is_fade_in ? progress : (1.0f - progress);
        }

        static bool has_active_fade_entries(const fade_effect_runtime &runtime)
        {
            if (runtime.active_count == 0u) return false;
            for (const auto &entry : runtime.entries)
            {
                if (!entry.valid || entry.ref_count == 0u) continue;
                if (entry.payload.remaining_time > 0.0f) return true;
            }
            return false;
        }

        static void schedule_fade_tick(post_effect *effect);

        static void tick_fade_effect(post_effect *effect)
        {
            if (!effect || !detail::g_context) return;
            auto *runtime = as_runtime<fade_effect_runtime>(effect);
            if (!runtime) return;

            auto &ctx = detail::get_context();
            detail::update_window_time(ctx.window_ctx);
            const f32 dt = static_cast<f32>(get_max_animation_delay());
            runtime->ticking = false;

            auto &owner_ids = runtime->owner_ids;
            owner_ids.clear();
            auto &seen_owners = runtime->seen_owners;
            seen_owners.clear();
            for (auto &entry : runtime->entries)
            {
                if (!entry.valid || entry.ref_count == 0u) continue;
                const f32 prev_time = entry.payload.remaining_time;
                entry.payload.remaining_time = amal::max(entry.payload.remaining_time - dt, 0.0f);
                if (entry.owner_id != 0u && (prev_time > 0.0f || entry.payload.remaining_time > 0.0f) &&
                    seen_owners.insert(entry.owner_id).second)
                    owner_ids.push_back(entry.owner_id);
            }

            for (u32 owner_id : owner_ids)
            {
                auto it = ctx.id_map.find(owner_id);
                if (it == ctx.id_map.end() || !it->second) continue;
                invalidate_owner_widget(it->second);
            }
            if (has_active_fade_entries(*runtime)) schedule_fade_tick(effect);
        }

        static void schedule_fade_tick(post_effect *effect)
        {
            if (!effect || !detail::g_context) return;
            auto *runtime = as_runtime<fade_effect_runtime>(effect);
            if (!runtime || runtime->ticking) return;
            auto &ctx = detail::get_context();
            detail::update_window_time(ctx.window_ctx);
            runtime->ticking = true;
            const f64 delay = get_max_animation_delay();
            schedule_delayed_host_task(runtime->task_owner_id, ctx.window_ctx->time + delay,
                                       [effect]() { tick_fade_effect(effect); });
        }

        static post_effect_node *make_node(void *data, PFN_post_effect_record record, PFN_post_effect_update update,
                                           PFN_post_effect_destroy destroy,
                                           PFN_post_effect_record_batch record_batch = nullptr,
                                           PFN_post_effect_update_batch update_batch = nullptr)
        {
            auto *node = acul::alloc<post_effect_node>();
            node->data = data;
            node->record = record;
            node->update = update;
            node->record_batch = record_batch;
            node->update_batch = update_batch;
            node->destroy = destroy;
            return node;
        }

        static draw_stream *get_default_stream(u32 default_stream_index)
        {
            auto *defaults = detail::get_context().streams.default_streams;
            ACUL_ASSERT(defaults && "default streams are not initialized");
            return defaults[default_stream_index];
        }

        template <class Handler, class Apply>
        static post_effect_node *make_draw_effect(Handler *handler, Apply apply)
        {
            auto *node = make_node(handler, nullptr, nullptr, &destroy_typed_effect_data<Handler>);
            node->apply = apply;
            return node;
        }

        template <class Runtime, class Post>
        static auto find_entry(Runtime *runtime, const Post *post) -> const typename decltype(runtime->entries)::value_type *
        {
            if (!post || post->id >= runtime->entries.size()) return nullptr;
            const auto &entry = runtime->entries[post->id];
            return entry.valid ? &entry : nullptr;
        }

        static post_effect_node *make_disabled_quads_node()
        {
            auto *data = acul::alloc<alpha_handler_data>();
            data->alpha = 0.5f;
            return make_draw_effect(data, [](void *opaque, void *items, u32 count, const void *) {
                const auto &handler = *static_cast<const alpha_handler_data *>(opaque);
                auto *values = static_cast<quads_instance_data *>(items);
                for (u32 i = 0; i < count; ++i) apply_alpha_to_quads(values[i], handler.alpha);
            });
        }

        static post_effect_node *make_disabled_textures_node()
        {
            auto *data = acul::alloc<alpha_handler_data>();
            data->alpha = 0.5f;
            return make_draw_effect(data, [](void *opaque, void *items, u32 count, const void *) {
                const auto &handler = *static_cast<const alpha_handler_data *>(opaque);
                auto *values = static_cast<textures_instance_data *>(items);
                for (u32 i = 0; i < count; ++i) apply_alpha_to_textures(values[i], handler.alpha);
            });
        }

        static post_effect_node *make_disabled_vertex_node()
        {
            auto *data = acul::alloc<alpha_handler_data>();
            data->alpha = 0.5f;
            return make_draw_effect(data, [](void *opaque, void *items, u32 count, const void *) {
                const auto &handler = *static_cast<const alpha_handler_data *>(opaque);
                auto *values = static_cast<vertex_stream_vertex *>(items);
                for (u32 i = 0; i < count; ++i) values[i].color = scale_packed_alpha(values[i].color, handler.alpha);
            });
        }

        static post_effect_node *make_rotate_vertex_node(post_effect *effect)
        {
            auto *data = acul::alloc<rotate_handler_data>();
            data->runtime = as_runtime<rotate_effect_runtime>(effect);
            return make_draw_effect(data, [](void *opaque, void *items, u32 count, const void *post) {
                const auto &handler = *static_cast<const rotate_handler_data *>(opaque);
                const auto *entry = find_entry(handler.runtime, static_cast<const rotate_post_data *>(post));
                if (!entry) return;
                auto *values = static_cast<vertex_stream_vertex *>(items);
                const auto &rotate = entry->payload;
                const f32 c = amal::cos(rotate.angle), s = amal::sin(rotate.angle);
                for (u32 i = 0; i < count; ++i)
                {
                    const auto local = values[i].position - rotate.center;
                    values[i].position = {rotate.center.x + local.x * c - local.y * s,
                                          rotate.center.y + local.x * s + local.y * c};
                }
            });
        }

        static post_effect_node *make_rotate_textured_vertex_node(post_effect *effect)
        {
            auto *data = acul::alloc<rotate_handler_data>();
            data->runtime = as_runtime<rotate_effect_runtime>(effect);
            return make_draw_effect(data, [](void *opaque, void *items, u32 count, const void *post) {
                const auto &handler = *static_cast<const rotate_handler_data *>(opaque);
                const auto *entry = find_entry(handler.runtime, static_cast<const rotate_post_data *>(post));
                if (!entry) return;
                auto *values = static_cast<textured_vertex_stream_vertex *>(items);
                const auto &rotate = entry->payload;
                const f32 c = amal::cos(rotate.angle), s = amal::sin(rotate.angle);
                for (u32 i = 0; i < count; ++i)
                {
                    const auto local = values[i].position - rotate.center;
                    values[i].position = {rotate.center.x + local.x * c - local.y * s,
                                          rotate.center.y + local.x * s + local.y * c};
                }
            });
        }

        static post_effect_node *make_scale_quads_node(post_effect *effect)
        {
            auto *data = acul::alloc<scale_handler_data>();
            data->runtime = as_runtime<scale_effect_runtime>(effect);
            return make_draw_effect(data, [](void *opaque, void *items, u32 count, const void *post) {
                const auto &handler = *static_cast<const scale_handler_data *>(opaque);
                const auto *entry = find_entry(handler.runtime, static_cast<const scale_post_data *>(post));
                if (!entry) return;
                auto *values = static_cast<quads_instance_data *>(items);
                for (u32 i = 0; i < count; ++i) apply_scale_to_quads(values[i], entry->payload);
            });
        }

        static post_effect_node *make_scale_textures_node(post_effect *effect)
        {
            auto *data = acul::alloc<scale_handler_data>();
            data->runtime = as_runtime<scale_effect_runtime>(effect);
            return make_draw_effect(data, [](void *opaque, void *items, u32 count, const void *post) {
                const auto &handler = *static_cast<const scale_handler_data *>(opaque);
                const auto *entry = find_entry(handler.runtime, static_cast<const scale_post_data *>(post));
                if (!entry) return;
                auto *values = static_cast<textures_instance_data *>(items);
                for (u32 i = 0; i < count; ++i) apply_scale_to_textures(values[i], entry->payload);
            });
        }

        static post_effect_node *make_fade_quads_node(post_effect *effect, bool is_fade_in)
        {
            auto *data = acul::alloc<fade_handler_data>();
            data->runtime = as_runtime<fade_effect_runtime>(effect);
            data->is_fade_in = is_fade_in;
            return make_draw_effect(data, [](void *opaque, void *items, u32 count, const void *post) {
                const auto &handler = *static_cast<const fade_handler_data *>(opaque);
                const auto *entry = find_entry(handler.runtime, static_cast<const fade_post_data *>(post));
                if (!entry) return;
                auto *values = static_cast<quads_instance_data *>(items);
                const f32 alpha = resolve_fade_alpha(entry->payload, handler.is_fade_in);
                for (u32 i = 0; i < count; ++i) apply_alpha_to_quads(values[i], alpha);
            });
        }

        static post_effect_node *make_fade_textures_node(post_effect *effect, bool is_fade_in)
        {
            auto *data = acul::alloc<fade_handler_data>();
            data->runtime = as_runtime<fade_effect_runtime>(effect);
            data->is_fade_in = is_fade_in;
            return make_draw_effect(data, [](void *opaque, void *items, u32 count, const void *post) {
                const auto &handler = *static_cast<const fade_handler_data *>(opaque);
                const auto *entry = find_entry(handler.runtime, static_cast<const fade_post_data *>(post));
                if (!entry) return;
                auto *values = static_cast<textures_instance_data *>(items);
                const f32 alpha = resolve_fade_alpha(entry->payload, handler.is_fade_in);
                for (u32 i = 0; i < count; ++i) apply_alpha_to_textures(values[i], alpha);
            });
        }

        static post_effect_node *make_fade_vertex_node(post_effect *effect, bool is_fade_in)
        {
            auto *data = acul::alloc<fade_handler_data>();
            data->runtime = as_runtime<fade_effect_runtime>(effect);
            data->is_fade_in = is_fade_in;
            return make_draw_effect(data, [](void *opaque, void *items, u32 count, const void *post) {
                const auto &handler = *static_cast<const fade_handler_data *>(opaque);
                const auto *entry = find_entry(handler.runtime, static_cast<const fade_post_data *>(post));
                if (!entry) return;
                auto *values = static_cast<vertex_stream_vertex *>(items);
                const f32 alpha = resolve_fade_alpha(entry->payload, handler.is_fade_in);
                for (u32 i = 0; i < count; ++i) values[i].color = scale_packed_alpha(values[i].color, alpha);
            });
        }

        static post_effect *get_post_effect_by_index(size_t index)
        {
            auto &effects = detail::get_context().post_effects;
            if (index >= effects.size()) return nullptr;
            return effects[index];
        }

        static void set_default_post_effect_by_index(size_t index, post_effect *effect)
        {
            auto &effects = detail::get_context().post_effects;
            effects[index] = effect;
        }
    } // namespace

    u32 get_default_post_effects_count() { return AUIK_POST_EFFECT_COUNT; }
    u32 get_post_effects_count() { return static_cast<u32>(detail::get_context().post_effects.size()); }
    post_effect *create_post_effect() { return create_post_effect_impl(); }

    post_effect_node *create_post_effect_node(void *data, PFN_post_effect_record record, PFN_post_effect_update update,
                                              PFN_post_effect_destroy destroy,
                                              PFN_post_effect_record_batch record_batch,
                                              PFN_post_effect_update_batch update_batch)
    {
        return make_node(data, record, update, destroy, record_batch, update_batch);
    }

    u32 push_post_effect_instance(post_effect *effect, class widget *owner, const void *data)
    {
        return (effect && effect->push_instance) ? effect->push_instance(effect, owner, data)
                                                 : AUIK_INVALID_POST_EFFECT_DATA_ID;
    }

    void update_post_effect_instance(post_effect *effect, u32 id, class widget *owner, const void *data)
    {
        if (effect && effect->update_instance) effect->update_instance(effect, id, owner, data);
    }

    void retain_post_effect_instance(post_effect *effect, u32 id)
    {
        if (effect && effect->retain_instance) effect->retain_instance(effect, id);
    }

    void release_post_effect_instance(post_effect *effect, u32 id)
    {
        if (effect && effect->release_instance) effect->release_instance(effect, id);
    }

    bool is_post_effect_instance_valid(const post_effect *effect, u32 id)
    {
        return (effect && effect->is_instance_valid) ? effect->is_instance_valid(effect, id) : false;
    }

    bool add_post_effect_handler(post_effect *effect, draw_stream *stream, post_effect_node *node)
    {
        return set_handler_impl(effect, stream, node);
    }

    u32 add_post_effect(post_effect *effect)
    {
        if (!effect) return AUIK_INVALID_POST_EFFECT_DATA_ID;
        auto &effects = detail::get_context().post_effects;
        effects.push_back(effect);
        return static_cast<u32>(effects.size() - 1u);
    }

    post_effect *get_post_effect(u32 index) { return get_post_effect_by_index(index); }

    void create_default_post_effects()
    {
        auto &effects = detail::get_context().post_effects;
        effects.resize(AUIK_POST_EFFECT_COUNT);
        set_default_post_effect_by_index(AUIK_POST_EFFECT_DISABLED, create_default_disabled_post_effect());
        set_default_post_effect_by_index(AUIK_POST_EFFECT_FADE_IN, create_default_fade_in_post_effect());
        set_default_post_effect_by_index(AUIK_POST_EFFECT_FADE_OUT, create_default_fade_out_post_effect());
        set_default_post_effect_by_index(AUIK_POST_EFFECT_ROTATE, create_default_rotate_post_effect());
        set_default_post_effect_by_index(AUIK_POST_EFFECT_SCALE, create_default_scale_post_effect());
    }

    post_effect *create_default_disabled_post_effect()
    {
        auto *effect = create_post_effect_impl();
        if (!effect) return nullptr;
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_QUAD_STREAM), make_disabled_quads_node());
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_OVERLAY_QUADS_STREAM), make_disabled_quads_node());
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_TEXTURED_QUADS_STREAM), make_disabled_textures_node());
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_VERTEX_STREAM), make_disabled_vertex_node());
        return effect;
    }

    post_effect *create_default_rotate_post_effect()
    {
        auto *effect = create_post_effect_impl();
        if (!effect) return nullptr;
        auto *runtime = acul::alloc<rotate_effect_runtime>();
        effect->runtime_data = runtime;
        effect->clear_runtime = [](void *runtime_data) {
            auto *rotate_runtime = static_cast<rotate_effect_runtime *>(runtime_data);
            if (!rotate_runtime) return;
            rotate_runtime->clear_entries();
            rotate_runtime->ticking = false;
        };
        effect->destroy_runtime = [](void *runtime_data) {
            auto *rotate_runtime = static_cast<rotate_effect_runtime *>(runtime_data);
            if (!rotate_runtime) return;
            acul::release(rotate_runtime);
        };
        effect->push_instance = &push_instance_impl<rotate_effect_runtime, rotate_post_runtime_data>;
        effect->update_instance = &update_instance_impl<rotate_effect_runtime, rotate_post_runtime_data>;
        effect->retain_instance = &retain_instance_impl<rotate_effect_runtime>;
        effect->release_instance = &release_instance_impl<rotate_effect_runtime>;
        effect->is_instance_valid = &is_instance_valid_impl<rotate_effect_runtime>;
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_VERTEX_STREAM), make_rotate_vertex_node(effect));
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_TEXTURED_VERTEX_STREAM),
                         make_rotate_textured_vertex_node(effect));
        return effect;
    }

    post_effect *get_disabled_post_effect() { return get_post_effect_by_index(AUIK_POST_EFFECT_DISABLED); }

    u32 create_rotate_post_effect_data(post_effect *effect, class widget *owner)
    {
        return push_instance_impl<rotate_effect_runtime, rotate_post_runtime_data>(effect, owner, nullptr);
    }

    rotate_post_runtime_data *get_rotate_post_effect_data(post_effect *effect, u32 id)
    {
        auto *runtime = as_runtime<rotate_effect_runtime>(effect);
        if (!runtime || id >= runtime->entries.size()) return nullptr;
        auto &entry = runtime->entries[id];
        if (!entry.valid || entry.ref_count == 0u) return nullptr;
        return &entry.payload;
    }

    const rotate_post_runtime_data *get_rotate_post_effect_data(const post_effect *effect, u32 id)
    {
        const auto *runtime = as_runtime<rotate_effect_runtime>(effect);
        if (!runtime || id >= runtime->entries.size()) return nullptr;
        const auto &entry = runtime->entries[id];
        if (!entry.valid || entry.ref_count == 0u) return nullptr;
        return &entry.payload;
    }

    void retain_rotate_post_effect_data(post_effect *effect, u32 id)
    {
        retain_instance_impl<rotate_effect_runtime>(effect, id);
    }

    void release_rotate_post_effect_data(post_effect *effect, u32 id)
    {
        release_instance_impl<rotate_effect_runtime>(effect, id);
    }

    bool is_rotate_post_effect_data_valid(post_effect *effect, u32 id)
    {
        return is_instance_valid_impl<rotate_effect_runtime>(effect, id);
    }

    post_effect *create_default_scale_post_effect()
    {
        auto *effect = create_post_effect_impl();
        if (!effect) return nullptr;
        auto *runtime = acul::alloc<scale_effect_runtime>();
        effect->runtime_data = runtime;
        effect->clear_runtime = [](void *runtime_data) {
            auto *scale_runtime = static_cast<scale_effect_runtime *>(runtime_data);
            if (!scale_runtime) return;
            scale_runtime->clear_entries();
            scale_runtime->ticking = false;
        };
        effect->destroy_runtime = [](void *runtime_data) {
            auto *scale_runtime = static_cast<scale_effect_runtime *>(runtime_data);
            if (!scale_runtime) return;
            acul::release(scale_runtime);
        };
        effect->push_instance = &push_instance_impl<scale_effect_runtime, scale_post_runtime_data>;
        effect->update_instance = &update_instance_impl<scale_effect_runtime, scale_post_runtime_data>;
        effect->retain_instance = &retain_instance_impl<scale_effect_runtime>;
        effect->release_instance = &release_instance_impl<scale_effect_runtime>;
        effect->is_instance_valid = &is_instance_valid_impl<scale_effect_runtime>;
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_QUAD_STREAM), make_scale_quads_node(effect));
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_OVERLAY_QUADS_STREAM), make_scale_quads_node(effect));
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_TEXTURED_QUADS_STREAM),
                         make_scale_textures_node(effect));
        return effect;
    }

    u32 create_scale_post_effect_data(post_effect *effect, class widget *owner)
    {
        return push_instance_impl<scale_effect_runtime, scale_post_runtime_data>(effect, owner, nullptr);
    }

    scale_post_runtime_data *get_scale_post_effect_data(post_effect *effect, u32 id)
    {
        auto *runtime = as_runtime<scale_effect_runtime>(effect);
        if (!runtime || id >= runtime->entries.size()) return nullptr;
        auto &entry = runtime->entries[id];
        if (!entry.valid || entry.ref_count == 0u) return nullptr;
        return &entry.payload;
    }

    const scale_post_runtime_data *get_scale_post_effect_data(const post_effect *effect, u32 id)
    {
        const auto *runtime = as_runtime<scale_effect_runtime>(effect);
        if (!runtime || id >= runtime->entries.size()) return nullptr;
        const auto &entry = runtime->entries[id];
        if (!entry.valid || entry.ref_count == 0u) return nullptr;
        return &entry.payload;
    }

    void retain_scale_post_effect_data(post_effect *effect, u32 id)
    {
        retain_instance_impl<scale_effect_runtime>(effect, id);
    }

    void release_scale_post_effect_data(post_effect *effect, u32 id)
    {
        release_instance_impl<scale_effect_runtime>(effect, id);
    }

    bool is_scale_post_effect_data_valid(post_effect *effect, u32 id)
    {
        return is_instance_valid_impl<scale_effect_runtime>(effect, id);
    }

    post_effect *create_default_fade_in_post_effect()
    {
        auto *effect = create_post_effect_impl();
        if (!effect) return nullptr;

        auto *runtime = acul::alloc<fade_effect_runtime>();
        runtime->task_owner_id = reinterpret_cast<u64>(effect);
        effect->runtime_data = runtime;
        effect->clear_runtime = [](void *runtime_data) {
            auto *fade_runtime = static_cast<fade_effect_runtime *>(runtime_data);
            if (!fade_runtime) return;
            fade_runtime->clear_entries();
            fade_runtime->ticking = false;
            cancel_delayed_tasks(fade_runtime->task_owner_id);
        };
        effect->destroy_runtime = [](void *runtime_data) {
            auto *fade_runtime = static_cast<fade_effect_runtime *>(runtime_data);
            if (!fade_runtime) return;
            cancel_delayed_tasks(fade_runtime->task_owner_id);
            acul::release(fade_runtime);
        };
        effect->push_instance = [](post_effect *effect, class widget *owner, const void *data) {
            const f32 duration = data ? *static_cast<const f32 *>(data) : 0.0f;
            fade_instance_data payload{};
            payload.remaining_time = amal::max(duration, 0.0f);
            payload.duration = amal::max(duration, 0.0f);
            const u32 id = push_instance_impl<fade_effect_runtime, fade_instance_data>(effect, owner, &payload);
            if (id != AUIK_INVALID_POST_EFFECT_DATA_ID && payload.remaining_time > 0.0f) schedule_fade_tick(effect);
            return id;
        };
        effect->update_instance = [](post_effect *effect, u32 id, class widget *owner, const void *data) {
            const f32 duration = data ? *static_cast<const f32 *>(data) : 0.0f;
            fade_instance_data payload{};
            payload.remaining_time = amal::max(duration, 0.0f);
            payload.duration = amal::max(duration, 0.0f);
            update_instance_impl<fade_effect_runtime, fade_instance_data>(effect, id, owner, &payload);
            if (payload.remaining_time > 0.0f) schedule_fade_tick(effect);
        };
        effect->retain_instance = &retain_instance_impl<fade_effect_runtime>;
        effect->release_instance = &release_instance_impl<fade_effect_runtime>;
        effect->is_instance_valid = &is_instance_valid_impl<fade_effect_runtime>;
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_QUAD_STREAM), make_fade_quads_node(effect, true));
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_OVERLAY_QUADS_STREAM),
                         make_fade_quads_node(effect, true));
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_TEXTURED_QUADS_STREAM),
                         make_fade_textures_node(effect, true));
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_VERTEX_STREAM), make_fade_vertex_node(effect, true));
        return effect;
    }

    post_effect *create_default_fade_out_post_effect()
    {
        auto *effect = create_post_effect_impl();
        if (!effect) return nullptr;

        auto *runtime = acul::alloc<fade_effect_runtime>();
        runtime->task_owner_id = reinterpret_cast<u64>(effect);
        effect->runtime_data = runtime;
        effect->clear_runtime = [](void *runtime_data) {
            auto *fade_runtime = static_cast<fade_effect_runtime *>(runtime_data);
            if (!fade_runtime) return;
            fade_runtime->clear_entries();
            fade_runtime->ticking = false;
            cancel_delayed_tasks(fade_runtime->task_owner_id);
        };
        effect->destroy_runtime = [](void *runtime_data) {
            auto *fade_runtime = static_cast<fade_effect_runtime *>(runtime_data);
            if (!fade_runtime) return;
            cancel_delayed_tasks(fade_runtime->task_owner_id);
            acul::release(fade_runtime);
        };
        effect->push_instance = [](post_effect *effect, class widget *owner, const void *data) {
            const f32 duration = data ? *static_cast<const f32 *>(data) : 0.0f;
            fade_instance_data payload{};
            payload.remaining_time = amal::max(duration, 0.0f);
            payload.duration = amal::max(duration, 0.0f);
            const u32 id = push_instance_impl<fade_effect_runtime, fade_instance_data>(effect, owner, &payload);
            if (id != AUIK_INVALID_POST_EFFECT_DATA_ID && payload.remaining_time > 0.0f) schedule_fade_tick(effect);
            return id;
        };
        effect->update_instance = [](post_effect *effect, u32 id, class widget *owner, const void *data) {
            const f32 duration = data ? *static_cast<const f32 *>(data) : 0.0f;
            fade_instance_data payload{};
            payload.remaining_time = amal::max(duration, 0.0f);
            payload.duration = amal::max(duration, 0.0f);
            update_instance_impl<fade_effect_runtime, fade_instance_data>(effect, id, owner, &payload);
            if (payload.remaining_time > 0.0f) schedule_fade_tick(effect);
        };
        effect->retain_instance = &retain_instance_impl<fade_effect_runtime>;
        effect->release_instance = &release_instance_impl<fade_effect_runtime>;
        effect->is_instance_valid = &is_instance_valid_impl<fade_effect_runtime>;
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_QUAD_STREAM), make_fade_quads_node(effect, false));
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_OVERLAY_QUADS_STREAM),
                         make_fade_quads_node(effect, false));
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_TEXTURED_QUADS_STREAM),
                         make_fade_textures_node(effect, false));
        set_handler_impl(effect, get_default_stream(AUIK_PRIMARY_VERTEX_STREAM), make_fade_vertex_node(effect, false));
        return effect;
    }

    post_effect *get_fade_in_post_effect() { return get_post_effect_by_index(AUIK_POST_EFFECT_FADE_IN); }
    post_effect *get_fade_out_post_effect() { return get_post_effect_by_index(AUIK_POST_EFFECT_FADE_OUT); }
    post_effect *get_rotate_post_effect() { return get_post_effect_by_index(AUIK_POST_EFFECT_ROTATE); }
    post_effect *get_scale_post_effect() { return get_post_effect_by_index(AUIK_POST_EFFECT_SCALE); }

    u32 create_fade_post_effect_data(post_effect *effect, class widget *owner, f32 duration_sec)
    {
        return push_post_effect_instance(effect, owner, &duration_sec);
    }

    void retain_fade_post_effect_data(post_effect *effect, u32 id) { retain_post_effect_instance(effect, id); }
    void release_fade_post_effect_data(post_effect *effect, u32 id) { release_post_effect_instance(effect, id); }
    bool is_fade_post_effect_data_valid(post_effect *effect, u32 id)
    {
        return is_post_effect_instance_valid(effect, id);
    }
    void reset_fade_post_effect_data(post_effect *effect, u32 id, class widget *owner, f32 duration_sec)
    {
        update_post_effect_instance(effect, id, owner, &duration_sec);
    }

    post_fx_chain *add_post_effect_to_widget(class widget *widget, post_effect *effect, const void *instance_data,
                                             const void *post_data)
    {
        if (!widget || !effect) return nullptr;
        auto *chain = widget->add_post_effect(effect, instance_data, post_data);
        if (chain) invalidate_owner_widget(widget);
        return chain;
    }

    bool remove_post_effect_from_widget(class widget *widget, post_fx_chain *chain)
    {
        if (!widget || !chain) return false;
        const bool removed = widget->remove_post_effect(chain);
        if (removed) invalidate_owner_widget(widget);
        return removed;
    }
} // namespace auik
