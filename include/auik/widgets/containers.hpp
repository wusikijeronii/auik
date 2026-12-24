#pragma once

#include <acul/type_traits.hpp>
#include "detail/popup_trigger.hpp"
#include "detail/scrollbar.hpp"
#include "scroll.hpp"
#include "text.hpp"

#define AUIK_TAG_BLOCK                   0x237AFC8Eu
#define AUIK_TAG_DRAW_BLOCK              0xB2F15B07u
#define AUIK_TAG_DUMMY                   0xD5A4C970u
#define AUIK_TAG_COLLAPSE_HEADER         0x565C9C5Eu
#define AUIK_TAG_COLLAPSE_HEADER_STATE   0xC03CA5C4u
#define AUIK_TAG_COLLAPSE_HEADER_TRIGGER 0x4ABB6689u
#define AUIK_TAG_WIDGET_STACK            0xE9A58F31u
#define AUIK_TAG_WIDGET_REF              0x7C5F435Au

namespace auik
{
    namespace detail
    {
        amal::vec2 compute_children_layout_required_size(const acul::vector<class widget *> &children,
                                                         const acul::vector<child_layout_flags> &layouts,
                                                         f32 inline_spacing_x, f32 wrap_width = 0.0f,
                                                         bool refresh_min_size = true);
        AUIK_EXPORT void layout_child_widgets(widget *layout_owner, const acul::vector<class widget *> &children,
                                              const acul::vector<child_layout_flags> &layouts,
                                              const amal::rect &content_rect, f32 inline_spacing_x);

        struct collapse_header_state_data final : public widget_state_data
        {
            bool expanded = true;

            u32 signature() const noexcept override { return AUIK_TAG_COLLAPSE_HEADER_STATE; }
        };

    } // namespace detail

    class AUIK_CLASS_EXPORT block : public widget, public umbf::block
    {
    public:
        acul::vector<class widget *> children;

        explicit block(u32 id, struct widget_flags widget_flags, u32 tag_id)
            : widget(id, widget_flags, event_flags::none, {{0.0f, 0.0f}, {0.0f, 0.0f}}, tag_id)
        {
        }

        ~block()
        {
            for (auto *child : children)
            {
                if (!child) continue;
                if (child->attached()) child->on_detach();
                child->set_parent(nullptr);
                child->set_focus_parent(nullptr);
                acul::release(child);
            }
        }

        void clear_children() { erase_children(0u, children.size()); }
        AUIK_EXPORT void erase_children(size_t first, size_t count);
        void erase_children_from(size_t first)
        {
            if (first < children.size()) erase_children(first, children.size() - first);
        }
        AUIK_EXPORT void add_child(widget *child, child_layout_flags layout = default_child_layout_flags());
        AUIK_EXPORT void add_children(const acul::vector<class widget *> &new_children,
                                      const acul::vector<child_layout_flags> &layouts = {});
        AUIK_EXPORT void add_child_to_background(widget *child,
                                                 child_layout_flags layout = default_child_layout_flags());
        AUIK_EXPORT void add_child_to_foreground(widget *child,
                                                 child_layout_flags layout = default_child_layout_flags());
        AUIK_EXPORT void set_child_layout(size_t index, child_layout_flags layout);
        AUIK_EXPORT void set_width(f32 value);
        AUIK_EXPORT void set_height(f32 value);
        AUIK_EXPORT void set_size(const amal::vec2 &value);
        void set_inline_spacing(f32 value) { _inline_spacing = value; }
        f32 inline_spacing() const { return _inline_spacing; }
        const acul::vector<child_layout_flags> &child_layouts() const { return _child_layouts; }
        amal::vec2 explicit_size() const { return _explicit_size; }

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void reset_clip_rect_records() override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void invalidate_style() override;
        AUIK_EXPORT bool update_locale() override;
        AUIK_EXPORT void add_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT void remove_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT u32 depth_requirement() const override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        u16 content_clip_id() const override { return parent() ? parent()->content_clip_id() : clip_id(); }
        u32 signature() const noexcept override { return AUIK_TAG_BLOCK; }
        umbf::block *as_snapshot_block() noexcept override { return this; }
        amal::vec4 content_clip_rect() const override
        {
            return parent() ? parent()->content_clip_rect() : clip_rect(content_clip_id());
        }
        AUIK_EXPORT void on_attach() override;
        AUIK_EXPORT void on_detach() override;
        AUIK_EXPORT void on_change(change_event &event) override;

    protected:
        AUIK_EXPORT virtual f32 resolved_inline_spacing() const;
        AUIK_EXPORT virtual amal::vec2 compute_content_min_size();
        AUIK_EXPORT virtual void layout_children(const amal::rect &content_rect);
        AUIK_EXPORT void update_layout_min_size_with(const amal::vec4 &margin, const amal::vec4 &padding);
        AUIK_EXPORT void update_layout_with(bool min_size_known, const amal::vec4 &margin, const amal::vec4 &padding);
        AUIK_EXPORT bool has_explicit_width() const;
        AUIK_EXPORT bool has_explicit_height() const;
        AUIK_EXPORT f32 resolved_explicit_width() const;
        AUIK_EXPORT f32 resolved_explicit_height() const;
        AUIK_EXPORT void refresh_child_layout(size_t index);
        AUIK_EXPORT void refresh_child_layouts();
        void set_content_layout(child_layout_flags value)
        {
            if (_content_layout == value) return;
            _content_layout = value;
            refresh_child_layouts();
        }
        acul::vector<child_layout_flags> _explicit_child_layouts;
        acul::vector<child_layout_flags> _child_layouts;
        child_layout_flags _content_layout = default_child_layout_flags();

    private:
        AUIK_EXPORT void add_child_to_layer(widget *child, child_layout_flags layout, enum depth_zone layer);
        AUIK_NO_EXPORT bool request_children_update();
        amal::vec2 _explicit_size = AUIK_SIZE_FIT;
        f32 _inline_spacing = 0.0f;
    };

    struct draw_block_flags_scope
    {
        enum enum_type
        {
            none = 0x0,
            clip_ignores_padding_x = 0x1,
            clip_ignores_padding_y = 0x2
        };
    };
    ACUL_ENUM_FLAGS(draw_block_flags);

    namespace detail
    {
        struct block_scroll_data : scroll_data
        {
            auik::style_id style_id = theme::STYLE_ID_INVALID;
            scrollbar *scrollbar_x = nullptr;
            scrollbar *scrollbar_y = nullptr;
            amal::vec4 content_padding{0.0f};
            bool clip_rect_overridden = false;
            amal::vec4 clip_rect_override{0.0f};
            u16 content_clip_id = 0xFFFFu;
            draw_block_flags flags = draw_block_flags::none;
            u32 scrollbar_track_style_tag = AUIK_STYLE_TAG_SCROLLBAR_TRACK_INTERNAL;
            u32 scrollbar_thumb_style_tag = AUIK_STYLE_TAG_SCROLLBAR_THUMB_INTERNAL;
        };

        class scrollable_block : public block
        {
        public:
            AUIK_EXPORT explicit scrollable_block(u32 id, struct widget_flags widget_flags, u32 tag_id);
            AUIK_EXPORT ~scrollable_block() override;

            AUIK_EXPORT style_update_flags update_style() override;
            AUIK_EXPORT void update_layout_min_size_force() override;
            AUIK_EXPORT void update_layout(bool min_size_known) override;
            AUIK_EXPORT void translate(const amal::vec2 &delta) override;
            AUIK_EXPORT void reset_clip_rect_records() override;
            AUIK_EXPORT void rebuild_clip_rects() override;
            AUIK_EXPORT void reset_draw_records() override;
            AUIK_EXPORT void invalidate_style() override;
            AUIK_EXPORT void add_state_flags_inherit(widget_state_flags flags) override;
            AUIK_EXPORT void remove_state_flags_inherit(widget_state_flags flags) override;
            AUIK_EXPORT u32 depth_requirement() const override;
            AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
            AUIK_EXPORT void back_hit_depth() override;
            AUIK_EXPORT void restore_hit_depth() override;
            AUIK_EXPORT void draw(draw_ctx &ctx) override;
            AUIK_EXPORT void on_scroll(const amal::vec2 &delta) override;
            AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
            AUIK_EXPORT void on_drag(const amal::vec2 &delta, key_press_state state) override;

            AUIK_EXPORT void set_scrollbar_style_tag(u32 track_tag_id);
            AUIK_EXPORT void set_scrollbar_style_tags(u32 track_tag_id, u32 thumb_tag_id);
            void set_content_padding(const amal::vec4 &value) { _scroll.content_padding = value; }
            amal::vec4 content_padding() const { return _scroll.content_padding; }
            void set_draw_block_flags(draw_block_flags flags) { _scroll.flags = flags; }
            struct draw_block_flags draw_block_flags() const { return _scroll.flags; }
            u32 scrollbar_track_style_tag() const { return _scroll.scrollbar_track_style_tag; }
            u32 scrollbar_thumb_style_tag() const { return _scroll.scrollbar_thumb_style_tag; }
            AUIK_EXPORT void override_content_clip_rect(const amal::vec4 &rect);
            bool has_visible_scrollbar_x() const { return _scroll.scrollbar_x && _scroll.scrollbar_x->visible(); }
            bool has_visible_scrollbar_y() const { return _scroll.scrollbar_y && _scroll.scrollbar_y->visible(); }
            void reset_scroll_offset() { _scroll.content_offset = {0.0f, 0.0f}; }
            AUIK_EXPORT void set_scroll_offset(const amal::vec2 &value);
            const amal::vec2 &scroll_offset() const { return _scroll.content_offset; }
            scroll_data *get_scroll_data() { return &_scroll; }
            const scroll_data *get_scroll_data() const { return &_scroll; }
            u16 content_clip_id() const override { return _scroll.content_clip_id; }
            amal::vec4 content_clip_rect() const override
            {
                if (_scroll.content_clip_id != 0xFFFFu) return clip_rect(_scroll.content_clip_id);
                if (clip_id() != 0xFFFFu) return clip_rect(clip_id());
                return parent() ? parent()->content_clip_rect() : get_main_viewport_rect();
            }

        protected:
            amal::vec2 scroll_content_size() const { return _scroll.content_size; }
            amal::vec2 scroll_view_size() const { return _scroll.view_size; }
            amal::vec2 content_offset() const { return _scroll.content_offset; }
            void set_scroll_style_id(style_id style_id) { _scroll.style_id = style_id; }
            style_id scroll_style_id() const { return _scroll.style_id; }

            AUIK_EXPORT void update_scroll_layout_min_size(const amal::vec4 &margin, const amal::vec4 &padding,
                                                           const amal::vec2 &style_min);
            AUIK_EXPORT void update_scroll_layout(bool min_size_known, const amal::vec4 &margin,
                                                  const amal::vec4 &padding, f32 inline_spacing);
            AUIK_EXPORT void ensure_scrollbars();
            AUIK_EXPORT void update_scroll_clip(const amal::vec2 &content_pos, const amal::vec2 &view_size);
            AUIK_EXPORT void rebuild_scroll_clip_rect();
            AUIK_EXPORT void rebuild_scroll_clip_rect(const amal::vec4 &padding);
            AUIK_EXPORT void request_scroll_layout_update(draw_reason_flags reason);
            AUIK_EXPORT style_extra_overflow scroll_overflow() const;
            AUIK_EXPORT static void scroll_to_callback(scroll_data &data, amal::axis axis);

            block_scroll_data _scroll{};
        };
    } // namespace detail

    class AUIK_CLASS_EXPORT draw_block : public detail::scrollable_block
    {
    public:
        AUIK_EXPORT explicit draw_block(u32 id, struct widget_flags widget_flags, u32 tag_id);
        ~draw_block() override = default;

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void reset_clip_rect_records() override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        u32 signature() const noexcept override { return AUIK_TAG_DRAW_BLOCK; }
        AUIK_EXPORT void set_style_tag(u32 tag_id);
        u32 style_tag() const { return _style_tag_id; }

    protected:
        AUIK_EXPORT f32 resolved_inline_spacing() const override;
        AUIK_EXPORT const style *draw_style() const;
        AUIK_EXPORT amal::vec4 draw_margin() const;
        AUIK_EXPORT amal::vec4 draw_padding() const;
        AUIK_EXPORT void sync_draw_bounds();

        detail::rect_data _bg_rect{};
        draw_data_id _bg_draw_id{};
        u32 _style_tag_id = 0u;
        u32 _border_mask_clear = 0u;
        style_selector _style{theme::STYLE_ID_INVALID, 0u};

        friend class table;
    };

    class widget_ref final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT explicit widget_ref(widget *target = nullptr,
                                        struct widget_flags widget_flags = widget_flags::visible |
                                                                           widget_flags::cache_snapshot);
        AUIK_EXPORT ~widget_ref() override;

        AUIK_EXPORT void set_target(widget *target);
        widget *target() const { return _target; }
        AUIK_EXPORT void set_ref_active(bool active);
        bool ref_active() const { return _ref_active; }

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void reset_clip_rect_records() override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void invalidate_style() override;
        AUIK_EXPORT bool update_locale() override;
        AUIK_EXPORT u32 depth_requirement() const override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        u32 signature() const noexcept override { return AUIK_TAG_WIDGET_REF; }
        umbf::block *as_snapshot_block() noexcept override { return this; }
        AUIK_EXPORT amal::vec2 requested_size() const override;
        u16 content_clip_id() const override { return clip_id(); }
        amal::vec4 content_clip_rect() const override
        {
            return clip_id() != 0xFFFFu ? clip_rect(clip_id()) : get_main_viewport_rect();
        }

    private:
        void save_target_layout();
        void restore_target_layout();
        void apply_target_layout();

        widget *_target = nullptr;
        widget *_saved_parent = nullptr;
        bool _ref_active = false;
        bool _saved_layout_valid = false;
        amal::vec2 _saved_position{0.0f, 0.0f};
        amal::vec2 _saved_size{0.0f, 0.0f};
    };

    class widget_stack final : public widget, public umbf::block
    {
    public:
        AUIK_EXPORT explicit widget_stack(struct widget_flags widget_flags = widget_flags::visible |
                                                                             widget_flags::attachable |
                                                                             widget_flags::cache_snapshot);
        AUIK_EXPORT ~widget_stack() override;

        AUIK_EXPORT void clear_children();
        AUIK_EXPORT void add_child(widget *child);
        AUIK_EXPORT void set_active_index(size_t index);
        size_t active_index() const { return _active_index; }
        widget *active_child() const;
        AUIK_EXPORT bool is_active_child(const widget *child) const;
        size_t child_count() const { return _children.size(); }
        const acul::vector<class widget *> &children() const { return _children; }

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT bool accepts_child_style_update(const widget *child) const override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void reset_clip_rect_records() override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void invalidate_style() override;
        AUIK_EXPORT bool update_locale() override;
        AUIK_EXPORT void add_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT void remove_state_flags_inherit(widget_state_flags flags) override;
        AUIK_EXPORT u32 depth_requirement() const override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_attach() override;
        AUIK_EXPORT void on_detach() override;
        u32 signature() const noexcept override { return AUIK_TAG_WIDGET_STACK; }
        umbf::block *as_snapshot_block() noexcept override { return this; }
        AUIK_EXPORT amal::vec2 requested_size() const override;
        u16 content_clip_id() const override { return parent() ? parent()->content_clip_id() : clip_id(); }
        amal::vec4 content_clip_rect() const override
        {
            return parent() ? parent()->content_clip_rect() : clip_rect(content_clip_id());
        }

    private:
        void set_child_ref_active(widget *child, bool active);

        acul::vector<class widget *> _children;
        size_t _active_index = 0u;
    };

    namespace detail
    {
        struct collapse_header_changes_scope
        {
            enum enum_type : u8
            {
                label = 0x01,
                expanded = 0x02,
                style = 0x04
            };
        };
        ACUL_ENUM_FLAGS(collapse_header_changes);
    } // namespace detail

    class collapse_header final : public block
    {
    public:
        AUIK_EXPORT explicit collapse_header(u32 id, string_view label, bool expanded, struct widget_flags widget_flags,
                                             u32 style_tag_id);
        AUIK_EXPORT ~collapse_header() override;

        // Batch property changes, then call mark_changed() once on the header.
        AUIK_EXPORT void set_label(string_view value);
        AUIK_EXPORT const acul::string &label() const;
        bool translated_label() const { return _label && _label->translated_text(); }
        const char *label_literal() const { return _label ? _label->translated_text_literal() : nullptr; }
        AUIK_EXPORT void set_expanded(bool value);
        bool expanded() const { return _expanded; }
        void toggle() { set_expanded(!_expanded); }
        AUIK_EXPORT void set_style_tag(u32 tag_id);
        u32 style_tag() const { return _style.tag_id; }
        AUIK_EXPORT void set_closed_style_tag(u32 tag_id);
        u32 closed_style_tag() const { return _closed_style_tag; }
        AUIK_EXPORT void set_content_style_tag(u32 tag_id);
        u32 content_style_tag() const { return _content_style.tag_id; }
        AUIK_EXPORT void set_trigger_style_tag(u32 tag_id);
        u32 trigger_style_tag() const { return _trigger_style_tag; }

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        AUIK_EXPORT void translate(const amal::vec2 &delta) override;
        AUIK_EXPORT void rebuild_clip_rects() override;
        AUIK_EXPORT void reset_draw_records() override;
        AUIK_EXPORT void invalidate_style() override;
        AUIK_EXPORT bool update_locale() override;
        AUIK_EXPORT void update_depth(const amal::vec2 &depth_range) override;
        AUIK_EXPORT void back_hit_depth() override;
        AUIK_EXPORT void restore_hit_depth() override;
        AUIK_EXPORT void draw(draw_ctx &ctx) override;
        AUIK_EXPORT void on_click(mouse_key key, key_press_state state, u32 click_count) override;
        AUIK_EXPORT void on_attach() override;
        AUIK_EXPORT void on_detach() override;
        AUIK_EXPORT void add_state_flags_inherit(widget_state_flags flags) override;
        u32 signature() const noexcept override { return AUIK_TAG_COLLAPSE_HEADER; }

    protected:
        AUIK_EXPORT void on_change(change_event &event) override;
        AUIK_EXPORT amal::vec2 compute_content_min_size() override;
        AUIK_EXPORT void layout_children(const amal::rect &content_rect) override;

    private:
        void sync_expanded_state();
        void apply_expansion_change();
        u32 current_header_style_tag() const;

        text *_label = nullptr;
        detail::popup_trigger *_trigger = nullptr;
        draw_data_id _header_bg{};
        draw_data_id _content_bg{};
        detail::rect_data _header_rect{};
        detail::rect_data _content_rect{};
        style_selector _style;
        style_selector _content_style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_COLLAPSE_HEADER_CONTENT};
        u32 _closed_style_tag = AUIK_STYLE_TAG_COLLAPSE_HEADER_CLOSED;
        u32 _trigger_style_tag = AUIK_STYLE_TAG_COLLAPSE_HEADER_TRIGGER;
        bool _expanded = true;
        detail::collapse_header_changes _changes{};
    };

    class AUIK_CLASS_EXPORT dummy final : public widget, public umbf::block
    {
    public:
        explicit dummy(u32 id, amal::vec2 size, struct widget_flags widget_flags)
            : widget(id, widget_flags, event_flags::none, {{0.0f, 0.0f}, size}, AUIK_TAG_DUMMY), _style({})
        {
        }

        AUIK_EXPORT style_update_flags update_style() override;
        AUIK_EXPORT void update_layout_min_size_force() override;
        AUIK_EXPORT void update_layout(bool min_size_known) override;
        void draw(draw_ctx &) override {}
        u32 signature() const noexcept override { return AUIK_TAG_DUMMY; }
        umbf::block *as_snapshot_block() noexcept override { return this; }
        u32 style_tag() const { return _style_tag_id; }
        void set_style_tag(u32 tag_id)
        {
            _style_tag_id = tag_id;
            _style = {theme::STYLE_ID_INVALID, tag_id};
        }

    private:
        u32 _style_tag_id = 0u;
        style_selector _style;
    };

    inline block *make_block(u32 id = AUIK_TAG_BLOCK)
    {
        return acul::alloc<block>(id, widget_flags::visible | widget_flags::attachable, AUIK_TAG_BLOCK);
    }

    inline draw_block *make_draw_block(u32 id)
    {
        return acul::alloc<draw_block>(id, widget_flags::visible | widget_flags::attachable | widget_flags::hittable,
                                       AUIK_TAG_DRAW_BLOCK);
    }

    inline draw_block *make_draw_block() { return make_draw_block(AUIK_TAG_DRAW_BLOCK); }

    inline dummy *make_dummy(amal::vec2 size = AUIK_SIZE_AUTO)
    {
        return acul::alloc<dummy>(AUIK_TAG_DUMMY, size, widget_flags::visible);
    }

    inline widget_stack *make_widget_stack() { return acul::alloc<widget_stack>(); }

    inline widget_ref *make_widget_ref(widget *target = nullptr) { return acul::alloc<widget_ref>(target); }

    inline collapse_header *make_collapse_header(u32 id, string_view label, bool expanded = true)
    {
        return acul::alloc<collapse_header>(id, label, expanded,
                                            widget_flags::visible | widget_flags::attachable | widget_flags::hittable |
                                                widget_flags::cache_snapshot,
                                            AUIK_STYLE_TAG_COLLAPSE_HEADER);
    }

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream block;
        extern AUIK_EXPORT const umbf::registry::block_stream draw_block;
        extern AUIK_EXPORT const umbf::registry::block_stream widget_stack;
        extern AUIK_EXPORT const umbf::registry::block_stream widget_ref;
        extern AUIK_EXPORT const umbf::registry::block_stream collapse_header;
        extern AUIK_EXPORT const umbf::registry::block_stream collapse_header_state;
        extern AUIK_EXPORT const umbf::registry::block_stream dummy;
    } // namespace streams
} // namespace auik
