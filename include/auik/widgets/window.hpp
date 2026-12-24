#pragma once

#include <acul/type_traits.hpp>
#include <acul/utility.hpp>
#include "containers.hpp"
#include "menu.hpp"

#define AUIK_TAG_WINDOW          0xB4382179u
#define AUIK_TAG_WINDOW_STATE    0x7D900222u
#define AUIK_TAG_VIEWPORT_WINDOW 0x965E5D42u
#define AUIK_TAG_WINDOW_HEADER   0x663566BEu
#define AUIK_TAG_WINDOW_CONTENT  0x2E80C7A1u

namespace auik
{
    struct window_state_data final : public detail::widget_state_data
    {
        amal::rect bounds{};

        u32 signature() const noexcept override { return AUIK_TAG_WINDOW_STATE; }
    };

    class popup_menu;
    class rubber_band;

    struct rubber_band_commit_event
    {
        rubber_band *band = nullptr;
        key_mode mods{};
    };

    struct window_flags_scope
    {
        enum enum_type
        {
            none = 0x0,
            resizable = 0x1,
            movable = 0x2,
            decorated = 0x4,
            docked = 0x8,
            dockable = 0x10,
            closable = 0x20,
            rubber_band = 0x100
        };
    };
    ACUL_ENUM_FLAGS(window_flags);

    constexpr inline window_flags get_decorated_window_flags()
    {
        return window_flags::resizable | window_flags::movable | window_flags::decorated | window_flags::dockable;
    }
    constexpr inline window_flags get_fixed_window_flags() { return window_flags::decorated; }
    constexpr inline window_flags get_popup_window_flags() { return window_flags::movable; }

    class AUIK_CLASS_EXPORT window : public widget, public umbf::block
    {
    private:
        class content_block final : public detail::scrollable_block
        {
        public:
            content_block(u32 id, struct widget_flags widget_flags, u32 tag_id)
                : detail::scrollable_block(id, widget_flags, tag_id)
            {
            }

            AUIK_EXPORT bool apply_window_style(style_id style_id, const class style &style);
        };

        friend class dockspace;
        content_block *_content_block = nullptr;

    public:
        acul::vector<class widget *> &children;
        auik::window_flags window_flags;

        AUIK_EXPORT bool accepts_shortcut_context(u32 context_id) const override;

        AUIK_EXPORT window(u32 id, string_view title, const amal::rect &bounds, auik::window_flags window_flags,
                           struct widget_flags widget_flags, draw_block *header = nullptr);
        AUIK_EXPORT ~window() override;
        AUIK_EXPORT void set_header(draw_block *header);
        AUIK_EXPORT void sync_window_flags();
        AUIK_EXPORT void bind_header_title(text *text);
        draw_block *header() const { return _header; }

        AUIK_EXPORT void clear_children();
        AUIK_EXPORT void erase_children(size_t first, size_t count);
        void erase_children_from(size_t first)
        {
            if (_content_block) _content_block->erase_children_from(first);
        }
        AUIK_EXPORT void add_child(widget *child, child_layout_flags layout = default_child_layout_flags());
        AUIK_EXPORT void add_children(const acul::vector<class widget *> &new_children);
        AUIK_EXPORT void set_menu_bar(menu_bar *menu);
        class menu_bar *menu_bar() const { return _menu_bar; }
        AUIK_EXPORT void override_content_clip_rect(const amal::vec4 &rect);
        const amal::vec2 &min_size() const { return _min_size; }
        void set_auto_size(bool width = true, bool height = true)
        {
            _auto_size = {width, height};
            set_size({width ? AUIK_SIZE_X_FIT : size().x, height ? AUIK_SIZE_Y_FIT : size().y});
        }
        void set_auto_position(bool x = true, bool y = true)
        {
            _auto_position = {x, y};
            _auto_position_resolved = false;
        }
        void begin_external_move_drag()
        {
            _move_drag_active = true;
            _resize_dir = {0, 0};
        }

        void on_context_menu(acul::unique_function<bool(const amal::vec2 &)> fn) { _context_menu = acul::move(fn); }
        using widget::dispatch_click;
        AUIK_EXPORT bool accepts_event(struct event_flags type, const event_base &event) const override;
        AUIK_EXPORT void dispatch_click(click_event &event) override;
        AUIK_EXPORT virtual bool open_context_menu(const amal::vec2 &position);
        rubber_band *get_rubber_band() const { return _rubber_band; }
        void on_rubber_band_commit(acul::unique_function<void(rubber_band_commit_event &)> callback)
        {
            _on_rubber_band_commit = acul::move(callback);
        }
        string_view get_title() const { return _title; }
        AUIK_EXPORT void set_title(string_view title);
        auik::block *content_block() { return _content_block; }
        const auik::block *content_block() const { return _content_block; }
        scroll_data *get_scroll_data() { return _content_block ? _content_block->get_scroll_data() : nullptr; }
        const scroll_data *get_scroll_data() const
        {
            return _content_block ? _content_block->get_scroll_data() : nullptr;
        }
        void reset_content_scroll_offset()
        {
            if (_content_block) _content_block->reset_scroll_offset();
        }
        void center_content_on(const widget *child)
        {
            if (!_content_block || !child || !child->visible() || !_content_block->has_visible_scrollbar_y()) return;
            const f32 child_center = child->position().y + child->size().y * 0.5f;
            const f32 viewport_center = _content_block->position().y + _content_block->size().y * 0.5f;
            _content_block->set_scroll_offset(
                {_content_block->scroll_offset().x, amal::max(child_center - viewport_center, 0.0f)});
        }
        const acul::vector<child_layout_flags> &child_layouts() const { return _content_block->child_layouts(); }
        using value_type = widget *;
        using iterator = acul::vector<value_type>::iterator;
        using const_iterator = acul::vector<value_type>::const_iterator;

        iterator begin() { return children.begin(); }
        iterator end() { return children.end(); }
        const_iterator begin() const { return children.begin(); }
        const_iterator end() const { return children.end(); }
        const_iterator cbegin() const { return children.cbegin(); }
        const_iterator cend() const { return children.cend(); }
        bool empty() const { return children.empty(); }
        size_t child_size() const { return children.size(); }
        value_type front() { return children.front(); }
        value_type back() { return children.back(); }
        const value_type front() const { return children.front(); }
        const value_type back() const { return children.back(); }
        value_type *data() { return children.data(); }
        const value_type *data() const { return children.data(); }
        void set_window_style_tag(u32 tag_id)
        {
            _window_style_tag = tag_id;
            _window_style = {theme::STYLE_ID_INVALID, tag_id};
        }
        u32 window_style_tag() const { return _window_style_tag; }
        void set_dock_style_tag(u32 tag_id)
        {
            _dock_style_tag = tag_id;
            _window_style.id = theme::STYLE_ID_INVALID;
        }
        u32 dock_style_tag() const { return _dock_style_tag; }
        AUIK_EXPORT bool preserves_dock_size() const;

        AUIK_EXPORT virtual style_update_flags update_style() override;
        AUIK_EXPORT void reset_clip_rect_records() override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void invalidate_style() override;
        AUIK_EXPORT bool update_locale() override;
        AUIK_EXPORT virtual void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT u32 depth_requirement() const override;
        AUIK_EXPORT virtual void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT virtual void back_hit_depth() override;
        AUIK_EXPORT virtual void restore_hit_depth() override;
        AUIK_EXPORT virtual void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        inline void sync_widget_flags() override
        {
            widget::sync_widget_flags(requested_event_flags | _window_event_flags);
        }
        AUIK_EXPORT virtual void draw(draw_ctx &ctx) override;
        u32 signature() const noexcept override { return AUIK_TAG_WINDOW; }
        umbf::block *as_snapshot_block() noexcept override { return this; }

    private:
        acul::string _title_storage;
        string_view _title;
        amal::vec2 _min_size{0.0f, 0.0f};
        amal::bvec2 _auto_size{false, false};
        amal::bvec2 _auto_position{false, false};
        bool _auto_position_resolved = false;
        draw_block *_header = nullptr;
        text *_header_title = nullptr;
        acul::unique_function<bool(const amal::vec2 &)> _context_menu;
        auik::menu_bar *_menu_bar = nullptr;
        rubber_band *_rubber_band = nullptr;
        acul::unique_function<void(rubber_band_commit_event &)> _on_rubber_band_commit = nullptr;
        amal::ivec2 _resize_dir{0, 0};
        bool _move_drag_active = false;
        detail::rect_data _resize_hit_rect{};
        f32 _resize_hit_depth = 0.0f;
        draw_data_id _resize_hit_draw_id{};
        draw_data_id _bg_draw_id{};
        auik::event_flags _window_event_flags = event_flags::none;
        u32 _window_style_tag = AUIK_STYLE_TAG_WINDOW;
        u32 _dock_style_tag = AUIK_STYLE_TAG_DOCKED_WINDOW;
        mutable style_selector _window_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_WINDOW};

    protected:
        // window subclasses may extend attach/detach while preserving the base window tree lifecycle.
        AUIK_EXPORT virtual void on_attach() override;
        AUIK_EXPORT virtual void on_detach() override;
        AUIK_EXPORT void add_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT void remove_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT virtual void on_change(change_event &event) override;

    private:
        AUIK_EXPORT virtual bool accepts_focus_on_mouse_press(element_id hit_id) const override;
        virtual u16 content_clip_id() const override { return clip_id(); }
        virtual amal::vec4 content_clip_rect() const override
        {
            if (_content_block && _content_block->content_clip_id() != 0xFFFFu)
                return clip_rect(_content_block->content_clip_id());
            if (clip_id() != 0xFFFFu) return clip_rect(clip_id());
            return get_main_viewport_rect();
        }
        AUIK_NO_EXPORT void sync_window_event_flags(bool scroll, bool hover);
        AUIK_NO_EXPORT void sync_rubber_band();
        AUIK_NO_EXPORT void commit_rubber_band();
        AUIK_NO_EXPORT void redraw_decorations(draw_reason_flags reason = draw_reason_flags::none);

        AUIK_EXPORT virtual void on_scroll(const amal::vec2 &delta) override;
        AUIK_EXPORT virtual void on_drag(const amal::vec2 &delta, key_press_state state) override;
        AUIK_EXPORT virtual void on_focus(bool focused) override;
        AUIK_EXPORT virtual void on_hover(hover_state state) override;
        AUIK_EXPORT virtual void on_click(mouse_key key, key_press_state state, u32 click_count) override;
        AUIK_NO_EXPORT void set_window_required_size(const amal::vec4 &border, const amal::vec2 &content,
                                                     f32 chrome_height);
        AUIK_NO_EXPORT const style &resolved_window_style() const;
    };

    inline window *make_decorated_window(u32 id, string_view title = "",
                                         const amal::rect &bounds = {AUIK_POS_IGNORE, AUIK_SIZE_AUTO})
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<window>(id, title, bounds, get_decorated_window_flags(), widget_flags);
    }

    inline window *make_decorated_window(u32 id, draw_block *header,
                                         const amal::rect &bounds = {AUIK_POS_IGNORE, AUIK_SIZE_AUTO})
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<window>(id, string_view{}, bounds, get_decorated_window_flags(), widget_flags, header);
    }

    inline window *make_popup_window(u32 id, const amal::rect &bounds = {AUIK_POS_IGNORE, AUIK_SIZE_AUTO})
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        return acul::alloc<window>(id, "", bounds, get_popup_window_flags(), widget_flags);
    }

    inline window *make_viewport_window(u32 id, string_view title = "")
    {
        constexpr widget_flags widget_flags =
            widget_flags::visible | widget_flags::attachable | widget_flags::cache_snapshot | widget_flags::hittable;
        auto *window = acul::alloc<auik::window>(id, title, amal::rect{AUIK_POS_IGNORE, AUIK_SIZE_FILL},
                                                 get_popup_window_flags(), widget_flags);
        window->set_rect_tag_id(AUIK_TAG_VIEWPORT_WINDOW);
        return window;
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream window;
        extern AUIK_EXPORT const umbf::registry::block_stream window_state;
    } // namespace streams
} // namespace auik
