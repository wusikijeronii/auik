#pragma once

#include <acul/algorithm.hpp>
#include <acul/comparator.hpp>
#include <acul/disposal_queue.hpp>
#include <acul/functional/unique_function.hpp>
#include <acul/limits.hpp>
#include <acul/op_result.hpp>
#include <acul/type_traits.hpp>
#include <acul/utility.hpp>
#include "detail/context.hpp"
#include "detail/events.hpp"
#include "draw.hpp"
#include "pending_filter.hpp"
#include "widgets/widget.hpp"

struct FT_LibraryRec_;
struct FT_FaceRec_;
struct hb_face_t;
struct hb_font_t;

#define AUIK_ICON_CHEVRON_RIGHT 0x87DCB881u
#define AUIK_ICON_CHEVRON_DOWN  0xE5275EADu
#define AUIK_ICON_CHEVRON_UP    0x9DE2813Bu
#define AUIK_ICON_CHECKMARK     0x0E3F8C25u
#define AUIK_ICON_CLOSE         0xBF822112u
#define AUIK_ICON_MENU          0xDDD65C07u
#define AUIK_HITBOX_PAD         4.0f
#define AUIK_FONT_WEIGHT_NORMAL 80
#define AUIK_FONT_WEIGHT_BOLD   200
#define AUIK_FONT_SLANT_NORMAL  0
#define AUIK_FONT_SLANT_ITALIC  100
#define AUIK_OP_DOMAIN          0x1C3D

#define AUIK_OP_CODE_FONT_PATH_EMPTY            1
#define AUIK_OP_CODE_FREETYPE_NOT_INITIALIZED   2
#define AUIK_OP_CODE_HARFBUZZ_FACE_CREATE_ERROR 3
#define AUIK_OP_CODE_FONT_NOT_REGISTERED        4
#define AUIK_OP_CODE_THEME_CREATE_ERROR         5

namespace auik
{
    namespace detail
    {
        struct text_font_access;
        AUIK_EXPORT u64 schedule_delayed_task_fn(u64 owner_id, f64 due_time, acul::unique_function<void()> fn);
    } // namespace detail

    using FT_Library = ::FT_LibraryRec_ *;
    using FT_Face = ::FT_FaceRec_ *;

    struct sync_options
    {
        struct pending_filter *pending_filter = nullptr;
        bool *host_refresh_request = nullptr;

        sync_options &set_pending_filter(struct pending_filter *value)
        {
            pending_filter = value;
            return *this;
        }

        sync_options &set_host_refresh_request(bool *value)
        {
            host_refresh_request = value;
            return *this;
        }
    };

    struct create_info
    {
        draw_stream *streams = nullptr;
        u32 streams_count = 0;
        detail::gpu_context *gpu_ctx = nullptr;
        detail::window_context *window_ctx = nullptr;
        sound_context *sound_ctx = nullptr;
        u32 frames_in_flight = 0;
        u32 max_textures_size = 32;
        struct sync_options sync_options{};
        PFN_translate_string string_locale = nullptr;

        create_info &set_gpu_backend(detail::gpu_context *gpu_backend)
        {
            this->gpu_ctx = gpu_backend;
            return *this;
        }

        create_info &set_draw_streams(draw_stream *streams, u32 streams_count)
        {
            this->streams = streams;
            this->streams_count = streams_count;
            return *this;
        }

        create_info &set_window_backend(detail::window_context *window_backend)
        {
            this->window_ctx = window_backend;
            return *this;
        }

        create_info &set_sound_backend(sound_context *sound_backend)
        {
            this->sound_ctx = sound_backend;
            return *this;
        }

        create_info &set_frames_in_flight(u32 frames_in_flight)
        {
            this->frames_in_flight = frames_in_flight;
            return *this;
        }

        create_info &set_max_textures_size(u32 max_textures_size)
        {
            this->max_textures_size = max_textures_size;
            return *this;
        }

        create_info &set_sync_options(const struct sync_options &value)
        {
            sync_options = value;
            return *this;
        }

        create_info &set_locale_callback(PFN_translate_string value)
        {
            string_locale = value;
            return *this;
        }
    };

    // library lifecycle and global render/layout invalidation.
    AUIK_EXPORT bool init_library(const create_info &create_info);
    AUIK_EXPORT void destroy_library();
    AUIK_EXPORT void update_styles();
    AUIK_EXPORT void record_layout_commands();
    AUIK_EXPORT void redraw_all_commands();

    // input state and platform-facing helpers.
    AUIK_EXPORT void set_cursor(cursor cursor);
    AUIK_EXPORT bool is_widget_focused(const widget *widget, bool include_descendants = false);
    AUIK_EXPORT bool is_widget_hovered(const widget *widget);
    AUIK_EXPORT void set_widget_attach_callback(u32 id, acul::unique_function<void(widget *)> callback);
    AUIK_EXPORT void set_widget_detach_callback(u32 id, acul::unique_function<void(widget *)> callback);

    // root widget ownership and focus management.
    // lays out and records a dynamically attached root. A fitted viewport change expands the refresh scope.
    AUIK_EXPORT void mark_widget_attached_to_tree(class widget *widget);
    AUIK_EXPORT void add_widget_to_root(class widget *widget, depth_zone zone = depth_zone::work);
    // refresh a reused hidden popup before its owner measures and positions it.
    AUIK_EXPORT void prepare_overlay_window(class widget *widget);
    // same global depth registration as a root, serviced by its owner's root UD without tree ownership.
    AUIK_EXPORT void add_overlay_window(class widget *widget, class widget *owner,
                                        depth_zone zone = depth_zone::foreground);
    AUIK_EXPORT void remove_overlay_window(class widget *widget);
    AUIK_EXPORT bool is_overlay_window(const widget *widget);

    AUIK_EXPORT void mark_locale_changed();
    AUIK_EXPORT bool remove_widget_from_root_unsync(class widget *widget);
    AUIK_EXPORT bool remove_widget_from_root_unsync(u32 id);
    AUIK_EXPORT bool remove_widget(class widget *widget);
    AUIK_EXPORT bool remove_widget(u32 id);
    AUIK_EXPORT bool hide_widget(u32 id);
    AUIK_EXPORT bool show_widget(u32 id);
    AUIK_EXPORT void focus_widget(class widget *widget);

    // transient widgets are redrawn independently from the persistent widget tree. Call mark_redraw() when the visual changes.
    AUIK_EXPORT void push_widget_to_transient_cache(class widget *widget);
    AUIK_EXPORT bool erase_widget_from_transient_cache(class widget *widget);

    // delayed host tasks used by animations, tooltips and other timed UI work.
    AUIK_EXPORT void cancel_all_delayed_tasks();
    AUIK_EXPORT void cancel_delayed_task(u64 task_id);
    AUIK_EXPORT void cancel_delayed_tasks(u64 owner_id);
    AUIK_EXPORT void pause_delayed_tasks(f64 now);
    AUIK_EXPORT void resume_delayed_tasks(f64 now);
    AUIK_EXPORT f64 next_delayed_task_in(f64 now);
    AUIK_EXPORT bool dispatch_delayed_tasks(f64 now);
    // GPU cache and viewport synchronization.
    AUIK_EXPORT void sync_draw_streams();
    AUIK_EXPORT void sync_clip_rect_cache();
    AUIK_EXPORT void sync_hit_rect_cache();
    AUIK_EXPORT viewport *make_viewport();
    AUIK_EXPORT viewport_group *make_viewport_group();
    AUIK_EXPORT void add_viewport(struct viewport *viewport);
    AUIK_EXPORT bool destroy_viewport(struct viewport *viewport);
    AUIK_EXPORT bool destroy_viewport_group(viewport_group *viewport);
    AUIK_EXPORT void set_main_viewport(struct viewport *viewport);
    AUIK_EXPORT void sync_viewport(struct viewport *viewport);
    AUIK_EXPORT void update_root_widgets_layout(struct viewport *viewport);
    inline void sync_gpu_cache();
    template <class traits, class F> inline bool add_render_command(class widget *widget, F &&fn);
    template <class F> inline bool add_render_command(F &&fn, bool force = false);
    inline bool can_update_widgets()
    {
        auto *ctx = detail::g_context;
        return ctx && !(ctx->dirty_flags & dirty_flags::destroying);
    }

    template <class F> inline u64 schedule_delayed_host_task(u64 owner_id, f64 due_time, F &&fn);

    inline void set_window_size(const amal::vec2 &size) { detail::get_io().display_size = size; }

    inline widget *get_widget_by_id(u32 id)
    {
        auto &ctx = detail::get_context();
        auto it = ctx.id_map.find(id);
        return it != ctx.id_map.end() ? it->second : nullptr;
    }

    inline void set_main_viewport(const amal::vec4 &viewport)
    {
        auto *main_viewport = detail::get_context().main_viewport;
        ACUL_ASSERT(main_viewport && "main viewport is not set");
        main_viewport->rect = {amal::vec2{viewport.x, viewport.y}, amal::vec2{viewport.z, viewport.w}};
        sync_viewport(main_viewport);
    }

    inline void sync_pending_events()
    {
        auto &ctx = detail::get_context();
        auto *pf = ctx.pending_filter;
        if (!pf || !pf->allow()) return;
        if (pf->has(pending_filter_flags::resize)) detail::mark_layout_dirty();
        if (pf->has(pending_filter_flags::mouse_move)) detail::on_mouse_move({0, 0});
    }

    inline void sync_frame()
    {
        auto &ctx = detail::get_context();
        if (ctx.pending_filter && ctx.pending_filter->mask != pending_filter_flags::none) sync_pending_events();
        if (ctx.dirty_flags & dirty_flags::hit_rect_sync) sync_hit_rect_cache();
        detail::flush_frame_change_flags();
        if (!ctx.disposal_queue.is_main_queue_empty()) ctx.disposal_queue.flush_main_queue();
        if (!ctx.transient_cache.empty() && !(ctx.dirty_flags & detail::layout_update_dirty_mask))
        {
            for (class widget *widget : ctx.transient_cache)
            {
                if (!widget || !widget->visible()) continue;
                widget->update_draw_commands(draw_reason_flags::transient);
            }
        }
    }

    inline void next_frame(void *sync_ctx)
    {
        auto &ctx = detail::get_context();
        // hiding/capturing the native cursor may generate a synthetic leave. keep the last real hovered element
        // stable until the explicit unbound session restores the cursor.
        if (!ctx.window_ctx->is_unbound_mode) detail::update_hover_id(ctx.gpu_ctx, sync_ctx);
        if (ctx.gpu_ctx && ctx.gpu_ctx->clear_clip_rects_reallocated)
            ctx.gpu_ctx->clear_clip_rects_reallocated(ctx.gpu_ctx, ctx.frame_id);
        detail::new_window_frame(ctx.window_ctx);
        ctx.frame_id = (ctx.frame_id + 1) % ctx.frames_in_flight;
        detail::clear_dirty_flags(detail::frame_end_dirty_mask);
    }

    inline void sync_gpu_cache()
    {
        auto &ctx = detail::get_context();
        const bool texture_bindings_changed = ctx.dirty_flags & dirty_flags::textures;
        if (ctx.dirty_flags & dirty_flags::styles) update_styles();
        if (ctx.dirty_flags & detail::layout_dirty_mask) record_layout_commands();
        else if (texture_bindings_changed) redraw_all_commands();
        if (ctx.dirty_flags & dirty_flags::clip_rect) sync_clip_rect_cache();
        if (ctx.dirty_flags & dirty_flags::streams) sync_draw_streams();
        detail::clear_dirty_flags(detail::gpu_cache_update_dirty_mask);
    }

    // Redraw the current frame without scheduling a host wake-up or invalidating layout.
    inline void mark_redraw() { detail::get_context().dirty_flags |= dirty_flags::redraw; }

    inline bool is_dirty_render()
    {
        return detail::get_context().dirty_flags &
               (dirty_flags::redraw | dirty_flags::layout | dirty_flags::fast_update);
    }

    inline bool is_dirty_layout() { return detail::get_context().dirty_flags & detail::layout_update_dirty_mask; }

    inline bool is_dirty_stream() { return detail::get_context().dirty_flags & dirty_flags::streams; }

    inline bool is_dirty_hit_rect() { return detail::get_context().dirty_flags & dirty_flags::hit_rect_sync; }

    inline bool is_dirty_clip_rect() { return detail::get_context().dirty_flags & dirty_flags::clip_rect; }

    inline bool has_delayed_tasks() { return !detail::get_context().delayed_tasks.empty(); }

    inline bool is_host_update_pending() { return detail::get_context().dirty_flags & dirty_flags::host_update; }

    // host scheduling and current input state. mark_host_refresh_request() is defined inline by context.hpp;
    // it only sets the host wake-up flag and does not invalidate layout or draw data.
    inline void mark_host_refresh_request();
    inline key_mode active_key_mods() { return detail::get_context().io.active_mods; }

    // wake the host and request the resize/interactive fast path for the next frame.
    inline void request_fast_update()
    {
        detail::mark_fast_update_dirty();
        mark_host_refresh_request();
    }

    inline bool is_fast_layout_update() { return detail::is_fast_layout_update(); }

    // Finish an interactive resize with a full layout on the current frame.
    inline void finish_fast_update()
    {
        detail::clear_dirty_flags(dirty_flags::fast_update);
        detail::mark_layout_dirty();
    }

    inline void set_raw_mouse_mode(bool value) { detail::get_context().raw_mouse_mode = value; }

    inline bool is_raw_mouse_mode() { return detail::get_context().raw_mouse_mode; }

    // explicit relative-mouse session for tool interactions.
    AUIK_EXPORT bool begin_unbound_drag();
    AUIK_EXPORT void end_unbound_drag();
    inline bool is_unbound_drag() { return detail::get_window_context()->is_unbound_mode; }

    inline host_window_state get_host_window_state() { return detail::get_window_context()->host_state; }

    inline f64 get_max_animation_delay()
    {
        auto *pf = detail::get_context().pending_filter;
        return pf ? pf->get_frame_rate() : 1.0 / 60.0;
    }

    // registers the shortcut model in the user-owned model database.
    AUIK_EXPORT bool setup_shortcut_model(model_db *db);

    // A keyboard shortcut can fall back to this widget after local lookup. Zero clears the context.
    AUIK_EXPORT void set_active_shortcut_context(u32 id);

    // Global shortcuts are checked after the focus chain and the active context.
    template <class F> inline void register_shortcut(const shortcut &shortcut, F &&fn, u32 tag = 0u)
    {
        detail::register_shortcut_record(shortcut, AUIK_TAG_GLOBAL, tag,
                                         acul::unique_function<void()>(acul::forward<F>(fn)));
    }

    // widget shortcuts participate in chain lookup and are removed through deregister_shortcuts(widget).
    template <class F>
    inline void register_shortcut(class widget *widget, const shortcut &shortcut, F &&fn, u32 tag = 0u)
    {
        detail::register_shortcut_record(shortcut, widget->id(), tag,
                                         acul::unique_function<void()>(acul::forward<F>(fn)));
        widget->add_event_flags(event_flags::shortcut);
    }

    inline void deregister_shortcut(const shortcut &shortcut)
    {
        detail::deregister_shortcut_record(shortcut, AUIK_TAG_GLOBAL);
    }

    inline void deregister_shortcut(class widget *widget, const shortcut &shortcut)
    {
        detail::deregister_shortcut_record(shortcut, widget->id());
        if (!detail::has_widget_shortcuts(widget->id())) widget->remove_event_flags(event_flags::shortcut);
    }

    inline void deregister_shortcuts(class widget *widget)
    {
        detail::deregister_widget_shortcuts(widget->id());
        widget->remove_event_flags(event_flags::shortcut);
    }

    // changes every registration selected by tag.
    AUIK_EXPORT u32 change_shortcut(u32 tag, const shortcut &value);
    // changes one registration selected by id and tag.
    AUIK_EXPORT bool change_shortcut(u32 id, u32 tag, const shortcut &value);
    // changes one registration selected by id and its current shortcut.
    AUIK_EXPORT bool change_shortcut(u32 id, const shortcut &shortcut, const struct shortcut &value);

    // queue UI mutations for the render synchronization point. immediate traits execute synchronously.
    template <class traits, class F> inline bool add_render_command(class widget *widget, F &&fn)
    {
        if constexpr (acul::is_same_v<typename traits::category, detail::immediate_event_traits_tag>)
        {
            fn();
            return true;
        }

        ACUL_ASSERT(widget && "widget is null");
        auto &ctx = detail::get_context();
        if (ctx.dirty_flags & dirty_flags::destroying) return false;
        detail::defer_widget_update(widget, acul::unique_function<void()>(acul::forward<F>(fn)));
        mark_host_refresh_request();
        return true;
    }

    template <class F> inline bool add_render_command(F &&fn, bool force)
    {
        auto &ctx = detail::get_context();
        if (ctx.dirty_flags & dirty_flags::destroying) return false;
        ctx.disposal_queue.emplace(acul::forward<F>(fn), force);
        mark_host_refresh_request();
        return true;
    }

    template <class F> inline u64 schedule_delayed_host_task(u64 owner_id, f64 due_time, F &&fn)
    {
        return detail::schedule_delayed_task_fn(owner_id, due_time,
                                                acul::unique_function<void()>(acul::forward<F>(fn)));
    }

    AUIK_EXPORT u32 get_service_pipelines_count();
    AUIK_EXPORT u32 get_default_streams_pipelines_count();
    AUIK_EXPORT u32 get_default_streams_count();

    struct font_load_flags_scope
    {
        enum enum_type : u32
        {
            none = 0x0,
            no_scale = (1u << 0),
            no_hinting = (1u << 1),
            render = (1u << 2),
            no_bitmap = (1u << 3),
            vertical_layout = (1u << 4),
            force_autohint = (1u << 5),
            crop_bitmap = (1u << 6),
            pedantic = (1u << 7),
            advance_only = (1u << 8),
            ignore_global_advance_width = (1u << 9),
            no_recurse = (1u << 10),
            ignore_transform = (1u << 11),
            monochrome = (1u << 12),
            linear_design = (1u << 13),
            sbits_only = (1u << 14),
            no_autohint = (1u << 15),
            target_normal = (0u << 16),
            target_light = (1u << 16),
            target_mono = (2u << 16),
            target_lcd = (3u << 16),
            target_lcd_v = (4u << 16),
            color = (1u << 20),
            compute_metrics = (1u << 21),
            bitmap_metrics_only = (1u << 22),
            svg_only = (1u << 23),
            no_svg = (1u << 24)
        };
    };
    ACUL_ENUM_FLAGS(font_load_flags);

    enum class font_render_mode : u32
    {
        normal = 0,
        light = 1,
        mono = 2,
        lcd = 3,
        lcd_v = 4,
        sdf = 5
    };

    struct font_info
    {
        acul::string path = "";
        acul::string fullname = "";
        int weight = 0;
        int slant = 0;
        bool text_font = false;
    };

    struct glyph
    {
        u32 atlas_id = AUIK_INVALID_DRAW_DATA_ID;
        struct texture_id texture_id = AUIK_INVALID_TEXTURE_ID;
        amal::ivec2 size{0, 0};
        amal::ivec2 offset{0, 0};
        amal::irect pixel_rect{};
        amal::rect uv_rect{};
        f32 advance_x = 0.0f;
        u32 colored : 1;
        u32 empty : 1;
        u32 codepoint : 30;

        glyph() : colored(0), empty(0), codepoint(0) {}

        bool visible() const { return !empty && !amal::is_rect_empty(pixel_rect) && texture_id.handle != 0; }
    };

    using glyph_cache = acul::hashmap<u32, glyph>;

    class font_registry : public acul::case_insensitive_map<acul::string, font_info>
    {
    public:
        acul::vector<acul::string> text_font_families() const
        {
            acul::vector<acul::string> out;
            for (auto it = cbegin(); it != cend(); ++it)
            {
                const auto &[family, faces] = *it;
                bool has_text_face = false;
                for (const auto &face : faces)
                {
                    if (face.text_font)
                    {
                        has_text_face = true;
                        break;
                    }
                }
                if (has_text_face) out.push_back(family);
            }
            return out;
        }
    };

    inline font_info *get_font_info_by_family(const font_registry &fonts, const acul::string &family,
                                              const acul::string &fullname)
    {
        auto it = fonts[family];
        if (it != fonts.cend())
        {
            auto &font_list = it->second;
            auto found = acul::find_if(font_list.begin(), font_list.end(),
                                       [&fullname](const font_info &font) { return font.fullname == fullname; });
            if (found != font_list.end()) return const_cast<font_info *>(&(*found));
            return const_cast<font_info *>(&(*font_list.begin()));
        }
        return nullptr;
    }

    inline font_info *get_font_info_by_family(const font_registry &fonts, const acul::string &family)
    {
        return get_font_info_by_family(fonts, family, family);
    }

    inline font_info *get_font_info_by_family(const font_registry &fonts, const acul::string &family, int weight,
                                              int slant = AUIK_FONT_SLANT_NORMAL)
    {
        auto it = fonts[family];
        if (it == fonts.cend()) return nullptr;
        auto &font_list = it->second;
        const auto found = acul::find_if(font_list.begin(), font_list.end(), [weight, slant](const font_info &font) {
            return font.weight == weight && font.slant == slant;
        });
        return found != font_list.end() ? const_cast<font_info *>(&(*found)) : nullptr;
    }

    class font
    {
    public:
        font() = default;
        AUIK_EXPORT explicit font(const font_info &info, int face_index = 0);
        AUIK_EXPORT explicit font(const acul::string &path, int face_index = 0);
        AUIK_EXPORT ~font();

        font(const font &) = delete;
        font &operator=(const font &) = delete;

        font(font &&other) noexcept;
        font &operator=(font &&other) noexcept;

        AUIK_EXPORT acul::op_result load(const font_info &info, int face_index = 0);
        AUIK_EXPORT acul::op_result load(const acul::string &path, int face_index = 0);
        AUIK_EXPORT void clear();

        AUIK_EXPORT void set_load_flags(font_load_flags flags);
        AUIK_EXPORT void add_load_flags(font_load_flags flags);
        AUIK_EXPORT void remove_load_flags(font_load_flags flags);
        font_load_flags load_flags() const { return _load_flags; }
        AUIK_EXPORT void set_render_mode(font_render_mode mode);
        font_render_mode render_mode() const { return _render_mode; }
        AUIK_EXPORT bool load_glyph(u32 size_px, u32 codepoint);
        AUIK_EXPORT bool load_glyphs(u32 size_px, const acul::vector<u32> &codepoints);
        AUIK_EXPORT bool load_glyphs(u32 size_px, const acul::string &utf8_text);

        bool is_loaded() const { return _face != nullptr; }
        int face_index() const { return _face_index; }
        size_t glyph_count() const;
        const font_info &info() const { return _info; }
        const acul::string &path() const { return _info.path; }
        const acul::string &fullname() const { return _info.fullname; }
        int weight() const { return _info.weight; }
        int slant() const { return _info.slant; }
        FT_Face native_handle() const { return _face; }
        glyph *find_glyph(u32 size_px, u32 codepoint);
        const glyph *find_glyph(u32 size_px, u32 codepoint) const;

    private:
        friend struct detail::text_font_access;

        struct font_size_data
        {
            u32 size_px = 0;
            hb_font_t *hb_font = nullptr;
            glyph_cache glyphs;
        };

        static constexpr u32 invalid_size_id = acul::numeric_limits<u32>::max();

        bool ensure_size_px(u32 size_px);
        u32 find_size_id(u32 size_px) const;
        u32 ensure_size_id(u32 size_px);
        glyph_cache *find_cache(u32 size_px);
        const glyph_cache *find_cache(u32 size_px) const;

        font_info _info;
        FT_Face _face = nullptr;
        hb_face_t *_hb_face = nullptr;
        int _face_index = 0;
        font_load_flags _load_flags = font_load_flags::none;
        font_render_mode _render_mode = font_render_mode::normal;
        u32 _active_size_px = 0;
        acul::vector<font_size_data> _sizes;
    };

    AUIK_EXPORT bool load_fonts(font_registry &fonts, const acul::vector<acul::string> &search_dirs = {});

    AUIK_EXPORT acul::string font_load_error_message(acul::op_result result);

    inline acul::op_result load_font(const font_registry &fonts, font &dst, const acul::string &family,
                                     const acul::string &fullname)
    {
        font_info *font_info = get_font_info_by_family(fonts, family, fullname);
        if (!font_info) return {ACUL_OP_OUT_OF_BOUNDS, AUIK_OP_DOMAIN, AUIK_OP_CODE_FONT_NOT_REGISTERED};
        return dst.load(*font_info);
    }

    inline acul::op_result load_font(const font_registry &fonts, font &dst, const acul::string &family)
    {
        return load_font(fonts, dst, family, family);
    }

    inline acul::op_result load_font(const font_registry &fonts, font &dst, const acul::string &family, int weight,
                                     int slant = AUIK_FONT_SLANT_NORMAL)
    {
        font_info *font_info = get_font_info_by_family(fonts, family, weight, slant);
        if (!font_info) return {ACUL_OP_OUT_OF_BOUNDS, AUIK_OP_DOMAIN, AUIK_OP_CODE_FONT_NOT_REGISTERED};
        return dst.load(*font_info);
    }

    inline f32 pt_to_px(f32 pt, f32 dpi)
    {
        constexpr f32 pixels_per_pt = 96.0f / 72.0f;
        return pt * dpi * pixels_per_pt;
    }

    inline u32 round_font_px(f32 size) { return static_cast<u32>(size + 0.5f); }

    struct font_icon_glyph_loader
    {
        u32 size = 0;
        acul::vector<u32> codepoints;
        acul::vector<u32> ids;
        font_load_flags load_flags = font_load_flags::none;
        font_render_mode render_mode = font_render_mode::normal;
        const font_icon_glyph_loader *next = nullptr;
    };

    AUIK_EXPORT bool load_font_icons(font *font, const font_icon_glyph_loader *loader);
    AUIK_EXPORT bool load_font_icons(const font_registry &fonts, const acul::string &family,
                                     const font_icon_glyph_loader *loader);

    AUIK_EXPORT bool load_remix_icons(const font_registry &fonts, f32 dpi = 1.0f,
                                      const font_icon_glyph_loader *next = nullptr);
} // namespace auik
