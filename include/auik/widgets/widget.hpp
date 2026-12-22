#pragma once

#include <acul/enum.hpp>
#include <acul/functional/unique_function.hpp>
#include <acul/memory/shared_ptr.hpp>
#include <acul/span.hpp>
#include <acul/string/string.hpp>
#include <acul/type_traits.hpp>
#include <acul/utility.hpp>
#include <acul/vector.hpp>
#include <amal/vector.hpp>
#include <umbf/umbf.hpp>
#include "../detail/context.hpp"
#include "../detail/events.hpp"
#include "../draw.hpp"
#include "../post_effects.hpp"
#include "../theme.hpp"
#include "../viewport.hpp"
#include "layout.hpp"

#define AUIK_WIDGET_SIGN_IGNORE 0xA087D252u
#define AUIK_UD_CUSTOM_DATA     0xFFFFu
#define AUIK_UD_LOCALE_LITERAL  0xFFFCu

namespace auik
{
    struct widget_flags_scope
    {
        enum enum_type : u16
        {
            none = 0x0,
            visible = 0x1,
            attachable = 0x2,
            hittable = 0x4,
            read_only = 0x8,
            disabled = 0x10,
            cache_snapshot = 0x20,
            cache_global = 0x40
        };
    };

    ACUL_ENUM_FLAGS(widget_flags);

    struct widget_state_flags_scope
    {
        enum enum_type : u8
        {
            none = 0x0,
            attached = 0x1,
            transient = 0x2,
            style_invalidated = 0x4,
            visible = 0x8
        };
    };

    ACUL_ENUM_FLAGS(widget_state_flags);

    namespace detail
    {
        struct widget_state_access;
        AUIK_EXPORT void request_style_refresh(class widget *widget);
        AUIK_EXPORT void defer_widget_update(class widget *widget, acul::unique_function<void()> update);
        AUIK_EXPORT void request_widget_refresh(class widget *widget, style_update_flags flags);
    } // namespace detail

    constexpr inline widget_flags get_default_widget_flags()
    {
        return widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot;
    }

    class AUIK_CLASS_EXPORT widget
    {
    public:
        struct user_data;
        struct user_bind;

        struct widget_flags widget_flags;
        struct event_flags requested_event_flags = event_flags::none;
        struct event_flags forward_to_parent = event_flags::scroll | event_flags::click;
        struct event_flags event_flags = event_flags::none;

        widget(u32 id, struct widget_flags flags, struct event_flags event_flags = event_flags::none,
               amal::rect bounds = {{0.0f, 0.0f}, AUIK_SIZE_INHERIT}, u32 tag_id = 0)
            : widget_flags(flags),
              requested_event_flags(event_flags),
              event_flags(resolve_event_flags(event_flags)),
              _synced_widget_flags(flags),
              _id(id),
              _parent(nullptr),
              _inline_size(bounds.size),
              _requested_size(resolve_style_size_from_inline(bounds.size, {AUIK_SIZE_X_FILL, AUIK_SIZE_Y_FIT})),
              _viewport(get_main_viewport()),
              _rect(detail::make_rect_data(id, tag_id,
                                           amal::rect{bounds.offset,
                                                      {size_concrete(bounds.size.x) ? bounds.size.x : 0.0f,
                                                       size_concrete(bounds.size.y) ? bounds.size.y : 0.0f}}))
        {
            if (widget_flags & widget_flags::visible) _widget_state_flags |= widget_state_flags::visible;
            ACUL_ASSERT(_viewport && "main viewport must be set before creating widgets");
        }

        AUIK_EXPORT virtual ~widget();

        virtual u32 signature() const noexcept { return AUIK_WIDGET_SIGN_IGNORE; }
        virtual umbf::block *as_snapshot_block() noexcept { return nullptr; }

        template <class T, class... Args> inline T *emplace_user_data(Args &&...args);
        template <class T, class... Args> inline T *emplace_user_data_tagged(u32 tag, Args &&...args);
        inline void *user_data(u32 tag = AUIK_UD_CUSTOM_DATA) const;
        template <class T> T *user_data(u32 tag = AUIK_UD_CUSTOM_DATA) const;
        struct user_data *user_data_head() { return _user_data; }
        const struct user_data *user_data_head() const { return _user_data; }
        AUIK_EXPORT void emplace_user_data_ref_head(u32 tag, void *handle);
        AUIK_EXPORT void emplace_user_data_ref_after_head(u32 tag, void *handle);
        template <class T, class... Args> inline T *emplace_user_data_head(u32 tag, Args &&...args);
        AUIK_EXPORT void pop_user_data_head(u32 expected_tag);
        AUIK_EXPORT void erase_user_data(u32 tag);

        inline struct user_bind &bind();
        inline u32 id() const { return _id; }
        inline bool attached() const { return _widget_state_flags & widget_state_flags::attached; }
        inline bool transient() const { return _widget_state_flags & widget_state_flags::transient; }
        inline bool style_invalidated() const { return _widget_state_flags & widget_state_flags::style_invalidated; }
        inline widget *parent() const { return _parent; }
        inline void set_parent(widget *parent)
        {
            _parent = parent;
            if ((widget_flags & widget_flags::visible) && (!_parent || _parent->visible()))
                add_state_flags_inherit(widget_state_flags::visible);
            else remove_state_flags_inherit(widget_state_flags::visible);
            if (_parent && !visible()) set_position(AUIK_POS_UNDEFINED);
        }
        virtual bool editing_text() const { return false; }

        inline widget *focus_parent() const { return _focus_parent; }
        inline void set_focus_parent(widget *parent) { _focus_parent = parent; }
        inline detail::rect_data &rect() { return _rect; }
        inline const detail::rect_data &rect() const { return _rect; }
        inline void set_rect_tag_id(u32 tag_id) { _rect.id.tag_id = tag_id; }
        inline bool visible() const
        {
            // during preparation setters are authoritative; there is no live state to synchronize yet.
            if (!attached() && !transient()) return logically_visible() && (!_parent || _parent->visible());
            return _widget_state_flags & widget_state_flags::visible;
        }
        inline bool logically_visible() const { return widget_flags & widget_flags::visible; }
        inline void set_visible() { set_widget_flag(widget_flags::visible); }
        inline void unset_visible() { unset_widget_flag(widget_flags::visible); }
        inline enum style_state style_state() const { return _style_state; }
        inline bool set_style_state(enum style_state value)
        {
            if (_style_state == value) return false;
            _style_state = value;
            return true;
        }

        inline f32 z_order() const { return _rect.depth; }
        inline const amal::vec2 &depth_range() const { return _depth_range; }
        inline enum depth_zone depth_zone() const { return _depth_zone; }
        inline void set_depth_zone(enum depth_zone zone) { _depth_zone = zone; }
        inline amal::rect bounds() { return _rect.bounds; }
        inline const amal::rect &bounds() const { return _rect.bounds; }
        inline amal::vec2 &position() { return _rect.bounds.offset; }
        inline const amal::vec2 &position() const { return _rect.bounds.offset; }
        inline amal::vec2 &size() { return _rect.bounds.size; }
        inline const amal::vec2 &size() const { return _rect.bounds.size; }
        inline const amal::vec2 &inline_size() const { return _inline_size; }
        virtual amal::vec2 requested_size() const { return _requested_size; }
        virtual amal::vec2 style_size() const { return requested_size(); }
        inline bool width_fill() const { return size_fill(requested_size().x); }
        inline bool height_fill() const { return size_fill(requested_size().y); }
        inline void set_position(const amal::vec2 &pos)
        {
            if (_rect.bounds.offset.x == pos.x && _rect.bounds.offset.y == pos.y) return;
            _rect.bounds.offset = pos;
            reset_external_draw_cull_state();
            detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
        }
        virtual void translate(const amal::vec2 &delta)
        {
            set_position(position() + delta);
            detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
        }
        inline void set_size(const amal::vec2 &size)
        {
            if (_inline_size == size) return;
            _inline_size = size;
            set_requested_size(resolve_style_size_from_inline(_inline_size, _requested_size));
        }
        inline void set_layout_size(const amal::vec2 &size)
        {
            const amal::vec2 resolved = {size_concrete(size.x) ? size.x : 0.0f, size_concrete(size.y) ? size.y : 0.0f};
            if (_rect.bounds.size.x == resolved.x && _rect.bounds.size.y == resolved.y) return;
            const bool width_changed = _rect.bounds.size.x != resolved.x;
            if (width_changed) _layout_dirty_flags |= layout_dirty_width;
            if (_rect.bounds.size.y != resolved.y) _layout_dirty_flags |= layout_dirty_height;
            _rect.bounds.size = resolved;
            reset_external_draw_cull_state();
            detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
        }
        inline const amal::vec2 &required_size() const { return _required_size; }
        inline void set_required_size(const amal::vec2 &size)
        {
            _required_size = {amal::max(size.x, 0.0f), amal::max(size.y, 0.0f)};
            _layout_dirty_flags &= ~layout_dirty_measure;
            _layout_dirty_flags |= layout_measure_updated;
        }
        inline void apply_style_layout(const class style &style) { apply_style_layout(style, style.mask()); }
        inline void apply_style_layout(const class style &style, detail::style_property_flags mask)
        {
            mask &= style.mask();
            amal::vec2 next_style_size = _requested_size;
            if (mask & detail::style_property_flags::width) next_style_size.x = style.width();
            if (mask & detail::style_property_flags::height) next_style_size.y = style.height();
            const amal::vec2 next_size = resolve_style_size_from_inline(_inline_size, next_style_size);
            if (next_size != _requested_size) set_requested_size(next_size);
        }
        inline amal::vec2 resolve_layout_size_from_required() const
        {
            amal::vec2 out = _rect.bounds.size;
            if ((!width_fixed() && !width_fill()) || out.x <= 0.0f) out.x = _required_size.x;
            if ((!height_fixed() && !height_fill()) || out.y <= 0.0f) out.y = _required_size.y;
            return out;
        }
        inline bool width_fixed() const { return size_static_layout(requested_size().x); }
        inline bool height_fixed() const { return size_static_layout(requested_size().y); }
        inline bool fixed() const
        {
            const auto requested = requested_size();
            return size_static_layout(requested.x) && size_static_layout(requested.y);
        }
        inline bool hittable() const { return widget_flags & widget_flags::hittable; }
        inline bool can_emit_hit(const draw_ctx &ctx) const { return hittable() && ctx.hit_allowed; }
        inline bool read_only() const { return widget_flags & widget_flags::read_only; }
        inline bool disabled() const { return widget_flags & widget_flags::disabled; }
        inline post_fx_chain *get_post_fx_chain() const { return _post_fx_chain; }
        inline post_effect *get_post_effect() const { return _post_fx_chain ? _post_fx_chain->post_effect : nullptr; }
        inline const void *get_post_data() const { return _post_fx_chain ? _post_fx_chain->post_data : nullptr; }
        inline u32 get_post_id() const
        {
            return _post_fx_chain ? _post_fx_chain->id : AUIK_INVALID_POST_EFFECT_DATA_ID;
        }
        AUIK_EXPORT post_fx_chain *add_post_effect(post_effect *effect, const void *instance_data = nullptr,
                                                   const void *post_data = nullptr);
        AUIK_EXPORT bool remove_post_effect(post_fx_chain *chain);
        AUIK_EXPORT void clear_post_effects();
        inline void set_post_effect(post_effect *effect, const void *data = nullptr)
        {
            clear_post_effects();
            if (effect) add_post_effect(effect, nullptr, data);
        }
        inline void set_post_id(u32 id)
        {
            if (_post_fx_chain) _post_fx_chain->id = id;
        }
        inline void set_post_data(const void *data)
        {
            if (!_post_fx_chain) _post_fx_chain = acul::alloc<post_fx_chain>();
            _post_fx_chain->post_data = data;
        }
        inline void clear_post_effect() { clear_post_effects(); }
        inline void set_widget_flag(struct widget_flags flag) { widget_flags |= flag; }
        inline void unset_widget_flag(struct widget_flags flag) { widget_flags &= ~flag; }
        inline void set_read_only() { set_widget_flag(widget_flags::read_only); }
        inline void set_mutable() { unset_widget_flag(widget_flags::read_only); }
        inline void set_disabled() { set_widget_flag(widget_flags::disabled); }
        inline void unset_disabled() { unset_widget_flag(widget_flags::disabled); }
        inline void set_cache_snapshot() { set_widget_flag(widget_flags::cache_snapshot); }
        inline void unset_cache_snapshot() { unset_widget_flag(widget_flags::cache_snapshot); }
        inline void set_cache_global() { set_widget_flag(widget_flags::cache_global); }
        inline void unset_cache_global() { unset_widget_flag(widget_flags::cache_global); }
        inline struct viewport *viewport() const { return _viewport; }
        inline void set_viewport(struct viewport *viewport) { _viewport = viewport; }
        inline void attach_to_viewport(struct viewport *viewport) { set_viewport(viewport); }
        inline const amal::vec2 &root_viewport_origin() const { return _root_viewport_origin; }
        inline void set_root_viewport_origin(const amal::vec2 &origin) { _root_viewport_origin = origin; }
        inline bool has_event_handler(struct event_flags flag) const { return event_flags & flag; }
        inline void set_event_flags(struct event_flags value)
        {
            requested_event_flags = value;
            sync_widget_flags();
        }
        inline void add_event_flags(struct event_flags value)
        {
            requested_event_flags |= value;
            sync_widget_flags();
        }
        inline void remove_event_flags(struct event_flags value)
        {
            requested_event_flags &= ~value;
            sync_widget_flags();
        }
        inline u16 clip_id() const { return _rect.clip_id; }
        inline void set_clip_id(u16 id) { _rect.clip_id = id; }
        inline void ensure_own_clip_rect(const amal::vec4 &rect)
        {
            if (_own_clip_id == 0xFFFFu) _own_clip_id = push_clip_rect(rect);
            else update_clip_rect(_own_clip_id, rect);
            _rect.clip_id = _own_clip_id;
        }

        virtual void reset_clip_rect_records() { _own_clip_id = _rect.clip_id = 0xFFFFu; }
        virtual void rebuild_clip_rects() {}
        virtual void reset_draw_records() { reset_external_draw_cull_state(); }
        virtual void invalidate_style() { _widget_state_flags |= widget_state_flags::style_invalidated; }
        virtual bool update_locale() { return false; }
        virtual void add_state_flags_inherit(widget_state_flags flags)
        {
            if ((flags & widget_state_flags::visible) && !logically_visible())
            {
                _widget_state_flags &= ~widget_state_flags::visible;
                flags &= ~widget_state_flags::visible;
            }
            _widget_state_flags |= flags;
        }
        virtual void remove_state_flags_inherit(widget_state_flags flags) { _widget_state_flags &= ~flags; }
        virtual void sync_widget_flags() { sync_widget_flags(resolve_event_flags(requested_event_flags)); }

        // setters only change local widget state. use these explicit synchronization points when an attached
        // widget must immediately apply a changed style or rebuild its layout/draw data.
        inline void sync_widget_style() { detail::request_style_refresh(this); }
        inline void sync_widget(style_update_flags flags) { detail::request_widget_refresh(this, flags); }

        void update_draw_commands(draw_reason_flags reason = draw_reason_flags::none)
        {
            if (reason & (draw_reason_flags::full_redraw | draw_reason_flags::record))
            {
                _external_draw_culled = false;
                _external_draw_invalidated = false;
            }
            draw_ctx draw_ctx{reason};
            draw_local(draw_ctx);
        }

        void invalidate_draw_commands(draw_reason_flags reason = draw_reason_flags::none)
        {
            draw_ctx draw_ctx{reason | draw_reason_flags::invalidate};
            draw_local(draw_ctx);
        }

        void draw_local(draw_ctx &owner_ctx)
        {
            if (!visible() && !(owner_ctx.reason & draw_reason_flags::invalidate)) return;
            draw_ctx local_ctx(owner_ctx);
            if (disabled()) local_ctx.hit_allowed = false;
            if (_post_fx_chain)
            {
                auto *tail = _post_fx_chain;
                while (tail->next) tail = tail->next;
                tail->next = local_ctx.post_fx_chain;
                local_ctx.post_fx_chain = _post_fx_chain;
                draw(local_ctx);
                tail->next = nullptr;
                return;
            }
            draw(local_ctx);
        }

        virtual void update_layout_min_size_force() { set_required_size(size()); }
        // Returns the arrange target for callers that also request a parent layout.
        widget *invalidate_layout_measure() { return layout_update_target(layout_request::invalidate_measure); }

        inline bool update_layout_min_size()
        {
            if (style_invalidated()) update_style_invalidated();
            if (!layout_measure_required(true)) return false;
            update_layout_min_size_force();
            return true;
        }
        // min_size_known means update_layout_min_size_force() has already been run for this
        // subtree in the current measure/arrange transaction.
        virtual void update_layout(bool min_size_known = true)
        {
            (void)min_size_known;
            _layout_dirty_flags = layout_dirty_none;
            detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
        }
        virtual u32 depth_requirement() const { return 1u; }
        AUIK_EXPORT virtual void update_depth(const amal::vec2 &depth_range);
        AUIK_EXPORT virtual void back_hit_depth();
        AUIK_EXPORT virtual void restore_hit_depth();
        AUIK_NO_EXPORT virtual style_update_flags update_style() = 0;
        style_update_flags update_style_invalidated(widget **layout_target = nullptr)
        {
            auto &ctx = detail::get_context();
            const bool force_resolution = style_invalidated();
            const bool restore_styles_flag = force_resolution && !(ctx.dirty_flags & dirty_flags::styles);
            if (restore_styles_flag) ctx.dirty_flags |= dirty_flags::styles;
            const style_update_flags flags = update_style();
            if (restore_styles_flag) ctx.dirty_flags &= ~dirty_flags::styles;
            _widget_state_flags &= ~widget_state_flags::style_invalidated;
            if (flags & (style_update_flags::layout | style_update_flags::parent_layout))
            {
                auto *target = invalidate_layout_measure();
                if (layout_target) *layout_target = target;
            }
            return flags;
        }
        // A container may suppress event-driven style updates for a child that it does not currently draw.
        virtual bool accepts_child_style_update(const widget *) const { return true; }
        AUIK_NO_EXPORT virtual void draw(draw_ctx &) = 0;

        // controls whether a mouse press on this hit target replaces ctx.focus_id.
        // return false for technical targets that should preserve the current focus leaf.
        virtual bool accepts_focus_on_mouse_press(element_id) const { return true; }
        // Local bindings take precedence. The fallback is the active widget ID or AUIK_TAG_GLOBAL.
        virtual bool accepts_shortcut_context(u32) const { return true; }
        virtual bool accepts_event(struct event_flags type, const event_base &event) const
        {
            return type != event_flags::click || !static_cast<const click_event &>(event).context_request;
        }
        // allows selected widgets to receive hover transitions while another element is being dragged.
        virtual bool accepts_drag_hover(element_id drag_id, element_id hover_id) const
        {
            (void)drag_id;
            (void)hover_id;
            return false;
        }
        // relative drags may continue with a hidden cursor after reaching a host-window boundary.
        // the input dispatcher owns the raw-mouse lifecycle; widgets only opt into that policy.
        virtual bool allows_unbounded_drag() const { return false; }

        virtual u16 content_clip_id() const { return clip_id(); }
        virtual amal::vec4 content_clip_rect() const { return clip_rect(content_clip_id()); }

        bool should_skip_external_draw_update(const amal::vec4 &clip_rect)
        {
            const auto &rect = bounds();
            const f32 rect_l = rect.offset.x;
            const f32 rect_t = rect.offset.y;
            const f32 rect_r = rect_l + rect.size.x;
            const f32 rect_b = rect_t + rect.size.y;
            const f32 clip_l = clip_rect.x;
            const f32 clip_t = clip_rect.y;
            const f32 clip_r = clip_l + clip_rect.z;
            const f32 clip_b = clip_t + clip_rect.w;
            const bool culled = rect_r <= clip_l || rect_b <= clip_t || rect_l >= clip_r || rect_t >= clip_b;
            const bool skip = _external_draw_culled && _external_draw_invalidated && culled;
            _external_draw_culled = culled;
            if (!culled) _external_draw_invalidated = false;
            return skip;
        }

        bool external_draw_culled() const { return _external_draw_culled; }
        void mark_external_draw_invalidated() { _external_draw_invalidated = true; }
        void reset_external_draw_cull_state()
        {
            _external_draw_culled = false;
            _external_draw_invalidated = false;
        }

        AUIK_EXPORT virtual void on_attach();
        AUIK_EXPORT virtual void on_detach();
        virtual void on_scroll(const amal::vec2 &delta) {}
        virtual void on_focus(bool focused) {}
        virtual void on_hover(hover_state state) {}
        virtual void on_click(mouse_key key, key_press_state state, u32 click_count) {}
        virtual void on_drag(const amal::vec2 &delta, key_press_state state) {}
        // Zero declines an external offer and lets the parent choose.
        virtual u64 preferred_drop_type(acul::span<const u64> types) const;
        virtual void on_drop(element_id drag_id, element_id drop_id) {}
        virtual void on_key(key key, key_press_state state, key_mode mods) {}
        virtual void on_char_input(u32 char_code, u32 count) {}
        virtual void on_change(change_event &) {}

        inline void dispatch_hover(hover_state state);
        inline void dispatch_click(mouse_key key, key_press_state state, u32 click_count);
        virtual void dispatch_click(click_event &event);
        inline void dispatch_drag(const amal::vec2 &delta, key_press_state state);
        inline bool dispatch_drag_cancel(element_id origin);
        inline void dispatch_drop(element_id drag_id, element_id drop_id);
        inline void dispatch_scroll(const amal::vec2 &delta);
        inline void dispatch_focus(bool focused);
        inline bool dispatch_key(key key, key_press_state state, key_mode mods);
        inline void dispatch_char(u32 char_code, u32 count);

        inline bool mark_changed()
        {
            invalidate_layout_measure();
            change_event event{};
            event.target = id();
            for (class widget *widget = this; widget; widget = widget->parent()) widget->dispatch_change(event);
            return event.is_prevented_default();
        }

    protected:
        // required_size() and the arranged bounds are independent layout caches. these
        // flags keep their validity in widget so every widget can use the same contract.
        bool layout_measure_required(bool min_size_known) const
        {
            return !min_size_known || (_layout_dirty_flags & layout_dirty_measure);
        }
        bool layout_width_dirty() const { return _layout_dirty_flags & layout_dirty_width; }
        bool layout_height_dirty() const { return _layout_dirty_flags & layout_dirty_height; }
        bool layout_measure_was_updated() const { return _layout_dirty_flags & layout_measure_updated; }
        void invalidate_layout_arrange() { _layout_dirty_flags |= layout_dirty_width | layout_dirty_height; }

        inline bool dispatch_change();
        inline bool dispatch_change(change_event &e);

        inline void redraw_external(bool has_record, draw_reason_flags update_reason = draw_reason_flags::external)
        {
            if (has_record) update_draw_commands(update_reason);
            else update_draw_commands(draw_reason_flags::external | draw_reason_flags::record);
            detail::get_context().dirty_flags |= dirty_flags::redraw;
        }

        AUIK_EXPORT void sync_widget_flags(struct event_flags flags);

        struct widget_flags _synced_widget_flags = widget_flags::none;
        post_fx_chain *_post_fx_chain = nullptr;
        post_fx_chain *_disabled_post_fx = nullptr;

        virtual void on_disabled_changed(bool disabled) { (void)disabled; }

        static inline amal::vec2 resolve_style_size_from_inline(const amal::vec2 &inline_size,
                                                                const amal::vec2 &style_size)
        {
            return {size_inherit(inline_size.x) ? style_size.x : inline_size.x,
                    size_inherit(inline_size.y) ? style_size.y : inline_size.y};
        }

        inline void set_requested_size(const amal::vec2 &size)
        {
            if (_requested_size == size) return;
            _requested_size = size;
            set_layout_size(size);
        }

        enum layout_dirty_bits : u8
        {
            layout_dirty_none = 0,
            layout_dirty_measure = 1u << 0u,
            layout_dirty_width = 1u << 1u,
            layout_dirty_height = 1u << 2u,
            layout_measure_updated = 1u << 3u,
            layout_dirty_all = layout_dirty_measure | layout_dirty_width | layout_dirty_height
        };

        u32 _id;
        widget *_parent = nullptr;
        widget *_focus_parent = nullptr;
        enum depth_zone _depth_zone = depth_zone::work;
        amal::vec2 _depth_range{0.0f, 1.0f};
        amal::vec2 _root_viewport_origin{0.0f, 0.0f};
        amal::vec2 _inline_size = AUIK_SIZE_INHERIT;
        amal::vec2 _requested_size{AUIK_SIZE_X_FILL, AUIK_SIZE_Y_FIT};
        struct viewport *_viewport = nullptr;
        detail::rect_data _rect{};
        u16 _own_clip_id = 0xFFFFu;
        amal::vec2 _required_size{0.0f, 0.0f};
        u8 _layout_dirty_flags = layout_dirty_all;
        enum style_state _style_state = style_state::normal;
        bool _external_draw_culled = false;
        bool _external_draw_invalidated = false;
        widget_state_flags _widget_state_flags = widget_state_flags::none;
        user_bind *_user_bind = nullptr;

    private:
        friend struct detail::widget_state_access;
        friend AUIK_EXPORT widget *resolve_parent_layout_update_target(widget *, bool);

        enum class layout_request : u8
        {
            resolve,
            visibility_change,
            invalidate_measure
        };

        widget *layout_update_target(layout_request request)
        {
            const bool invalidate = request == layout_request::invalidate_measure;
            // A depth zone limits arrange. Measure dependencies can cross it
            // (e.g. a window measures its content block).
            auto *target = this;
            for (auto *node = this; node; node = node->_parent)
            {
                if (invalidate)
                {
                    node->_layout_dirty_flags |= layout_dirty_measure;
                    node->_layout_dirty_flags &= ~layout_measure_updated;
                }
                // A change to the boundary itself can still resize its parent.
                if (node != this && node->fixed()) break;
                if (target != node || !node->_parent) continue;
                if (node->_parent->_depth_zone == _depth_zone) target = node->_parent;
                else if (!invalidate)
                {
                    if (request == layout_request::visibility_change && node == this && position_undefined(position()))
                        return node->_parent;
                    break;
                }
            }
            return target;
        }
        friend void detail::defer_widget_update(widget *, acul::unique_function<void()>);

        acul::shared_ptr<bool> _deferred_update_live;
        struct user_data *_user_data = nullptr;

        void commit_initial_widget_state()
        {
            if (logically_visible() && (!_parent || _parent->visible()))
                add_state_flags_inherit(widget_state_flags::visible);
            else remove_state_flags_inherit(widget_state_flags::visible);
            _synced_widget_flags = widget_flags;
        }

        inline struct event_flags resolve_event_flags(struct event_flags flags) const
        {
            if (disabled()) return event_flags::none;
            if (read_only()) return event_flags::none;
            return flags;
        }

        inline void apply_disabled_post_effect()
        {
            if (!_disabled_post_fx) _disabled_post_fx = add_post_effect(get_disabled_post_effect());
        }

        inline void restore_pre_disabled_post_effect()
        {
            if (!_disabled_post_fx) return;
            remove_post_effect(_disabled_post_fx);
            _disabled_post_fx = nullptr;
        }

        inline void append_user_data_node(struct user_data *node);
        AUIK_NO_EXPORT void clear_user_data();
    };

    struct widget::user_data
    {
        u32 tag_id = AUIK_UD_CUSTOM_DATA;
        void *handle = nullptr;
        void (*destroy)(void *) = nullptr;
        user_data *pNext = nullptr;
    };

    struct widget::user_bind
    {
        explicit user_bind(widget *owner) : _owner(owner) {}

        user_bind &on_hover(acul::unique_function<void(hover_event &)> fn)
        {
            on_hover_fn = acul::move(fn);
            if (_owner && on_hover_fn) _owner->add_event_flags(event_flags::hover);
            return *this;
        }

        user_bind &on_click(acul::unique_function<void(click_event &)> fn)
        {
            on_click_fn = acul::move(fn);
            if (_owner && on_click_fn) _owner->add_event_flags(event_flags::click);
            return *this;
        }

        user_bind &on_drag(acul::unique_function<void(drag_event &)> fn)
        {
            on_drag_fn = acul::move(fn);
            if (_owner && on_drag_fn) _owner->add_event_flags(event_flags::drag);
            return *this;
        }

        // Return true after reverting the preview to consume Escape without a drop or release.
        user_bind &on_drag_cancel(acul::unique_function<bool(element_id)> fn)
        {
            on_drag_cancel_fn = acul::move(fn);
            return *this;
        }

        using drop_filter = u64 (*)(acul::span<const u64>);

        user_bind &on_drop(acul::unique_function<void(drop_event &)> fn, drop_filter filter = nullptr)
        {
            on_drop_fn = acul::move(fn);
            preferred_drop_type_fn = filter;
            if (_owner && on_drop_fn) _owner->add_event_flags(event_flags::drop);
            return *this;
        }

        user_bind &on_scroll(acul::unique_function<void(scroll_event &)> fn)
        {
            on_scroll_fn = acul::move(fn);
            if (_owner && on_scroll_fn) _owner->add_event_flags(event_flags::scroll);
            return *this;
        }

        user_bind &on_focus(acul::unique_function<void(focus_event &)> fn)
        {
            on_focus_fn = acul::move(fn);
            if (_owner && on_focus_fn) _owner->add_event_flags(event_flags::focus);
            return *this;
        }

        user_bind &on_key(acul::unique_function<void(key_event &)> fn)
        {
            on_key_fn = acul::move(fn);
            if (_owner && on_key_fn) _owner->add_event_flags(event_flags::key_input);
            return *this;
        }

        user_bind &on_char(acul::unique_function<void(char_event &)> fn)
        {
            on_char_fn = acul::move(fn);
            if (_owner && on_char_fn) _owner->add_event_flags(event_flags::char_input);
            return *this;
        }

        user_bind &on_change(acul::unique_function<void(change_event &)> fn)
        {
            on_change_fn = acul::move(fn);
            if (_owner && on_change_fn) _owner->add_event_flags(event_flags::change);
            return *this;
        }

        // instance lifecycle hooks are independent of public widget IDs.
        void (*on_attach_fn)(widget *) = nullptr;
        void (*on_detach_fn)(widget *) = nullptr;
        void (*on_destroy_fn)(widget *) = nullptr;
        acul::unique_function<void(hover_event &)> on_hover_fn = nullptr;
        acul::unique_function<void(click_event &)> on_click_fn = nullptr;
        acul::unique_function<void(drag_event &)> on_drag_fn = nullptr;
        acul::unique_function<bool(element_id)> on_drag_cancel_fn = nullptr;
        acul::unique_function<void(drop_event &)> on_drop_fn = nullptr;
        drop_filter preferred_drop_type_fn = nullptr;
        acul::unique_function<void(scroll_event &)> on_scroll_fn = nullptr;
        acul::unique_function<void(focus_event &)> on_focus_fn = nullptr;
        acul::unique_function<void(key_event &)> on_key_fn = nullptr;
        acul::unique_function<void(char_event &)> on_char_fn = nullptr;
        acul::unique_function<void(change_event &)> on_change_fn = nullptr;

    private:
        widget *_owner = nullptr;
    };

    template <class T, class... Args> inline T *widget::emplace_user_data(Args &&...args)
    {
        return emplace_user_data_tagged<T>(AUIK_UD_CUSTOM_DATA, acul::forward<Args>(args)...);
    }

    template <class T, class... Args> inline T *widget::emplace_user_data_tagged(u32 tag, Args &&...args)
    {
        auto *value = acul::alloc<T>(acul::forward<Args>(args)...);
        auto *node = acul::alloc<struct user_data>();
        node->tag_id = tag;
        node->handle = value;
        node->destroy = [](void *ptr) { acul::release(static_cast<T *>(ptr)); };
        append_user_data_node(node);
        return value;
    }

    inline void *widget::user_data(u32 tag) const
    {
        for (auto *node = _user_data; node; node = node->pNext)
            if (node->tag_id == tag) return node->handle;
        return nullptr;
    }

    template <class T> inline T *widget::user_data(u32 tag) const { return static_cast<T *>(user_data(tag)); }

    template <class T, class... Args> inline T *widget::emplace_user_data_head(u32 tag, Args &&...args)
    {
        auto *value = acul::alloc<T>(acul::forward<Args>(args)...);
        auto *node = acul::alloc<struct user_data>();
        node->tag_id = tag;
        node->handle = value;
        node->destroy = [](void *ptr) { acul::release(static_cast<T *>(ptr)); };
        node->pNext = _user_data;
        _user_data = node;
        return value;
    }

    inline u64 widget::preferred_drop_type(acul::span<const u64> types) const
    {
        return _user_bind && _user_bind->preferred_drop_type_fn ? _user_bind->preferred_drop_type_fn(types) : 0;
    }

    inline widget::user_bind &widget::bind()
    {
        if (!_user_bind) _user_bind = acul::alloc<struct user_bind>(this);
        return *_user_bind;
    }

    inline void widget::append_user_data_node(struct user_data *node)
    {
        if (!_user_data)
        {
            _user_data = node;
            return;
        }
        auto *tail = _user_data;
        while (tail->pNext) tail = tail->pNext;
        tail->pNext = node;
    }

    inline void widget::dispatch_hover(hover_state state)
    {
        hover_event e{};
        e.state = state;
        const auto &ctx = detail::get_context();
        e.target = state == hover_state::leave ? ctx.last_hover_id : ctx.hover_id;
        if (_user_bind && _user_bind->on_hover_fn)
        {
            _user_bind->on_hover_fn(e);
            if (e.is_prevented_default()) return;
        }
        on_hover(state);
    }

    template <typename Event, typename Filter>
    widget *resolve_event_target(widget *target, const Event &event, Filter filter)
    {
        for (; target; target = target->parent())
        {
            if (target->has_event_handler(Event::type) && target->accepts_event(Event::type, event) && filter(target))
                return target;
            if (!(target->forward_to_parent & Event::type)) break;
        }
        return nullptr;
    }

    template <typename Event> widget *resolve_event_target(widget *target, const Event &event)
    {
        return resolve_event_target(target, event, [](widget *) { return true; });
    }

    inline click_event make_click_event(mouse_key key, key_press_state state, u32 click_count)
    {
        click_event e{};
        e.key = key;
        e.state = state;
        e.click_count = click_count;
        const auto &io = detail::get_context().io;
        e.target = io.clicked_id;
        e.drag_id = io.drag_id;
        e.mods = io.active_mods;
        return e;
    }

    inline void widget::dispatch_click(mouse_key key, key_press_state state, u32 click_count)
    {
        auto event = make_click_event(key, state, click_count);
        dispatch_click(event);
    }

    inline void widget::dispatch_click(click_event &e)
    {
        if (_user_bind && _user_bind->on_click_fn)
        {
            _user_bind->on_click_fn(e);
            if (e.is_prevented_default()) return;
        }
        on_click(e.key, e.state, e.click_count);
    }

    inline void widget::dispatch_drag(const amal::vec2 &delta, key_press_state state)
    {
        drag_event e{};
        e.delta = delta;
        e.state = state;
        const auto &io = detail::get_context().io;
        e.origin = io.drag_id;
        e.mods = io.active_mods;
        if (_user_bind && _user_bind->on_drag_fn)
        {
            _user_bind->on_drag_fn(e);
            if (e.is_prevented_default()) return;
        }
        on_drag(delta, state);
    }

    inline bool widget::dispatch_drag_cancel(element_id origin)
    {
        return _user_bind && _user_bind->on_drag_cancel_fn && _user_bind->on_drag_cancel_fn(origin);
    }

    inline void widget::dispatch_drop(element_id drag_id, element_id drop_id)
    {
        drop_event e{};
        e.drag_id = drag_id;
        e.drop_id = drop_id;
        if (_user_bind && _user_bind->on_drop_fn)
        {
            _user_bind->on_drop_fn(e);
            if (e.is_prevented_default()) return;
        }
        on_drop(drag_id, drop_id);
    }

    inline void widget::dispatch_scroll(const amal::vec2 &delta)
    {
        scroll_event e{};
        e.delta = delta;
        if (_user_bind && _user_bind->on_scroll_fn)
        {
            _user_bind->on_scroll_fn(e);
            if (e.is_prevented_default()) return;
        }
        on_scroll(delta);
    }

    inline void widget::dispatch_focus(bool focused)
    {
        focus_event e{};
        e.focused = focused;
        if (_user_bind && _user_bind->on_focus_fn)
        {
            _user_bind->on_focus_fn(e);
            if (e.is_prevented_default()) return;
        }
        on_focus(focused);
    }

    inline bool widget::dispatch_key(key key, key_press_state state, key_mode mods)
    {
        key_event e{};
        e.key = key;
        e.state = state;
        e.mods = mods;
        if (_user_bind && _user_bind->on_key_fn)
        {
            _user_bind->on_key_fn(e);
            if (e.is_prevented_default()) return true;
        }
        on_key(key, state, mods);
        return false;
    }

    inline void widget::dispatch_char(u32 char_code, u32 count)
    {
        char_event e{};
        e.char_code = char_code;
        e.count = count;
        if (_user_bind && _user_bind->on_char_fn)
        {
            _user_bind->on_char_fn(e);
            if (e.is_prevented_default()) return;
        }
        on_char_input(char_code, count);
    }

    inline bool widget::dispatch_change()
    {
        change_event e{};
        e.target = id();
        e.current_target = id();
        return dispatch_change(e);
    }

    inline bool widget::dispatch_change(change_event &e)
    {
        e.current_target = id();
        if (_user_bind && _user_bind->on_change_fn) _user_bind->on_change_fn(e);
        if (!e.is_prevented_default()) on_change(e);
        return e.is_prevented_default();
    }

    namespace detail
    {
        struct widget_state_access
        {
            static void set_transient(class widget *widget, bool transient)
            {
                if (transient)
                {
                    if (!widget->attached() && !widget->transient()) widget->commit_initial_widget_state();
                    widget->_widget_state_flags |= widget_state_flags::transient;
                }
                else widget->_widget_state_flags &= ~widget_state_flags::transient;
            }
        };

        AUIK_EXPORT void setup_root_window(class widget *widget);
        AUIK_EXPORT void teardown_root_window(class widget *widget);
    } // namespace detail

    AUIK_EXPORT void raise_global_depth(class widget *widget);
    AUIK_EXPORT u32 get_global_depth_index(const widget *widget);
} // namespace auik

namespace acul
{
    template <> AUIK_EXPORT bin_stream &bin_stream::write(auik::widget *);
    template <> AUIK_EXPORT bin_stream &bin_stream::read(auik::widget *&);
} // namespace acul
