#include <acul/assert.hpp>
#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/detail/depth.hpp>
#include <auik/detail/rect.hpp>
#include <auik/pipelines.hpp>
#include <auik/widgets/combobox.hpp>
#include <auik/widgets/containers.hpp>
#include <auik/widgets/detail/popup_trigger.hpp>
#include <auik/widgets/detail/selectable.hpp>
#include <auik/widgets/text.hpp>
#include <auik/widgets/tooltip.hpp>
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

        static void sync_preview_clip(widget *preview, const amal::rect &preview_rect, u16 parent_clip_id,
                                      u16 &preview_clip_id)
        {
            if (!preview || parent_clip_id == 0xFFFFu) return;
            const amal::vec4 preview_clip =
                detail::intersect_rects(clip_rect(parent_clip_id), {preview_rect.offset.x, preview_rect.offset.y,
                                                                    preview_rect.size.x, preview_rect.size.y});
            if (preview_clip_id == 0xFFFFu) preview_clip_id = push_clip_rect(preview_clip);
            else update_clip_rect(preview_clip_id, preview_clip);
            preview->set_clip_id(preview_clip_id);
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

        class combo_row final : public block
        {
        public:
            combo_row(u32 owner, u32 index, PFN_on_ex_combo_create &on_ex_combo_create)
                : block(AUIK_TAG_COMBO_BOX_ITEM, detail::get_selectable_item_flags(), AUIK_TAG_COMBO_BOX_ITEM)
            {
                set_size({AUIK_SIZE_X_FILL, AUIK_SIZE_Y_FIT});
                rect().id = make_element_id(owner, AUIK_TAG_COMBO_BOX_ITEM, index);
                on_ex_combo_create(this, index);
            }

            void set_selected(bool selected)
            {
                const u32 tag = selected ? AUIK_STYLE_TAG_COMBO_BOX_ITEM_SELECTED : AUIK_STYLE_TAG_COMBO_BOX_ITEM;
                if (_style.tag_id == tag) return;
                _style = {theme::STYLE_ID_INVALID, tag};
                invalidate_style();
            }

            style_update_flags update_style() override
            {
                auto flags = block::update_style();
                flags |= resolve_style_selector(_style, id(), parent() ? parent()->id() : 0u, style_state());
                return flags;
            }

            void update_layout_min_size_force() override
            {
                const auto &style = get_theme()->get_style(_style.id);
                update_layout_min_size_with(style.margin(), style.padding());
            }

            void update_layout(bool known) override
            {
                const auto &style = get_theme()->get_style(_style.id);
                update_layout_with(known, style.margin(), style.padding());
            }

            void update_depth(const amal::vec2 &range) override
            {
                block::update_depth(range);
                detail::depth_cursor cursor(depth_range(), depth_requirement());
                rect().depth = rect().hit_depth = detail::next_depth(cursor.next(1u));
            }

            void reset_draw_records() override
            {
                block::reset_draw_records();
                _background = {};
            }

            void draw(draw_ctx &ctx) override
            {
                quads_instance_data bg{};
                bg.rect = bounds();
                bg.z_order = rect().depth;
                const bool drawn = fill_quads_instance_by_style(get_theme()->get_style(_style.id), clip_id(), bg);
                emit_quads_instance(ctx, get_primary_quads_stream(), _background, bg, rect(), drawn, can_emit_hit(ctx));

                // The whole row is a single hit target, including its content.
                draw_ctx visual = ctx;
                visual.hit_allowed = false;
                block::draw(visual);
            }

        private:
            style_selector _style{theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_COMBO_BOX_ITEM};
            draw_data_id _background{};
        };
    } // namespace

    detail::combobox_list_base::combobox_list_base(u32 id, amal::vec2 inline_size, struct widget_flags widget_flags)
        : widget(id, widget_flags, event_flags::click | event_flags::focus, {{0.0f, 0.0f}, inline_size},
                 AUIK_TAG_COMBO_BOX)
    {
        _trigger = acul::alloc<detail::popup_trigger>(AUIK_STYLE_TAG_COMBO_BOX, AUIK_TAG_COMBO_BOX,
                                                      AUIK_ICON_CHEVRON_DOWN, AUIK_ICON_CHEVRON_UP, true);
        _trigger->set_update_target(this);
        _trigger->set_hit_id(make_element_id(id, AUIK_TAG_COMBO_BOX, 0u));

        _popup = acul::alloc<window>(AUIK_TAG_COMBO_BOX_POPUP, "", amal::rect{{0.0f, 0.0f}, {0.0f, 0.0f}},
                                     window_flags::none, widget_flags::hittable);
        _popup->rect().id.widget_id = this->id();
        _popup->set_window_style_tag(AUIK_STYLE_TAG_COMBO_BOX_POPUP);
        _popup->set_dock_style_tag(0u);
        _popup->set_auto_size(false, false);
        _popup->set_focus_parent(this);
    }

    detail::combobox_list_base::~combobox_list_base()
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
        if (_preview) acul::release(_preview);
        if (_trigger) acul::release(_trigger);
    }

    u32 detail::combobox_list_base::item_count() const { return static_cast<u32>(_popup->children.size()); }

    void detail::combobox_list_base::update_selection(u32 index)
    {
        auto *item = _popup->children[index];
        item->set_style_state(style_state::normal);
        set_row_selected(*item, is_selected(index));
        item->update_style_invalidated();
    }

    template <class Base> void detail::widget_combo<Base>::set_widget_items(u32 count, PFN_on_ex_combo_create on_ex_combo_create)
    {
        ACUL_ENSURE(!count || on_ex_combo_create);
        this->_popup->clear_children();
        _on_ex_combo_create = acul::move(on_ex_combo_create);
        if (!this->_preview)
        {
            auto *preview = acul::alloc<block>(this->id(), widget_flags::visible, AUIK_TAG_BLOCK);
            preview->set_size(AUIK_SIZE_FIT);
            this->_preview = preview;
            this->_preview->set_parent(this);
        }
        for (u32 i = 0; i < count; ++i)
        {
            auto *row = acul::alloc<combo_row>(this->id(), i, _on_ex_combo_create);
            this->_popup->add_child(row);
        }
        this->items_changed();
    }

    template <class Base>
    void detail::text_combo<Base>::set_text_items(const acul::vector<string_view> &items, bool append)
    {
        if (!this->_preview)
        {
            auto *label = acul::alloc<text>(AUIK_TAG_TEXT, "", amal::vec2{0.0f, 0.0f}, widget_flags::visible);
            label->set_style_mask(detail::style_property_flags::text_color | detail::style_property_flags::text_size |
                                  detail::style_property_flags::font);
            label->set_width_mode(text_layout_width_mode::bounds);
            label->set_overflow_mode(text_overflow_mode::ellipsis);
            label->set_parent(this);
            this->_preview = label;
        }
        if (!append) this->_popup->clear_children();
        const u32 first = this->item_count();
        for (auto value : items)
        {
            const auto row_id = make_element_id(AUIK_TAG_COMBO_BOX_ITEM, AUIK_TAG_COMBO_BOX_ITEM, this->item_count());
            auto *item = acul::alloc<selectable>(row_id, value, false, amal::vec2{AUIK_SIZE_X_FILL, AUIK_SIZE_Y_FIT},
                                                 this->_popup, get_selectable_item_flags());
            // Route hits to the control without sharing its delayed-task owner ID.
            item->rect().id.widget_id = this->id();
            item->set_style_tag(AUIK_STYLE_TAG_COMBO_BOX_ITEM);
            if constexpr (acul::is_same_v<Base, multiple_combobox_base>) item->set_selected_icon(AUIK_ICON_CHECKMARK);
            else item->set_selected_style_tag(AUIK_STYLE_TAG_COMBO_BOX_ITEM_SELECTED);
            this->_popup->add_child(item);
        }
        this->items_changed(first);
    }

    template <class Base> void detail::text_combo<Base>::set_row_selected(widget &row, bool selected)
    {
        static_cast<selectable &>(row).set_selected(selected);
    }

    template <class Base> void detail::text_combo<Base>::refresh_preview(u32 index)
    {
        auto *label = static_cast<text *>(this->_preview);
        if (index < this->item_count()) label->set_text(*static_cast<selectable *>(this->_popup->children[index]));
        else if (const auto *hint = placeholder()) label->set_text(*hint);
        else label->set_text(string_view{});
    }

    template <class Base> void detail::text_combo<Base>::configure_preview(enum style_state state, f32)
    {
        auto *label = static_cast<text *>(this->_preview);
        label->set_style_tag(this->style_tag());
        label->set_style_state(state);
        const auto hover = get_context().hover_id;
        const auto *hovered = this->is_open() && hover.widget_id == this->id() &&
                                      hover.tag_id == AUIK_TAG_COMBO_BOX_ITEM && hover.element_id < this->item_count()
                                  ? static_cast<selectable *>(this->_popup->children[hover.element_id])
                                  : nullptr;
        update_truncated_tip(this, hovered);
    }

    template <class Base> amal::vec2 detail::text_combo<Base>::measure_preview()
    {
        auto required = measure_combo_label_natural_size(static_cast<text *>(this->_preview));
        for (auto *child : this->_popup->children)
        {
            child->update_layout_min_size();
            required.x = amal::max(required.x, child->required_size().x);
        }
        return required;
    }

    template <class Base> void detail::text_combo<Base>::set_preview_width(f32 width)
    {
        auto *label = static_cast<text *>(this->_preview);
        if (label->max_width() == width) return;
        label->set_max_width(width);
        label->invalidate_layout_measure();
    }

    template <class Base> void detail::widget_combo<Base>::set_row_selected(widget &row, bool selected)
    {
        static_cast<combo_row &>(row).set_selected(selected);
    }

    template <class Base> void detail::widget_combo<Base>::build_preview(block *content, u32 index)
    {
        if (index < this->item_count()) _on_ex_combo_create(content, index);
    }

    template <class Base> void detail::widget_combo<Base>::refresh_preview(u32 index)
    {
        auto *row = static_cast<block *>(this->_preview);
        row->clear_children();
        build_preview(row, index);
    }

    template <class Base> void detail::widget_combo<Base>::configure_preview(enum style_state, f32 spacing)
    {
        static_cast<block *>(this->_preview)->set_inline_spacing(spacing);
    }

    template <class Base> amal::vec2 detail::widget_combo<Base>::measure_preview()
    {
        this->_preview->update_layout_min_size();
        return this->_preview->required_size();
    }

    template <class Base> f32 detail::widget_combo<Base>::popup_width(f32 padding, f32 available)
    {
        f32 width = this->size().x;
        const f32 spacing = static_cast<block *>(this->_preview)->inline_spacing();
        for (auto *child : this->_popup->children)
        {
            auto *row = static_cast<combo_row *>(child);
            if (row->inline_spacing() != spacing)
            {
                row->set_inline_spacing(spacing);
                row->invalidate_layout_measure();
            }
            row->update_layout_min_size();
            width = amal::max(width, row->required_size().x + padding);
        }
        return amal::min(width, available);
    }

    void detail::combobox_list_base::items_changed(u32 first)
    {
        reset_selection(item_count());
        for (u32 i = first; i < item_count(); ++i)
        {
            _popup->children[i]->set_focus_parent(_popup);
            update_selection(i);
        }
        if (!first) sync_preview();
        else invalidate_layout_measure();
        mark_host_refresh_request();
        if (_open)
        {
            sync_combo_selection_layout(this);
            redraw_all_commands();
        }
    }

    void detail::combobox_list_base::sync_preview()
    {
        refresh_preview(preview_index());
        _preview->update_depth(_content_depth_range);
        _preview->invalidate_layout_measure();
        get_context().dirty_flags |= dirty_flags::redraw;
    }

    void detail::combobox_base::reset_selection(u32 count)
    {
        if (_selected_index >= count) _selected_index = count ? count - 1 : 0;
    }

    void detail::combobox_base::set_selected_index(u32 index)
    {
        if (!item_count()) return;
        index = amal::min(index, item_count() - 1);
        if (_selected_index == index) return;
        const u32 previous = _selected_index;
        _selected_index = index;
        update_selection(previous);
        update_selection(index);
        sync_preview();
        mark_host_refresh_request();
    }

    void detail::combobox_base::choose(u32 index)
    {
        close();
        commit_selection(index);
        mark_changed();
    }

    void detail::combobox_base::on_change(change_event &event)
    {
        if (event.target != id() || !attached() || !visible() || clip_id() == 0xFFFFu) return;
        sync_widget(style_update_flags::parent_layout | style_update_flags::redraw);
    }

    bool detail::multiple_combobox_base::is_selected(u32 index) const
    {
        for (u32 selected : _selected_indices)
            if (selected == index) return true;
        return false;
    }

    void detail::multiple_combobox_base::set_selected_indices(const acul::vector<u32> &indices)
    {
        acul::vector<u32> next;
        for (u32 index : indices)
            if (index < item_count() && acul::find(next.begin(), next.end(), index) == next.end())
                next.push_back(index);
        if (next == _selected_indices) return;
        const bool update_preview = _selected_indices.size() <= 1 || next.size() <= 1;
        _selected_indices = acul::move(next);
        for (u32 i = 0; i < item_count(); ++i) update_selection(i);
        if (update_preview) sync_preview();
        if (!mark_changed()) mark_host_refresh_request();
    }

    void detail::multiple_combobox_base::choose(u32 index)
    {
        const bool was_multiple = _selected_indices.size() > 1;
        auto it = acul::find(_selected_indices.begin(), _selected_indices.end(), index);
        if (it == _selected_indices.end()) _selected_indices.push_back(index);
        else _selected_indices.erase(it);
        update_selection(index);
        if (!was_multiple || _selected_indices.size() <= 1) sync_preview();
        if (mark_changed()) return;
        sync_combo_selection_layout(this);
        redraw_all_commands();
    }

    combobox::combobox(u32 id, const acul::vector<string_view> &items, u32 selected_index, amal::vec2 inline_size,
                       struct widget_flags widget_flags)
        : text_combo(id, selected_index, inline_size, widget_flags)
    {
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
    }

    const acul::string &combobox::selected_text() const
    {
        static const acul::string empty{};
        if (!_popup || selected_index() >= _popup->children.size()) return empty;
        auto *item = static_cast<detail::selectable *>(_popup->children[selected_index()]);
        return item ? item->str() : empty;
    }

    template <class Base> acul::vector<acul::string> detail::text_combo<Base>::text_items() const
    {
        acul::vector<acul::string> out{};
        if (!this->_popup) return out;
        out.resize(this->_popup->children.size());
        for (u32 i = 0; i < this->_popup->children.size(); ++i)
        {
            auto *item = static_cast<detail::selectable *>(this->_popup->children[i]);
            out[i] = item ? item->str() : acul::string{};
        }
        return out;
    }

    template <class Base> acul::vector<string_view> detail::text_combo<Base>::text_views() const
    {
        acul::vector<string_view> out{};
        if (!this->_popup) return out;
        out.reserve(this->_popup->children.size());
        for (auto *child : this->_popup->children)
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

    namespace detail
    {
        template class text_combo<combobox_base>;
        template class text_combo<multiple_combobox_base>;
        template class widget_combo<combobox_base>;
        template class widget_combo<multiple_combobox_base>;
    } // namespace detail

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

    void combobox::commit_selection(u32 index)
    {
        if (!_model_binding) return set_selected_index(index);
        if (!is_model_binding_valid(*_model_binding)) return;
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

    void combobox::set_items(const acul::vector<string_view> &items) { set_text_items(items); }
    void combobox::add_item(string_view value) { set_text_items({value}, true); }
    void combobox::add_items(const acul::vector<string_view> &items) { set_text_items(items, true); }

    multiple_combobox::multiple_combobox(u32 id, const acul::vector<string_view> &items, string_view placeholder,
                                         amal::vec2 inline_size, struct widget_flags widget_flags)
        : text_combo(id, inline_size, widget_flags)
    {
        set_items(items);
        set_placeholder(placeholder);
    }

    multiple_combobox::~multiple_combobox() = default;

    bool multiple_combobox::update_locale()
    {
        const bool changed = text_combo::update_locale();
        return (_placeholder && _placeholder->update_locale()) || changed;
    }

    void multiple_combobox::set_items(const acul::vector<string_view> &items) { set_text_items(items); }

    void multiple_combobox::set_placeholder(acul::string value) { set_placeholder(string_view{value}); }

    void multiple_combobox::set_placeholder(string_view value)
    {
        if (!value.str || !*value.str)
        {
            if (!_placeholder) return;
            _placeholder.reset();
        }
        else if (_placeholder) _placeholder->set_text(value);
        else _placeholder = acul::make_unique<text>(AUIK_TAG_TEXT, value, amal::vec2{0.f, 0.f}, widget_flags::none);
        if (selected_indices().size() != 1) sync_preview();
    }

    ex_combobox::ex_combobox(u32 id, u32 count, PFN_on_ex_combo_create on_ex_combo_create, u32 index, amal::vec2 size)
        : widget_combo(id, index, size, detail::get_combobox_widget_flags() & ~widget_flags::cache_snapshot)
    {
        set_items(count, acul::move(on_ex_combo_create));
    }

    void ex_combobox::set_items(u32 count, PFN_on_ex_combo_create on_ex_combo_create)
    {
        set_widget_items(count, acul::move(on_ex_combo_create));
    }

    ex_multiple_combobox::ex_multiple_combobox(u32 id, u32 count, PFN_on_ex_combo_create on_ex_combo_create, amal::vec2 size)
        : widget_combo(id, size, detail::get_combobox_widget_flags() & ~widget_flags::cache_snapshot)
    {
        set_items(count, acul::move(on_ex_combo_create));
    }

    ex_multiple_combobox::~ex_multiple_combobox() = default;

    void ex_multiple_combobox::set_multiple_placeholder(text *placeholder)
    {
        if (_multiple_placeholder.get() == placeholder) return;
        ACUL_ENSURE(!placeholder || !placeholder->parent());
        _multiple_placeholder.reset(placeholder);
        if (selected_indices().size() > 1)
        {
            sync_preview();
            mark_host_refresh_request();
        }
    }

    void ex_multiple_combobox::build_preview(block *content, u32 index)
    {
        if (selected_indices().size() > 1)
        {
            if (_multiple_placeholder) push_widget_to_ex_combobox(_multiple_placeholder->clone(_multiple_placeholder->id()), content);
        }
        else widget_combo::build_preview(content, index);
    }

    void ex_multiple_combobox::set_items(u32 count, PFN_on_ex_combo_create on_ex_combo_create)
    {
        set_widget_items(count, acul::move(on_ex_combo_create));
    }

    style_update_flags detail::combobox_list_base::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;
        const enum style_state control_state = get_combo_control_style_state(_open, style_state(), id());
        style_update_flags flags = resolve_style_selector(_style, id(), parent_id, control_state);
        apply_style_layout(get_theme()->get_style(_style.id));
        if (_trigger)
        {
            _trigger->set_style_tag(_style.tag_id);
            _trigger->set_open(_open);
            flags |= _trigger->update_style(id(), parent_id, control_state);
        }
        configure_preview(control_state, get_theme()->get_style(_style.id).inline_spacing());
        flags |= _preview->update_style_invalidated();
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
                auto *item = _popup->children[transition.prev_id.element_id];
                item->set_style_state(style_state::normal);
                flags |= item->update_style_invalidated();
            }
            if (transition.current_id.tag_id == AUIK_TAG_COMBO_BOX_ITEM &&
                transition.current_id.element_id < _popup->children.size())
            {
                auto *item = _popup->children[transition.current_id.element_id];
                item->set_style_state(transition.current_state);
                flags |= item->update_style_invalidated();
            }
        }
        return flags;
    }

    void detail::combobox_list_base::update_layout_min_size_force()
    {
        const auto &style = get_theme()->get_style(_style.id);
        const style_id popup_style_id = get_theme()->get_resolved_style(
            AUIK_STYLE_TAG_COMBO_BOX_POPUP, _popup ? _popup->id() : 0u, 0, style_state::normal);
        const amal::vec4 popup_padding = get_theme()->get_style(popup_style_id).padding();
        const auto preview_required = measure_preview();
        if (_trigger) _trigger->update_layout_min_size_force({0.0f, 0.0f}, true);
        const f32 icon_height =
            _trigger && _trigger->icon_size().y > 0.0f ? _trigger->icon_size().y : style.text_size();
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();
        const f32 trigger_width =
            _trigger ? _trigger->required_size().x : (style.text_size() + style.padding().x + style.padding().z);
        const f32 spacing = amal::max(style.inline_spacing(), 8.0f);
        // The trigger's required size already includes the control padding and margins.
        const f32 icon_width = amal::max(trigger_width - padding.x - padding.z - margin.x - margin.z, 0.f);
        const f32 control_width = padding.x + preview_required.x + spacing + icon_width + padding.z;
        const f32 popup_width = popup_padding.x + preview_required.x + popup_padding.z;
        const f32 compact_width = amal::max(control_width, popup_width);
        amal::vec2 min_size = {width_fixed() ? style_size().x : 0.0f, height_fixed() ? style_size().y : 0.0f};
        // A fill control can clip the preview. Only the trigger and its insets must fit.
        if (width_fill()) min_size.x = amal::max(style.min_width(), padding.x + spacing + icon_width + padding.z);
        if (height_fill()) min_size.y = 0.0f;
        if (min_size.x <= 0.0f) min_size.x = width_fixed() ? 140.0f : compact_width;
        const f32 preview_height = amal::max(preview_required.y, style.text_size());
        const f32 content_min_height = amal::max(preview_height, icon_height) + padding.y + padding.w;
        min_size.y = amal::max(min_size.y, content_min_height);
        set_required_size({min_size.x + margin.x + margin.z, min_size.y + margin.y + margin.w});
    }

    void detail::combobox_list_base::update_layout(bool min_size_known)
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

    void detail::combobox_list_base::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        _preview_rect.offset += delta;
        if (_trigger) _trigger->translate(delta);
        if (_preview) _preview->translate(delta);
        sync_preview_clip(_preview, _preview_rect, clip_id(), _preview_clip_id);
        if (_open && _popup) static_cast<class widget *>(_popup)->translate(delta);
    }

    void detail::combobox_list_base::remove_state_flags_inherit(widget_state_flags flags)
    {
        widget::remove_state_flags_inherit(flags);
        if ((flags & widget_state_flags::visible) && _trigger) _trigger->cancel_icon_animation();
    }

    void detail::combobox_list_base::reset_clip_rect_records()
    {
        widget::reset_clip_rect_records();
        _preview_clip_id = 0xFFFFu;
        if (_preview) _preview->reset_clip_rect_records();
        if (_popup) _popup->reset_clip_rect_records();
    }

    void detail::combobox_list_base::reset_draw_records()
    {
        widget::reset_draw_records();
        if (_trigger) _trigger->reset_draw_records();
        if (_preview) _preview->reset_draw_records();
        if (_popup) _popup->reset_draw_records();
    }

    void detail::combobox_list_base::rebuild_clip_rects()
    {
        ACUL_ENSURE(parent() && "combobox must have parent");
        set_clip_id(parent()->content_clip_id());
        if (_trigger) _trigger->rebuild_clip_rects(clip_id());
        sync_preview_clip(_preview, _preview_rect, clip_id(), _preview_clip_id);
        _preview->rebuild_clip_rects();
        if (_popup) _popup->rebuild_clip_rects();
    }

    void detail::combobox_list_base::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        amal::vec2 trigger_range{};
        detail::assign_next_depth(this->depth_range(), trigger_range);
        if (_trigger) _trigger->update_depth(trigger_range);
        detail::assign_next_depth(trigger_range, _content_depth_range);
        if (_preview) _preview->update_depth(_content_depth_range);
    }

    void detail::combobox_list_base::back_hit_depth()
    {
        widget::back_hit_depth();
        if (_trigger) _trigger->back_hit_depth();
        if (_preview) _preview->back_hit_depth();
        if (_popup) static_cast<class widget *>(_popup)->back_hit_depth();
    }

    void detail::combobox_list_base::restore_hit_depth()
    {
        widget::restore_hit_depth();
        if (_trigger) _trigger->restore_hit_depth();
        if (_preview) _preview->restore_hit_depth();
        if (_popup) static_cast<class widget *>(_popup)->restore_hit_depth();
    }

    void detail::combobox_list_base::draw(draw_ctx &ctx)
    {
        const bool transient = ctx.reason & draw_reason_flags::transient;
        const bool draw_transient_payload = transient || (ctx.reason & draw_reason_flags::record);

        if (!transient)
        {
            if (_trigger) _trigger->draw(ctx, can_emit_hit(ctx));

            draw_ctx preview_ctx = ctx;
            preview_ctx.hit_allowed = false;
            _preview->draw_local(preview_ctx);
        }

        if (transient && draw_transient_payload && _trigger) _trigger->draw(ctx, false);

        if (transient) return;
        if (_open && _popup) _popup->draw_local(ctx);
    }

    void detail::combobox_list_base::on_focus(bool focused)
    {
        if (!focused)
        {
            add_render_command<detail::focus_event_traits>(this, [this]() {
                if (!_open || is_widget_focused(this, true)) return;
                close();
                redraw_all_commands();
            });
            mark_host_refresh_request();
            return;
        }
        if (_open) set_style_state(style_state::focus);
    }

    void detail::combobox_list_base::on_click(mouse_key key, key_press_state state, u32 click_count)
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
                    choose(index);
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

    void detail::combobox_list_base::invalidate_style()
    {
        widget::invalidate_style();
        if (_trigger) _trigger->invalidate_style();
        if (_preview) _preview->invalidate_style();
        if (_popup) _popup->invalidate_style();
    }

    bool detail::combobox_list_base::update_locale()
    {
        bool changed = widget::update_locale();
        if (_preview) changed |= _preview->update_locale();
        if (_popup) changed |= _popup->update_locale();
        return changed;
    }

    void detail::combobox_list_base::on_drag(const amal::vec2 &delta, key_press_state state)
    {
        if (_open && _popup && detail::is_scrollbar_tag(detail::get_context().io.drag_id.tag_id))
            _popup->dispatch_drag(delta, state);
    }

    void detail::combobox_list_base::on_scroll(const amal::vec2 &delta)
    {
        if (_open && _popup) _popup->dispatch_scroll(delta);
    }

    void detail::combobox_list_base::open()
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

    void detail::combobox_list_base::close()
    {
        if (!_open) return;
        _open = false;
        if (_outside_click_task) cancel_delayed_task(_outside_click_task);
        _outside_click_task = 0;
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

    void detail::combobox_list_base::toggle()
    {
        if (_open) close();
        else open();
    }

    void detail::combobox_list_base::rebuild_control_layout()
    {
        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 padding = style.padding();
        const f32 icon_slot_x = _trigger ? _trigger->icon_slot_left() : position().x + size().x - padding.z;
        const f32 spacing = amal::max(style.inline_spacing(), 8.0f);
        const f32 preview_x = position().x + padding.x;
        const f32 preview_w = amal::max(icon_slot_x - preview_x - spacing, 0.0f);
        const f32 preview_h = _preview->required_size().y;
        const f32 content_h = amal::max(size().y - padding.y - padding.w, 0.0f);
        const amal::vec2 preview_pos = {preview_x,
                                        position().y + padding.y + amal::floor((content_h - preview_h) * 0.5f)};
        // Allow vertical overhang while keeping preview content clear of the trigger.
        _preview_rect = {{preview_pos.x, position().y}, {preview_w, size().y}};
        _preview->set_position(preview_pos);
        set_preview_width(preview_w);
        _preview->set_layout_size({preview_w, preview_h});
        sync_preview_clip(_preview, _preview_rect, clip_id(), _preview_clip_id);
        _preview->update_layout(true);
    }

    void detail::combobox_list_base::update_popup_layout()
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
        const f32 popup_width = this->popup_width(popup_padding.x + popup_padding.z, viewport.z);
        const f32 popup_x = amal::min(position().x, viewport.x + viewport.z - popup_width);
        const amal::vec2 measure_popup_pos = {popup_x, position().y + size().y - 1.0f};
        _popup->set_position(measure_popup_pos);
        _popup->set_size({popup_width, AUIK_COMBO_BOX_POPUP_ITEM_FALLBACK_HEIGHT});
        _popup->attach_to_viewport(this->viewport());
        _popup->set_visible();
        _popup->sync_widget_flags();
        add_overlay_window(_popup, _popup->focus_parent());
        static_cast<class widget *>(_popup)->update_layout(false);

        // Use the arranged content extent, including per-row pixel snapping.
        const auto *body = static_cast<detail::scrollable_block *>(_popup->content_block());
        const f32 measured_h = amal::ceil(body->get_scroll_data()->content_size.y + popup_padding.y + popup_padding.w);
        const f32 desired_h = amal::max(measured_h, AUIK_COMBO_BOX_POPUP_ITEM_FALLBACK_HEIGHT);
        const f32 max_popup_h = popup_style.max_height() > 0.0f ? amal::max(popup_style.max_height(), min_popup_h)
                                                                : amal::max(desired_h, min_popup_h);
        const auto placement =
            resolve_dropdown_popup_placement(position().y, size().y, desired_h, min_popup_h, max_popup_h, viewport);
        _popup->set_window_style_tag(AUIK_STYLE_TAG_COMBO_BOX_POPUP);
        _popup->update_style_invalidated();
        _popup->window_flags = window_flags::none;

        _popup->set_position({popup_x, placement.y});
        _popup->set_size({popup_width, placement.height});
        _popup->attach_to_viewport(this->viewport());
        _popup->set_visible();
        _popup->sync_widget_flags();
        if (_center_selection_on_open) _popup->reset_content_scroll_offset();
        static_cast<class widget *>(_popup)->update_layout(false);
        if (_center_selection_on_open)
        {
            center_popup_item(_popup, first_selected());
            _center_selection_on_open = false;
        }
    }

    void detail::combobox_list_base::schedule_outside_click_tick()
    {
        if (!detail::g_context) return;
        detail::update_window_time(detail::get_context().window_ctx);
        const f64 delay = get_max_animation_delay() > 0.0 ? get_max_animation_delay() : (1.0 / 60.0);
        _outside_click_task = schedule_delayed_host_task(id(), detail::get_context().window_ctx->time + delay,
                                                         [this]() { tick_outside_click(); });
    }

    void detail::combobox_list_base::tick_outside_click()
    {
        if (!_open || !detail::g_context) return;

        add_render_command<detail::click_event_traits>(this, [this, task = _outside_click_task]() {
            if (task != _outside_click_task || !_open || !detail::g_context) return;
            _outside_click_task = 0;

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

    bool detail::combobox_list_base::has_draw_record() const { return _trigger && _trigger->has_draw_record(); }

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
            const auto *hint = widget->placeholder();
            const auto source = hint ? hint->source_text() : string_view{};
            detail::write_localized_string(stream, source.str, source.translated);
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
