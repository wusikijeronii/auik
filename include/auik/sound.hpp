#pragma once

#include <acul/assert.hpp>
#include <acul/scalars.hpp>
#include <auik/symbol_export.h>

namespace auik
{
    struct sound_context;

    using PFN_init_sound_system = void (*)(sound_context *);
    using PFN_destroy_sound_system = void (*)(sound_context *);
    using PFN_play_system_hand_sound = void (*)(sound_context *);

    struct sound_context
    {
        PFN_init_sound_system init = nullptr;
        PFN_destroy_sound_system destroy = nullptr;
        PFN_play_system_hand_sound play_system_hand_sound = nullptr;
    };

    AUIK_EXPORT sound_context *get_default_sound_context();

    inline void init_sound_system(sound_context *ctx)
    {
        ACUL_ASSERT(ctx && "invalid sound context");
        auto *init = ctx->init;
        if (init) init(ctx);
    }

    inline void destroy_sound_system(sound_context *ctx)
    {
        ACUL_ASSERT(ctx && "invalid sound context");
        auto *destroy = ctx->destroy;
        if (destroy) destroy(ctx);
    }

    inline void play_system_hand_sound(sound_context *ctx)
    {
        ACUL_ASSERT(ctx && "invalid sound context");
        auto *play = ctx->play_system_hand_sound;
        if (play) play(ctx);
    }
} // namespace auik
