#pragma once

#include <amal/vector.hpp>
#include "draw.hpp"

#define AUIK_POST_EFFECT_DISABLED        0
#define AUIK_POST_EFFECT_FADE_IN         1
#define AUIK_POST_EFFECT_FADE_OUT        2
#define AUIK_POST_EFFECT_ROTATE          3
#define AUIK_POST_EFFECT_SCALE           4
#define AUIK_POST_EFFECT_COUNT           5
#define AUIK_INVALID_POST_EFFECT_DATA_ID 0xFFFFFFFFu

namespace auik
{
    class widget;

    struct rotate_post_data
    {
        u32 id = AUIK_INVALID_POST_EFFECT_DATA_ID;
    };

    struct rotate_post_runtime_data
    {
        amal::vec2 center{0.0f, 0.0f};
        f32 angle = 0.0f;
        f32 animation_from = 0.0f;
        f32 animation_to = 0.0f;
        f64 animation_start = 0.0;
        bool animating = false;
    };

    struct fade_post_data
    {
        u32 id = AUIK_INVALID_POST_EFFECT_DATA_ID;
    };

    struct scale_post_data
    {
        u32 id = AUIK_INVALID_POST_EFFECT_DATA_ID;
    };

    struct scale_post_runtime_data
    {
        amal::vec2 scale{1.0f, 1.0f};
        amal::vec2 animation_from{1.0f, 1.0f};
        amal::vec2 animation_to{1.0f, 1.0f};
        f64 animation_start = 0.0;
        bool animating = false;
    };

    template <class T>
    struct post_effect_instance_entry
    {
        u32 owner_id = 0u;
        u32 ref_count = 0u;
        bool valid = false;
        T payload{};
    };

    template <class T>
    struct post_effect_runtime_state
    {
        acul::vector<post_effect_instance_entry<T>> entries;
        u32 active_count = 0u;
        u64 task_owner_id = 0u;
        bool ticking = false;

        void clear_entries()
        {
            entries.clear();
            active_count = 0u;
        }
    };

    AUIK_EXPORT u32 get_default_post_effects_count();
    AUIK_EXPORT u32 get_post_effects_count();
    AUIK_EXPORT post_effect *create_post_effect();
    AUIK_EXPORT post_effect_node *create_post_effect_node(void *data, PFN_post_effect_record record,
                                                       PFN_post_effect_update update,
                                                       PFN_post_effect_destroy destroy = nullptr,
                                                       PFN_post_effect_record_batch record_batch = nullptr,
                                                       PFN_post_effect_update_batch update_batch = nullptr);
    AUIK_EXPORT u32 push_post_effect_instance(post_effect *effect, class widget *owner, const void *data = nullptr);
    AUIK_EXPORT void update_post_effect_instance(post_effect *effect, u32 id, class widget *owner, const void *data = nullptr);
    AUIK_EXPORT void retain_post_effect_instance(post_effect *effect, u32 id);
    AUIK_EXPORT void release_post_effect_instance(post_effect *effect, u32 id);
    AUIK_EXPORT bool is_post_effect_instance_valid(const post_effect *effect, u32 id);
    AUIK_EXPORT bool add_post_effect_handler(post_effect *effect, draw_stream *stream, post_effect_node *node);
    AUIK_EXPORT u32 add_post_effect(post_effect *effect);
    AUIK_EXPORT post_effect *get_post_effect(u32 index);

    AUIK_EXPORT void create_default_post_effects();
    AUIK_EXPORT post_effect *create_default_disabled_post_effect();
    AUIK_EXPORT post_effect *create_default_fade_in_post_effect();
    AUIK_EXPORT post_effect *create_default_fade_out_post_effect();
    AUIK_EXPORT post_effect *create_default_rotate_post_effect();
    AUIK_EXPORT post_effect *create_default_scale_post_effect();
    AUIK_EXPORT post_effect *get_disabled_post_effect();
    AUIK_EXPORT post_effect *get_fade_in_post_effect();
    AUIK_EXPORT post_effect *get_fade_out_post_effect();
    AUIK_EXPORT post_effect *get_rotate_post_effect();
    AUIK_EXPORT post_effect *get_scale_post_effect();
    AUIK_EXPORT u32 create_rotate_post_effect_data(post_effect *effect, class widget *owner);
    AUIK_EXPORT rotate_post_runtime_data *get_rotate_post_effect_data(post_effect *effect, u32 id);
    AUIK_EXPORT const rotate_post_runtime_data *get_rotate_post_effect_data(const post_effect *effect, u32 id);
    AUIK_EXPORT void retain_rotate_post_effect_data(post_effect *effect, u32 id);
    AUIK_EXPORT void release_rotate_post_effect_data(post_effect *effect, u32 id);
    AUIK_EXPORT bool is_rotate_post_effect_data_valid(post_effect *effect, u32 id);
    AUIK_EXPORT u32 create_scale_post_effect_data(post_effect *effect, class widget *owner);
    AUIK_EXPORT scale_post_runtime_data *get_scale_post_effect_data(post_effect *effect, u32 id);
    AUIK_EXPORT const scale_post_runtime_data *get_scale_post_effect_data(const post_effect *effect, u32 id);
    AUIK_EXPORT void retain_scale_post_effect_data(post_effect *effect, u32 id);
    AUIK_EXPORT void release_scale_post_effect_data(post_effect *effect, u32 id);
    AUIK_EXPORT bool is_scale_post_effect_data_valid(post_effect *effect, u32 id);
    AUIK_EXPORT u32 create_fade_post_effect_data(post_effect *effect, class widget *owner, f32 duration_sec);
    AUIK_EXPORT void retain_fade_post_effect_data(post_effect *effect, u32 id);
    AUIK_EXPORT void release_fade_post_effect_data(post_effect *effect, u32 id);
    AUIK_EXPORT bool is_fade_post_effect_data_valid(post_effect *effect, u32 id);
    AUIK_EXPORT void reset_fade_post_effect_data(post_effect *effect, u32 id, class widget *owner, f32 duration_sec);
    AUIK_EXPORT post_fx_chain *add_post_effect_to_widget(class widget *widget, post_effect *effect,
                                                      const void *instance_data = nullptr,
                                                      const void *post_data = nullptr);
    AUIK_EXPORT bool remove_post_effect_from_widget(class widget *widget, post_fx_chain *chain);
} // namespace auik
