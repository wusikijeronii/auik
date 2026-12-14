#include <acul/assert.hpp>
#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/detail/depth.hpp>
#include <auik/detail/rect.hpp>
#include <auik/pipelines.hpp>
#include <auik/widgets/combobox.hpp>
#include <auik/widgets/detail/popup_trigger.hpp>
#include <auik/widgets/detail/selectable.hpp>
#include <auik/widgets/text.hpp>
#include <auik/widgets/window.hpp>
#include "../core/session_stream_utils.hpp"

#define AUIK_COMBO_BOX_POPUP_ITEM_FALLBACK_HEIGHT 24.0f

namespace auik
{
    namespace
    {
        struct dropdown_popup_placement
        {
            bool place_above = false;
            bool need_scroll = false;
            f32 height = 0.0f;
            f32 y = 0.0f;
        };

        static inline bool is_combo_control_element(element_id element_id, u32 combo_id)
        {
            return element_id.widget_id == combo_id && element_id.tag_id == AUIK_TAG_COMBO_BOX;
        }

        static inline style_state get_combo_control_style_state(bool open, enum style_state state, u32 combo_id)
        {
            if (open) return style_state::focus;
            if (detail::g_context && is_combo_control_element(detail::get_context().hover_id, combo_id))
                return state == style_state::active ? style_state::active : style_state::hover;
            if (state != style_state::focus) return state;
            return style_state::normal;
        }

        static void sync_combo_label_clip(text *label, const amal::rect &label_rect, u16 parent_clip_id,
                                          u16 &label_clip_id)
        {
            if (!label || parent_clip_id == 0xFFFFu) return;
            const amal::vec4 label_clip =
                detail::intersect_rects(clip_rect(parent_clip_id), {label_rect.offset.x, label_rect.offset.y,
                                                                    label_rect.size.x, label_rect.size.y});
            if (label_clip_id == 0xFFFFu) label_clip_id = push_clip_rect(label_clip);
            else update_clip_rect(label_clip_id, label_clip);
            label->set_clip_id(label_clip_id);
        }

        static inline dropdown_popup_placement resolve_dropdown_popup_placement(f32 control_y, f32 control_h,
                                                                                f32 desired_h, f32 min_h, f32 max_h,
                                                                                const amal::vec4 &viewport)
        {
            const f32 below_space = amal::max(viewport.y + viewport.w - (control_y + control_h), 0.0f);
            const f32 above_space = amal::max(control_y - viewport.y, 0.0f);
            // for dropdowns min-height is a placement threshold, not a request to stretch short content.
            const f32 bounded_h = amal::min(desired_h, max_h);
            const bool fits_below = bounded_h <= below_space;
            const bool place_above = !fits_below && below_space < min_h && above_space > below_space;
            const f32 available_h = place_above ? above_space : below_space;
            const f32 popup_h = amal::min(bounded_h, available_h);
            const bool need_scroll = desired_h > popup_h;
            const f32 popup_y = place_above ? control_y - popup_h : control_y + control_h;
            return {place_above, need_scroll, popup_h, popup_y};
        }

        static void center_popup_item(window *popup, u32 index)
        {
            if (!popup || index >= popup->children.size()) return;
            auto *item = popup->children[index];
            popup->center_content_on(item);
        }

        static amal::vec2 measure_combo_label_natural_size(text *label)
        {
            if (!label) return {};
            const amal::vec2 previous_size = label->size();
            const f32 previous_max_width = label->max_width();
            label->set_max_width(0.0f);
            label->set_layout_size({0.0f, 0.0f});
            label->invalidate_layout_measure();
            label->update_layout_min_size();
            const amal::vec2 required = label->required_size();
            label->set_layout_size(previous_size);
            label->set_max_width(previous_max_width);
            label->invalidate_layout_measure();
            return required;
        }

        static void sync_combo_selection_layout(widget *combo)
        {
            if (!combo) return;
            widget *layout_target = resolve_parent_layout_update_target(combo);
            if (!layout_target) layout_target = combo;
            layout_target->update_layout(false);
        }

    } // namespace

    combobox::combobox(u32 id, const acul::vector<string_view> &items, u32 selected_index, amal::vec2 inline_size,
                       struct widget_flags widget_flags)
        : widget(id, widget_flags, event_flags::click | event_flags::focus, {{0.0f, 0.0f}, inline_size},
                 AUIK_TAG_COMBO_BOX),
          _selected_index(selected_index)
    {
        _trigger = acul::alloc<detail::popup_trigger>(AUIK_STYLE_TAG_COMBO_BOX, AUIK_TAG_COMBO_BOX,
                                                      AUIK_ICON_CHEVRON_DOWN, AUIK_ICON_CHEVRON_UP, true);
        _trigger->set_update_target(this);
        _trigger->set_hit_id(make_element_id(id, AUIK_TAG_COMBO_BOX, 0u));
        _label = acul::alloc<text>(AUIK_TAG_TEXT, "", amal::vec2{0.0f, 0.0f}, widget_flags::visible);
        _label->set_style_mask(detail::style_property_flags::text_color | detail::style_property_flags::text_size |
                               detail::style_property_flags::font);
        _label->set_width_mode(text_layout_width_mode::bounds);
        _label->set_overflow_mode(text_overflow_mode::ellipsis);
        _label->set_parent(this);

        _popup = acul::alloc<window>(AUIK_TAG_COMBO_BOX_POPUP, "", amal::rect{{0.0f, 0.0f}, {0.0f, 0.0f}},
                                     window_flags::none, widget_flags::hittable);
        _popup->rect().id.widget_id = this->id();
        _popup->set_window_style_tag(AUIK_STYLE_TAG_COMBO_BOX_POPUP);
        _popup->set_dock_style_tag(0u);
        _popup->set_auto_size(false, false);
        _popup->set_focus_parent(this);

        set_items(items);
    }

    combobox::~combobox()
    {
        if (_model_binding)
        {
            _model_binding->on_records = nullptr;
            _model_binding->on_field_change = nullptr;
            detach_model_binding(*_model_binding);
        }
        _open = false;
        if (_popup)
        {
            _popup->unset_visible();
            _popup->sync_widget_flags();
        }
        erase_widget_from_transient_cache(this);
        cancel_delayed_tasks(id());
        if (_popup) acul::release(_popup);
        if (_label) acul::release(_label);
        if (_trigger) acul::release(_trigger);
    }

    const acul::string &combobox::selected_text() const
    {
        static const acul::string empty{};
        if (!_popup || _selected_index >= _popup->children.size()) return empty;
        auto *item = static_cast<detail::selectable *>(_popup->children[_selected_index]);
        return item ? item->str() : empty;
    }

    acul::vector<acul::string> combobox::items() const
    {
        acul::vector<acul::string> out{};
        if (!_popup) return out;
        out.resize(_popup->children.size());
        for (u32 i = 0; i < _popup->children.size(); ++i)
        {
            auto *item = static_cast<detail::selectable *>(_popup->children[i]);
            out[i] = item ? item->str() : acul::string{};
        }
        return out;
    }

    acul::vector<string_view> combobox::item_text_views() const
    {
        acul::vector<string_view> out{};
        if (!_popup) return out;
        out.reserve(_popup->children.size());
        for (auto *child : _popup->children)
        {
            auto *item = static_cast<detail::selectable *>(child);
            if (!item)
            {
                out.push_back({});
                continue;
            }
            out.push_back(item->source_text());
        }
        return out;
    }

    void combobox::set_model_binding(struct model_binding *binding)
    {
        if (_model_binding)
        {
            _model_binding->on_records = nullptr;
            _model_binding->on_field_change = nullptr;
            detach_model_binding(*_model_binding);
        }
        _model_binding = binding;
        if (!_model_binding) return;

        _model_binding->on_records = [this](const model_records_event &) { rebuild_from_model_binding(); };
        _model_binding->on_field_change = [this](model_record_id, model_field_id) { rebuild_from_model_binding(); };
        attach_model_binding(*_model_binding);
        rebuild_model_binding_records(*_model_binding);
        rebuild_from_model_binding();
    }

    void combobox::rebuild_from_model_binding()
    {
        if (!_model_binding || !is_model_binding_valid(*_model_binding))
        {
            set_items(acul::vector<string_view>{});
            return;
        }

        auto *model = find_model(_model_binding->db, _model_binding->model_id);
        acul::vector<acul::string> items;
        if (model) items.reserve(_model_binding->records.size());
        bool has_selected = false;
        u32 selected_index = 0u;
        if (model)
        {
            for (u32 item_index = 0; item_index < _model_binding->records.size(); ++item_index)
            {
                const model_record_id record_id = _model_binding->records[item_index];
                acul::string text{};
                bool selected = false;
                read_model_binding_value(*_model_binding, record_id, AUIK_COMBO_BOX_TEXT_FIELD, text);
                items.push_back(acul::move(text));

                if (!has_selected &&
                    read_model_binding_value(*_model_binding, record_id, AUIK_COMBO_BOX_SELECTED_FIELD, selected) &&
                    selected)
                {
                    has_selected = true;
                    selected_index = item_index;
                }
            }
        }

        acul::vector<string_view> views;
        views.reserve(items.size());
        for (const auto &item : items) views.push_back(string_view{item});
        set_items(views);
        if (has_selected) set_selected_index(selected_index);
    }

    void combobox::request_model_selected_index(u32 index)
    {
        if (!_model_binding || !is_model_binding_valid(*_model_binding)) return;
        acul::vector<model_field *> changed_fields;
        for (u32 item_index = 0; item_index < _model_binding->records.size(); ++item_index)
        {
            const model_record_id record_id = _model_binding->records[item_index];
            bool selected = false;
            const bool next = item_index == index;
            if (read_model_binding_value(*_model_binding, record_id, AUIK_COMBO_BOX_SELECTED_FIELD, selected) &&
                selected == next)
                continue;

            model_field_access access{};
            if (!access_model_binding_field(*_model_binding, record_id, AUIK_COMBO_BOX_SELECTED_FIELD, access))
                continue;
            if (!write_model_field_access_value<bool>(_model_binding->db, _model_binding->model_id, access, next))
                continue;
            if (auto *field = resolve_model_field(_model_binding->db, _model_binding->model_id, access))
                changed_fields.push_back(field);
        }
        for (auto *field : changed_fields)
            if (field) dispatch_model_field(*field);
    }

    void combobox::set_items(const acul::vector<string_view> &items)
    {
        const u32 prev_selected = _selected_index;
        _popup->unset_visible();
        _popup->sync_widget_flags();
        _popup->clear_children();

        for (u32 i = 0; i < items.size(); ++i)
        {
            auto *item = acul::alloc<detail::selectable>(make_element_id(id(), AUIK_TAG_COMBO_BOX_ITEM, i), items[i],
                                                         false, amal::vec2{AUIK_SIZE_X_FILL, AUIK_SIZE_Y_FIT}, _popup,
                                                         detail::get_selectable_item_flags());
            item->set_style_tag(AUIK_STYLE_TAG_COMBO_BOX_ITEM);
            item->set_selected_style_tag(AUIK_STYLE_TAG_COMBO_BOX_ITEM_SELECTED);
            item->set_focus_parent(_popup);
            _popup->add_child(item);
        }

        if (_popup->children.empty()) _selected_index = 0u;
        else if (prev_selected >= _popup->children.size())
            _selected_index = static_cast<u32>(_popup->children.size() - 1u);
        else _selected_index = prev_selected;

        for (u32 i = 0; i < _popup->children.size(); ++i)
        {
            auto *item = static_cast<detail::selectable *>(_popup->children[i]);
            if (!item) continue;
            item->set_style_state(style_state::normal);
            item->set_selected(i == _selected_index);
            item->update_style_invalidated();
        }

        sync_label_text();
        auto &ctx = detail::get_context();
        ctx.dirty_flags |= dirty_flags::redraw;
        mark_host_refresh_request();
        if (_open)
        {
            update_popup_layout();
            redraw_all_commands();
        }
    }

    void combobox::add_item(string_view text)
    {
        if (!_popup) return;
        const u32 index = static_cast<u32>(_popup->children.size());
        auto *item = acul::alloc<detail::selectable>(make_element_id(id(), AUIK_TAG_COMBO_BOX_ITEM, index), text, false,
                                                     amal::vec2{AUIK_SIZE_X_FILL, AUIK_SIZE_Y_FIT}, _popup,
                                                     detail::get_selectable_item_flags());
        item->set_style_tag(AUIK_STYLE_TAG_COMBO_BOX_ITEM);
        item->set_selected_style_tag(AUIK_STYLE_TAG_COMBO_BOX_ITEM_SELECTED);
        item->set_focus_parent(_popup);
        item->set_style_state(style_state::normal);
        item->set_selected(index == _selected_index);
        item->update_style_invalidated();
        _popup->add_child(item);
        if (index == 0u) _selected_index = 0u;
        sync_label_text();

        auto &ctx = detail::get_context();
        ctx.dirty_flags |= dirty_flags::redraw;
        mark_host_refresh_request();
        if (_open)
        {
            update_popup_layout();
            redraw_all_commands();
        }
    }

    void combobox::add_items(const acul::vector<string_view> &items)
    {
        for (string_view item : items) add_item(item);
    }

    void combobox::set_selected_index(u32 index)
    {
        const u32 count = _popup ? static_cast<u32>(_popup->children.size()) : 0u;
        if (count == 0u)
        {
            _selected_index = 0u;
            sync_label_text();
            return;
        }
        if (index >= count) index = count - 1u;
        if (_selected_index == index) return;

        if (_selected_index < count)
        {
            auto *prev = static_cast<detail::selectable *>(_popup->children[_selected_index]);
            if (prev)
            {
                prev->set_style_state(style_state::normal);
                prev->set_selected(false);
                prev->update_style_invalidated();
            }
        }
        auto *next = static_cast<detail::selectable *>(_popup->children[index]);
        if (next)
        {
            next->set_style_state(style_state::normal);
            next->set_selected(true);
            next->update_style_invalidated();
        }
        _selected_index = index;
        sync_label_text();
        auto &ctx = detail::get_context();
        ctx.dirty_flags |= dirty_flags::redraw;
        mark_host_refresh_request();
    }

    style_update_flags combobox::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;
        const enum style_state control_state = get_combo_control_style_state(_open, style_state(), id());
        style_update_flags flags = resolve_style_selector(_style, id(), parent_id, control_state);
        apply_style_layout(get_theme()->get_style(_style.id));
        if (_trigger)
        {
            _trigger->set_open(_open);
            flags |= _trigger->update_style(id(), parent_id, control_state);
        }
        _label->set_style_tag(_style.tag_id);
        _label->set_style_state(control_state);
        flags |= _label->update_style_invalidated();
        if (_popup)
        {
            const auto transition = detail::get_widget_style_selector_transition(id());
            if (transition.current_id.tag_id == AUIK_TAG_WINDOW ||
                detail::is_scrollbar_tag(transition.current_id.tag_id) ||
                detail::is_scrollbar_tag(transition.prev_id.tag_id))
                flags |= _popup->update_style_invalidated();
            if (transition.prev_id.tag_id == AUIK_TAG_COMBO_BOX_ITEM &&
                transition.prev_id.element_id < _popup->children.size())
            {
                auto *item = static_cast<detail::selectable *>(_popup->children[transition.prev_id.element_id]);
                item->set_style_state(style_state::normal);
                flags |= item->update_style_invalidated();
            }
            if (transition.current_id.tag_id == AUIK_TAG_COMBO_BOX_ITEM &&
                transition.current_id.element_id < _popup->children.size())
            {
                auto *item = static_cast<detail::selectable *>(_popup->children[transition.current_id.element_id]);
                item->set_style_state(transition.current_state);
                flags |= item->update_style_invalidated();
            }
        }
        return flags;
    }

    void combobox::update_layout_min_size_force()
    {
        const auto &style = get_theme()->get_style(_style.id);
        const style_id popup_style_id = get_theme()->get_resolved_style(
            AUIK_STYLE_TAG_COMBO_BOX_POPUP, _popup ? _popup->id() : 0u, 0, style_state::normal);
        const amal::vec4 popup_padding = get_theme()->get_style(popup_style_id).padding();
        // measure label natural size, independent of the currently assigned combo bounds.
        const amal::vec2 label_required = measure_combo_label_natural_size(_label);
        amal::vec2 max_item_required = label_required;
        if (_popup)
        {
            for (auto *child : _popup->children)
            {
                auto *item = static_cast<detail::selectable *>(child);
                if (!item) continue;
                item->update_layout_min_size();
                const amal::vec2 item_required = item->required_size();
                max_item_required.x = amal::max(max_item_required.x, item_required.x);
                max_item_required.y = amal::max(max_item_required.y, item_required.y);
            }
        }
        if (_trigger) _trigger->update_layout_min_size_force({0.0f, 0.0f}, true);

        const f32 icon_height =
            _trigger && _trigger->icon_size().y > 0.0f ? _trigger->icon_size().y : style.text_size();
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();
        const f32 trigger_width =
            _trigger ? _trigger->required_size().x : (style.text_size() + style.padding().x + style.padding().z);
        const f32 spacing = amal::max(style.inline_spacing(), 8.0f);
        const f32 control_width = padding.x + max_item_required.x + spacing + trigger_width + padding.z;
        const f32 popup_width = popup_padding.x + max_item_required.x + popup_padding.z;
        const f32 compact_width = amal::max(control_width, popup_width);
        amal::vec2 min_size = {width_fixed() ? style_size().x : 0.0f, height_fixed() ? style_size().y : 0.0f};
        // A fill control can clip the label. Only the trigger and its insets must fit.
        if (width_fill()) min_size.x = amal::max(style.min_width(), padding.x + spacing + trigger_width + padding.z);
        if (height_fill()) min_size.y = 0.0f;
        if (min_size.x <= 0.0f) min_size.x = width_fixed() ? 140.0f : compact_width;
        const f32 label_height = amal::max(label_required.y, style.text_size());
        const f32 content_min_height = amal::max(label_height, icon_height) + padding.y + padding.w;
        min_size.y = amal::max(min_size.y, content_min_height);
        set_required_size({min_size.x + margin.x + margin.z, min_size.y + margin.y + margin.w});
    }

    void combobox::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();

        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec2 layout_origin = position();
        const amal::vec2 min_required = required_size();
        const amal::vec2 min_combo = {amal::max(min_required.x - margin.x - margin.z, 0.0f),
                                      amal::max(min_required.y - margin.y - margin.w, 0.0f)};
        amal::vec2 widsize = {amal::max(size().x - margin.x - margin.z, 0.0f),
                              amal::max(size().y - margin.y - margin.w, 0.0f)};
        // Keep the trigger inside the assigned bounds even when the popup needs more width.
        if (width_fill()) widsize.x = widsize.x > 0.0f ? widsize.x : min_combo.x;
        else if (!width_fixed()) widsize.x = min_combo.x;
        else widsize.x = amal::max(widsize.x, min_combo.x);
        if (!height_fill() && !height_fixed()) widsize.y = min_combo.y;
        else widsize.y = amal::max(widsize.y, min_combo.y);

        const amal::vec2 pos = {layout_origin.x + margin.x, layout_origin.y + margin.y};
        set_position(pos);
        set_layout_size(widsize);
        widget::update_layout(true);
        set_clip_id(parent()->content_clip_id());

        if (_trigger)
        {
            const amal::rect trigger_outer_bounds = {
                layout_origin, {widsize.x + margin.x + margin.z, widsize.y + margin.y + margin.w}};
            _trigger->update_layout(trigger_outer_bounds, clip_id());
        }
        rebuild_control_layout();
        if (_open) update_popup_layout();
        else if (_popup)
        {
            _popup->unset_visible();
            _popup->sync_widget_flags();
        }
    }

    void combobox::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        _label_rect.offset += delta;
        if (_trigger) _trigger->translate(delta);
        if (_label) _label->translate(delta);
        sync_combo_label_clip(_label, _label_rect, clip_id(), _label_clip_id);
        if (_open && _popup) static_cast<class widget *>(_popup)->translate(delta);
    }

    void combobox::reset_clip_rect_records()
    {
        widget::reset_clip_rect_records();
        _label_clip_id = 0xFFFFu;
        if (_label) _label->reset_clip_rect_records();
        if (_popup) _popup->reset_clip_rect_records();
    }

    void combobox::reset_draw_records()
    {
        widget::reset_draw_records();
        if (_trigger) _trigger->reset_draw_records();
        if (_label) _label->reset_draw_records();
        if (_popup) _popup->reset_draw_records();
    }

    void combobox::rebuild_clip_rects()
    {
        ACUL_ENSURE(parent() && "combobox must have parent");
        set_clip_id(parent()->content_clip_id());
        if (_trigger) _trigger->rebuild_clip_rects(clip_id());
        sync_combo_label_clip(_label, _label_rect, clip_id(), _label_clip_id);
        if (_popup) _popup->rebuild_clip_rects();
    }

    void combobox::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        amal::vec2 trigger_range{};
        detail::assign_next_depth(this->depth_range(), trigger_range);
        if (_trigger) _trigger->update_depth(trigger_range);
        detail::assign_next_depth(trigger_range, _content_depth_range);
        if (_label) _label->update_depth(_content_depth_range);
    }

    void combobox::back_hit_depth()
    {
        widget::back_hit_depth();
        if (_trigger) _trigger->back_hit_depth();
        if (_label) _label->back_hit_depth();
        if (_popup) static_cast<class widget *>(_popup)->back_hit_depth();
    }

    void combobox::restore_hit_depth()
    {
        widget::restore_hit_depth();
        if (_trigger) _trigger->restore_hit_depth();
        if (_label) _label->restore_hit_depth();
        if (_popup) static_cast<class widget *>(_popup)->restore_hit_depth();
    }

    void combobox::draw(draw_ctx &ctx)
    {
        const bool transient = ctx.reason & draw_reason_flags::transient;
        const bool draw_transient_payload = transient || (ctx.reason & draw_reason_flags::record);

        if (!transient)
        {
            if (_trigger) _trigger->draw(ctx, can_emit_hit(ctx));

            draw_ctx label_ctx = ctx;
            label_ctx.hit_allowed = false;
            _label->draw_local(label_ctx);
        }

        if (transient && draw_transient_payload && _trigger) _trigger->draw(ctx, false);

        if (transient) return;
        if (_open && _popup) _popup->draw_local(ctx);
    }

    void combobox::on_focus(bool focused)
    {
        if (!focused)
        {
            add_render_command<detail::focus_event_traits>(this, [this]() {
                if (!_open) return;
                close();
                redraw_all_commands();
            });
            mark_host_refresh_request();
            return;
        }
        if (_open) set_style_state(style_state::focus);
    }

    void combobox::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        (void)click_count;
        if (key != mouse_key::left || state != key_press_state::press) return;
        const auto hover_id = detail::get_context().hover_id;
        if (_open && _popup && detail::is_scrollbar_tag(hover_id.tag_id))
        {
            _popup->dispatch_click(key, state, click_count);
            return;
        }
        if (_open && hover_id.widget_id == id() && hover_id.tag_id == AUIK_TAG_COMBO_BOX_ITEM && _popup)
        {
            const u32 index = hover_id.element_id;
            if (index < _popup->children.size() && _popup->children[index] && _popup->children[index]->visible())
            {
                add_render_command<detail::click_event_traits>(this, [this, index]() {
                    if (!_popup || index >= _popup->children.size()) return;
                    close();
                    if (_model_binding) request_model_selected_index(index);
                    else set_selected_index(index);
                    const bool prevented = mark_changed();
                    if (prevented) return;
                    // selection is already handled by the AUIK render queue. rebuild the invalidated label and its
                    // layout owner before the immediate full redraw; deferring this through sync_widget() records
                    // the previous glyph instances and only fixes them after an unrelated relayout.
                    sync_combo_selection_layout(this);
                    // closing the transient popup changes the set of draw records immediately. the layout request
                    // above does not invalidate the popup records by itself.
                    redraw_all_commands();
                });
                mark_host_refresh_request();
            }
            return;
        }
        add_render_command<detail::click_event_traits>(this, [this]() {
            toggle();
            redraw_all_commands();
        });
        mark_host_refresh_request();
    }

    void combobox::invalidate_style()
    {
        widget::invalidate_style();
        if (_trigger) _trigger->invalidate_style();
        if (_label) _label->invalidate_style();
        if (_popup) _popup->invalidate_style();
    }

    bool combobox::update_locale()
    {
        bool changed = widget::update_locale();
        if (_label) changed |= _label->update_locale();
        if (_popup) changed |= _popup->update_locale();
        return changed;
    }

    void combobox::on_drag(const amal::vec2 &delta, key_press_state state)
    {
        if (_open && _popup && detail::is_scrollbar_tag(detail::get_context().io.drag_id.tag_id))
            _popup->dispatch_drag(delta, state);
    }

    void combobox::on_scroll(const amal::vec2 &delta)
    {
        if (_open && _popup) _popup->dispatch_scroll(delta);
    }

    void combobox::open()
    {
        if (_open) return;
        _open = true;
        _center_selection_on_open = true;
        add_event_flags(event_flags::drag | event_flags::scroll);
        sync_widget_flags();
        set_style_state(style_state::focus);
        if (_trigger) _trigger->set_open(true);
        update_style();
        update_popup_layout();
        detail::get_context().dirty_flags |= dirty_flags::redraw;
        schedule_outside_click_tick();
        if (_trigger) _trigger->start_icon_animation(true);
    }

    void combobox::close()
    {
        if (!_open) return;
        _open = false;
        remove_event_flags(event_flags::drag | event_flags::scroll);
        sync_widget_flags();
        set_style_state(style_state::normal);
        if (_trigger) _trigger->set_open(false);
        update_style();
        if (_popup)
        {
            _popup->unset_visible();
            _popup->sync_widget_flags();
        }
        if (_trigger) _trigger->start_icon_animation(false);
    }

    void combobox::toggle()
    {
        if (_open) close();
        else open();
    }

    void combobox::rebuild_control_layout()
    {
        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 padding = style.padding();
        const f32 icon_slot_x = _trigger ? _trigger->icon_slot_left() : position().x + size().x - padding.z;
        const f32 spacing = amal::max(style.inline_spacing(), 8.0f);
        const f32 label_w = amal::max(icon_slot_x - (position().x + padding.x) - spacing, 0.0f);
        const f32 label_h = _label->required_size().y;
        const f32 content_h = amal::max(size().y - padding.y - padding.w, 0.0f);
        const amal::vec2 label_pos = {position().x + padding.x,
                                      position().y + padding.y + amal::floor((content_h - label_h) * 0.5f)};
        // the label is aligned by its typographic line box, but rasterized glyphs may overhang that box by a
        // fraction of a pixel (descenders such as 'g' expose this after pixel snapping). keep horizontal clipping
        // away from the trigger while allowing the glyphs to use the control's vertical padding.
        _label_rect = {{label_pos.x, position().y}, {label_w, size().y}};
        _label->set_position(label_pos);
        if (_label->max_width() != label_w)
        {
            _label->set_max_width(label_w);
            _label->invalidate_layout_measure();
        }
        _label->set_layout_size({label_w, label_h});
        _label->update_layout(true);
        sync_combo_label_clip(_label, _label_rect, clip_id(), _label_clip_id);
    }

    void combobox::sync_label_text()
    {
        if (!_popup || _selected_index >= _popup->children.size())
        {
            _label->set_text(acul::string{});
            _label->invalidate_layout_measure();
            return;
        }
        auto *item = static_cast<detail::selectable *>(_popup->children[_selected_index]);
        if (!item) _label->set_text(acul::string{});
        else _label->set_text(*item);
        _label->invalidate_layout_measure();
    }

    void combobox::update_popup_layout()
    {
        prepare_overlay_window(_popup);
        _popup->set_window_style_tag(AUIK_STYLE_TAG_COMBO_BOX_POPUP);
        _popup->update_style_invalidated();
        _popup->window_flags = window_flags::none;
        const auto &popup_style = get_theme()->get_style(
            get_theme()->get_resolved_style(AUIK_STYLE_TAG_COMBO_BOX_POPUP, _popup->id(), 0, style_state::normal));
        const amal::vec4 popup_padding = popup_style.padding();
        const f32 min_popup_h = amal::max(popup_style.min_height(), AUIK_COMBO_BOX_POPUP_ITEM_FALLBACK_HEIGHT);
        const amal::vec4 viewport = get_widget_viewport_rect(this);
        const f32 content_width = amal::max(size().x - popup_padding.x - popup_padding.z, 0.0f);
        const amal::vec2 measure_popup_pos = {position().x, position().y + size().y - 1.0f};
        _popup->set_position(measure_popup_pos);
        _popup->set_size({size().x, AUIK_COMBO_BOX_POPUP_ITEM_FALLBACK_HEIGHT});
        _popup->attach_to_viewport(this->viewport());
        _popup->set_visible();
        _popup->sync_widget_flags();
        add_overlay_window(_popup, _popup->focus_parent());
        static_cast<class widget *>(_popup)->update_layout(false);

        const amal::vec2 content_origin = measure_popup_pos + amal::vec2{popup_padding.x, popup_padding.y};
        amal::vec2 cursor = content_origin;
        for (u32 i = 0; i < _popup->children.size(); ++i)
        {
            auto *child = static_cast<detail::selectable *>(_popup->children[i]);
            if (!child || !child->visible()) continue;
            child->update_layout_min_size();
            child->set_layout_size({content_width, child->required_size().y});
            child->set_position(cursor);
            child->update_layout(true);
            cursor = {content_origin.x, cursor.y + child->required_size().y};
        }

        const f32 measured_h =
            (cursor.y > content_origin.y) ? (cursor.y - measure_popup_pos.y + popup_padding.w) : 0.0f;
        const f32 desired_h = amal::max(measured_h, AUIK_COMBO_BOX_POPUP_ITEM_FALLBACK_HEIGHT);
        const f32 max_popup_h = popup_style.max_height() > 0.0f ? amal::max(popup_style.max_height(), min_popup_h)
                                                                : amal::max(desired_h, min_popup_h);
        const auto placement =
            resolve_dropdown_popup_placement(position().y, size().y, desired_h, min_popup_h, max_popup_h, viewport);
        _popup->set_window_style_tag(AUIK_STYLE_TAG_COMBO_BOX_POPUP);
        _popup->update_style_invalidated();
        _popup->window_flags = window_flags::none;

        _popup->set_position({position().x, placement.y});
        _popup->set_size({size().x, placement.height});
        _popup->attach_to_viewport(this->viewport());
        _popup->set_visible();
        _popup->sync_widget_flags();
        if (_center_selection_on_open) _popup->reset_content_scroll_offset();
        static_cast<class widget *>(_popup)->update_layout(false);
        if (_center_selection_on_open)
        {
            center_popup_item(_popup, _selected_index);
            _center_selection_on_open = false;
        }
    }

    void combobox::schedule_outside_click_tick()
    {
        if (!detail::g_context) return;
        detail::update_window_time(detail::get_context().window_ctx);
        const f64 delay = get_max_animation_delay() > 0.0 ? get_max_animation_delay() : (1.0 / 60.0);
        schedule_delayed_host_task(id(), detail::get_context().window_ctx->time + delay,
                                   [this]() { tick_outside_click(); });
    }

    void combobox::tick_outside_click()
    {
        if (!_open || !detail::g_context) return;

        add_render_command<detail::click_event_traits>(this, [this]() {
            if (!_open || !detail::g_context) return;

            auto &ctx = detail::get_context();
            if (style_state() != style_state::focus)
            {
                set_style_state(style_state::focus);
                update_style();
                redraw_external(has_draw_record());
            }
            const bool mouse_down = ctx.io.mouse_down;
            if (!mouse_down)
            {
                const amal::vec2 mouse_pos = get_mouse_pos();
                const auto &combo_rect = bounds();
                const bool in_combo = mouse_pos.x >= combo_rect.offset.x && mouse_pos.y >= combo_rect.offset.y &&
                                      mouse_pos.x < (combo_rect.offset.x + combo_rect.size.x) &&
                                      mouse_pos.y < (combo_rect.offset.y + combo_rect.size.y);
                bool in_popup = false;
                if (_popup)
                {
                    const auto &popup_rect = _popup->bounds();
                    in_popup = mouse_pos.x >= popup_rect.offset.x && mouse_pos.y >= popup_rect.offset.y &&
                               mouse_pos.x < (popup_rect.offset.x + popup_rect.size.x) &&
                               mouse_pos.y < (popup_rect.offset.y + popup_rect.size.y);
                }
                if (!in_combo && !in_popup && ctx.focus_id != id())
                {
                    close();
                    redraw_all_commands();
                    return;
                }
            }
            schedule_outside_click_tick();
        });
        mark_host_refresh_request();
    }

    bool combobox::has_draw_record() const { return _trigger && _trigger->has_draw_record(); }

    multiple_combobox::multiple_combobox(u32 id, const acul::vector<string_view> &items, string_view placeholder,
                                         amal::vec2 inline_size, struct widget_flags widget_flags)
        : widget(id, widget_flags, event_flags::click | event_flags::focus, {{0.0f, 0.0f}, inline_size},
                 AUIK_TAG_COMBO_BOX)
    {
        _trigger = acul::alloc<detail::popup_trigger>(AUIK_STYLE_TAG_COMBO_BOX, AUIK_TAG_COMBO_BOX,
                                                      AUIK_ICON_CHEVRON_DOWN, AUIK_ICON_CHEVRON_UP, true);
        _trigger->set_update_target(this);
        _trigger->set_hit_id(make_element_id(id, AUIK_TAG_COMBO_BOX, 0u));
        _label = acul::alloc<text>(AUIK_TAG_TEXT, "", amal::vec2{0.0f, 0.0f}, widget_flags::visible);
        _label->set_style_mask(detail::style_property_flags::text_color | detail::style_property_flags::text_size |
                               detail::style_property_flags::font);
        _label->set_width_mode(text_layout_width_mode::bounds);
        _label->set_overflow_mode(text_overflow_mode::ellipsis);
        _label->set_parent(this);

        _popup = acul::alloc<window>(AUIK_TAG_COMBO_BOX_POPUP, "", amal::rect{{0.0f, 0.0f}, {0.0f, 0.0f}},
                                     window_flags::none, widget_flags::hittable);
        _popup->rect().id.widget_id = this->id();
        _popup->set_window_style_tag(AUIK_STYLE_TAG_COMBO_BOX_POPUP);
        _popup->set_dock_style_tag(0u);
        _popup->set_auto_size(false, false);
        _popup->set_focus_parent(this);
        set_items(items);
        set_placeholder(placeholder);
    }

    multiple_combobox::~multiple_combobox()
    {
        _open = false;
        if (_popup)
        {
            _popup->unset_visible();
            _popup->sync_widget_flags();
        }
        erase_widget_from_transient_cache(this);
        cancel_delayed_tasks(id());
        if (_popup) acul::release(_popup);
        if (_label) acul::release(_label);
        if (_trigger) acul::release(_trigger);
    }

    acul::vector<acul::string> multiple_combobox::items() const
    {
        acul::vector<acul::string> out{};
        if (!_popup) return out;
        out.resize(_popup->children.size());
        for (u32 i = 0; i < _popup->children.size(); ++i)
        {
            auto *item = static_cast<detail::selectable *>(_popup->children[i]);
            out[i] = item ? item->str() : acul::string{};
        }
        return out;
    }

    acul::vector<string_view> multiple_combobox::item_text_views() const
    {
        acul::vector<string_view> out{};
        if (!_popup) return out;
        out.reserve(_popup->children.size());
        for (auto *child : _popup->children)
        {
            auto *item = static_cast<detail::selectable *>(child);
            if (!item) out.push_back({});
            else out.push_back(item->source_text());
        }
        return out;
    }

    void multiple_combobox::set_items(const acul::vector<string_view> &items)
    {
        _popup->unset_visible();
        _popup->sync_widget_flags();
        _popup->clear_children();
        _selected_indices.clear();
        for (u32 i = 0; i < items.size(); ++i)
        {
            auto *item = acul::alloc<detail::selectable>(make_element_id(id(), AUIK_TAG_COMBO_BOX_ITEM, i), items[i],
                                                         false, amal::vec2{AUIK_SIZE_X_FILL, AUIK_SIZE_Y_FIT}, _popup,
                                                         detail::get_selectable_item_flags());
            item->set_style_tag(AUIK_STYLE_TAG_COMBO_BOX_ITEM);
            item->set_selected_icon(AUIK_ICON_CHECKMARK);
            item->set_focus_parent(_popup);
            _popup->add_child(item);
        }
        sync_label_text();
        detail::get_context().dirty_flags |= dirty_flags::redraw;
        mark_host_refresh_request();
    }

    void multiple_combobox::set_placeholder(acul::string value) { set_placeholder(string_view{value}); }

    void multiple_combobox::set_placeholder(string_view value)
    {
        _placeholder = value.str ? value.str : "";
        _translated_placeholder = value.translated;
        _placeholder_literal = value.translated ? _placeholder : acul::string{};
        sync_label_text();
    }

    bool multiple_combobox::is_selected(u32 index) const
    {
        for (u32 selected : _selected_indices)
            if (selected == index) return true;
        return false;
    }

    void multiple_combobox::set_selected_indices(const acul::vector<u32> &indices)
    {
        const auto prev_selected = _selected_indices;
        _selected_indices.clear();
        const u32 count = _popup ? static_cast<u32>(_popup->children.size()) : 0u;
        for (u32 index : indices)
        {
            if (index >= count || is_selected(index)) continue;
            _selected_indices.push_back(index);
        }
        for (u32 i = 0; i < count; ++i)
        {
            auto *item = static_cast<detail::selectable *>(_popup->children[i]);
            if (!item) continue;
            item->set_style_state(style_state::normal);
            item->set_selected(is_selected(i));
            item->update_style_invalidated();
        }
        const bool changed = _selected_indices != prev_selected;
        if (!changed) return;
        const bool prevented = changed && mark_changed();
        sync_label_text();
        if (prevented) return;
        detail::get_context().dirty_flags |= dirty_flags::redraw;
        mark_host_refresh_request();
    }

    style_update_flags multiple_combobox::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;
        const enum style_state control_state = get_combo_control_style_state(_open, style_state(), id());
        style_update_flags flags = resolve_style_selector(_style, id(), parent_id, control_state);
        apply_style_layout(get_theme()->get_style(_style.id));
        if (_trigger)
        {
            _trigger->set_open(_open);
            flags |= _trigger->update_style(id(), parent_id, control_state);
        }
        _label->set_style_tag(_style.tag_id);
        _label->set_style_state(control_state);
        flags |= _label->update_style_invalidated();
        if (_popup)
        {
            const auto transition = detail::get_widget_style_selector_transition(id());
            if (transition.current_id.tag_id == AUIK_TAG_WINDOW ||
                detail::is_scrollbar_tag(transition.current_id.tag_id) ||
                detail::is_scrollbar_tag(transition.prev_id.tag_id))
                flags |= _popup->update_style_invalidated();
            if (transition.prev_id.tag_id == AUIK_TAG_COMBO_BOX_ITEM &&
                transition.prev_id.element_id < _popup->children.size())
            {
                auto *item = static_cast<detail::selectable *>(_popup->children[transition.prev_id.element_id]);
                item->set_style_state(style_state::normal);
                item->set_selected(is_selected(item->rect().id.element_id));
                flags |= item->update_style_invalidated();
            }
            if (transition.current_id.tag_id == AUIK_TAG_COMBO_BOX_ITEM &&
                transition.current_id.element_id < _popup->children.size())
            {
                auto *item = static_cast<detail::selectable *>(_popup->children[transition.current_id.element_id]);
                item->set_style_state(transition.current_state);
                item->set_selected(is_selected(item->rect().id.element_id));
                flags |= item->update_style_invalidated();
            }
        }
        return flags;
    }

    void multiple_combobox::update_layout_min_size_force()
    {
        const auto &style = get_theme()->get_style(_style.id);
        const style_id popup_style_id = get_theme()->get_resolved_style(
            AUIK_STYLE_TAG_COMBO_BOX_POPUP, _popup ? _popup->id() : 0u, 0, style_state::normal);
        const amal::vec4 popup_padding = get_theme()->get_style(popup_style_id).padding();
        const amal::vec2 label_required = measure_combo_label_natural_size(_label);
        amal::vec2 max_item_required = label_required;
        if (_popup)
        {
            for (auto *child : _popup->children)
            {
                auto *item = static_cast<detail::selectable *>(child);
                if (!item) continue;
                item->update_layout_min_size();
                const amal::vec2 item_required = item->required_size();
                max_item_required.x = amal::max(max_item_required.x, item_required.x);
                max_item_required.y = amal::max(max_item_required.y, item_required.y);
            }
        }
        if (_trigger) _trigger->update_layout_min_size_force({0.0f, 0.0f}, true);
        const f32 icon_height =
            _trigger && _trigger->icon_size().y > 0.0f ? _trigger->icon_size().y : style.text_size();
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();
        const f32 trigger_width =
            _trigger ? _trigger->required_size().x : (style.text_size() + style.padding().x + style.padding().z);
        const f32 spacing = amal::max(style.inline_spacing(), 8.0f);
        const f32 control_width = padding.x + max_item_required.x + spacing + trigger_width + padding.z;
        const f32 popup_width = popup_padding.x + max_item_required.x + popup_padding.z;
        const f32 compact_width = amal::max(control_width, popup_width);
        amal::vec2 min_size = {width_fixed() ? style_size().x : 0.0f, height_fixed() ? style_size().y : 0.0f};
        // A fill control can clip the label. Only the trigger and its insets must fit.
        if (width_fill()) min_size.x = amal::max(style.min_width(), padding.x + spacing + trigger_width + padding.z);
        if (height_fill()) min_size.y = 0.0f;
        if (min_size.x <= 0.0f) min_size.x = width_fixed() ? 140.0f : compact_width;
        const f32 label_height = amal::max(label_required.y, style.text_size());
        const f32 content_min_height = amal::max(label_height, icon_height) + padding.y + padding.w;
        min_size.y = amal::max(min_size.y, content_min_height);
        set_required_size({min_size.x + margin.x + margin.z, min_size.y + margin.y + margin.w});
    }

    void multiple_combobox::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();
        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec2 layout_origin = position();
        const amal::vec2 min_required = required_size();
        const amal::vec2 min_combo = {amal::max(min_required.x - margin.x - margin.z, 0.0f),
                                      amal::max(min_required.y - margin.y - margin.w, 0.0f)};
        amal::vec2 widsize = {amal::max(size().x - margin.x - margin.z, 0.0f),
                              amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (width_fill()) widsize.x = widsize.x > 0.0f ? widsize.x : min_combo.x;
        else if (!width_fixed()) widsize.x = min_combo.x;
        else widsize.x = amal::max(widsize.x, min_combo.x);
        if (!height_fill() && !height_fixed()) widsize.y = min_combo.y;
        else widsize.y = amal::max(widsize.y, min_combo.y);
        set_position({layout_origin.x + margin.x, layout_origin.y + margin.y});
        set_layout_size(widsize);
        widget::update_layout(true);
        set_clip_id(parent()->content_clip_id());
        if (_trigger)
        {
            const amal::rect trigger_outer_bounds = {
                layout_origin, {widsize.x + margin.x + margin.z, widsize.y + margin.y + margin.w}};
            _trigger->update_layout(trigger_outer_bounds, clip_id());
        }
        rebuild_control_layout();
        if (_open) update_popup_layout();
        else if (_popup)
        {
            _popup->unset_visible();
            _popup->sync_widget_flags();
        }
    }

    void multiple_combobox::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        _label_rect.offset += delta;
        if (_trigger) _trigger->translate(delta);
        if (_label) _label->translate(delta);
        sync_combo_label_clip(_label, _label_rect, clip_id(), _label_clip_id);
        if (_open && _popup) static_cast<class widget *>(_popup)->translate(delta);
    }

    void multiple_combobox::reset_clip_rect_records()
    {
        widget::reset_clip_rect_records();
        _label_clip_id = 0xFFFFu;
        if (_label) _label->reset_clip_rect_records();
        if (_popup) _popup->reset_clip_rect_records();
    }

    void multiple_combobox::reset_draw_records()
    {
        widget::reset_draw_records();
        if (_trigger) _trigger->reset_draw_records();
        if (_label) _label->reset_draw_records();
        if (_popup) _popup->reset_draw_records();
    }

    void multiple_combobox::rebuild_clip_rects()
    {
        ACUL_ENSURE(parent() && "multiple_combobox must have parent");
        set_clip_id(parent()->content_clip_id());
        if (_trigger) _trigger->rebuild_clip_rects(clip_id());
        sync_combo_label_clip(_label, _label_rect, clip_id(), _label_clip_id);
        if (_popup) _popup->rebuild_clip_rects();
    }

    void multiple_combobox::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        amal::vec2 trigger_range{};
        detail::assign_next_depth(this->depth_range(), trigger_range);
        if (_trigger) _trigger->update_depth(trigger_range);
        detail::assign_next_depth(trigger_range, _content_depth_range);
        if (_label) _label->update_depth(_content_depth_range);
    }

    void multiple_combobox::back_hit_depth()
    {
        widget::back_hit_depth();
        if (_trigger) _trigger->back_hit_depth();
        if (_label) _label->back_hit_depth();
        if (_popup) static_cast<class widget *>(_popup)->back_hit_depth();
    }

    void multiple_combobox::restore_hit_depth()
    {
        widget::restore_hit_depth();
        if (_trigger) _trigger->restore_hit_depth();
        if (_label) _label->restore_hit_depth();
        if (_popup) static_cast<class widget *>(_popup)->restore_hit_depth();
    }

    void multiple_combobox::draw(draw_ctx &ctx)
    {
        const bool transient = ctx.reason & draw_reason_flags::transient;
        const bool draw_transient_payload = transient || (ctx.reason & draw_reason_flags::record);

        if (!transient)
        {
            if (_trigger) _trigger->draw(ctx, can_emit_hit(ctx));
            draw_ctx label_ctx = ctx;
            label_ctx.hit_allowed = false;
            _label->draw_local(label_ctx);
        }
        if (transient && draw_transient_payload && _trigger) _trigger->draw(ctx, false);
        if (transient) return;
        if (_open && _popup) _popup->draw_local(ctx);
    }

    void multiple_combobox::on_focus(bool focused)
    {
        if (!focused)
        {
            add_render_command<detail::focus_event_traits>(this, [this]() {
                if (!_open) return;
                close();
                redraw_all_commands();
            });
            mark_host_refresh_request();
            return;
        }
        if (_open) set_style_state(style_state::focus);
    }

    void multiple_combobox::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        (void)click_count;
        if (key != mouse_key::left || state != key_press_state::press) return;
        const auto hover_id = detail::get_context().hover_id;
        if (_open && _popup && detail::is_scrollbar_tag(hover_id.tag_id))
        {
            _popup->dispatch_click(key, state, click_count);
            return;
        }
        if (_open && hover_id.widget_id == id() && hover_id.tag_id == AUIK_TAG_COMBO_BOX_ITEM && _popup)
        {
            const u32 index = hover_id.element_id;
            if (index < _popup->children.size() && _popup->children[index] && _popup->children[index]->visible())
            {
                add_render_command<detail::click_event_traits>(this, [this, index]() {
                    if (is_selected(index))
                    {
                        for (u32 i = 0; i < _selected_indices.size(); ++i)
                        {
                            if (_selected_indices[i] != index) continue;
                            _selected_indices.erase(_selected_indices.begin() + i);
                            break;
                        }
                    }
                    else _selected_indices.push_back(index);
                    const bool prevented = mark_changed();
                    for (u32 i = 0; i < _popup->children.size(); ++i)
                    {
                        auto *item = static_cast<detail::selectable *>(_popup->children[i]);
                        if (!item) continue;
                        item->set_style_state(style_state::normal);
                        item->set_selected(is_selected(i));
                        item->update_style_invalidated();
                    }
                    sync_label_text();
                    if (!prevented)
                    {
                        sync_combo_selection_layout(this);
                        redraw_all_commands();
                    }
                });
                mark_host_refresh_request();
            }
            return;
        }
        add_render_command<detail::click_event_traits>(this, [this]() {
            toggle();
            redraw_all_commands();
        });
        mark_host_refresh_request();
    }

    void multiple_combobox::invalidate_style()
    {
        widget::invalidate_style();
        if (_trigger) _trigger->invalidate_style();
        if (_label) _label->invalidate_style();
        if (_popup) _popup->invalidate_style();
    }

    bool multiple_combobox::update_locale()
    {
        bool changed = widget::update_locale();
        if (_label) changed |= _label->update_locale();
        if (_popup) changed |= _popup->update_locale();
        return changed;
    }

    void multiple_combobox::on_drag(const amal::vec2 &delta, key_press_state state)
    {
        if (_open && _popup && detail::is_scrollbar_tag(detail::get_context().io.drag_id.tag_id))
            _popup->dispatch_drag(delta, state);
    }

    void multiple_combobox::on_scroll(const amal::vec2 &delta)
    {
        if (_open && _popup) _popup->dispatch_scroll(delta);
    }

    void multiple_combobox::open()
    {
        if (_open) return;
        _open = true;
        _center_selection_on_open = true;
        add_event_flags(event_flags::drag | event_flags::scroll);
        sync_widget_flags();
        set_style_state(style_state::focus);
        if (_trigger) _trigger->set_open(true);
        update_style();
        update_popup_layout();
        detail::get_context().dirty_flags |= dirty_flags::redraw;
        schedule_outside_click_tick();
        if (_trigger) _trigger->start_icon_animation(true);
    }

    void multiple_combobox::close()
    {
        if (!_open) return;
        _open = false;
        remove_event_flags(event_flags::drag | event_flags::scroll);
        sync_widget_flags();
        set_style_state(style_state::normal);
        if (_trigger) _trigger->set_open(false);
        update_style();
        if (_popup)
        {
            _popup->unset_visible();
            _popup->sync_widget_flags();
        }
        if (_trigger) _trigger->start_icon_animation(false);
    }

    void multiple_combobox::toggle()
    {
        if (_open) close();
        else open();
    }

    void multiple_combobox::rebuild_control_layout()
    {
        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 padding = style.padding();
        const f32 icon_slot_x = _trigger ? _trigger->icon_slot_left() : position().x + size().x - padding.z;
        const f32 spacing = amal::max(style.inline_spacing(), 8.0f);
        const f32 label_w = amal::max(icon_slot_x - (position().x + padding.x) - spacing, 0.0f);
        const f32 label_h = _label->required_size().y;
        const f32 content_h = amal::max(size().y - padding.y - padding.w, 0.0f);
        const amal::vec2 label_pos = {position().x + padding.x,
                                      position().y + padding.y + amal::floor((content_h - label_h) * 0.5f)};
        _label_rect = {{label_pos.x, position().y}, {label_w, size().y}};
        _label->set_position(label_pos);
        if (_label->max_width() != label_w)
        {
            _label->set_max_width(label_w);
            _label->invalidate_layout_measure();
        }
        _label->set_layout_size({label_w, label_h});
        _label->update_layout(true);
        sync_combo_label_clip(_label, _label_rect, clip_id(), _label_clip_id);
    }

    void multiple_combobox::sync_label_text()
    {
        if (_selected_indices.size() == 1u && _selected_indices[0] < _popup->children.size())
        {
            auto *item = static_cast<detail::selectable *>(_popup->children[_selected_indices[0]]);
            if (!item) _label->set_text(_placeholder);
            else _label->set_text(*item);
            _label->invalidate_layout_measure();
            return;
        }

        if (_translated_placeholder) _label->set_text(string_view{_placeholder_literal.c_str(), true});
        else _label->set_text(_placeholder);
        _label->invalidate_layout_measure();
    }

    void multiple_combobox::update_popup_layout()
    {
        prepare_overlay_window(_popup);
        _popup->set_window_style_tag(AUIK_STYLE_TAG_COMBO_BOX_POPUP);
        _popup->update_style_invalidated();
        _popup->window_flags = window_flags::none;
        const auto &popup_style = get_theme()->get_style(
            get_theme()->get_resolved_style(AUIK_STYLE_TAG_COMBO_BOX_POPUP, _popup->id(), 0, style_state::normal));
        const amal::vec4 popup_padding = popup_style.padding();
        const f32 min_popup_h = amal::max(popup_style.min_height(), AUIK_COMBO_BOX_POPUP_ITEM_FALLBACK_HEIGHT);
        const amal::vec4 viewport = get_widget_viewport_rect(this);
        const f32 content_width = amal::max(size().x - popup_padding.x - popup_padding.z, 0.0f);
        const amal::vec2 measure_popup_pos = {position().x, position().y + size().y - 1.0f};
        _popup->set_position(measure_popup_pos);
        _popup->set_size({size().x, AUIK_COMBO_BOX_POPUP_ITEM_FALLBACK_HEIGHT});
        _popup->attach_to_viewport(this->viewport());
        _popup->set_visible();
        _popup->sync_widget_flags();
        add_overlay_window(_popup, _popup->focus_parent());
        static_cast<class widget *>(_popup)->update_layout(false);
        const amal::vec2 content_origin = measure_popup_pos + amal::vec2{popup_padding.x, popup_padding.y};
        amal::vec2 cursor = content_origin;
        for (u32 i = 0; i < _popup->children.size(); ++i)
        {
            auto *child = static_cast<detail::selectable *>(_popup->children[i]);
            if (!child || !child->visible()) continue;
            child->update_layout_min_size();
            child->set_layout_size({content_width, child->required_size().y});
            child->set_position(cursor);
            child->update_layout(true);
            cursor = {content_origin.x, cursor.y + child->required_size().y};
        }
        const f32 measured_h =
            (cursor.y > content_origin.y) ? (cursor.y - measure_popup_pos.y + popup_padding.w) : 0.0f;
        const f32 desired_h = amal::max(measured_h, AUIK_COMBO_BOX_POPUP_ITEM_FALLBACK_HEIGHT);
        const f32 max_popup_h = popup_style.max_height() > 0.0f ? amal::max(popup_style.max_height(), min_popup_h)
                                                                : amal::max(desired_h, min_popup_h);
        const auto placement =
            resolve_dropdown_popup_placement(position().y, size().y, desired_h, min_popup_h, max_popup_h, viewport);
        _popup->window_flags = window_flags::none;
        _popup->set_position({position().x, placement.y});
        _popup->set_size({size().x, placement.height});
        _popup->attach_to_viewport(this->viewport());
        _popup->set_visible();
        _popup->sync_widget_flags();
        if (_center_selection_on_open) _popup->reset_content_scroll_offset();
        static_cast<class widget *>(_popup)->update_layout(false);
        if (_center_selection_on_open)
        {
            if (!_selected_indices.empty()) center_popup_item(_popup, _selected_indices[0]);
            _center_selection_on_open = false;
        }
    }

    void multiple_combobox::schedule_outside_click_tick()
    {
        if (!detail::g_context) return;
        detail::update_window_time(detail::get_context().window_ctx);
        const f64 delay = get_max_animation_delay() > 0.0 ? get_max_animation_delay() : (1.0 / 60.0);
        schedule_delayed_host_task(id(), detail::get_context().window_ctx->time + delay,
                                   [this]() { tick_outside_click(); });
    }

    void multiple_combobox::tick_outside_click()
    {
        if (!_open || !detail::g_context) return;
        add_render_command<detail::click_event_traits>(this, [this]() {
            if (!_open || !detail::g_context) return;
            auto &ctx = detail::get_context();
            if (style_state() != style_state::focus)
            {
                set_style_state(style_state::focus);
                update_style();
                redraw_external(has_draw_record());
            }
            if (!ctx.io.mouse_down)
            {
                const amal::vec2 mouse_pos = get_mouse_pos();
                const auto &combo_rect = bounds();
                const bool in_combo = mouse_pos.x >= combo_rect.offset.x && mouse_pos.y >= combo_rect.offset.y &&
                                      mouse_pos.x < (combo_rect.offset.x + combo_rect.size.x) &&
                                      mouse_pos.y < (combo_rect.offset.y + combo_rect.size.y);
                bool in_popup = false;
                if (_popup)
                {
                    const auto &popup_rect = _popup->bounds();
                    in_popup = mouse_pos.x >= popup_rect.offset.x && mouse_pos.y >= popup_rect.offset.y &&
                               mouse_pos.x < (popup_rect.offset.x + popup_rect.size.x) &&
                               mouse_pos.y < (popup_rect.offset.y + popup_rect.size.y);
                }
                if (!in_combo && !in_popup && ctx.focus_id != id())
                {
                    close();
                    redraw_all_commands();
                    return;
                }
            }
            schedule_outside_click_tick();
        });
        mark_host_refresh_request();
    }

    bool multiple_combobox::has_draw_record() const { return _trigger && _trigger->has_draw_record(); }

    namespace
    {
        void write_combobox(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<combobox *>(block);
            detail::write_widget_common_data(stream, *widget);
            const auto items = widget->item_text_views();
            stream.write(static_cast<u32>(items.size()));
            for (const auto &item : items)
                detail::write_localized_string(stream, item.str ? item.str : "", item.translated);
            stream.write(widget->selected_index()).write(widget->style_tag());
        }

        umbf::block *read_combobox(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            u32 item_count = 0u;
            stream.read(item_count);
            acul::vector<acul::string> item_storage;
            acul::vector<bool> item_translated;
            item_storage.resize(item_count);
            item_translated.resize(item_count);
            for (u32 i = 0u; i < item_count; ++i)
            {
                auto item = detail::read_localized_string(stream);
                item_storage[i] = acul::move(item.text);
                item_translated[i] = item.translated;
            }
            u32 selected_index = 0u;
            u32 style_tag = AUIK_STYLE_TAG_COMBO_BOX;
            stream.read(selected_index).read(style_tag);

            acul::vector<string_view> items;
            items.reserve(item_storage.size());
            for (u32 i = 0u; i < item_storage.size(); ++i)
                items.push_back({item_storage[i].c_str(), item_translated[i]});
            auto *widget = acul::alloc<combobox>(common.id, items, selected_index, common.inline_size,
                                                 widget_flags(common.widget_flags));
            widget->set_style_tag(style_tag);
            detail::apply_widget_common_data(widget, common);
            return widget;
        }

        void write_multiple_combobox(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<multiple_combobox *>(block);
            detail::write_widget_common_data(stream, *widget);
            const auto items = widget->item_text_views();
            stream.write(static_cast<u32>(items.size()));
            for (const auto &item : items)
                detail::write_localized_string(stream, item.str ? item.str : "", item.translated);
            detail::write_localized_string(
                stream, widget->translated_placeholder() ? widget->placeholder_literal() : widget->placeholder(),
                widget->translated_placeholder());
            const auto &selected_indices = widget->selected_indices();
            stream.write(static_cast<u32>(selected_indices.size()));
            if (!selected_indices.empty())
                stream.write(selected_indices.data(), static_cast<u32>(selected_indices.size()));
            stream.write(widget->style_tag());
        }

        umbf::block *read_multiple_combobox(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            u32 item_count = 0u;
            stream.read(item_count);
            acul::vector<acul::string> item_storage;
            acul::vector<bool> item_translated;
            item_storage.resize(item_count);
            item_translated.resize(item_count);
            for (u32 i = 0u; i < item_count; ++i)
            {
                auto item = detail::read_localized_string(stream);
                item_storage[i] = acul::move(item.text);
                item_translated[i] = item.translated;
            }
            auto placeholder = detail::read_localized_string(stream);
            u32 selected_count = 0u;
            stream.read(selected_count);
            acul::vector<u32> selected_indices;
            selected_indices.resize(selected_count);
            if (selected_count != 0u) stream.read(selected_indices.data(), selected_count);
            u32 style_tag = AUIK_STYLE_TAG_COMBO_BOX;
            stream.read(style_tag);

            acul::vector<string_view> items;
            items.reserve(item_storage.size());
            for (u32 i = 0u; i < item_storage.size(); ++i)
                items.push_back({item_storage[i].c_str(), item_translated[i]});
            auto *widget = acul::alloc<multiple_combobox>(common.id, items,
                                                          string_view{placeholder.text.c_str(), placeholder.translated},
                                                          common.inline_size, widget_flags(common.widget_flags));
            widget->set_style_tag(style_tag);
            widget->set_selected_indices(selected_indices);
            detail::apply_widget_common_data(widget, common);
            return widget;
        }
    } // namespace

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream combobox{read_combobox, write_combobox};
        extern AUIK_EXPORT const umbf::registry::block_stream multiple_combobox{read_multiple_combobox,
                                                                                write_multiple_combobox};
    } // namespace streams
} // namespace auik
