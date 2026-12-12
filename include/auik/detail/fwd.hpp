#pragma once

#include <acul/scalars.hpp>

namespace auik
{
    enum class style_state : u8;

    struct texture_id;
    struct draw_data_id;
    class theme;
    class widget;
    class window;
    class dockspace;
    class image;
    class image_button;
    class text;
    class draw_block;
    struct viewport;
    struct draw_stream;
    struct draw_pipeline;
    struct post_effect;
    struct sound_context;
    struct model_db;

    namespace detail
    {
        struct window_context;
        struct context;
        struct gpu_context;
    } // namespace detail
} // namespace auik
