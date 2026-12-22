#include <acul/algorithm.hpp>
#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/detail/depth.hpp>
#include <auik/detail/rect.hpp>
#include <auik/widgets/combobox.hpp>
#include <auik/widgets/detail/selectable.hpp>
#include <auik/widgets/primitives.hpp>
#include <auik/widgets/tabbar.hpp>
#include <auik/widgets/window.hpp>
#include "../core/session_stream_utils.hpp"

#define AUIK_TABBAR_POPUP_ITEM_FALLBACK_HEIGHT 24.0f
#define AUIK_TABBAR_SCROLL_STEP                32.0f
#define TABBAR_MODEL_TEXT_FIELD_ID             0u
#define TABBAR_MODEL_SELECTED_FIELD_ID         1u
#define TABBAR_MODEL_CHANGED_FIELD_ID          2u

namespace auik
{
    struct dropdown_popup_placement
    {
        bool place_above = false;
        bool need_scroll = false;
        f32 height = 0.0f;
        f32 y = 0.0f;
    };

    static inline dropdown_popup_placement resolve_dropdown_popup_placement(f32 control_y, f32 control_h, f32 desired_h,
                                                                            f32 min_h, f32 max_h,
                                                                            const amal::vec4 &viewport)
    {
        const f32 gap = 0.0f;
        const f32 below_space = amal::max(viewport.y + viewport.w - (control_y + control_h + gap), 0.0f);
        const f32 above_space = amal::max(control_y - gap - viewport.y, 0.0f);
        const f32 bounded_h = amal::max(amal::min(desired_h, max_h), min_h);
        const bool fits_below = bounded_h <= below_space;
        const bool place_above = !fits_below && below_space < min_h && above_space > below_space;
        const f32 available_h = place_above ? above_space : below_space;
        const f32 popup_h = amal::min(bounded_h, available_h);
        const bool need_scroll = desired_h > popup_h;
        const f32 popup_y = place_above ? control_y - gap - popup_h + 1.0f : control_y + control_h + gap - 1.0f;
        return {place_above, need_scroll, popup_h, popup_y};
    }

    static inline bool should_own_full_clip_rect(const tabbar &tabbar) { return tabbar.fixed() || !tabbar.parent(); }

    static inline bool is_content_width_constrained(const tabbar &tabbar)
    {
        return tabbar.required_size().x > 0.0f && tabbar.size().x + 0.5f < tabbar.required_size().x;
    }

    static inline bool should_own_content_clip_rect(const tabbar &tabbar)
    {
        return tabbar.scrollable() || tabbar.clipped() || tabbar.fixed() || !tabbar.parent() ||
               is_content_width_constrained(tabbar);
    }

    static inline amal::vec2 snap_drag_visual_position(const amal::vec2 &position)
    {
        return {amal::round(position.x), amal::round(position.y)};
    }

    amal::vec2 tabbar::resolve_drag_visual_position(const amal::vec2 &base, const amal::vec2 &candidate,
                                                    const amal::vec2 &size) const
    {
        const amal::vec2 snapped = base + snap_drag_visual_position(candidate - base);
        const auto parent_bounds = drag_bounds();
        if (parent_bounds.size.x <= 0.0f) return snapped;

        const f32 min_x = parent_bounds.offset.x;
        const f32 max_x = amal::max(parent_bounds.offset.x + parent_bounds.size.x - size.x, min_x);
        return {amal::clamp(snapped.x, min_x, max_x), snapped.y};
    }

    static inline f32 dominant_scroll_axis(const amal::vec2 &delta)
    {
        return amal::abs(delta.x) > amal::abs(delta.y) ? delta.x : delta.y;
    }

    static inline bool is_tabbar_item_hovered(u32 widget_id, u32 item_tag_id, u32 element_id)
    {
        const auto hover_id = detail::get_context().hover_id;
        if (hover_id.widget_id != widget_id || hover_id.element_id != element_id) return false;
        return hover_id.tag_id == item_tag_id || hover_id.tag_id == AUIK_TAG_CLOSE_BUTTON ||
               hover_id.tag_id == AUIK_TAG_TABBAR_CHANGE_ICON;
    }

    static bool read_tabbar_model_selected(model_binding &binding, model_record_id record_id)
    {
        bool selected = false;
        read_model_binding_value(binding, record_id, TABBAR_MODEL_SELECTED_FIELD_ID, selected);
        return selected;
    }

    static bool read_tabbar_model_changed(model_binding &binding, model_record_id record_id)
    {
        bool changed = false;
        read_model_binding_value(binding, record_id, TABBAR_MODEL_CHANGED_FIELD_ID, changed);
        return changed;
    }

    static inline tabbar_flags normalize_tab_bar_flags(tabbar_flags flags)
    {
        if (flags & tabbar_flags::scroll) flags &= ~tabbar_flags::popup;
        return flags;
    }

    static inline event_flags make_tab_bar_event_flags(tabbar_flags flags)
    {
        flags = normalize_tab_bar_flags(flags);
        event_flags out = event_flags::click | event_flags::hover;
        if (flags & tabbar_flags::popup) out |= event_flags::focus;
        if (flags & tabbar_flags::scroll) out |= event_flags::scroll;
        if (flags & tabbar_flags::movable) out |= event_flags::drag;
        return out;
    }

    static inline void refresh_selection_owner(tabbar &tabbar, style_update_flags flags)
    {
        auto &ctx = detail::get_context();
        ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;

        if (flags & (style_update_flags::layout | style_update_flags::parent_layout))
        {
            if (widget *target = resolve_parent_layout_update_target(&tabbar)) target->update_layout(false);
        }

        draw_reason_flags reason = get_draw_reason_from_style_update(flags);
        if ((flags & style_update_flags::redraw) && reason == draw_reason_flags::none)
            reason = draw_reason_flags::external;
        tabbar.update_draw_commands(reason);
        mark_host_refresh_request();
    }

    static inline void refresh_layout_owner(tabbar &tabbar)
    {
        auto &ctx = detail::get_context();
        widget *target = resolve_parent_layout_update_target(&tabbar);
        if (!target) target = &tabbar;
        if (target->clip_id() == 0xFFFFu)
        {
            ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
            mark_host_refresh_request();
            return;
        }
        target->update_layout(false);
        target->update_draw_commands(draw_reason_flags::layout);
        ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        mark_host_refresh_request();
    }

    static inline void invalidate_item_draw_records(tabbar::item &item)
    {
        if (item.tab) item.tab->invalidate_draw_commands(draw_reason_flags::layout);
        if (item.change_icon) item.change_icon->invalidate_draw_commands(draw_reason_flags::layout);
        if (item.close_button) item.close_button->invalidate_draw_commands(draw_reason_flags::layout);
    }

    tabbar::tabbar(u32 id, acul::vector<acul::string> items, struct tabbar_flags tabbar_flags,
                   struct widget_flags widget_flags, amal::vec2 inline_size)
        : tabbar(id, tabbar_flags, widget_flags, inline_size)
    {
        acul::vector<string_view> views;
        views.reserve(items.size());
        for (const auto &item : items) views.push_back(string_view{item});
        set_items(views);
    }

    tabbar::tabbar(u32 id, const acul::vector<string_view> &items, struct tabbar_flags tabbar_flags,
                   struct widget_flags widget_flags, amal::vec2 inline_size)
        : tabbar(id, tabbar_flags, widget_flags, inline_size)
    {
        set_items(items);
    }

    tabbar::tabbar(u32 id, struct tabbar_flags tabbar_flags, struct widget_flags widget_flags, amal::vec2 inline_size)
        : widget(id, widget_flags, make_tab_bar_event_flags(tabbar_flags), {{0.0f, 0.0f}, inline_size},
                 AUIK_TAG_TABBAR),
          _tabbar_flags(normalize_tab_bar_flags(tabbar_flags))
    {
        _scroll.widget = this;
        _scroll.on_scroll_to = scroll_to_callback;
        if (popup())
        {
            _overflow_button =
                acul::alloc<detail::popup_trigger>(AUIK_STYLE_TAG_TABBAR_POPUP_BUTTON, AUIK_TAG_TABBAR_POPUP_BTN,
                                                   AUIK_ICON_CHEVRON_DOWN, AUIK_ICON_CHEVRON_UP, true);
            _overflow_button->set_update_target(this);
            _overflow_button->set_hit_id(make_element_id(id, AUIK_TAG_TABBAR_POPUP_BTN, 0u));
            ensure_overflow_icon_resources();

            _popup = acul::alloc<window>(AUIK_TAG_TABBAR_POPUP, "", amal::rect{{0.0f, 0.0f}, {0.0f, 0.0f}},
                                         window_flags::none, widget_flags::hittable);
            _popup->rect().id.widget_id = id;
            _popup->set_window_style_tag(AUIK_STYLE_TAG_TABBAR_POPUP);
            _popup->set_dock_style_tag(0u);
            _popup->set_auto_size(false, false);
            _popup->set_focus_parent(this);
        }
    }

    tabbar::~tabbar()
    {
        if (_model_binding)
        {
            _model_binding->on_records = nullptr;
            _model_binding->on_field_change = nullptr;
            detach_model_binding(*_model_binding);
        }
        close_popup(false);
        if (_popup) acul::release(_popup);
        if (_overflow_button) acul::release(_overflow_button);
        for (auto &item : _items) release_item(item);
        _items.clear();
    }

    widget *tabbar::change_icon(u32 element_id)
    {
        const u32 index = find_index_by_element_id(element_id);
        return index < _items.size() ? _items[index].change_icon : nullptr;
    }

    const widget *tabbar::change_icon(u32 element_id) const
    {
        const u32 index = find_index_by_element_id(element_id);
        return index < _items.size() ? _items[index].change_icon : nullptr;
    }

    tabbar::value_type *tabbar::data()
    {
        _item_data_cache.clear();
        _item_data_cache.reserve(_items.size());
        for (const auto &item : _items) _item_data_cache.push_back(item.tab);
        return _item_data_cache.empty() ? nullptr : _item_data_cache.data();
    }

    const tabbar::value_type *tabbar::data() const
    {
        _item_data_cache.clear();
        _item_data_cache.reserve(_items.size());
        for (const auto &item : _items) _item_data_cache.push_back(item.tab);
        return _item_data_cache.empty() ? nullptr : _item_data_cache.data();
    }

    void *tabbar::item_user_data_by_element_id(u32 element_id) const
    {
        const u32 index = find_index_by_element_id(element_id);
        return index < _items.size() ? _items[index].user_data : nullptr;
    }

    void tabbar::set_tab_changed(u32 element_id)
    {
        const u32 index = find_index_by_element_id(element_id);
        if (index >= _items.size() || _items[index].changed) return;
        _items[index].changed = true;
        refresh_layout_owner(*this);
        detail::get_context().dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        mark_host_refresh_request();
    }

    void tabbar::set_tab_unchanged(u32 element_id)
    {
        const u32 index = find_index_by_element_id(element_id);
        if (index >= _items.size() || !_items[index].changed) return;
        _items[index].changed = false;
        refresh_layout_owner(*this);
        detail::get_context().dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        mark_host_refresh_request();
    }

    bool tabbar::is_changed(u32 element_id) const
    {
        const u32 index = find_index_by_element_id(element_id);
        return index < _items.size() && _items[index].changed;
    }

    widget *create_tab_changed_icon(u32 id)
    {
        auto *icon = acul::alloc<rect_widget>(id, amal::rect{{0.0f, 0.0f}, AUIK_SIZE_INHERIT},
                                              widget_flags::attachable | widget_flags::hittable);
        icon->set_style_tag(AUIK_STYLE_TAG_TABBAR_CHANGE_ICON);
        return icon;
    }

    void tabbar::set_changed_icon_create_cb(PFN_on_changed_icon_create cb)
    {
        if (_on_changed_icon_create == cb) return;
        for (auto &item : _items)
        {
            if (item.change_icon)
            {
                item.change_icon->invalidate_draw_commands(draw_reason_flags::layout);
                acul::release(item.change_icon);
                item.change_icon = nullptr;
            }
        }

        _on_changed_icon_create = cb;
        if (_on_changed_icon_create)
        {
            for (auto &item : _items)
            {
                item.change_icon = _on_changed_icon_create(id());
                if (!item.change_icon) continue;
                item.change_icon->set_parent(this);
                item.change_icon->set_focus_parent(this);
                item.change_icon->rect().id = make_element_id(id(), AUIK_TAG_TABBAR_CHANGE_ICON, item.element_id);
                item.change_icon->set_rect_tag_id(AUIK_TAG_TABBAR_CHANGE_ICON);
                item.change_icon->update_style_invalidated();
            }
            sync_changed_from_model_binding();
        }

        rebuild_items();
        refresh_layout_owner(*this);
    }

    tabbar::item tabbar::create_tab_item(u32 element_id, string_view text)
    {
        item item{};
        item.element_id = element_id;
        item.tab = acul::alloc<detail::selectable>(make_element_id(id(), _item_style_tag, element_id), text, false,
                                                   amal::vec2{AUIK_SIZE_X_INHERIT, AUIK_SIZE_Y_INHERIT}, this,
                                                   detail::get_selectable_item_flags());
        item.tab->set_style_tag(_item_style_tag);
        item.tab->set_selected_style_tag(_selected_item_style_tag);
        item.tab->set_focus_parent(this);
        item.tab->update_style_invalidated();

        if (_on_changed_icon_create)
        {
            item.change_icon = _on_changed_icon_create(id());
            if (item.change_icon)
            {
                item.change_icon->set_parent(this);
                item.change_icon->set_focus_parent(this);
                item.change_icon->rect().id = make_element_id(id(), AUIK_TAG_TABBAR_CHANGE_ICON, element_id);
                item.change_icon->set_rect_tag_id(AUIK_TAG_TABBAR_CHANGE_ICON);
                item.change_icon->update_style_invalidated();
            }
        }

        if (closable())
        {
            item.close_button = make_close_button(AUIK_TAG_CLOSE_BUTTON, _close_button_style_tag);
            item.close_button->set_parent(this);
            item.close_button->rect().id = make_element_id(id(), AUIK_TAG_CLOSE_BUTTON, element_id);
            item.close_button->set_focus_parent(this);
            item.close_button->update_style_invalidated();
        }
        return item;
    }

    void tabbar::release_item(item &item)
    {
        acul::release(item.tab);
        acul::release(item.change_icon);
        acul::release(item.close_button);
        item = {};
    }

    void tabbar::sync_items()
    {
        if (_items.empty()) return;
        u32 first_selected_index = static_cast<u32>(-1);
        for (u32 i = 0; i < _items.size(); ++i)
        {
            auto *tab = _items[i].tab;
            if (!tab || !tab->selected()) continue;
            if (first_selected_index == static_cast<u32>(-1)) first_selected_index = i;
            else if (!multiple()) tab->set_selected(false);
        }
        if (first_selected_index == static_cast<u32>(-1))
            if (auto_select_first_item() && _items[0].tab) _items[0].tab->set_selected(true);

        const auto transition = detail::get_widget_style_selector_transition(id());
        for (u32 i = 0; i < _items.size(); ++i)
        {
            auto &item = _items[i];
            const u32 element_id = item.element_id;
            if (item.tab) item.tab->rect().id.element_id = element_id;
            if (item.change_icon)
            {
                item.change_icon->rect().id = make_element_id(id(), AUIK_TAG_TABBAR_CHANGE_ICON, element_id);
                item.change_icon->set_rect_tag_id(AUIK_TAG_TABBAR_CHANGE_ICON);
            }
            if (item.close_button)
                item.close_button->rect().id = make_element_id(id(), AUIK_TAG_CLOSE_BUTTON, element_id);

            if (_popup)
            {
                auto *popup_item = acul::alloc<detail::selectable>(
                    make_element_id(id(), _popup_item_style_tag, element_id),
                    item.tab ? item.tab->source_text() : string_view{}, false,
                    amal::vec2{AUIK_SIZE_X_INHERIT, AUIK_SIZE_Y_INHERIT}, _popup, detail::get_selectable_item_flags());
                popup_item->set_style_tag(_popup_item_style_tag);
                popup_item->set_selected_style_tag(_selected_item_style_tag);
                popup_item->set_focus_parent(_popup);
                _popup->add_child(popup_item);
            }
            update_item_state(i, transition);
        }
    }

    void tabbar::rebuild_items()
    {
        if (_popup) _popup->clear_children();
        sync_items();
    }

    void tabbar::set_items(acul::vector<acul::string> items)
    {
        acul::vector<string_view> views;
        views.reserve(items.size());
        for (const auto &item : items) views.push_back(string_view{item});
        set_items(views);
    }

    void tabbar::set_model_binding(struct model_binding *binding)
    {
        if (_model_binding)
        {
            _model_binding->on_records = nullptr;
            _model_binding->on_field_change = nullptr;
            detach_model_binding(*_model_binding);
        }
        _model_binding = binding;
        if (!_model_binding) return;

        _model_binding->on_records = [this](const model_records_event &event) { handle_model_records(event); };
        _model_binding->on_field_change = [this](model_record_id record_id, model_field_id field_id) {
            if (!_model_binding) return;
            u32 index = static_cast<u32>(-1);
            for (u32 i = 0u; i < _model_binding->records.size(); ++i)
            {
                if (_model_binding->records[i] != record_id) continue;
                index = i;
                break;
            }
            if (index >= _items.size()) return;
            if (field_id == TABBAR_MODEL_SELECTED_FIELD_ID)
            {
                const bool selected = read_tabbar_model_selected(*_model_binding, record_id);
                if (selected) set_selected(_items[index].element_id);
                else if (_items[index].tab) _items[index].tab->set_selected(false);
                const auto transition = detail::get_widget_style_selector_transition(id());
                if (selected)
                {
                    for (u32 item_index = 0u; item_index < _items.size(); ++item_index)
                        update_item_state(item_index, transition);
                }
                else update_item_state(index, transition);
                refresh_layout_owner(*this);
                return;
            }
            if (field_id == TABBAR_MODEL_CHANGED_FIELD_ID)
            {
                _items[index].changed = read_tabbar_model_changed(*_model_binding, record_id);
                const auto transition = detail::get_widget_style_selector_transition(id());
                update_item_state(index, transition);
                refresh_layout_owner(*this);
                return;
            }
            if (field_id != TABBAR_MODEL_TEXT_FIELD_ID) return;
            acul::string text{};
            read_model_binding_value(*_model_binding, record_id, TABBAR_MODEL_TEXT_FIELD_ID, text);
            update_item_text(index, text);
        };
        attach_model_binding(*_model_binding);
        rebuild_model_binding_records(*_model_binding);
        rebuild_from_model_binding();
    }

    void tabbar::rebuild_from_model_binding()
    {
        if (!_model_binding || !is_model_binding_valid(*_model_binding))
        {
            set_items(acul::vector<string_view>{});
            return;
        }

        auto *model = find_model(_model_binding->db, _model_binding->model_id);
        acul::vector<acul::string> items;
        if (model) items.reserve(_model_binding->records.size());
        if (model)
        {
            for (model_record_id record_id : _model_binding->records)
            {
                acul::string text{};
                read_model_binding_value(*_model_binding, record_id, TABBAR_MODEL_TEXT_FIELD_ID, text);
                items.push_back(acul::move(text));
            }
        }
        set_items(acul::move(items));
        sync_selection_from_model_binding();
        sync_changed_from_model_binding();
        update_depth(depth_range());
    }

    void tabbar::handle_model_records(const model_records_event &event)
    {
        if (!_model_binding || !is_model_binding_valid(*_model_binding))
        {
            rebuild_from_model_binding();
            refresh_layout_owner(*this);
            return;
        }

        switch (event.op)
        {
            case model_records_op::create:
            {
                acul::string text{};
                read_model_binding_value(*_model_binding, event.record_id, TABBAR_MODEL_TEXT_FIELD_ID, text);
                const u32 insert_index = amal::min(event.to_index, static_cast<u32>(_items.size()));
                insert_item(insert_index, text);
                if (insert_index < _items.size())
                {
                    const bool selected = read_tabbar_model_selected(*_model_binding, event.record_id);
                    const bool changed = read_tabbar_model_changed(*_model_binding, event.record_id);
                    _items[insert_index].changed = changed;
                    if (selected) set_selected(_items[insert_index].element_id);
                    else if (_items[insert_index].tab) _items[insert_index].tab->set_selected(false);
                    const auto transition = detail::get_widget_style_selector_transition(id());
                    if (selected)
                    {
                        for (u32 item_index = 0u; item_index < _items.size(); ++item_index)
                            update_item_state(item_index, transition);
                    }
                    else update_item_state(insert_index, transition);
                }
                update_depth(depth_range());
                break;
            }
            case model_records_op::destroy:
            {
                remove_item(event.from_index);
                update_depth(depth_range());
                break;
            }
            case model_records_op::move:
            case model_records_op::order:
            case model_records_op::reset:
                rebuild_from_model_binding();
                break;
        }
        refresh_layout_owner(*this);
    }

    void tabbar::sync_selection_from_model_binding()
    {
        if (!_model_binding || !is_model_binding_valid(*_model_binding)) return;
        bool changed = false;
        bool has_selected = false;
        for (u32 index = 0u; index < _items.size() && index < _model_binding->records.size(); ++index)
        {
            const model_record_id record_id = _model_binding->records[index];
            bool selected = read_tabbar_model_selected(*_model_binding, record_id);
            if (selected && !multiple() && has_selected) selected = false;
            if (selected) has_selected = true;
            if (_items[index].tab)
            {
                changed = changed || _items[index].tab->selected() != selected;
                _items[index].tab->set_selected(selected);
            }
        }

        const auto transition = detail::get_widget_style_selector_transition(id());
        style_update_flags flags = style_update_flags::none;
        for (u32 index = 0u; index < _items.size(); ++index) flags |= update_item_state(index, transition);
        if (changed ||
            (flags & (style_update_flags::layout | style_update_flags::parent_layout | style_update_flags::redraw)))
            refresh_selection_owner(*this, flags);
    }

    void tabbar::sync_changed_from_model_binding()
    {
        if (!_model_binding || !is_model_binding_valid(*_model_binding)) return;
        bool changed = false;
        for (u32 index = 0u; index < _items.size() && index < _model_binding->records.size(); ++index)
        {
            const model_record_id record_id = _model_binding->records[index];
            const bool next_changed = read_tabbar_model_changed(*_model_binding, record_id);
            if (index >= _items.size() || _items[index].changed == next_changed) continue;
            _items[index].changed = next_changed;
            changed = true;
        }
        if (!changed) return;
        detail::get_context().dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        refresh_layout_owner(*this);
        mark_host_refresh_request();
    }

    void tabbar::set_items(const acul::vector<string_view> &items)
    {
        const bool had_items = !_items.empty() || (_popup && !_popup->children.empty());
        if (had_items)
        {
            invalidate_draw_commands(draw_reason_flags::layout);
        }
        if (_popup) _popup->clear_children();
        for (auto &item : _items) release_item(item);
        _items.clear();
        _next_element_id = 1u;
        _last_selected_element_id = 0u;
        _change_element_id = 0u;
        for (u32 i = 0; i < items.size(); ++i)
        {
            const u32 element_id = _next_element_id++;
            _items.push_back(create_tab_item(element_id, items[i]));
        }
        if (!_items.empty() && auto_select_first_item()) _items[0].tab->set_selected(true);
        rebuild_items();
    }

    void tabbar::insert_item(u32 index, string_view item)
    {
        index = amal::min(index, static_cast<u32>(_items.size()));
        const u32 element_id = _next_element_id++;
        _items.insert(_items.begin() + index, create_tab_item(element_id, item));
        if (_items.size() == 1u && auto_select_first_item())
        {
            if (_items[0].tab) _items[0].tab->set_selected(true);
        }
        rebuild_items();
    }

    void tabbar::remove_item(u32 index)
    {
        if (index >= _items.size()) return;

        invalidate_item_draw_records(_items[index]);
        const bool removed_selected = _items[index].tab && _items[index].tab->selected();
        release_item(_items[index]);
        _items.erase(_items.begin() + index);
        if (!_items.empty() && removed_selected && selected_ids().empty() && auto_select_first_item())
        {
            u32 fallback_index = find_index_by_element_id(_last_selected_element_id);
            if (fallback_index >= _items.size())
                fallback_index = amal::min(index, static_cast<u32>(_items.size() - 1u));
            if (_items[fallback_index].tab) _items[fallback_index].tab->set_selected(true);
        }
        rebuild_items();
    }

    void tabbar::update_item_text(u32 index, string_view text)
    {
        if (index >= _items.size() || !_items[index].tab) return;
        _items[index].tab->set_text(text);
        _items[index].tab->invalidate_layout_measure();
        rebuild_items();
        refresh_layout_owner(*this);
    }

    void tabbar::set_style_tag(u32 tag_id)
    {
        if (tag_id == 0u) tag_id = AUIK_STYLE_TAG_GLOBAL;
        if (_style.tag_id == tag_id) return;
        _style = {theme::STYLE_ID_INVALID, tag_id};
        if (tag_id != AUIK_STYLE_TAG_GLOBAL) set_rect_tag_id(tag_id);
    }

    void tabbar::update_item_tags()
    {
        for (u32 i = 0; i < _items.size(); ++i)
        {
            const u32 element_id = _items[i].element_id;
            if (auto *tab = _items[i].tab)
            {
                tab->rect().id.tag_id = _item_style_tag;
                tab->set_style_tag(_item_style_tag);
                tab->set_selected_style_tag(_selected_item_style_tag);
            }
            if (i < _items.size() && _items[i].change_icon)
            {
                _items[i].change_icon->rect().id = make_element_id(id(), AUIK_TAG_TABBAR_CHANGE_ICON, element_id);
                _items[i].change_icon->set_rect_tag_id(AUIK_TAG_TABBAR_CHANGE_ICON);
            }
            if (_popup && i < _popup->children.size())
            {
                auto *popup_item = static_cast<detail::selectable *>(_popup->children[i]);
                if (popup_item)
                {
                    popup_item->rect().id = make_element_id(id(), _popup_item_style_tag, element_id);
                    popup_item->set_style_tag(_popup_item_style_tag);
                    popup_item->set_selected_style_tag(_selected_item_style_tag);
                }
            }
            if (i < _items.size() && _items[i].close_button)
            {
                _items[i].close_button->set_style_tag(_close_button_style_tag);
            }
        }
    }

    void tabbar::sync_tags()
    {
        reset_draw_records();
        if (_style.id != theme::STYLE_ID_INVALID) refresh_layout_owner(*this);
    }

    acul::vector<u32> tabbar::selected_ids() const
    {
        acul::vector<u32> out;
        for (const auto &item : _items)
            if (item.tab && item.tab->selected()) out.push_back(item.element_id);
        return out;
    }

    bool tabbar::is_selected(u32 element_id) const
    {
        const u32 index = find_index_by_element_id(element_id);
        return index < _items.size() && _items[index].tab && _items[index].tab->selected();
    }

    void tabbar::set_selected(u32 element_id)
    {
        const u32 index = find_index_by_element_id(element_id);
        if (index >= _items.size()) return;
        if (multiple())
        {
            if (_items[index].tab) _items[index].tab->set_selected(true);
            return;
        }
        for (u32 item_index = 0u; item_index < _items.size(); ++item_index)
            if (_items[item_index].tab) _items[item_index].tab->set_selected(item_index == index);
    }

    void tabbar::set_selected(const acul::vector<u32> &element_ids)
    {
        for (auto &item : _items)
            if (item.tab) item.tab->set_selected(false);
        for (u32 element_id : element_ids)
        {
            const u32 index = find_index_by_element_id(element_id);
            if (index >= _items.size() || !_items[index].tab) continue;
            _items[index].tab->set_selected(true);
            if (!multiple()) break;
        }
    }

    style_state tabbar::resolve_tab_item_state(u32 index,
                                               const detail::widget_style_selector_transition &transition) const
    {
        if (index >= _items.size()) return style_state::normal;
        if (transition.current_id.widget_id == id() && transition.current_id.tag_id == _item_style_tag &&
            transition.current_id.element_id == _items[index].element_id)
            return transition.current_state;
        return style_state::normal;
    }

    style_update_flags tabbar::update_item_state(u32 index, const detail::widget_style_selector_transition &transition)
    {
        style_update_flags out = update_tab_item_style(index, transition);
        if (_popup && index < _popup->children.size()) out |= update_popup_item_style(index, transition);
        return out;
    }

    style_update_flags tabbar::update_tab_item_style(u32 index,
                                                     const detail::widget_style_selector_transition &transition)
    {
        if (index >= _items.size()) return style_update_flags::none;
        auto *tab = _items[index].tab;
        if (!tab) return style_update_flags::none;
        const bool selected = is_selected(_items[index].element_id);
        const bool selected_changed = tab->selected() != selected;
        const bool state_changed = tab->set_style_state(resolve_tab_item_state(index, transition));
        tab->set_selected(selected);
        style_update_flags out = tab->update_style_invalidated();
        if (state_changed || selected_changed) out |= style_update_flags::redraw;
        return out;
    }

    style_update_flags tabbar::update_close_button_style(u32 index,
                                                         const detail::widget_style_selector_transition &transition)
    {
        if (index >= _items.size() || !_items[index].close_button) return style_update_flags::none;
        enum style_state close_state = style_state::normal;
        if (transition.current_id.tag_id == AUIK_TAG_CLOSE_BUTTON &&
            transition.current_id.element_id == _items[index].element_id)
            close_state = transition.current_state;
        const bool state_changed = _items[index].close_button->set_style_state(close_state);
        style_update_flags out = _items[index].close_button->update_style_invalidated();
        if (state_changed) out |= style_update_flags::redraw;
        return out;
    }

    style_update_flags tabbar::update_change_icon_style(u32 index,
                                                        const detail::widget_style_selector_transition &transition)
    {
        if (index >= _items.size() || !_items[index].change_icon) return style_update_flags::none;
        enum style_state icon_state = style_state::normal;
        if (transition.current_id.tag_id == AUIK_TAG_TABBAR_CHANGE_ICON &&
            transition.current_id.element_id == _items[index].element_id)
            icon_state = transition.current_state;
        const bool state_changed = _items[index].change_icon->set_style_state(icon_state);
        style_update_flags out = _items[index].change_icon->update_style_invalidated();
        if (state_changed) out |= style_update_flags::redraw;
        return out;
    }

    style_update_flags tabbar::update_popup_item_style(u32 index,
                                                       const detail::widget_style_selector_transition &transition)
    {
        if (!_popup || index >= _popup->children.size()) return style_update_flags::none;
        auto *child = static_cast<detail::selectable *>(_popup->children[index]);
        if (!child) return style_update_flags::none;
        const bool selected = index < _items.size() && is_selected(_items[index].element_id);
        const bool selected_changed = child->selected() != selected;
        enum style_state state = style_state::normal;
        if (index < _items.size() && transition.current_id.tag_id == _popup_item_style_tag &&
            transition.current_id.element_id == _items[index].element_id)
            state = transition.current_state;
        const bool state_changed = child->set_style_state(state);
        child->set_selected(selected);
        style_update_flags out = child->update_style_invalidated();
        if (state_changed || selected_changed) out |= style_update_flags::redraw;
        return out;
    }

    style_update_flags tabbar::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;
        style_update_flags out = resolve_style_selector(_style, id(), parent_id, style_state());
        apply_style_layout(get_theme()->get_style(_style.id));
        const auto transition = detail::get_widget_style_selector_transition(id());
        const bool transition_targets_self =
            transition.current_id.widget_id == id() || transition.prev_id.widget_id == id();
        const bool transition_targets_item =
            transition.current_id.tag_id == _item_style_tag || transition.prev_id.tag_id == _item_style_tag;
        const bool transition_targets_close =
            transition.current_id.tag_id == AUIK_TAG_CLOSE_BUTTON || transition.prev_id.tag_id == AUIK_TAG_CLOSE_BUTTON;
        const bool transition_targets_change = transition.current_id.tag_id == AUIK_TAG_TABBAR_CHANGE_ICON ||
                                               transition.prev_id.tag_id == AUIK_TAG_TABBAR_CHANGE_ICON;
        const bool transition_targets_popup_item =
            transition.current_id.tag_id == _popup_item_style_tag || transition.prev_id.tag_id == _popup_item_style_tag;
        const bool transition_targets_overflow = transition.current_id.tag_id == AUIK_TAG_TABBAR_POPUP_BTN ||
                                                 transition.prev_id.tag_id == AUIK_TAG_TABBAR_POPUP_BTN;
        const bool local_hover_transition =
            transition_targets_self &&
            (transition_targets_item || transition_targets_close || transition_targets_change ||
             transition_targets_popup_item || transition_targets_overflow);

        if (_overflow_button)
        {
            enum style_state overflow_state = _open ? style_state::focus : style_state::normal;
            if (transition.current_id.tag_id == AUIK_TAG_TABBAR_POPUP_BTN)
                overflow_state = _open ? style_state::focus : transition.current_state;
            _overflow_button->set_style_state(overflow_state);
            out |= _overflow_button->update_style(AUIK_TAG_TABBAR_POPUP_BTN, id(), overflow_state);
        }

        if (local_hover_transition)
        {
            const u32 prev_index = find_index_by_element_id(transition.prev_id.element_id);
            const u32 current_index = find_index_by_element_id(transition.current_id.element_id);
            if (transition_targets_item)
            {
                out |= update_tab_item_style(prev_index, transition);
                if (current_index != prev_index) out |= update_tab_item_style(current_index, transition);
            }
            if (transition_targets_close)
            {
                out |= update_close_button_style(prev_index, transition);
                if (current_index != prev_index) out |= update_close_button_style(current_index, transition);
            }
            if (transition_targets_change)
            {
                out |= update_change_icon_style(prev_index, transition);
                if (current_index != prev_index) out |= update_change_icon_style(current_index, transition);
            }
            if (transition_targets_item || transition_targets_close || transition_targets_change)
            {
                const bool prev_changed = prev_index < _items.size() && _items[prev_index].changed;
                const bool current_changed = current_index < _items.size() && _items[current_index].changed;
                if (prev_changed || current_changed) update_layout_from_current_bounds(true);
            }
        }
        else
        {
            for (u32 i = 0; i < _items.size(); ++i)
            {
                out |= update_tab_item_style(i, transition);
                out |= update_change_icon_style(i, transition);
                out |= update_close_button_style(i, transition);
            }
        }

        if (_popup)
        {
            out |= _popup->update_style_invalidated();
            if (local_hover_transition && transition_targets_popup_item)
            {
                const u32 prev_index = find_index_by_element_id(transition.prev_id.element_id);
                const u32 current_index = find_index_by_element_id(transition.current_id.element_id);
                out |= update_popup_item_style(prev_index, transition);
                if (current_index != prev_index) out |= update_popup_item_style(current_index, transition);
            }
            else
            {
                for (u32 i = 0; i < _popup->children.size(); ++i) out |= update_popup_item_style(i, transition);
            }
        }
        return out;
    }

    amal::vec2 tabbar::measure_overflow_size()
    {
        if (!_overflow_button) return {0.0f, 0.0f};
        ensure_overflow_icon_resources();
        _overflow_button->update_layout_min_size_force({0.0f, 0.0f}, true);
        return _overflow_button->required_size();
    }

    void tabbar::ensure_overflow_icon_resources()
    {
        if (!_overflow_button) return;
        _overflow_button->set_icons(AUIK_ICON_CHEVRON_DOWN, AUIK_ICON_CHEVRON_UP);
    }

    void tabbar::update_overflow_button_style()
    {
        if (!_overflow_button) return;
        const enum style_state state = _open ? style_state::focus : style_state::normal;
        _overflow_button->set_style_state(state);
        _overflow_button->update_style(AUIK_TAG_TABBAR_POPUP_BTN, id(), state);
    }

    amal::vec2 tabbar::resolve_tab_required_size(u32 index)
    {
        if (index >= _items.size() || !_items[index].tab) return {0.0f, 0.0f};
        auto *tab = _items[index].tab;
        tab->set_layout_size({0.0f, 0.0f});
        tab->update_layout_min_size();
        amal::vec2 required = tab->required_size();
        amal::vec2 change_required{0.0f, 0.0f};
        amal::vec2 close_required{0.0f, 0.0f};
        if (index < _items.size())
        {
            auto *change_icon = _items[index].change_icon;
            if (change_icon)
            {
                change_icon->set_layout_size({0.0f, 0.0f});
                change_icon->update_layout_min_size();
                change_required = change_icon->required_size();
            }
        }
        if (index < _items.size())
        {
            auto *close_button = _items[index].close_button;
            if (close_button)
            {
                close_button->set_layout_size({0.0f, 0.0f});
                close_button->update_layout_min_size();
                close_required = close_button->required_size();
            }
        }
        const amal::vec2 slot_required{amal::max(change_required.x, close_required.x),
                                       amal::max(change_required.y, close_required.y)};
        required.x += slot_required.x;
        required.y = amal::max(required.y, slot_required.y);
        return required;
    }

    void tabbar::update_layout_min_size_force()
    {
        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();
        const f32 inline_spacing = amal::max(style.inline_spacing(), 0.0f);
        amal::vec2 tabs_size{0.0f, 0.0f};
        for (u32 i = 0; i < _items.size(); ++i)
        {
            const amal::vec2 required = resolve_tab_required_size(i);
            if (required.x <= 0.0f && required.y <= 0.0f) continue;
            if (tabs_size.x > 0.0f) tabs_size.x += inline_spacing;
            tabs_size.x += required.x;
            tabs_size.y = amal::max(tabs_size.y, required.y);
        }

        if (popup())
        {
            const amal::vec2 overflow_size = measure_overflow_size();
            tabs_size.y = amal::max(tabs_size.y, overflow_size.y);
        }

        amal::vec2 min_size = {width_fixed() ? size().x : 0.0f, height_fixed() ? size().y : 0.0f};
        if (min_size.x <= 0.0f)
        {
            const f32 visual_min_width =
                content_width_fit() ? tabs_size.x : (popup() ? measure_overflow_size().x : 0.0f);
            min_size.x = visual_min_width + padding.x + padding.z;
        }
        if (min_size.y <= 0.0f) min_size.y = tabs_size.y + padding.y + padding.w;
        set_required_size({min_size.x + margin.x + margin.z, min_size.y + margin.y + margin.w});
    }

    void tabbar::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();

        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();
        const f32 inline_spacing = amal::max(style.inline_spacing(), 0.0f);
        const amal::vec2 layout_origin = position();
        const amal::vec2 min_required = required_size();
        amal::vec2 widsize = {amal::max(size().x - margin.x - margin.z, 0.0f),
                              amal::max(size().y - margin.y - margin.w, 0.0f)};
        const amal::vec2 min_inner = {amal::max(min_required.x - margin.x - margin.z, 0.0f),
                                      amal::max(min_required.y - margin.y - margin.w, 0.0f)};
        const bool width_constrained_by_layout = parent() && size().x > 0.0f && size().x + 0.5f < min_required.x;
        if (!width_fixed())
        {
            if (!width_constrained_by_layout) widsize.x = amal::max(widsize.x, min_inner.x);
        }
        else widsize.x = amal::max(widsize.x, min_inner.x);
        widsize.y = amal::max(widsize.y, min_inner.y);

        set_position({layout_origin.x + margin.x, layout_origin.y + margin.y});
        set_layout_size(widsize);
        widget::update_layout(true);

        if (detail::is_fast_layout_update() && !popup() && !scrollable() && !movable() && !_on_changed_icon_create &&
            acul::none_of(_items.begin(), _items.end(), [](const auto &item) { return item.close_button != nullptr; }))
        {
            const f32 content_x = position().x + padding.x;
            const f32 content_y = position().y + padding.y;
            const f32 content_h = amal::max(size().y - padding.y - padding.w, 0.0f);
            const bool own_full_clip = should_own_full_clip_rect(*this);
            const amal::vec4 parent_clip = get_layout_parent_clip_rect();
            const amal::vec4 full_clip =
                detail::intersect_rects(parent_clip, {position().x, position().y, size().x, size().y});
            const f32 tabs_clip_right = position().x + size().x - padding.z;
            const amal::vec4 tabs_clip = detail::intersect_rects(
                parent_clip, {position().x, position().y, amal::max(tabs_clip_right - position().x, 0.0f), size().y});

            if (own_full_clip)
            {
                if (_full_clip_id == 0xFFFFu) _full_clip_id = push_clip_rect(full_clip);
                else update_clip_rect(_full_clip_id, full_clip);
                set_clip_id(_full_clip_id);
            }
            else
            {
                _full_clip_id = 0xFFFFu;
                set_clip_id(get_layout_parent_clip_id());
            }

            if (should_own_content_clip_rect(*this))
            {
                if (_content_clip_id == 0xFFFFu) _content_clip_id = push_clip_rect(tabs_clip);
                else update_clip_rect(_content_clip_id, tabs_clip);
            }
            else _content_clip_id = 0xFFFFu;

            f32 cursor_x = content_x;
            _visible_count = static_cast<u32>(_items.size());
            _overflow_start = static_cast<u32>(_items.size());
            for (u32 i = 0; i < _items.size(); ++i)
            {
                auto *tab = _items[i].tab;
                if (!tab) continue;
                if (i > 0u) cursor_x += inline_spacing;
                const amal::vec2 required = resolve_tab_required_size(i);
                tab->set_visible();
                tab->sync_widget_flags();
                const bool fill_tab_height = tab->height_fill();
                const f32 tab_h = fill_tab_height ? content_h : required.y;
                const f32 tab_y =
                    fill_tab_height ? content_y : content_y + amal::max((content_h - required.y) * 0.5f, 0.0f);
                tab->set_layout_size({required.x, tab_h});
                tab->set_position({cursor_x, tab_y});
                tab->update_layout(true);
                cursor_x += required.x;
            }
            for (auto &item : _items)
            {
                if (item.close_button)
                {
                    item.close_button->unset_visible();
                    item.close_button->sync_widget_flags();
                }
                if (item.change_icon) item.change_icon->sync_widget_flags();
            }
            if (_overflow_button) _overflow_button->set_open(false);
            close_popup();
            return;
        }

        const f32 content_x = position().x + padding.x;
        const f32 content_y = position().y + padding.y;
        const f32 content_w = amal::max(size().x - padding.x - padding.z, 0.0f);
        const f32 content_h = amal::max(size().y - padding.y - padding.w, 0.0f);
        const amal::vec2 overflow_size = popup() ? measure_overflow_size() : amal::vec2{0.0f, 0.0f};
        const f32 popup_reserved = popup() ? overflow_size.x : 0.0f;

        const bool own_full_clip = should_own_full_clip_rect(*this);
        const amal::vec4 parent_clip = get_layout_parent_clip_rect();
        const amal::vec4 full_clip =
            detail::intersect_rects(parent_clip, {position().x, position().y, size().x, size().y});
        const f32 tabs_clip_right = position().x + size().x - padding.z - popup_reserved;
        const amal::vec4 tabs_clip = detail::intersect_rects(
            parent_clip, {position().x, position().y, amal::max(tabs_clip_right - position().x, 0.0f), size().y});
        if (own_full_clip)
        {
            if (_full_clip_id == 0xFFFFu) _full_clip_id = push_clip_rect(full_clip);
            else update_clip_rect(_full_clip_id, full_clip);
            set_clip_id(_full_clip_id);
        }
        else
        {
            _full_clip_id = 0xFFFFu;
            set_clip_id(get_layout_parent_clip_id());
        }
        if (should_own_content_clip_rect(*this))
        {
            if (_content_clip_id == 0xFFFFu) _content_clip_id = push_clip_rect(tabs_clip);
            else update_clip_rect(_content_clip_id, tabs_clip);
        }
        else _content_clip_id = 0xFFFFu;
        f32 cursor_x = content_x - (scrollable() ? _scroll.content_offset.x : 0.0f);
        f32 total_w = 0.0f;
        _visible_count = 0u;
        _overflow_start = static_cast<u32>(_items.size());
        const f32 visible_tabs_right = content_x + amal::max(content_w - popup_reserved, 0.0f);

        const u32 drag_index = find_index_by_element_id(drag_element_id());
        for (u32 i = 0; i < _items.size(); ++i)
        {
            auto *tab = _items[i].tab;
            if (!tab) continue;
            if (i > 0u) cursor_x += inline_spacing;
            amal::vec2 required = resolve_tab_required_size(i);
            amal::vec2 change_required{0.0f, 0.0f};
            amal::vec2 close_required{0.0f, 0.0f};
            auto *change_icon = i < _items.size() ? _items[i].change_icon : nullptr;
            auto *close_button = i < _items.size() ? _items[i].close_button : nullptr;
            if (change_icon) change_required = change_icon->required_size();
            if (close_button) close_required = close_button->required_size();
            const amal::vec2 slot_required{amal::max(change_required.x, close_required.x),
                                           amal::max(change_required.y, close_required.y)};
            const bool fits_popup = cursor_x + required.x <= visible_tabs_right;
            const bool visible = !popup() || fits_popup;
            const u32 element_id = _items[i].element_id;
            const bool hovered = element_id != 0u && is_tabbar_item_hovered(id(), _item_style_tag, element_id);
            const bool changed = i < _items.size() && _items[i].changed && change_icon;
            const bool show_change_icon = visible && changed && !hovered;
            const bool show_close_button = visible && (hovered || !changed);
            if (!visible && _overflow_start == _items.size()) _overflow_start = i;
            if (visible) ++_visible_count;
            if (!popup() || visible) tab->set_visible();
            else tab->unset_visible();
            tab->sync_widget_flags();
            if (close_button && closable())
            {
                if (show_close_button) close_button->set_visible();
                else close_button->unset_visible();
                close_button->sync_widget_flags();
            }
            if (change_icon)
            {
                if (show_change_icon) change_icon->set_visible();
                else change_icon->unset_visible();
                change_icon->sync_widget_flags();
            }
            const bool fill_tab_height = tab->height_fill();
            const f32 tab_h = fill_tab_height ? content_h : required.y;
            const f32 tab_y =
                fill_tab_height ? content_y : content_y + amal::max((content_h - required.y) * 0.5f, 0.0f);
            tab->set_layout_size({required.x, tab_h});
            const amal::vec2 tab_base_pos{cursor_x, tab_y};
            amal::vec2 drag_visual_offset{0.0f, 0.0f};
            if (movable() && i == drag_index && _drag_moved)
            {
                const amal::vec2 visual_pos =
                    resolve_drag_visual_position(tab_base_pos, {_drag_position_x, tab_base_pos.y}, {required.x, tab_h});
                _drag_position_x = visual_pos.x;
                drag_visual_offset.x = visual_pos.x - tab_base_pos.x;
            }
            else if (movable() && i == drag_index) _drag_position_x = tab_base_pos.x;
            tab->set_position(tab_base_pos + drag_visual_offset);
            tab->update_layout(true);
            if (change_icon)
            {
                const f32 icon_x =
                    cursor_x + required.x - slot_required.x + amal::max(slot_required.x - change_required.x, 0.0f);
                const f32 icon_y = tab->position().y + amal::max((tab->size().y - change_required.y) * 0.5f, 0.0f);
                change_icon->set_position(amal::vec2{icon_x, icon_y} + drag_visual_offset);
                change_icon->set_layout_size(change_required);
                change_icon->update_layout(true);
            }
            if (close_button)
            {
                const f32 close_x =
                    cursor_x + required.x - slot_required.x + amal::max(slot_required.x - close_required.x, 0.0f);
                const f32 close_y = tab->position().y + amal::max((tab->size().y - close_required.y) * 0.5f, 0.0f);
                close_button->set_position(amal::vec2{close_x, close_y} + drag_visual_offset);
                close_button->set_layout_size(close_required);
                close_button->update_layout(true);
            }
            cursor_x += required.x;
            total_w += required.x;
            if (i > 0u) total_w += inline_spacing;
        }

        _scroll.content_size.x = total_w;
        _scroll.view_size.x = amal::max(content_w - popup_reserved, 0.0f);
        const f32 old_scroll_offset = _scroll.content_offset.x;
        clamp_scroll_offset();
        if (scrollable() && old_scroll_offset != _scroll.content_offset.x)
        {
            const f32 dx = old_scroll_offset - _scroll.content_offset.x;
            for (auto &item : _items)
            {
                if (item.tab) item.tab->translate({dx, 0.0f});
                if (item.change_icon) item.change_icon->translate({dx, 0.0f});
                if (item.close_button) item.close_button->translate({dx, 0.0f});
            }
            if (movable() && drag_index < _items.size()) _drag_position_x += dx;
            detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
        }

        if (popup() && _overflow_button && _overflow_start < _items.size())
        {
            _overflow_button->update_layout({{position().x + size().x - padding.z - overflow_size.x,
                                              content_y + amal::max((content_h - overflow_size.y) * 0.5f, 0.0f)},
                                             overflow_size},
                                            clip_id());
        }
        else
        {
            if (_overflow_button) _overflow_button->set_open(false);
            close_popup();
        }

        if (_open) update_popup_layout();
        else if (_popup)
        {
            _popup->unset_visible();
            _popup->sync_widget_flags();
        }
    }

    void tabbar::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        if (dragging()) _drag_position_x += delta.x;
        if (_full_clip_id != 0xFFFFu || _content_clip_id != 0xFFFFu)
        {
            const auto &style = get_theme()->get_style(_style.id);
            const amal::vec4 padding = style.padding();
            const amal::vec2 overflow_size = popup() ? measure_overflow_size() : amal::vec2{0.0f, 0.0f};
            const f32 popup_reserved = popup() ? overflow_size.x : 0.0f;
            const amal::vec4 parent_clip = get_layout_parent_clip_rect();
            const amal::vec4 full_clip =
                detail::intersect_rects(parent_clip, {position().x, position().y, size().x, size().y});
            const f32 tabs_clip_right = position().x + size().x - padding.z - popup_reserved;
            const amal::vec4 tabs_clip = detail::intersect_rects(
                parent_clip, {position().x, position().y, amal::max(tabs_clip_right - position().x, 0.0f), size().y});
            if (_full_clip_id != 0xFFFFu) update_clip_rect(_full_clip_id, full_clip);
            else set_clip_id(get_layout_parent_clip_id());
            if (_content_clip_id != 0xFFFFu) update_clip_rect(_content_clip_id, tabs_clip);
        }
        else set_clip_id(get_layout_parent_clip_id());
        for (auto &item : _items)
        {
            if (item.tab) item.tab->translate(delta);
            if (item.change_icon) item.change_icon->translate(delta);
            if (item.close_button) item.close_button->translate(delta);
        }
        if (_overflow_button) _overflow_button->translate(delta);
        if (_open && _popup) static_cast<class widget *>(_popup)->translate(delta);
    }

    void tabbar::reset_clip_rect_records()
    {
        widget::reset_clip_rect_records();
        _full_clip_id = 0xFFFFu;
        _content_clip_id = 0xFFFFu;
        for (auto &item : _items)
        {
            if (item.tab) item.tab->reset_clip_rect_records();
            if (item.change_icon) item.change_icon->reset_clip_rect_records();
            if (item.close_button) item.close_button->reset_clip_rect_records();
        }
        if (_popup) _popup->reset_clip_rect_records();
    }

    void tabbar::rebuild_clip_rects()
    {
        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 padding = style.padding();
        const amal::vec2 overflow_size = popup() ? measure_overflow_size() : amal::vec2{0.0f, 0.0f};
        const f32 popup_reserved = popup() ? overflow_size.x : 0.0f;
        const bool own_full_clip = should_own_full_clip_rect(*this);
        const amal::vec4 parent_clip = get_layout_parent_clip_rect();
        const amal::vec4 full_clip =
            detail::intersect_rects(parent_clip, {position().x, position().y, size().x, size().y});
        const f32 tabs_clip_right = position().x + size().x - padding.z - popup_reserved;
        const amal::vec4 tabs_clip = detail::intersect_rects(
            parent_clip, {position().x, position().y, amal::max(tabs_clip_right - position().x, 0.0f), size().y});
        if (own_full_clip)
        {
            if (_full_clip_id == 0xFFFFu) _full_clip_id = push_clip_rect(full_clip);
            else update_clip_rect(_full_clip_id, full_clip);
            set_clip_id(_full_clip_id);
        }
        else
        {
            _full_clip_id = 0xFFFFu;
            set_clip_id(get_layout_parent_clip_id());
        }
        if (should_own_content_clip_rect(*this))
        {
            if (_content_clip_id == 0xFFFFu) _content_clip_id = push_clip_rect(tabs_clip);
            else update_clip_rect(_content_clip_id, tabs_clip);
        }
        else _content_clip_id = 0xFFFFu;
        for (auto &item : _items)
        {
            if (item.tab) item.tab->rebuild_clip_rects();
            if (item.change_icon) item.change_icon->rebuild_clip_rects();
            if (item.close_button) item.close_button->rebuild_clip_rects();
        }
        if (_overflow_button) _overflow_button->rebuild_clip_rects(clip_id());
        if (_popup) _popup->rebuild_clip_rects();
    }

    void tabbar::reset_draw_records()
    {
        widget::reset_draw_records();
        for (auto &item : _items)
        {
            if (item.tab) item.tab->reset_draw_records();
            if (item.change_icon) item.change_icon->reset_draw_records();
            if (item.close_button) item.close_button->reset_draw_records();
        }
        if (_overflow_button) _overflow_button->reset_draw_records();
        if (_popup) _popup->reset_draw_records();
    }

    void tabbar::invalidate_style()
    {
        widget::invalidate_style();
        for (auto &item : _items)
        {
            if (item.tab) item.tab->invalidate_style();
            if (item.change_icon) item.change_icon->invalidate_style();
            if (item.close_button) item.close_button->invalidate_style();
        }
        if (_overflow_button) _overflow_button->invalidate_style();
        if (_popup) _popup->invalidate_style();
    }

    bool tabbar::update_locale()
    {
        bool changed = widget::update_locale();
        for (auto &item : _items)
        {
            if (item.tab) changed |= item.tab->update_locale();
            if (item.change_icon) changed |= item.change_icon->update_locale();
            if (item.close_button) changed |= item.close_button->update_locale();
        }
        if (_popup) changed |= _popup->update_locale();
        return changed;
    }

    void tabbar::add_state_flags_inherit(widget_state_flags flags)
    {
        widget::add_state_flags_inherit(flags);
        if ((flags & widget_state_flags::visible) && !visible()) flags &= ~widget_state_flags::visible;
        for (auto &item : _items)
        {
            if (item.tab) item.tab->add_state_flags_inherit(flags);
            if (item.change_icon) item.change_icon->add_state_flags_inherit(flags);
            if (item.close_button) item.close_button->add_state_flags_inherit(flags);
        }
    }

    void tabbar::remove_state_flags_inherit(widget_state_flags flags)
    {
        widget::remove_state_flags_inherit(flags);
        for (auto &item : _items)
        {
            if (item.tab) item.tab->remove_state_flags_inherit(flags);
            if (item.change_icon) item.change_icon->remove_state_flags_inherit(flags);
            if (item.close_button) item.close_button->remove_state_flags_inherit(flags);
        }
    }

    void tabbar::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        const u32 tab_layer_requirement = depth_requirement() > 1u ? depth_requirement() - 1u : 1u;
        detail::depth_cursor cursor(this->depth_range(), tab_layer_requirement + 1u);
        const amal::vec2 tab_range = cursor.next(tab_layer_requirement);
        const amal::vec2 control_range = cursor.next(1u);
        for (u32 i = 0; i < _items.size(); ++i)
        {
            auto *tab = _items[i].tab;
            if (tab) tab->update_depth(tab_range);
            if (i < _items.size() && _items[i].change_icon) _items[i].change_icon->update_depth(control_range);
            if (i < _items.size() && _items[i].close_button)
            {
                _items[i].close_button->update_depth(control_range);
            }
        }
        if (_overflow_button) _overflow_button->update_depth(control_range);
        if (dragging()) update_drag_depth();
    }

    u32 tabbar::depth_requirement() const
    {
        u32 tab_requirement = 1u;
        for (auto &item : _items)
        {
            if (item.tab) tab_requirement = amal::max(tab_requirement, item.tab->depth_requirement());
            if (item.change_icon) tab_requirement = amal::max(tab_requirement, item.change_icon->depth_requirement());
            if (item.close_button) tab_requirement = amal::max(tab_requirement, item.close_button->depth_requirement());
        }
        if (_overflow_button) tab_requirement = amal::max(tab_requirement, _overflow_button->depth_requirement());
        return tab_requirement + 1u;
    }

    void tabbar::back_hit_depth()
    {
        widget::back_hit_depth();
        for (auto &item : _items)
        {
            if (item.tab) item.tab->back_hit_depth();
            if (item.change_icon) item.change_icon->back_hit_depth();
            if (item.close_button) item.close_button->back_hit_depth();
        }
        if (_overflow_button) _overflow_button->back_hit_depth();
        if (_popup) _popup->back_hit_depth();
    }

    void tabbar::restore_hit_depth()
    {
        widget::restore_hit_depth();
        for (auto &item : _items)
        {
            if (item.tab) item.tab->restore_hit_depth();
            if (item.change_icon) item.change_icon->restore_hit_depth();
            if (item.close_button) item.close_button->restore_hit_depth();
        }
        if (_overflow_button) _overflow_button->restore_hit_depth();
        if (_popup) _popup->restore_hit_depth();
    }

    u16 tabbar::get_layout_parent_clip_id() const { return parent() ? parent()->content_clip_id() : clip_id(); }

    amal::vec4 tabbar::get_layout_parent_clip_rect() const
    {
        return parent() ? parent()->content_clip_rect() : amal::vec4{position().x, position().y, size().x, size().y};
    }

    bool tabbar::draw_transition_targets(draw_ctx &ctx)
    {
        const auto transition = detail::get_widget_style_selector_transition(id());
        bool emitted = false;
        auto draw_target = [&](const element_id &element_id) {
            if (!element_id || element_id.widget_id != id()) return;
            if (element_id.tag_id == _item_style_tag)
            {
                const u32 index = find_index_by_element_id(element_id.element_id);
                if (index >= _items.size() || !_items[index].tab || !_items[index].tab->visible()) return;
                draw_ctx tab_ctx = ctx;
                _items[index].tab->draw_local(tab_ctx);
                emitted = true;
                return;
            }
            if (element_id.tag_id == AUIK_TAG_CLOSE_BUTTON)
            {
                const u32 index = find_index_by_element_id(element_id.element_id);
                if (index >= _items.size() || !_items[index].close_button || !_items[index].close_button->visible())
                    return;
                draw_ctx close_ctx = ctx;
                _items[index].close_button->draw_local(close_ctx);
                emitted = true;
                return;
            }
            if (element_id.tag_id == AUIK_TAG_TABBAR_CHANGE_ICON)
            {
                const u32 index = find_index_by_element_id(element_id.element_id);
                if (index >= _items.size() || !_items[index].change_icon || !_items[index].change_icon->visible())
                    return;
                draw_ctx icon_ctx = ctx;
                _items[index].change_icon->draw_local(icon_ctx);
                emitted = true;
                return;
            }
            if (element_id.tag_id == AUIK_TAG_TABBAR_POPUP_BTN && _overflow_button && _overflow_start < _items.size())
            {
                ensure_overflow_icon_resources();
                _overflow_button->draw(ctx, can_emit_hit(ctx));
                emitted = true;
                return;
            }
            if (element_id.tag_id == _popup_item_style_tag && _popup)
            {
                const u32 index = find_index_by_element_id(element_id.element_id);
                if (index >= _popup->children.size()) return;
                auto *child = _popup->children[index];
                if (!child || !child->visible()) return;
                draw_ctx popup_ctx = ctx;
                child->draw_local(popup_ctx);
                emitted = true;
            }
        };
        draw_target(transition.prev_id);
        draw_target(transition.current_id);
        return emitted;
    }

    void tabbar::draw(draw_ctx &ctx)
    {
        if (!(widget_flags & widget_flags::visible)) return;
        if ((!(ctx.reason & draw_reason_flags::record) && !(ctx.reason & draw_reason_flags::invalidate)) &&
            ctx.reason == draw_reason_flags::none && draw_transition_targets(ctx))
            return;

        const auto invalidate_hidden_widget = [&](class widget *widget) {
            if (!widget) return;
            if ((ctx.reason & draw_reason_flags::record))
            {
                widget->reset_draw_records();
                return;
            }
            draw_ctx invalidate_ctx = ctx;
            invalidate_ctx.reason |= draw_reason_flags::invalidate;
            invalidate_ctx.hit_allowed = false;
            widget->draw_local(invalidate_ctx);
        };

        const u32 drag_index = find_index_by_element_id(drag_element_id());
        for (u32 i = 0; i < _items.size(); ++i)
        {
            auto *tab = _items[i].tab;
            if (!tab) continue;
            auto *change_icon = i < _items.size() ? _items[i].change_icon : nullptr;
            auto *close_button = i < _items.size() ? _items[i].close_button : nullptr;
            if (!tab->visible())
            {
                invalidate_hidden_widget(tab);
                invalidate_hidden_widget(change_icon);
                invalidate_hidden_widget(close_button);
                continue;
            }
            draw_ctx tab_ctx = ctx;
            const u16 item_clip = i == drag_index ? get_layout_parent_clip_id() : content_clip_id();
            tab->set_clip_id(item_clip);
            tab->draw_local(tab_ctx);
            if (change_icon && change_icon->visible())
            {
                draw_ctx icon_ctx = ctx;
                change_icon->set_clip_id(item_clip);
                change_icon->draw_local(icon_ctx);
            }
            else invalidate_hidden_widget(change_icon);
            if (close_button && close_button->visible())
            {
                draw_ctx close_ctx = ctx;
                close_button->set_clip_id(item_clip);
                close_button->draw_local(close_ctx);
            }
            else invalidate_hidden_widget(close_button);
        }
        if (_overflow_button && _overflow_start < _items.size())
        {
            ensure_overflow_icon_resources();
            draw_ctx overflow_ctx = ctx;
            _overflow_button->draw(overflow_ctx, can_emit_hit(overflow_ctx));
        }
        else if (_overflow_button && !(ctx.reason & draw_reason_flags::record))
        {
            draw_ctx invalidate_ctx = ctx;
            invalidate_ctx.reason |= draw_reason_flags::invalidate;
            invalidate_ctx.hit_allowed = false;
            _overflow_button->draw(invalidate_ctx, false);
        }
        else if (_overflow_button && (ctx.reason & draw_reason_flags::record)) _overflow_button->reset_draw_records();
    }

    void tabbar::on_focus(bool focused)
    {
        if (!focused)
        {
            add_render_command<detail::focus_event_traits>(this, [this]() {
                close_popup();
                redraw_all_commands();
            });
            mark_host_refresh_request();
        }
    }

    void tabbar::on_hover(hover_state state)
    {
        bool changed = apply_hover_style_state(*this, state);
        const auto transition = detail::get_widget_style_selector_transition(id());
        const auto hover_id = detail::get_context().hover_id;
        auto slot_needs_refresh = [&](u32 index) {
            if (index >= _items.size()) return false;
            auto &item = _items[index];
            const bool changed_icon = item.changed && item.change_icon;
            const bool has_default_close = closable() && item.close_button;
            if (!changed_icon && !has_default_close) return false;
            const u32 element_id = item.element_id;
            if (element_id == 0u) return false;
            const bool hovered = is_tabbar_item_hovered(id(), _item_style_tag, element_id);
            const bool want_change_visible = changed_icon && !hovered;
            const bool want_close_visible = has_default_close && (hovered || !changed_icon);
            return (item.change_icon && item.change_icon->visible() != want_change_visible) ||
                   (has_default_close && item.close_button->visible() != want_close_visible);
        };
        bool slot_changed = false;
        auto check_slot = [&](const element_id &element_id) {
            if (element_id.widget_id != id()) return;
            if (element_id.tag_id != _item_style_tag && element_id.tag_id != AUIK_TAG_CLOSE_BUTTON &&
                element_id.tag_id != AUIK_TAG_TABBAR_CHANGE_ICON)
                return;
            const u32 index = find_index_by_element_id(element_id.element_id);
            slot_changed = slot_changed || slot_needs_refresh(index);
        };
        check_slot(transition.prev_id);
        check_slot(transition.current_id);
        check_slot(hover_id);
        if (slot_changed)
        {
            update_layout_from_current_bounds(true);
            update_draw_commands(draw_reason_flags::layout);
            detail::get_context().dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
            mark_host_refresh_request();
        }
        if (changed)
        {
            update_style();
            update_draw_commands();
            detail::get_context().dirty_flags |= dirty_flags::redraw;
        }
    }

    void tabbar::handle_item_click(u32 element_id)
    {
        const u32 index = find_index_by_element_id(element_id);
        if (index >= _items.size()) return;
        const auto prev_selected_ids = selected_ids();
        const u32 prev_selected = prev_selected_ids.empty() ? 0u : prev_selected_ids[0];
        if (!multiple())
        {
            set_selected(element_id);
        }
        else
        {
            const auto mods = detail::get_context().io.active_mods;
            if (mods & key_mode::alt)
            {
                if (_items[index].tab) _items[index].tab->set_selected(false);
            }
            else if (mods & key_mode::control)
            {
                if (_items[index].tab) _items[index].tab->set_selected(!_items[index].tab->selected());
            }
            else
            {
                for (u32 item_index = 0u; item_index < _items.size(); ++item_index)
                    if (_items[item_index].tab) _items[item_index].tab->set_selected(item_index == index);
            }
        }
        const auto next_selected_ids = selected_ids();
        if (next_selected_ids == prev_selected_ids) return;
        const u32 next_selected = next_selected_ids.empty() ? 0u : next_selected_ids[0];
        if (prev_selected != 0u && prev_selected != next_selected) _last_selected_element_id = prev_selected;
        if (_last_selected_element_id == 0u && next_selected != 0u) _last_selected_element_id = next_selected;
        if (mark_changed(tabbar_change_reason::selection, element_id)) return;
        const auto transition = detail::get_widget_style_selector_transition(id());
        style_update_flags flags = style_update_flags::none;
        auto update_changed = [&](u32 changed_id) {
            if (changed_id == 0u) return;
            const u32 changed_index = find_index_by_element_id(changed_id);
            if (changed_index < _items.size()) flags |= update_item_state(changed_index, transition);
        };
        for (u32 selected_id : prev_selected_ids) update_changed(selected_id);
        for (u32 selected_id : next_selected_ids)
        {
            bool already_updated = false;
            for (u32 prev_id : prev_selected_ids)
            {
                if (prev_id != selected_id) continue;
                already_updated = true;
                break;
            }
            if (!already_updated) update_changed(selected_id);
        }
        refresh_selection_owner(*this, flags);
    }

    void tabbar::close_item(u32 element_id)
    {
        const u32 index = find_index_by_element_id(element_id);
        if (index >= _items.size()) return;
        if (mark_changed(tabbar_change_reason::close, element_id)) return;
        invalidate_item_draw_records(_items[index]);
        const bool closed_selected = _items[index].tab && _items[index].tab->selected();

        release_item(_items[index]);
        _items.erase(_items.begin() + index);
        if (!_items.empty() && closed_selected && selected_ids().empty() && auto_select_first_item())
        {
            const u32 last_index = find_index_by_element_id(_last_selected_element_id);
            if (last_index < _items.size())
            {
                if (_items[last_index].tab) _items[last_index].tab->set_selected(true);
            }
            else
            {
                const u32 fallback_index =
                    amal::min(index > 0u ? index - 1u : 0u, static_cast<u32>(_items.size() - 1u));
                if (_items[fallback_index].tab) _items[fallback_index].tab->set_selected(true);
            }
        }
        if (drag_element_id() == element_id) end_drag();
        rebuild_items();
        refresh_layout_owner(*this);
    }

    u32 tabbar::find_index_by_element_id(u32 element_id) const
    {
        for (u32 i = 0; i < _items.size(); ++i)
            if (_items[i].element_id == element_id) return i;
        return static_cast<u32>(-1);
    }

    void tabbar::reorder_item(u32 from, u32 to)
    {
        if (from >= _items.size()) return;
        to = amal::min(to, static_cast<u32>(_items.size() - 1u));
        if (from == to) return;
        const u32 changed_element_id = _items[from].element_id;
        item item = _items[from];
        _items.erase(_items.begin() + from);
        to = amal::min(to, static_cast<u32>(_items.size()));
        _items.insert(_items.begin() + to, item);
        rebuild_items();
        mark_changed(tabbar_change_reason::reorder, changed_element_id);
        refresh_layout_owner(*this);
    }

    u32 tabbar::drag_element_id() const
    {
        const auto drag_id = detail::get_context().io.drag_id;
        if (drag_id.widget_id != id() || drag_id.tag_id != _item_style_tag) return 0u;
        return find_index_by_element_id(drag_id.element_id) < _items.size() ? drag_id.element_id : 0u;
    }

    void tabbar::begin_drag()
    {
        const u32 element_id = drag_element_id();
        const u32 index = find_index_by_element_id(element_id);
        if (!movable() || index >= _items.size()) return;
        _drag_grab_offset = {0.0f, 0.0f};
        auto *tab = _items[index].tab;
        if (!tab) return;
        const auto bounds = tab->bounds();
        _drag_grab_offset = detail::get_io().mouse_pos - bounds.offset;
        _drag_grab_offset.x = amal::clamp(_drag_grab_offset.x, 0.0f, amal::max(bounds.size.x, 0.0f));
        _drag_grab_offset.y = amal::clamp(_drag_grab_offset.y, 0.0f, amal::max(bounds.size.y, 0.0f));
        _drag_position_x = bounds.offset.x;
        _drag_moved = false;
        update_drag_depth();
    }

    void tabbar::end_drag()
    {
        auto &ctx = detail::get_context();
        if (ctx.io.drag_id.widget_id == id() && ctx.io.drag_id.tag_id == _item_style_tag)
        {
            ctx.io.drag_id = {};
            if (ctx.frame_cache.drag_widget_id == id())
            {
                ctx.frame_cache.drag_widget_id = 0u;
                ctx.frame_cache.drag_delta = {0.0f, 0.0f};
                ctx.frame_cache.changes &= ~detail::frame_change_flags::drag_delta;
            }
        }
        _drag_grab_offset = {0.0f, 0.0f};
        _drag_position_x = 0.0f;
        _drag_moved = false;
        update_depth(depth_range());
    }

    u32 tabbar::insertion_index_at(const amal::vec2 &point) const
    {
        u32 drop_index = 0u;
        for (u32 i = 0; i < _items.size(); ++i)
        {
            auto *tab = _items[i].tab;
            if (!tab || !tab->visible()) continue;
            const auto bounds = tab->bounds();
            const f32 center_x = bounds.offset.x + bounds.size.x * 0.5f;
            if (point.x < center_x) return drop_index;
            ++drop_index;
        }
        return drop_index;
    }

    void tabbar::adopt_drag()
    {
        const u32 element_id = drag_element_id();
        if (element_id == 0u || !movable()) return;
        begin_drag();
        const u32 index = find_index_by_element_id(element_id);
        if (index >= _items.size()) return;
        auto *tab = _items[index].tab;
        if (!tab) return;

        const auto bounds = tab->bounds();
        if (bounds.size.x <= 0.0f || bounds.size.y <= 0.0f) return;
        const auto mouse = detail::get_io().mouse_pos;
        const amal::vec2 grab{
            amal::clamp(_drag_grab_offset.x, 0.0f, bounds.size.x),
            amal::clamp(_drag_grab_offset.y, 0.0f, bounds.size.y),
        };
        const amal::vec2 target_pos = snap_drag_visual_position({mouse.x - grab.x, bounds.offset.y});
        _drag_position_x = target_pos.x;
        _drag_moved = true;
        update_layout_from_current_bounds(true);
    }

    bool tabbar::update_drag_realtime_order(f32 delta_x)
    {
        u32 drag_index = find_index_by_element_id(drag_element_id());
        if (drag_index >= _items.size()) return false;
        auto *drag_tab = _items[drag_index].tab;
        if (!drag_tab) return false;

        bool changed = false;
        if (delta_x > 0.0f)
        {
            while (drag_index + 1u < _items.size())
            {
                auto *neighbor = _items[drag_index + 1u].tab;
                if (!neighbor || !neighbor->visible()) break;
                const auto drag_bounds = drag_tab->bounds();
                const auto neighbor_bounds = neighbor->bounds();
                const f32 drag_edge = _drag_position_x + drag_bounds.size.x;
                const f32 neighbor_center = neighbor_bounds.offset.x + neighbor_bounds.size.x * 0.5f;
                if (drag_edge < neighbor_center) break;
                if (!swap_drag_with_neighbor(drag_index, drag_index + 1u)) break;
                changed = true;
                ++drag_index;
            }
        }
        else if (delta_x < 0.0f)
        {
            while (drag_index > 0u)
            {
                auto *neighbor = _items[drag_index - 1u].tab;
                if (!neighbor || !neighbor->visible()) break;
                const auto neighbor_bounds = neighbor->bounds();
                const f32 drag_edge = _drag_position_x;
                const f32 neighbor_center = neighbor_bounds.offset.x + neighbor_bounds.size.x * 0.5f;
                if (drag_edge > neighbor_center) break;
                if (!swap_drag_with_neighbor(drag_index, drag_index - 1u)) break;
                changed = true;
                --drag_index;
            }
        }
        return changed;
    }

    bool tabbar::swap_drag_with_neighbor(u32 drag_index, u32 neighbor_index)
    {
        if (drag_index >= _items.size() || neighbor_index >= _items.size() || drag_index == neighbor_index)
            return false;
        auto *drag_tab = _items[drag_index].tab;
        auto *neighbor_tab = _items[neighbor_index].tab;
        if (!drag_tab || !neighbor_tab) return false;

        const bool move_right = neighbor_index > drag_index;
        const amal::vec2 neighbor_pos = neighbor_tab->position();
        const amal::vec2 drag_size = drag_tab->size();
        const amal::vec2 neighbor_size = neighbor_tab->size();
        const f32 inline_spacing = amal::max(get_theme()->get_style(_style.id).inline_spacing(), 0.0f);

        const f32 new_neighbor_x = move_right ? neighbor_pos.x - drag_size.x - inline_spacing
                                              : neighbor_pos.x + neighbor_size.x + inline_spacing;
        const amal::vec2 snapped_neighbor_pos = snap_drag_visual_position({new_neighbor_x, neighbor_pos.y});
        const amal::vec2 neighbor_delta = snapped_neighbor_pos - neighbor_pos;
        auto translate_item = [](item &item, const amal::vec2 &delta) {
            if (item.tab) item.tab->translate(delta);
            if (item.change_icon && item.change_icon->visible()) item.change_icon->translate(delta);
            if (item.close_button && item.close_button->visible()) item.close_button->translate(delta);
        };
        translate_item(_items[neighbor_index], neighbor_delta);

        const item item_tmp = _items[drag_index];
        _items[drag_index] = _items[neighbor_index];
        _items[neighbor_index] = item_tmp;
        return true;
    }

    void tabbar::update_drag_depth()
    {
        const u32 drag_index = find_index_by_element_id(drag_element_id());
        if (drag_index >= _items.size()) return;

        const amal::vec2 parent_work_range = detail::depth_foreground_range(depth_range());
        amal::vec2 child_top_range{};
        detail::assign_next_depth(parent_work_range, child_top_range);
        const amal::vec2 tab_range = detail::depth_foreground_range(child_top_range);
        if (_items[drag_index].tab) _items[drag_index].tab->update_depth(tab_range);
        if (drag_index < _items.size() && _items[drag_index].change_icon)
        {
            amal::vec2 icon_range = tab_range;
            _items[drag_index].change_icon->update_depth(icon_range);
        }
        if (drag_index < _items.size() && _items[drag_index].close_button)
        {
            amal::vec2 close_range = tab_range;
            _items[drag_index].close_button->update_depth(close_range);
        }
    }

    void tabbar::update_layout_from_current_bounds(bool min_size_known)
    {
        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        set_position({position().x - margin.x, position().y - margin.y});
        if (!width_fixed()) set_layout_size({size().x + margin.x + margin.z, size().y});
        update_layout(min_size_known);
    }

    void tabbar::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        (void)click_count;
        if (key != mouse_key::left || state != key_press_state::press) return;

        const auto hover_id = detail::get_context().hover_id;
        if (hover_id.widget_id != id()) return;
        if (closable() && hover_id.tag_id == AUIK_TAG_CLOSE_BUTTON)
        {
            add_render_command<detail::click_event_traits>(this, [this, element_id = hover_id.element_id]() {
                close_item(element_id);
                close_popup();
                redraw_all_commands();
            });
            mark_host_refresh_request();
            return;
        }
        if (hover_id.tag_id == _item_style_tag)
        {
            add_render_command<detail::click_event_traits>(this, [this, element_id = hover_id.element_id]() {
                if (_drag_moved) return;
                const bool was_open = _open;
                handle_item_click(element_id);
                close_popup();
                if (was_open) redraw_all_commands();
            });
            mark_host_refresh_request();
            return;
        }
        if (hover_id.tag_id == _popup_item_style_tag)
        {
            add_render_command<detail::click_event_traits>(this, [this, element_id = hover_id.element_id]() {
                handle_item_click(element_id);
                close_popup();
                redraw_all_commands();
            });
            mark_host_refresh_request();
            return;
        }
        if (hover_id.tag_id == AUIK_TAG_TABBAR_POPUP_BTN)
        {
            add_render_command<detail::click_event_traits>(this, [this]() {
                toggle_popup();
                redraw_all_commands();
            });
            mark_host_refresh_request();
        }
    }

    void tabbar::on_drag(const amal::vec2 &delta, key_press_state state)
    {
        if (!movable())
        {
            end_drag();
            return;
        }

        if (state == key_press_state::press)
        {
            begin_drag();
            return;
        }
        const u32 element_id = drag_element_id();
        const u32 drag_index = find_index_by_element_id(element_id);
        if (state == key_press_state::release)
        {
            const bool had_drag = element_id != 0u;
            const bool should_snap_layout = _drag_moved && drag_index < _items.size();
            end_drag();
            if (should_snap_layout) mark_changed(tabbar_change_reason::reorder, element_id);
            if (should_snap_layout || had_drag)
            {
                add_render_command<detail::drag_event_traits>(this, [this, should_snap_layout]() {
                    if (should_snap_layout) update_layout_from_current_bounds(false);
                    update_draw_commands(draw_reason_flags::layout);
                    detail::get_context().dirty_flags |= dirty_flags::redraw;
                });
                mark_host_refresh_request();
            }
            return;
        }
        if (state != key_press_state::repeat || drag_index >= _items.size()) return;
        if (delta.x == 0.0f && delta.y == 0.0f) return;

        const f32 previous_drag_x = _drag_position_x;
        if (auto *drag_tab = _items[drag_index].tab)
        {
            const auto drag_bounds = drag_tab->bounds();
            const auto &ctx = detail::get_context();
            const f32 candidate_x =
                ctx.raw_mouse_mode ? _drag_position_x + delta.x : ctx.io.mouse_pos.x - _drag_grab_offset.x;
            _drag_position_x =
                resolve_drag_visual_position(drag_bounds.offset, {candidate_x, drag_bounds.offset.y}, drag_bounds.size)
                    .x;
        }
        else return;

        const f32 drag_delta_x = _drag_position_x - previous_drag_x;
        if (drag_delta_x == 0.0f) return;

        _drag_moved = true;
        add_render_command<detail::drag_event_traits>(this, [this, drag_delta_x, element_id]() {
            if (drag_element_id() != element_id) return;
            update_layout_from_current_bounds(true);
            if (update_drag_realtime_order(drag_delta_x)) update_layout_from_current_bounds(true);
            update_draw_commands(draw_reason_flags::layout);
            detail::get_context().dirty_flags |= dirty_flags::redraw;
        });
    }

    void tabbar::on_scroll(const amal::vec2 &delta)
    {
        if (_open && _popup)
        {
            const auto mouse = detail::get_context().io.mouse_pos;
            const auto rect = _popup->bounds();
            if (mouse.x >= rect.offset.x && mouse.y >= rect.offset.y && mouse.x < rect.offset.x + rect.size.x &&
                mouse.y < rect.offset.y + rect.size.y)
            {
                _popup->dispatch_scroll(delta);
                return;
            }
        }
        if (!scrollable()) return;
        const f32 amount = dominant_scroll_axis(delta);
        if (amount == 0.0f) return;
        const f32 prev_scroll_offset = _scroll.content_offset.x;
        _scroll.content_offset.x -= amount * AUIK_TABBAR_SCROLL_STEP;
        clamp_scroll_offset();
        if (prev_scroll_offset == _scroll.content_offset.x) return;
        add_render_command<detail::scroll_event_traits>(this, [this]() {
            update_layout_from_current_bounds(true);
            auto &ctx = detail::get_context();
            ctx.dirty_flags |= dirty_flags::hit_rect_update;
            invalidate_draw_commands(draw_reason_flags::layout);
            update_draw_commands(draw_reason_flags::layout);
            ctx.dirty_flags |= dirty_flags::redraw;
            mark_host_refresh_request();
        });
        mark_host_refresh_request();
    }

    bool tabbar::scroll_to_tab(u32 element_id)
    {
        f32 offset = 0.0f;
        return tab_scroll_offset(element_id, offset) && _scroll.scroll_to(offset, amal::axis::x);
    }

    bool tabbar::tab_scroll_offset(u32 element_id, f32 &offset) const
    {
        if (!scrollable() || _scroll.view_size.x <= 0.0f) return false;
        const u32 index = find_index_by_element_id(element_id);
        if (index >= _items.size() || !_items[index].tab) return false;

        const auto *tab = _items[index].tab;
        const auto &style = get_theme()->get_style(_style.id);
        const f32 content_x = position().x + style.padding().x;
        const f32 item_left = tab->position().x - content_x + _scroll.content_offset.x;
        const f32 item_right = item_left + tab->size().x;
        const f32 visible_left = _scroll.content_offset.x;
        const f32 visible_right = visible_left + _scroll.view_size.x;
        offset = visible_left;
        if (item_left < visible_left) offset = item_left;
        else if (item_right > visible_right) offset = item_right - _scroll.view_size.x;
        offset = amal::clamp(offset, 0.0f, _scroll.max_offset.x);
        return true;
    }

    void tabbar::clamp_scroll_offset()
    {
        _scroll.set_metrics(_scroll.content_size.x, _scroll.view_size.x, amal::axis::x);
    }

    void tabbar::scroll_to_callback(scroll_data &data, amal::axis axis)
    {
        if (axis != amal::axis::x || !data.widget) return;
        refresh_layout_owner(*static_cast<tabbar *>(data.widget));
    }

    void tabbar::update_popup_layout()
    {
        if (!_popup || _overflow_start >= _items.size()) return;

        prepare_overlay_window(_popup);
        _popup->set_parent(nullptr);
        _popup->set_window_style_tag(AUIK_STYLE_TAG_TABBAR_POPUP);
        _popup->window_flags = window_flags::none;
        _popup->set_visible();
        _popup->sync_widget_flags();
        _popup->update_style_invalidated();

        const auto &popup_style = get_theme()->get_style(
            get_theme()->get_resolved_style(AUIK_STYLE_TAG_TABBAR_POPUP, _popup->id(), 0, style_state::normal));
        const amal::vec4 popup_padding = popup_style.padding();
        const f32 min_popup_h = amal::max(popup_style.min_height(), AUIK_TABBAR_POPUP_ITEM_FALLBACK_HEIGHT);

        f32 content_width = 0.0f;
        f32 measured_h = popup_padding.y + popup_padding.w;
        for (u32 i = 0; i < _popup->children.size(); ++i)
        {
            auto *child = _popup->children[i];
            if (!child) continue;
            const bool visible = i >= _overflow_start;
            if (visible) child->set_visible();
            else child->unset_visible();
            child->sync_widget_flags();
            if (!visible) continue;
            if (!child->fixed()) child->set_layout_size({0.0f, 0.0f});
            child->update_layout_min_size();
            content_width = amal::max(content_width, child->required_size().x);
            measured_h += child->required_size().y;
        }

        const f32 min_button_width = _overflow_button ? _overflow_button->required_size().x : 0.0f;
        const f32 popup_w = amal::max(content_width + popup_padding.x + popup_padding.z, min_button_width);
        const amal::vec4 viewport = get_widget_viewport_rect(this);
        const f32 desired_h = amal::max(measured_h, AUIK_TABBAR_POPUP_ITEM_FALLBACK_HEIGHT);
        const f32 max_popup_h = popup_style.max_height() > 0.0f ? amal::max(popup_style.max_height(), min_popup_h)
                                                                : amal::max(desired_h, min_popup_h);
        const auto placement =
            resolve_dropdown_popup_placement(position().y, size().y, desired_h, min_popup_h, max_popup_h, viewport);
        _popup->window_flags = window_flags::none;
        _popup->set_position({position().x + size().x - popup_w, placement.y});
        _popup->set_size({popup_w, placement.height});
        _popup->attach_to_viewport(this->viewport());
        _popup->update_depth(_popup->depth_range());
        _popup->update_layout(false);

        content_width = amal::max(popup_w - popup_padding.x - popup_padding.z, 0.0f);
        amal::vec2 cursor = _popup->position() + amal::vec2{popup_padding.x, popup_padding.y};
        for (u32 i = 0; i < _popup->children.size(); ++i)
        {
            auto *child = _popup->children[i];
            if (!child || !child->visible()) continue;
            if (!child->fixed()) child->set_layout_size({0.0f, 0.0f});
            child->update_layout_min_size();
            if (!child->fixed()) child->set_layout_size({content_width, 0.0f});
            else child->set_layout_size({content_width, child->size().y});
            child->set_position(cursor);
            child->update_layout(true);
            cursor.y += child->required_size().y;
        }
    }

    void tabbar::open_popup()
    {
        if (!popup() || !_popup || _overflow_start >= _items.size()) return;
        if (_open) return;
        _open = true;
        add_event_flags(event_flags::scroll);
        sync_widget_flags();
        if (_overflow_button)
        {
            _overflow_button->set_open(true);
            update_overflow_button_style();
            _overflow_button->start_icon_animation(true);
        }
        update_popup_layout();
        add_overlay_window(_popup, _popup->focus_parent());
        detail::get_context().dirty_flags |= dirty_flags::redraw;
    }

    void tabbar::close_popup(bool refresh_style)
    {
        const bool was_open = _open;
        _open = false;
        if (!scrollable()) remove_event_flags(event_flags::scroll);
        sync_widget_flags();
        if (_overflow_button)
        {
            _overflow_button->set_open(false);
            if (refresh_style) update_overflow_button_style();
            if (refresh_style && was_open) _overflow_button->start_icon_animation(false);
        }
        if (_popup)
        {
            _popup->unset_visible();
            _popup->sync_widget_flags();
        }
    }

    namespace
    {
        struct tabbar_data
        {
            detail::widget_common_data common{};
            acul::vector<acul::string> items;
            acul::vector<bool> translated_items;
            acul::vector<u32> selected_ids;
            u32 tabbar_flags = 0u;
            u32 style_tag = AUIK_STYLE_TAG_GLOBAL;
            u32 item_style_tag = AUIK_STYLE_TAG_TABBAR_ITEM;
            u32 selected_item_style_tag = AUIK_STYLE_TAG_TABBAR_ITEM_SELECTED;
            u32 popup_item_style_tag = AUIK_STYLE_TAG_TABBAR_POPUP_ITEM;
            u32 close_button_style_tag = AUIK_STYLE_TAG_CLOSE_BUTTON;
            f32 scroll_offset = 0.0f;
        };

        void write_tabbar(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<tabbar *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(static_cast<u32>(widget->child_size()));
            for (auto *tab : *widget)
            {
                const string_view text = tab ? tab->source_text() : string_view{};
                detail::write_localized_string(stream, text.str ? text.str : "", text.translated);
            }
            const auto &selected_ids = widget->selected_ids();
            stream.write(static_cast<u32>(selected_ids.size()));
            if (!selected_ids.empty()) stream.write(selected_ids.data(), selected_ids.size());
            stream.write(static_cast<u32>(widget->tabbar_flags()))
                .write(widget->style_tag())
                .write(widget->item_style_tag())
                .write(widget->selected_item_style_tag())
                .write(widget->popup_item_style_tag())
                .write(widget->close_button_style_tag())
                .write(widget->scroll_offset());
        }

        tabbar_data read_tabbar_data(acul::bin_stream &stream)
        {
            tabbar_data out{};
            out.common = detail::read_widget_common_data(stream);
            u32 item_count = 0u;
            stream.read(item_count);
            out.items.reserve(item_count);
            out.translated_items.reserve(item_count);
            for (u32 i = 0u; i < item_count; ++i)
            {
                auto item = detail::read_localized_string(stream);
                out.translated_items.push_back(item.translated);
                out.items.push_back(acul::move(item.text));
            }
            u32 selected_ids_count = 0u;
            stream.read(selected_ids_count);
            out.selected_ids.resize(selected_ids_count);
            if (!out.selected_ids.empty()) stream.read(out.selected_ids.data(), out.selected_ids.size());
            stream.read(out.tabbar_flags)
                .read(out.style_tag)
                .read(out.item_style_tag)
                .read(out.selected_item_style_tag)
                .read(out.popup_item_style_tag)
                .read(out.close_button_style_tag)
                .read(out.scroll_offset);
            return out;
        }

        umbf::block *read_tabbar(acul::bin_stream &stream)
        {
            const auto data = read_tabbar_data(stream);
            acul::vector<string_view> items;
            items.reserve(data.items.size());
            for (u32 i = 0u; i < data.items.size(); ++i)
            {
                const bool translated = i < data.translated_items.size() && data.translated_items[i];
                items.push_back(string_view{data.items[i].c_str(), translated});
            }
            auto *widget = acul::alloc<tabbar>(data.common.id, tabbar_flags(data.tabbar_flags),
                                               widget_flags(data.common.widget_flags), data.common.inline_size);
            widget->set_item_style_tag(data.item_style_tag);
            widget->set_selected_item_style_tag(data.selected_item_style_tag);
            widget->set_popup_item_style_tag(data.popup_item_style_tag);
            widget->set_close_button_style_tag(data.close_button_style_tag);
            widget->set_items(items);
            widget->set_style_tag(data.style_tag);
            widget->set_selected(data.selected_ids);
            widget->set_scroll_offset(data.scroll_offset);
            detail::apply_widget_common_data(widget, data.common);
            return widget;
        }
    } // namespace

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream tabbar{read_tabbar, write_tabbar};
    } // namespace streams
} // namespace auik
