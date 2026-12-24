#include <acul/utility.hpp>
#include <acul/assert.hpp>
#include <auik/auik.hpp>
#include <auik/detail/depth.hpp>
#include <auik/pipelines.hpp>
#include <auik/sound.hpp>
#include <auik/widgets/checkbox.hpp>
#include <auik/widgets/containers.hpp>
#include <auik/widgets/image.hpp>
#include <auik/widgets/modal_window.hpp>
#include <auik/widgets/text.hpp>
#include <auik/widgets/text_button.hpp>
#include "../core/session_stream_utils.hpp"

#define MODAL_INTERNAL_WIDGET_FLAGS          (widget_flags::visible)
#define MODAL_INTERNAL_HITTABLE_WIDGET_FLAGS (widget_flags::visible | widget_flags::hittable)

namespace auik
{
    static inline bool point_in_rect(const amal::vec2 &point, const amal::rect &rect)
    {
        return point.x >= rect.offset.x && point.y >= rect.offset.y && point.x < rect.offset.x + rect.size.x &&
               point.y < rect.offset.y + rect.size.y;
    }

    class modal_controls_row final : public widget
    {
    public:
        modal_controls_row(u32 owner_id, checkbox *checkbox, text *label, acul::vector<text_button *> buttons)
            : widget(AUIK_MODAL_CONTROLS_ID, MODAL_INTERNAL_WIDGET_FLAGS, event_flags::none,
                     {{0.0f, 0.0f}, AUIK_SIZE_INHERIT}, AUIK_STYLE_TAG_MODAL_CONTROLS_AREA),
              _owner_id(owner_id),
              _controls_style({theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_MODAL_CONTROLS_AREA}),
              _checkbox(checkbox),
              _label(label),
              _buttons(acul::move(buttons))
        {
            add_control(_checkbox, make_layout_flags(child_layout::inline_, horizontal_align::left, vertical_align::center));
            add_control(_label, make_layout_flags(child_layout::inline_, horizontal_align::left, vertical_align::center));
            configure_control_hit_rect(_checkbox, AUIK_MODAL_BATCH_ID, 0u);
            for (auto *button : _buttons)
                add_control(button, make_layout_flags(child_layout::inline_, horizontal_align::right, vertical_align::center));
            for (u32 i = 0; i < _buttons.size(); ++i) configure_control_hit_rect(_buttons[i], AUIK_MODAL_BUTTON_ID, i);
        }

        ~modal_controls_row() override
        {
            // The queue reuses its label across dialogs.
            if (_label)
            {
                _label->reset_draw_records();
                _label->set_focus_parent(nullptr);
                _label->set_parent(nullptr);
            }
            for (auto *child : _children)
                if (child != _label) acul::release(child);
        }

        style_update_flags update_style() override
        {
            const u32 parent_id = parent() ? parent()->id() : 0u;
            style_update_flags flags = resolve_style_selector(_controls_style, id(), parent_id, style_state());
            const auto transition = detail::get_widget_style_selector_transition(_owner_id);
            if (_label) flags |= _label->update_style_invalidated();
            if (_checkbox)
            {
                const bool selected =
                    transition.current_id.widget_id == _owner_id && transition.current_id.tag_id == AUIK_MODAL_BATCH_ID;
                const enum style_state checkbox_state = selected ? transition.current_state : style_state::normal;
                _checkbox->set_style_state(checkbox_state);
                flags |= _checkbox->update_style_invalidated();
            }
            for (u32 i = 0; i < _buttons.size(); ++i)
            {
                auto *button = _buttons[i];
                if (!button) continue;
                const bool selected = transition.current_id.widget_id == _owner_id &&
                                      transition.current_id.tag_id == AUIK_MODAL_BUTTON_ID &&
                                      transition.current_id.element_id == i;
                button->set_style_state(selected ? transition.current_state : style_state::normal);
                flags |= button->update_style_invalidated();
            }
            return flags;
        }

        void update_layout_min_size_force() override
        {
            const auto &controls_style = get_theme()->get_style(_controls_style.id);
            const amal::vec4 controls_margin = controls_style.margin();
            const amal::vec4 controls_padding = controls_style.padding();
            const f32 gap = inline_gap();
            const amal::vec2 row_size = detail::compute_children_layout_required_size(_children, _child_layouts, gap);
            set_required_size(
                {controls_margin.x + controls_margin.z + controls_padding.x + controls_padding.z + row_size.x,
                 controls_margin.y + controls_margin.w + controls_padding.y + controls_padding.w + row_size.y});
        }
        void update_layout(bool min_size_known) override
        {
            if (layout_measure_required(min_size_known)) update_layout_min_size_force();
            ACUL_ENSURE(parent() && "modal_controls_row must have parent");
            set_clip_id(parent()->content_clip_id());

            const auto &controls_style = get_theme()->get_style(_controls_style.id);
            const amal::vec4 controls_margin = controls_style.margin();
            const amal::vec4 controls_padding = controls_style.padding();
            const f32 gap = inline_gap();

            const amal::vec2 origin = position();
            const f32 outer_width = size().x > 0.0f ? size().x : required_size().x;
            const f32 outer_height = required_size().y;
            set_position({origin.x + controls_margin.x, origin.y + controls_margin.y});
            set_layout_size({amal::max(outer_width - controls_margin.x - controls_margin.z, 0.0f),
                             amal::max(outer_height - controls_margin.y - controls_margin.w, 0.0f)});
            widget::update_layout(true);

            const amal::vec2 content_pos = position() + amal::vec2{controls_padding.x, controls_padding.y};
            const amal::vec2 content_size = {amal::max(size().x - controls_padding.x - controls_padding.z, 0.0f),
                                             amal::max(size().y - controls_padding.y - controls_padding.w, 0.0f)};
            amal::rect row{content_pos, content_size};
            if (!_checkbox)
            {
                row.size.x = amal::min(row.size.x, required_size().x - controls_margin.x - controls_margin.z -
                                                       controls_padding.x - controls_padding.z);
                row.offset.x += (content_size.x - row.size.x) * 0.5f;
            }
            detail::layout_child_widgets(this, _children, _child_layouts, row, gap);
        }

        void translate(const amal::vec2 &delta) override
        {
            if (delta.x == 0.0f && delta.y == 0.0f) return;
            widget::translate(delta);
            for (auto *child : _children)
                if (child) child->translate(delta);
        }

        void rebuild_clip_rects() override
        {
            if (parent()) set_clip_id(parent()->content_clip_id());
            for (auto *child : _children)
                if (child) child->rebuild_clip_rects();
        }

        void reset_draw_records() override
        {
            for (auto *child : _children)
                if (child) child->reset_draw_records();
        }

        void update_depth(const amal::vec2 &depth_range) override
        {
            widget::update_depth(depth_range);
            for (auto *child : _children)
                if (child) child->update_depth(depth_range);
        }

        void back_hit_depth() override
        {
            widget::back_hit_depth();
            for (auto *child : _children)
                if (child) child->back_hit_depth();
        }

        void restore_hit_depth() override
        {
            widget::restore_hit_depth();
            for (auto *child : _children)
                if (child) child->restore_hit_depth();
        }

        void draw(draw_ctx &ctx) override
        {
            if (_checkbox)
            {
                draw_ctx checkbox_ctx = ctx;
                configure_control_hit_rect(_checkbox, AUIK_MODAL_BATCH_ID, 0u);
                _checkbox->draw_local(checkbox_ctx);
            }
            if (_label)
            {
                draw_ctx label_ctx = ctx;
                label_ctx.hit_allowed = false;
                _label->draw_local(label_ctx);
            }
            for (u32 i = 0; i < _buttons.size(); ++i)
            {
                auto *button = _buttons[i];
                if (!button) continue;
                draw_ctx button_ctx = ctx;
                configure_control_hit_rect(button, AUIK_MODAL_BUTTON_ID, i);
                button->draw_local(button_ctx);
            }
        }

        u16 content_clip_id() const override { return parent() ? parent()->content_clip_id() : clip_id(); }
        amal::vec4 content_clip_rect() const override
        {
            return parent() ? parent()->content_clip_rect() : clip_rect(content_clip_id());
        }

    private:
        u32 _owner_id = 0u;
        style_selector _controls_style;
        checkbox *_checkbox = nullptr;
        text *_label = nullptr;
        acul::vector<class widget *> _children;
        acul::vector<child_layout_flags> _child_layouts;
        acul::vector<text_button *> _buttons;

        void add_control(widget *child, child_layout_flags layout)
        {
            if (!child) return;
            child->set_parent(this);
            child->set_focus_parent(this);
            _children.push_back(child);
            _child_layouts.push_back(layout);
        }

        void configure_control_hit_rect(widget *child, u32 tag_id, u32 element_id) const
        {
            if (!child) return;
            auto &rect = child->rect();
            rect.id.widget_id = _owner_id;
            rect.id.tag_id = tag_id;
            rect.id.element_id = element_id;
        }

        f32 inline_gap() const
        {
            if (!parent()) return 4.0f;
            auto *theme = get_theme();
            const u32 parent_id = parent()->parent() ? parent()->parent()->id() : 0u;
            const auto style_id = theme->get_resolved_style(AUIK_STYLE_TAG_WINDOW, parent()->id(), parent_id);
            return amal::max(theme->get_style(style_id).inline_spacing(), 0.0f);
        }
    };

    modal_window::modal_window(u32 id, acul::string title, const amal::rect &bounds, auik::window_flags window_flags,
                             struct widget_flags widget_flags)
        : window(id, acul::move(title), bounds, window_flags, widget_flags),
          _center_on_layout(bounds.offset == amal::vec2 AUIK_POS_IGNORE)
    {
        set_window_style_tag(AUIK_STYLE_TAG_MODAL_WINDOW);
    }

    void modal_window::update_layout(bool min_size_known)
    {
        if (!parent())
        {
            window::update_layout(min_size_known);
            return;
        }

        if (_center_on_layout) set_position(parent()->position());
        const auto requested = requested_size();
        if (size_fit(requested.x) || size_fit(requested.y))
        {
            if (layout_measure_required(min_size_known)) update_layout_min_size_force();
            auto modal_size = size();
            if (size_fit(requested.x)) modal_size.x = required_size().x;
            if (size_fit(requested.y)) modal_size.y = required_size().y;
            for (u32 pass = 0; pass < 3u; ++pass)
            {
                set_layout_size(modal_size);
                window::update_layout(true);
                invalidate_layout_measure();
                update_layout_min_size();
                auto next_size = modal_size;
                if (size_fit(requested.x)) next_size.x = required_size().x;
                if (size_fit(requested.y)) next_size.y = required_size().y;
                if (next_size == modal_size) break;
                modal_size = next_size;
            }
            set_layout_size(modal_size);
            min_size_known = true;
        }

        if (_center_on_layout)
        {
            set_position(parent()->position() + amal::max((parent()->size() - size()) * 0.5f, amal::vec2{0.0f}));
            _center_on_layout = false;
        }
        window::update_layout(min_size_known);
    }

    void modal_window::close()
    {
        if (_queue) _queue->remove_modal(this);
    }

    void modal_window::invoke_close_callback()
    {
        if (_on_close) _on_close();
    }

    modal_queue::modal_queue(u32 id, struct widget_flags widget_flags)
        : widget(id, widget_flags, event_flags::click | event_flags::hover | event_flags::drag,
                 {{0.0f, 0.0f}, AUIK_SIZE_INHERIT}, AUIK_TAG_MODAL_BACKDROP)
    {
    }

    modal_queue::~modal_queue()
    {
        clear_modal(false);
        release_pending_entries();
    }

    bool modal_queue::attached() const
    {
        auto &map = detail::get_context().id_map;
        auto it = map.find(id());
        return it != map.end() && it->second == this;
    }

    void modal_queue::request_redraw()
    {
        auto &ctx = detail::get_context();
        ctx.dirty_flags |= dirty_flags::redraw;
        mark_host_refresh_request();
    }

    void modal_queue::update_modal_draw_commands(draw_reason_flags reason)
    {
        request_redraw();
        if (!attached()) return;
        update_draw_commands(reason);
    }

    void modal_queue::relayout_modal_draw_commands()
    {
        request_redraw();
        if (!attached()) return;
        update_layout(false);
        update_active_modal_depth();
        update_draw_commands(draw_reason_flags::layout);
    }

    void modal_queue::invalidate_modal_draw_commands()
    {
        if (!attached()) return;
        invalidate_draw_commands(draw_reason_flags::full_redraw);
    }

    void modal_queue::request_modal_rebuild()
    {
        if (_modal)
        {
            request_redraw();
            return;
        }
        if (!attached())
        {
            rebuild_modal();
            return;
        }
        request_redraw();
        if (_rebuild_pending) return;
        _rebuild_pending = true;
        add_render_command<detail::deferred_event_traits>(this, [this]() {
            _rebuild_pending = false;
            rebuild_modal();
        });
    }

    void modal_queue::clear_modal(bool invalidate_draw)
    {
        if (!_modal) return;
        if (invalidate_draw) invalidate_modal_draw_commands();
        if (_modal->attached()) _modal->on_detach();
        if (_modal->signature() == AUIK_TAG_MODAL_WINDOW) static_cast<modal_window *>(_modal)->set_queue(nullptr);
        acul::release(_modal);
        _modal = nullptr;
        _batch_checkbox = nullptr;
        if (invalidate_draw) request_redraw();
    }

    void modal_queue::release_pending_entries()
    {
        for (auto &entry : _entries)
            if (entry.widget) acul::release(entry.widget);
        _entries.clear();
    }

    void modal_queue::erase_entry(size_t index)
    {
        if (index >= _entries.size()) return;
        auto &entry = _entries[index];
        if (entry.prevent_close && _prevent_close_count > 0) --_prevent_close_count;
        decrement_group_count(entry.message.group_id);
        if (entry.widget) acul::release(entry.widget);
        _entries.erase(_entries.begin() + index);
    }

    bool modal_queue::remove_modal(widget *modal, bool invoke_callback)
    {
        if (!modal || modal != _modal) return false;
        invalidate_modal_draw_commands();
        if (invoke_callback && modal->signature() == AUIK_TAG_MODAL_WINDOW)
            static_cast<modal_window *>(modal)->invoke_close_callback();
        if (invoke_callback && !_entries.empty() && _entries.front().on_close) _entries.front().on_close();
        if (modal->attached()) modal->on_detach();
        if (modal->signature() == AUIK_TAG_MODAL_WINDOW) static_cast<modal_window *>(modal)->set_queue(nullptr);
        _modal = nullptr;
        _batch_checkbox = nullptr;
        acul::release(modal);
        if (!_entries.empty()) erase_entry(0u);
        focus_widget(nullptr);
        request_redraw();
        rebuild_modal();
        return true;
    }

    void modal_queue::close_all_windows_now()
    {
        clear_modal();
        release_pending_entries();
        _group_counts.clear();
        _rebuild_pending = false;
        _close_all_pending = false;
        _prevent_close_count = 0;
        focus_widget(nullptr);
        request_redraw();
    }

    style_update_flags modal_queue::update_style()
    {
        style_update_flags out = style_update_flags::redraw;
        if (_modal)
        {
            out |= _modal->update_style_invalidated();
            if (_modal->signature() == AUIK_TAG_MODAL_WINDOW)
                for (auto *child : static_cast<modal_window *>(_modal)->children)
                {
                    if (!child) continue;
                    out |= child->update_style_invalidated();
                }
        }
        return out;
    }

    void modal_queue::update_layout_min_size_force()
    {
        if (!active_modal())
        {
            set_required_size({0.0f, 0.0f});
            return;
        }
        const auto viewport = get_widget_viewport_rect(this);
        set_required_size({viewport.z, viewport.w});
        active_modal()->update_layout_min_size();
    }

    void modal_queue::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();
        if (!active_modal())
        {
            set_position({0.0f, 0.0f});
            set_layout_size({0.0f, 0.0f});
            widget::update_layout(true);
            return;
        }
        const auto viewport = get_widget_viewport_rect(this);
        set_position({viewport.x, viewport.y});
        set_layout_size({viewport.z, viewport.w});
        widget::update_layout(true);
        const auto bounds_r = bounds();
        ensure_own_clip_rect({bounds_r.offset.x, bounds_r.offset.y, bounds_r.size.x, bounds_r.size.y});

        active_modal()->update_layout(false);
    }

    void modal_queue::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        if (_modal) _modal->translate(delta);
    }

    void modal_queue::reset_clip_rect_records()
    {
        widget::reset_clip_rect_records();
        if (_modal) _modal->reset_clip_rect_records();
    }

    void modal_queue::rebuild_clip_rects()
    {
        if (!active_modal())
        {
            invalidate_hit_rect(_backdrop_draw);
            return;
        }
        const auto bounds_r = bounds();
        ensure_own_clip_rect({bounds_r.offset.x, bounds_r.offset.y, bounds_r.size.x, bounds_r.size.y});
        invalidate_hit_rect(_backdrop_draw);

        if (auto *modal = active_modal()) modal->rebuild_clip_rects();
    }

    void modal_queue::reset_draw_records()
    {
        _backdrop_draw = {};
        if (_modal) _modal->reset_draw_records();
    }

    void modal_queue::update_active_modal_depth()
    {
        if (!active_modal()) return;
        const amal::vec2 modal_root_range = depth_range();
        _rect.depth = modal_root_range.x;
        _rect.hit_depth = _rect.depth;
        amal::vec2 modal_range{};
        detail::assign_next_depth(modal_root_range, modal_range);
        active_modal()->update_depth(modal_range);
    }

    void modal_queue::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        update_active_modal_depth();
    }

    void modal_queue::back_hit_depth()
    {
        widget::back_hit_depth();
        _rect.hit_depth = rect().hit_depth;
        if (active_modal()) active_modal()->back_hit_depth();
    }

    void modal_queue::restore_hit_depth()
    {
        widget::restore_hit_depth();
        _rect.hit_depth = _rect.depth;
        if (active_modal()) active_modal()->restore_hit_depth();
    }

    void modal_queue::draw(draw_ctx &ctx)
    {
        if (!visible() && !(ctx.reason & draw_reason_flags::invalidate)) return;

        auto *modal = active_modal();
        if (!modal) return;

        const auto viewport = get_widget_viewport_rect(this);
        const amal::rect backdrop_rect{{viewport.x, viewport.y}, {viewport.z, viewport.w}};
        auto backdrop_hit = rect();
        backdrop_hit.bounds = backdrop_rect;

        quads_instance_data backdrop{};
        backdrop.rect = backdrop_rect;
        backdrop.z_order = z_order();
        const auto backdrop_style_id =
            get_theme()->get_resolved_style(AUIK_STYLE_TAG_MODAL_BACKDROP, AUIK_TAG_MODAL_BACKDROP, id());
        const bool backdrop_visible =
            fill_quads_instance_by_style(get_theme()->get_style(backdrop_style_id), clip_id(), backdrop);
        emit_quads_instance(ctx, get_overlay_quads_stream(), _backdrop_draw, backdrop, backdrop_hit, backdrop_visible,
                            true);

        auto &modal_hit = modal->rect();
        modal_hit.id = make_element_id(id(), AUIK_TAG_MODAL_WINDOW);

        draw_ctx modal_ctx = ctx;
        modal_ctx.post_fx_chain = nullptr;
        modal->draw_local(modal_ctx);
    }

    void modal_queue::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        (void)click_count;
        if (key != mouse_key::left) return;
        auto *modal = active_modal();
        if (!modal) return;
        const auto hover_id = detail::get_context().hover_id;
        if (hover_id.widget_id == id() && hover_id.tag_id == AUIK_MODAL_BATCH_ID && state == key_press_state::press)
        {
            add_render_command<detail::click_event_traits>(this, [this]() {
                if (!_batch_checkbox) return;
                _batch_checkbox->set_value(!_batch_checkbox->value());
                update_modal_draw_commands(draw_reason_flags::external);
            });
            return;
        }
        if (hover_id.widget_id == id() && hover_id.tag_id == AUIK_MODAL_BUTTON_ID && state == key_press_state::release)
        {
            const u32 button_index = hover_id.element_id;
            add_render_command<detail::click_event_traits>(this, [this, button_index]() { apply_button(button_index); });
            return;
        }
        if (state != key_press_state::press) return;
        if (point_in_rect(get_mouse_pos(), modal->bounds())) return;
        play_system_hand_sound(get_sound_context());
    }

    void modal_queue::on_drag(const amal::vec2 &delta, key_press_state state)
    {
        auto *modal = active_modal();
        if (!modal) return;
        const auto drag_id = detail::get_context().io.drag_id;
        if (state != key_press_state::repeat) return;
        if (drag_id.widget_id != id() || drag_id.tag_id != AUIK_TAG_MODAL_WINDOW) return;
        modal->translate(delta);
        update_modal_draw_commands(draw_reason_flags::external);
    }

    void modal_queue::set_apply_all_label(text *label)
    {
        if (_apply_all_label.get() == label) return;
        const bool rebuild = _modal && group_count(_entries.front().message.group_id) > 1u;
        if (rebuild) clear_modal();
        _apply_all_label.reset(label);
        if (label) label->set_style_tag(AUIK_STYLE_TAG_MODAL_BATCH_LABEL);
        if (rebuild) request_modal_rebuild();
    }

    void modal_queue::set_icon(image *image)
    {
        if (!image)
        {
            _icon = {};
            rebuild_modal();
            return;
        }
        set_icon(image->texture_id(), image->size(), {image->uv_offset(), image->uv_size()});
    }

    void modal_queue::set_icon(texture_id texture_id, const amal::vec2 &size, const amal::rect &uv_rect)
    {
        _icon.texture_id = texture_id;
        _icon.size = size;
        _icon.uv_rect = uv_rect;
        _icon.valid = texture_id.handle != 0 && size.x > 0.0f && size.y > 0.0f;
        rebuild_modal();
    }

    void modal_queue::set_modal_width(f32 value)
    {
        _modal_width = amal::max(value, 0.0f);
        rebuild_modal();
    }

    void modal_queue::push(modal_message &&message)
    {
        if (message.prevent_close) ++_prevent_close_count;
        if (message.group_id != 0u) ++_group_counts[message.group_id];
        modal_entry entry;
        entry.prevent_close = message.prevent_close;
        entry.message = acul::move(message);
        _entries.push_back(acul::move(entry));
        request_modal_rebuild();
    }

    void modal_queue::invalidate_style()
    {
        widget::invalidate_style();
        if (_modal) _modal->invalidate_style();
    }

    bool modal_queue::update_locale()
    {
        bool changed = widget::update_locale();
        if (_apply_all_label) changed |= _apply_all_label->update_locale();
        if (_modal) changed |= _modal->update_locale();
        return changed;
    }

    void modal_queue::push(modal_widget &&modal)
    {
        if (!modal.widget) return;
        modal.widget->set_widget_flag(widget_flags::attachable);
        if (modal.prevent_close) ++_prevent_close_count;
        modal_entry entry;
        entry.widget = modal.widget;
        entry.on_close = acul::move(modal.on_close);
        entry.custom = true;
        entry.prevent_close = modal.prevent_close;
        _entries.push_back(acul::move(entry));
        request_modal_rebuild();
    }

    void modal_queue::close_active_window()
    {
        if (_modal) remove_modal(_modal);
    }

    void modal_queue::close_all_windows()
    {
        if (_close_all_pending) return;
        _close_all_pending = true;
        add_render_command<detail::deferred_event_traits>(this, [this]() { close_all_windows_now(); });
        mark_host_refresh_request();
    }

    u32 modal_queue::group_count(u32 group_id) const
    {
        if (group_id == 0u) return 0u;
        auto it = _group_counts.find(group_id);
        return it == _group_counts.end() ? 0u : it->second;
    }

    void modal_queue::decrement_group_count(u32 group_id)
    {
        if (group_id == 0u) return;
        auto it = _group_counts.find(group_id);
        if (it == _group_counts.end()) return;
        if (it->second <= 1u) _group_counts.erase(it);
        else --it->second;
    }

    void modal_queue::rebuild_modal()
    {
        _rebuild_pending = false;
        if (_modal || _entries.empty()) return;

        auto &entry = _entries.front();
        if (entry.custom)
        {
            _modal = entry.widget;
            entry.widget = nullptr;
            _modal->set_parent(this);
            _modal->set_focus_parent(this);
            if (!_modal->viewport()) _modal->set_viewport(viewport());
            if (_modal->signature() == AUIK_TAG_MODAL_WINDOW) static_cast<modal_window *>(_modal)->set_queue(this);
            _modal->on_attach();
            _modal->update_style_invalidated();
            raise_global_depth(this);
            update_active_modal_depth();
            relayout_modal_draw_commands();
            focus_widget(_modal);
            return;
        }

        auto &message = entry.message;
        f32 modal_width = _modal_width;

        auto *modal = acul::alloc<modal_window>(AUIK_TAG_MODAL_WINDOW, message.header,
                                               amal::rect{AUIK_POS_IGNORE, {modal_width, AUIK_SIZE_Y_FIT}},
                                               window_flags::movable, widget_flags::visible);
        auto *theme = get_theme();
        const auto &modal_style =
            theme->get_style(theme->get_resolved_style(AUIK_STYLE_TAG_MODAL_WINDOW, AUIK_TAG_MODAL_WINDOW, id()));
        const auto &message_area_style = theme->get_style(
            theme->get_resolved_style(AUIK_STYLE_TAG_MODAL_MESSAGE_AREA, AUIK_MODAL_MESSAGE_ID, AUIK_TAG_MODAL_WINDOW));
        f32 text_width = modal_width - modal_style.padding().x - modal_style.padding().z -
                         message_area_style.margin().x - message_area_style.margin().z -
                         message_area_style.padding().x - message_area_style.padding().z;
        text_width = amal::max(text_width, 120.0f);
        image *icon = nullptr;
        if (_icon.valid)
        {
            const auto &icon_style = theme->get_style(
                theme->get_resolved_style(AUIK_STYLE_TAG_MODAL_ICON, AUIK_MODAL_DEFAULT_ICON, AUIK_MODAL_MESSAGE_ID));
            const f32 icon_height = amal::max(icon_style.min_height(), _icon.size.y);
            const auto icon_size = _icon.size * (icon_height / _icon.size.y);
            icon = acul::alloc<image>(AUIK_MODAL_DEFAULT_ICON, _icon.texture_id, icon_size, _icon.uv_rect,
                                      MODAL_INTERNAL_WIDGET_FLAGS);
        }
        if (icon) icon->set_rect_tag_id(AUIK_STYLE_TAG_MODAL_ICON);

        auto *title = acul::alloc<text>(AUIK_MODAL_HEADER_ID, message.header, amal::vec2 AUIK_SIZE_FIT,
                                        MODAL_INTERNAL_WIDGET_FLAGS,
                                        make_text_layout_flags(text_overflow_mode::ellipsis, text_wrap_mode::word));
        title->set_style_tag(AUIK_STYLE_TAG_MODAL_TITLE);
        title->set_max_width(text_width);
        title->set_tight_content_height(true);

        auto *body = acul::alloc<text>(AUIK_MODAL_MESSAGE_ID, message.message, amal::vec2 AUIK_SIZE_FIT,
                                       MODAL_INTERNAL_WIDGET_FLAGS,
                                       make_text_layout_flags(text_overflow_mode::ellipsis, text_wrap_mode::word));
        body->set_style_tag(AUIK_STYLE_TAG_MODAL_BODY);
        body->set_max_width(text_width);
        body->set_tight_content_height(true);

        auto *message_row = acul::alloc<draw_block>(AUIK_MODAL_MESSAGE_ID, MODAL_INTERNAL_WIDGET_FLAGS, AUIK_TAG_BLOCK);
        message_row->set_style_tag(AUIK_STYLE_TAG_MODAL_MESSAGE_AREA);
        const auto centered = make_layout_flags(child_layout::block, horizontal_align::center);
        if (icon)
        {
            auto *icon_box =
                acul::alloc<draw_block>(AUIK_MODAL_DEFAULT_ICON, MODAL_INTERNAL_WIDGET_FLAGS, AUIK_TAG_BLOCK);
            icon_box->set_style_tag(AUIK_STYLE_TAG_MODAL_ICON);
            icon_box->add_child(icon);
            message_row->add_child(icon_box, centered);
        }
        message_row->add_child(title, centered);
        message_row->add_child(body, centered);
        modal->add_child(message_row);

        text *batch_label = nullptr;
        if (_apply_all_label && group_count(message.group_id) > 1u)
        {
            _batch_checkbox =
                acul::alloc<checkbox>(AUIK_MODAL_BATCH_ID, false, MODAL_INTERNAL_HITTABLE_WIDGET_FLAGS);
            batch_label = _apply_all_label.get();
            batch_label->invalidate_style();
        }

        acul::vector<text_button *> buttons;
        for (u32 i = 0; i < message.buttons.size(); ++i)
        {
            const bool is_last_button = i + 1u == message.buttons.size();
            const u32 button_style =
                is_last_button ? AUIK_STYLE_TAG_MODAL_PRIMARY_BUTTON : AUIK_STYLE_TAG_TRANSPARENT_BUTTON;
            auto *button = acul::alloc<text_button>(
                AUIK_MODAL_BUTTON_ID, message.buttons[i].first, amal::vec2{AUIK_SIZE_X_INHERIT, AUIK_SIZE_Y_INHERIT},
                MODAL_INTERNAL_HITTABLE_WIDGET_FLAGS, event_flags::none, button_style);
            buttons.push_back(button);
        }
        modal->add_child(acul::alloc<modal_controls_row>(id(), _batch_checkbox, batch_label, acul::move(buttons)));

        modal->set_parent(this);
        modal->set_focus_parent(this);
        modal->set_queue(this);
        modal->update_style_invalidated();
        _modal = modal;
        raise_global_depth(this);
        update_active_modal_depth();
        relayout_modal_draw_commands();
        focus_widget(modal);
    }

    void modal_queue::apply_button(u32 button_index)
    {
        if (_entries.empty() || _entries.front().custom) return;
        if (button_index >= _entries.front().message.buttons.size()) return;

        const u32 active_group_id = _entries.front().message.group_id;
        const bool consume_all = _batch_checkbox && _batch_checkbox->value();

        bool first = true;
        for (size_t i = 0; i < _entries.size();)
        {
            auto &entry = _entries[i];
            if (entry.custom)
            {
                ++i;
                continue;
            }
            auto &message = entry.message;
            const bool consume_message = first || (consume_all && message.group_id == active_group_id);
            if (!consume_message)
            {
                ++i;
                continue;
            }

            auto *modal_before_callback = _modal;
            const size_t message_count_before_callback = _entries.size();
            if (button_index < message.buttons.size())
            {
                auto &callback = message.buttons[button_index].second;
                if (callback) callback();
            }
            if (_close_all_pending)
            {
                close_all_windows_now();
                return;
            }
            if (_modal != modal_before_callback || i >= _entries.size() ||
                _entries.size() != message_count_before_callback)
                return;

            if (i == 0u) clear_modal();
            erase_entry(i);
            first = false;

            if (!consume_all) break;
        }
        rebuild_modal();
    }

    namespace
    {
        void write_modal_queue(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<modal_queue *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->modal_width());
        }

        umbf::block *read_modal_queue(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            f32 modal_width = AUIK_MODAL_WINDOW_WIDTH;
            stream.read(modal_width);

            auto *widget = acul::alloc<modal_queue>(common.id, widget_flags(common.widget_flags));
            widget->set_modal_width(modal_width);
            detail::apply_widget_common_data(widget, common);
            return widget;
        }
    } // namespace

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream modal_queue{read_modal_queue, write_modal_queue};
    } // namespace streams
} // namespace auik
