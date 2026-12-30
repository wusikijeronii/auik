#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/detail/depth.hpp>
#include <auik/detail/rect.hpp>
#include <auik/pipelines.hpp>
#include <auik/widgets/menu.hpp>
#include <auik/widgets/separator.hpp>
#include <auik/widgets/titlebar.hpp>
#include <auik/widgets/window.hpp>
#include "../core/session_stream_utils.hpp"

#define AUIK_MENU_POPUP_ITEM_FALLBACK_HEIGHT 24.0f

namespace auik
{
    static acul::vector<string_view> make_string_views(acul::initializer_list<const char *> items)
    {
        acul::vector<string_view> out;
        out.reserve(items.size());
        for (const char *item : items) out.push_back(string_view{item});
        return out;
    }

    static inline amal::vec2 get_menu_popup_depth_range(const amal::vec2 &parent_range)
    {
        amal::vec2 overlay_range{};
        detail::assign_next_depth(parent_range, overlay_range);
        amal::vec2 popup_range{};
        detail::assign_next_depth(overlay_range, popup_range);
        return popup_range;
    }

    static void sync_menu_item_style(class widget *widget)
    {
        class widget *target = nullptr;
        const auto style_flags = widget->update_style_invalidated(&target);
        if (style_flags == style_update_flags::none) return;

        auto &ctx = detail::get_context();
        if (style_flags & style_update_flags::parent_layout)
        {
            target->update_layout(false);
            target->update_draw_commands(get_draw_reason_from_style_update(style_flags));
            ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
            return;
        }

        if (style_flags & style_update_flags::layout)
        {
            widget->update_layout(false);
            ctx.dirty_flags |= dirty_flags::hit_rect_update;
        }
        if (style_flags & style_update_flags::redraw)
        {
            widget->update_draw_commands(get_draw_reason_from_style_update(style_flags));
            ctx.dirty_flags |= dirty_flags::redraw;
        }
    }

    static bool has_menu_child_groups(const acul::vector<acul::vector<u32>> &groups)
    {
        for (const auto &group : groups)
            if (!group.empty()) return true;
        return false;
    }

    static widget_flags get_popup_item_flags(const menu_bar::menu_item *data)
    {
        struct widget_flags flags = widget_flags::visible | widget_flags::hittable;
        if (!data) return flags;
        if (data->read_only()) flags |= widget_flags::read_only;
        if (data->disabled()) flags |= widget_flags::disabled;
        return flags;
    }

    class menu_bar::popup_item final : public widget
    {
    public:
        popup_item(u32 owner_id, u32 item_id, u32 hit_element_id, const menu_item *data, widget *parent)
            : widget(AUIK_TAG_COMBO_BOX_ITEM, get_popup_item_flags(data), event_flags::none, {},
                     AUIK_TAG_COMBO_BOX_ITEM),
              _selected_options({}),
              _style({theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_COMBO_BOX_ITEM}),
              _selected_style({theme::STYLE_ID_INVALID, _selected_options.tag_id}),
              _label(acul::alloc<text>(AUIK_TAG_TEXT, data ? data->source_text() : string_view{},
                                       amal::vec2{0.0f, 0.0f}, widget_flags::visible,
                                       make_text_layout_flags(text_overflow_mode::ellipsis))),
              _shortcut(acul::alloc<text>(AUIK_TAG_TEXT, data ? data->shortcut_source() : string_view{},
                                          amal::vec2{0.0f, 0.0f}, widget_flags::visible,
                                          make_text_layout_flags(text_overflow_mode::clip))),
              _item_id(item_id),
              _has_next(data && data->has_group_layer())
        {
            set_parent(parent);
            _label->set_style_tag(AUIK_STYLE_TAG_NO_PAD);
            _shortcut->set_style_tag(AUIK_STYLE_TAG_MENU_SHORTCUT);
            _label->set_parent(this);
            _shortcut->set_parent(this);
            sync_text_widget_flags();
            _rect.id.widget_id = owner_id;
            _rect.id.element_id = hit_element_id;
        }

        ~popup_item() override
        {
            acul::release(_label);
            acul::release(_shortcut);
        }

        bool update_locale() override
        {
            bool changed = _label && _label->update_locale();
            if (_shortcut) changed |= _shortcut->update_locale();
            return changed;
        }

        style_update_flags update_style() override
        {
            sync_text_widget_flags();
            const u32 parent_id = parent() ? parent()->id() : 0u;
            style_update_flags out = resolve_style_selector(_style, _item_id, parent_id, style_state());
            if (selected_style_enabled())
                out |= resolve_style_selector(_selected_style, _item_id, parent_id, style_state::normal);
            out |= _label->update_style_invalidated();
            out |= _shortcut->update_style_invalidated();
            return out;
        }

    private:
        friend class menu_bar;

        void sync_menu_item_flags(const menu_item *data)
        {
            if (data && data->disabled()) set_disabled();
            else unset_disabled();
            if (data && data->read_only()) set_read_only();
            else set_mutable();
            sync_widget_flags();
            sync_text_widget_flags();
        }

        void set_selected(bool value) { _selected = value; }
        void sync_selection_state(bool enabled, bool selected)
        {
            set_selected(selected);
            const bool mode_changed = _selected_enabled != enabled;
            _selected_enabled = enabled;
            _style = {theme::STYLE_ID_INVALID,
                      enabled ? AUIK_STYLE_TAG_COMBO_BOX_ITEM_MULTI : AUIK_STYLE_TAG_COMBO_BOX_ITEM};
            _selected_options = enabled
                                    ? detail::make_selectable_icon_options(AUIK_ICON_CHECKMARK)
                                    : detail::make_selectable_highlight_options(AUIK_STYLE_TAG_COMBO_BOX_ITEM_SELECTED);
            _selected_style = {theme::STYLE_ID_INVALID, _selected_options.tag_id};
            if (mode_changed)
            {
                _selected_icon_texture = {};
                _selected_icon_size = {0.0f, 0.0f};
                _selected_bg = {};
                _selected_icon_draw = {};
            }
        }

    public:
        u32 item_id() const { return _item_id; }
        bool has_draw_record() const { return _draw_recorded; }

        void reset_draw_records() override
        {
            _bg = {};
            _selected_bg = {};
            _selected_icon_draw = {};
            _next_icon_draw = {};
            _label->reset_draw_records();
            _shortcut->reset_draw_records();
            _draw_recorded = false;
        }

        void add_state_flags_inherit(widget_state_flags flags) override
        {
            widget::add_state_flags_inherit(flags);
            if ((flags & widget_state_flags::visible) && !visible()) flags &= ~widget_state_flags::visible;
            _label->add_state_flags_inherit(flags);
            _shortcut->add_state_flags_inherit(flags);
        }

        void remove_state_flags_inherit(widget_state_flags flags) override
        {
            widget::remove_state_flags_inherit(flags);
            _label->remove_state_flags_inherit(flags);
            _shortcut->remove_state_flags_inherit(flags);
        }

        void update_layout_min_size_force() override
        {
            _label->set_layout_size({0.0f, 0.0f});
            _shortcut->set_layout_size({0.0f, 0.0f});
            _label->update_layout_min_size();
            _shortcut->update_layout_min_size();
            ensure_next_icon_resources();
            ensure_selected_icon_resources();
            const auto &style = get_theme()->get_style(_style.id);
            const amal::vec4 margin = style.margin();
            const amal::vec4 padding = style.padding();
            const f32 spacing = amal::max(style.inline_spacing(), 8.0f);
            const bool has_shortcut = !_shortcut->str().empty();
            const f32 selected_icon_w = selected_icon_slot_width(style);
            f32 w = selected_icon_w + _label->required_size().x;
            if (has_shortcut) w += spacing + _shortcut->required_size().x;
            if (_has_next) w += next_icon_spacing(spacing) + next_icon_size(style).x;
            const f32 h =
                amal::max(selected_icon_size(style).y,
                          amal::max(_label->required_size().y, amal::max(_shortcut->required_size().y,
                                                                         _has_next ? next_icon_size(style).y : 0.0f)));
            set_required_size(
                {w + padding.x + padding.z + margin.x + margin.z, h + padding.y + padding.w + margin.y + margin.w});
        }
        void update_layout(bool min_size_known) override
        {
            if (layout_measure_required(min_size_known)) update_layout_min_size_force();
            const auto &style = get_theme()->get_style(_style.id);
            const amal::vec4 margin = style.margin();
            const amal::vec4 padding = style.padding();
            const f32 spacing = amal::max(style.inline_spacing(), 8.0f);
            const amal::vec2 layout_origin = position();
            const amal::vec2 min_inner = {required_size().x - margin.x - margin.z,
                                          required_size().y - margin.y - margin.w};
            const amal::vec2 widsize = {amal::max(size().x - margin.x - margin.z, min_inner.x),
                                        amal::max(size().y - margin.y - margin.w, min_inner.y)};
            set_position({layout_origin.x + margin.x, layout_origin.y + margin.y});
            set_layout_size(widsize);
            widget::update_layout(true);
            set_clip_id(parent()->content_clip_id());

            const amal::vec2 content_pos = position() + amal::vec2{padding.x, padding.y};
            const amal::vec2 content_size = {amal::max(size().x - padding.x - padding.z, 0.0f),
                                             amal::max(size().y - padding.y - padding.w, 0.0f)};
            const f32 selected_icon_w = selected_icon_slot_width(style);
            const amal::vec2 icon_size = next_icon_size(style);
            const amal::vec2 next_size = _has_next ? icon_size : amal::vec2{0.0f, 0.0f};
            const bool has_shortcut = !_shortcut->str().empty();
            const amal::vec2 shortcut_required = has_shortcut ? _shortcut->required_size() : amal::vec2{0.0f, 0.0f};
            const f32 arrow_spacing = _has_next ? next_icon_spacing(spacing) : 0.0f;
            const f32 right_w =
                next_size.x + arrow_spacing + shortcut_required.x + (shortcut_required.x > 0.0f ? spacing : 0.0f);
            rebuild_selected_icon_layout(style, content_pos, content_size);
            const amal::vec2 label_required = _label->required_size();
            _label->set_layout_size({amal::max(content_size.x - selected_icon_w - right_w, 0.0f), label_required.y});
            _label->set_position({content_pos.x + selected_icon_w,
                                  content_pos.y + amal::floor((content_size.y - label_required.y) * 0.5f)});
            _label->update_layout(true);
            f32 right_x = content_pos.x + content_size.x;
            if (_has_next)
            {
                right_x -= next_size.x;
                // keep the chevron near the row edge even when the text has a wider trailing inset.
                const f32 icon_x = right_x + amal::max(padding.z - spacing, 0.0f);
                _next_icon_rect = {{icon_x, content_pos.y + amal::max((content_size.y - next_size.y) * 0.5f, 0.0f)},
                                   next_size};
                right_x -= arrow_spacing;
            }
            if (has_shortcut)
            {
                right_x -= shortcut_required.x;
                _shortcut->set_position(
                    {right_x, content_pos.y + amal::floor((content_size.y - shortcut_required.y) * 0.5f)});
                // text::update_layout() applies its own margin. pass the complete outer size here; passing the
                // margin-stripped size makes text subtract the menu shortcut margin for a second time.
                _shortcut->set_layout_size(shortcut_required);
                _shortcut->update_layout(true);
            }
        }

        void translate(const amal::vec2 &delta) override
        {
            widget::translate(delta);
            _label->translate(delta);
            _shortcut->translate(delta);
            _next_icon_rect.offset += delta;
            _selected_icon_rect.bounds.offset += delta;
        }

        void rebuild_clip_rects() override
        {
            set_clip_id(parent()->content_clip_id());
            draw_data_id *hit_ids[] = {&_bg, &_selected_bg, &_selected_icon_draw, &_next_icon_draw};
            invalidate_hit_rect_batch(hit_ids, 4);
            _selected_icon_rect.clip_id = clip_id();
            _label->rebuild_clip_rects();
            _shortcut->rebuild_clip_rects();
        }

        void update_depth(const amal::vec2 &depth_range) override
        {
            widget::update_depth(depth_range);
            amal::vec2 text_range{};
            detail::assign_next_depth(this->depth_range(), text_range);
            _label->update_depth(text_range);
            _shortcut->update_depth(text_range);
            _content_depth_range = text_range;
            _selected_icon_rect.depth = detail::next_depth(_content_depth_range);
            _selected_icon_rect.hit_depth = _selected_icon_rect.depth;
        }

        void back_hit_depth() override
        {
            widget::back_hit_depth();
            _label->back_hit_depth();
            _shortcut->back_hit_depth();
        }

        void restore_hit_depth() override
        {
            widget::restore_hit_depth();
            _label->restore_hit_depth();
            _shortcut->restore_hit_depth();
        }

        void draw(draw_ctx &ctx) override
        {
            if ((ctx.reason & draw_reason_flags::record)) _draw_recorded = true;
            else if ((ctx.reason & draw_reason_flags::invalidate)) _draw_recorded = false;
            auto *quads_stream = get_primary_quads_stream();
            quads_instance_data bg{};
            bg.rect = bounds();
            bg.z_order = z_order();
            if (_selected && selected_style_enabled())
            {
                quads_instance_data selected_bg = bg;
                const bool selected_visible =
                    fill_quads_instance_by_style(get_theme()->get_style(_selected_style.id), clip_id(), selected_bg);
                emit_quads_instance(ctx, quads_stream, _selected_bg, selected_bg, rect(), selected_visible,
                                    can_emit_hit(ctx));
            }
            const bool draw_state_bg = !_selected || !selected_style_enabled();
            const bool visible =
                draw_state_bg && fill_quads_instance_by_style(get_theme()->get_style(_style.id), clip_id(), bg);
            emit_quads_instance(ctx, quads_stream, _bg, bg, rect(), visible, can_emit_hit(ctx));
            _label->draw_local(ctx);
            if (!_shortcut->str().empty()) _shortcut->draw_local(ctx);
            draw_selected_icon(ctx);
            draw_next_icon(ctx);
        }

    private:
        bool selected_style_enabled() const { return _selected_options.tag_id != detail::AUIK_SELECTABLE_STYLE_NONE; }
        bool selected_icon_enabled() const { return _selected_options.icon_id != detail::AUIK_SELECTABLE_STYLE_NONE; }

        void sync_text_widget_flags()
        {
            sync_text_widget_flags(_label);
            sync_text_widget_flags(_shortcut);
        }

        void sync_text_widget_flags(text *text)
        {
            if (!text) return;
            if (disabled()) text->set_disabled();
            else text->unset_disabled();
            if (read_only()) text->set_read_only();
            else text->set_mutable();
            auto **chain = text == _label ? &_label_disabled_fx : &_shortcut_disabled_fx;
            if (disabled())
            {
                if (!*chain) *chain = text->add_post_effect(get_disabled_post_effect());
            }
            else if (*chain && text->remove_post_effect(*chain)) *chain = nullptr;
        }

        void ensure_selected_icon_resources()
        {
            if (!selected_icon_enabled()) return;
            if (_selected_icon_texture.handle != 0) return;
            if (auto *cached = get_cached_image(_selected_options.icon_id))
            {
                _selected_icon_texture = cached->texture_id();
                _selected_icon_size = cached->size();
                _selected_icon_uv_rect = {cached->uv_offset(), cached->uv_size()};
                return;
            }
            _selected_icon_texture = {};
            _selected_icon_size = {0.0f, 0.0f};
            _selected_icon_uv_rect = {{0.0f, 0.0f}, {1.0f, 1.0f}};
        }

        amal::vec2 selected_icon_size(const class style &style) const
        {
            if (!selected_icon_enabled()) return {0.0f, 0.0f};
            if (_selected_icon_size.x > 0.0f && _selected_icon_size.y > 0.0f) return _selected_icon_size;
            return {style.text_size(), style.text_size()};
        }

        f32 selected_icon_slot_width(const class style &style)
        {
            if (!selected_icon_enabled()) return 0.0f;
            ensure_selected_icon_resources();
            return selected_icon_size(style).x + amal::max(style.inline_spacing(), 8.0f);
        }

        void rebuild_selected_icon_layout(const class style &style, const amal::vec2 &content_pos,
                                          const amal::vec2 &content_size)
        {
            if (!selected_icon_enabled()) return;
            ensure_selected_icon_resources();
            const amal::vec2 icon_size = selected_icon_size(style);
            _selected_icon_rect.bounds = {
                {content_pos.x, content_pos.y + amal::max((content_size.y - icon_size.y) * 0.5f, 0.0f)}, icon_size};
            _selected_icon_rect.clip_id = clip_id();
            _selected_icon_rect.depth = detail::next_depth(_content_depth_range);
            _selected_icon_rect.hit_depth = _selected_icon_rect.depth;
        }

        void draw_selected_icon(draw_ctx &ctx)
        {
            if (!_selected || !selected_icon_enabled()) return;
            ensure_selected_icon_resources();
            auto *stream = get_primary_textured_quads_stream();
            texture_id texture = _selected_icon_texture;
            if (!stream || texture.handle == 0) return;
            if ((detail::get_context().dirty_flags & dirty_flags::textures) ||
                texture.bind_slot == AUIK_INVALID_DRAW_DATA_ID)
                texture.bind_slot = get_texture_bind_slot(texture.handle);
            if (texture.bind_slot == AUIK_INVALID_DRAW_DATA_ID) return;

            textures_instance_data icon{};
            icon.rect = _selected_icon_rect.bounds;
            icon.uv_rect = _selected_icon_uv_rect;
            icon.tint_color = get_theme()->get_style(_style.id).text_color();
            icon.z_order = _selected_icon_rect.depth;
            icon.texture_id = static_cast<u16>(texture.bind_slot);
            icon.clip_id = clip_id();
            icon.flags = texture.flags | AUIK_TEXTURE_INSTANCE_TINT_BIT;
            emit_context_draw(ctx, stream, _selected_icon_draw, &icon, _selected_icon_rect, false);
        }

        void ensure_next_icon_resources()
        {
            if (!_has_next) return;
            if (auto *cached = get_cached_image(AUIK_ICON_CHEVRON_RIGHT))
            {
                _next_icon_texture = cached->texture_id();
                _next_icon_size = cached->size();
                _next_icon_uv_rect = {cached->uv_offset(), cached->uv_size()};
                return;
            }
            _next_icon_texture = {};
            _next_icon_size = {0.0f, 0.0f};
            _next_icon_uv_rect = {{0.0f, 0.0f}, {1.0f, 1.0f}};
        }

        f32 next_icon_spacing(f32 row_spacing) const
        {
            auto *theme = get_theme();
            const auto popup_style =
                theme->get_resolved_style(AUIK_STYLE_TAG_MENU_POPUP, parent()->id(), 0, style_state::normal);
            return amal::max(row_spacing, theme->get_style(popup_style).inline_spacing());
        }

        amal::vec2 next_icon_size(const class style &style) const
        {
            if (_next_icon_size.x > 0.0f && _next_icon_size.y > 0.0f) return _next_icon_size;
            return {style.text_size(), style.text_size()};
        }

        void draw_next_icon(draw_ctx &ctx)
        {
            if (!_has_next) return;
            ensure_next_icon_resources();
            auto *stream = get_primary_textured_quads_stream();
            texture_id texture = _next_icon_texture;
            if (!stream || texture.handle == 0) return;
            if ((detail::get_context().dirty_flags & dirty_flags::textures) ||
                texture.bind_slot == AUIK_INVALID_DRAW_DATA_ID)
                texture.bind_slot = get_texture_bind_slot(texture.handle);
            if (texture.bind_slot == AUIK_INVALID_DRAW_DATA_ID) return;

            textures_instance_data icon{};
            icon.rect = _next_icon_rect;
            icon.uv_rect = _next_icon_uv_rect;
            icon.tint_color = get_theme()->get_style(_style.id).text_color();
            icon.z_order = detail::next_depth(_content_depth_range);
            icon.texture_id = static_cast<u16>(texture.bind_slot);
            icon.clip_id = clip_id();
            icon.flags = texture.flags | AUIK_TEXTURE_INSTANCE_TINT_BIT;
            emit_context_draw(ctx, stream, _next_icon_draw, &icon, rect(), false);
        }

        draw_data_id _bg{};
        draw_data_id _selected_bg{};
        draw_data_id _selected_icon_draw{};
        draw_data_id _next_icon_draw{};
        detail::selectable_style_options _selected_options{};
        style_selector _style;
        style_selector _selected_style;
        text *_label = nullptr;
        text *_shortcut = nullptr;
        texture_id _selected_icon_texture{};
        amal::rect _selected_icon_uv_rect{{0.0f, 0.0f}, {1.0f, 1.0f}};
        amal::vec2 _selected_icon_size{0.0f, 0.0f};
        detail::rect_data _selected_icon_rect{};
        post_fx_chain *_label_disabled_fx = nullptr;
        post_fx_chain *_shortcut_disabled_fx = nullptr;
        texture_id _next_icon_texture{};
        amal::rect _next_icon_uv_rect{{0.0f, 0.0f}, {1.0f, 1.0f}};
        amal::vec2 _next_icon_size{0.0f, 0.0f};
        amal::rect _next_icon_rect{};
        amal::vec2 _content_depth_range{0.0f, 1.0f};
        u32 _item_id = 0u;
        bool _has_next = false;
        bool _selected = false;
        bool _selected_enabled = false;
        bool _draw_recorded = false;
    };

    menu_bar::menu_bar(u32 id, const acul::vector<string_view> &items, amal::vec2 inline_size,
                       struct widget_flags widget_flags)
        : tabbar(id, acul::vector<string_view>{}, tabbar_flags::none, widget_flags, inline_size),
          _menu_base(this, AUIK_STYLE_TAG_MENU_BAR_ITEM, AUIK_STYLE_TAG_MENU_BAR_ITEM)
    {
        add_event_flags(event_flags::focus);
        set_style_tag(AUIK_STYLE_TAG_WINDOW_MENU_BAR);
        set_item_style_tag(AUIK_STYLE_TAG_MENU_BAR_ITEM);
        set_selected_item_style_tag(AUIK_STYLE_TAG_MENU_BAR_ITEM);
        _menu_style = {theme::STYLE_ID_INVALID, AUIK_STYLE_TAG_WINDOW_MENU_BAR};
        add_items(items);
    }

    menu_bar::~menu_bar()
    {
        _open_path.clear();
        for (auto *popup : _popups) acul::release(popup);
        _popups.clear();
    }

    void menu_bar::set_menu_style_tag(u32 tag_id)
    {
        if (_menu_style.tag_id == tag_id) return;
        _style = {theme::STYLE_ID_INVALID, tag_id};
        set_rect_tag_id(tag_id);
        _menu_style = {theme::STYLE_ID_INVALID, tag_id};
    }

    void menu_bar::set_menu_item_style_tag(u32 tag_id)
    {
        if (_item_style_tag == tag_id) return;
        _menu_base.set_item_style_tags(tag_id, tag_id);
        set_item_style_tag(tag_id);
        set_selected_item_style_tag(tag_id);
        update_item_tags();
        sync_tags();
    }

    void menu_bar::set_popup_depth_mode(enum popup_depth_mode mode)
    {
        if (_popup_depth_mode == mode) return;
        _popup_depth_mode = mode;
    }

    void menu_bar::set_selected_enabled(bool value)
    {
        if (_selected_enabled == value) return;
        _selected_enabled = value;
    }

    void menu_bar::sync_selection_mode_changes()
    {
        for (auto *popup : _popups)
        {
            if (!popup) continue;
            for (auto *child : popup->children)
            {
                if (!child || child->rect().id.tag_id != AUIK_TAG_COMBO_BOX_ITEM) continue;
                auto *item = static_cast<popup_item *>(child);
                item->sync_selection_state(_selected_enabled, is_item_selected(popup_child_item_id(child)));
                sync_menu_item_style(item);
            }
        }
        mark_host_refresh_request();
    }

    menu_bar::menu_item *menu_bar::create_item(string_view text, widget *parent)
    {
        return _menu_base.create_item(text, parent);
    }

    menu_bar::menu_item *menu_bar::find_item(u32 element_id) { return _menu_base.find_item(element_id); }

    const menu_bar::menu_item *menu_bar::find_item(u32 element_id) const { return _menu_base.find_item(element_id); }

    menu_bar::menu_item *menu_bar::item(u32 element_id) { return find_item(element_id); }

    const menu_bar::menu_item *menu_bar::item(u32 element_id) const { return find_item(element_id); }

    detail::selectable *menu_bar::create_root_tab(menu_item *item)
    {
        if (!item) return nullptr;
        auto *tab = acul::alloc<detail::selectable>(
            make_element_id(id(), _item_style_tag, item->element_id()), item->source_text(), false,
            amal::vec2{AUIK_SIZE_X_INHERIT, AUIK_SIZE_Y_INHERIT}, this, detail::get_selectable_item_flags());
        tab->set_style_tag(_item_style_tag);
        tab->set_selected_style_tag(_selected_item_style_tag);
        tab->set_focus_parent(this);
        tab->update_style_invalidated();
        return tab;
    }

    void menu_bar::append_root_tab(menu_item *item)
    {
        if (auto *tab = create_root_tab(item))
        {
            struct item root_item{};
            root_item.element_id = item->element_id();
            root_item.tab = tab;
            _items.push_back(root_item);
        }
    }

    void menu_bar::release_root_tabs()
    {
        if (!_items.empty()) invalidate_draw_commands(draw_reason_flags::layout);
        for (auto &item : _items) release_item(item);
        _items.clear();
    }

    void menu_bar::set_item_shortcut(u32 element_id, acul::string shortcut)
    {
        if (auto *item = find_item(element_id)) item->set_shortcut(acul::move(shortcut));
    }

    void menu_bar::set_popup_viewport(struct viewport *viewport)
    {
        if (_popup_viewport == viewport) return;
        _popup_viewport = viewport;
        for (auto *popup : _popups)
            if (popup) popup->attach_to_viewport(get_popup_viewport());
        reposition_open_popups();
        detail::mark_layout_dirty();
    }

    void menu_bar::set_item_disabled(u32 element_id, bool disabled)
    {
        auto *item = find_item(element_id);
        if (!item || item->disabled() == disabled) return;

        if (disabled) item->set_disabled();
        else item->unset_disabled();

        if (auto *child = find_popup_child(element_id))
        {
            auto *popup_item = static_cast<class popup_item *>(child);
            popup_item->sync_menu_item_flags(item);
            sync_menu_item_style(popup_item);
        }
        request_redraw();
    }

    bool menu_bar::is_item_selected(u32 element_id) const
    {
        if (const auto *item = find_item(element_id)) return item->selected();
        return false;
    }

    void menu_bar::set_item_selected(u32 element_id, bool selected)
    {
        auto *item = find_item(element_id);
        if (!item || item->selected() == selected) return;
        item->set_selected(selected);
        if (mark_changed()) return;
        sync_popup_item_states();
        detail::get_context().dirty_flags |= dirty_flags::redraw;
        mark_host_refresh_request();
    }

    void menu_bar::set_selected_items(const acul::vector<u32> &element_ids)
    {
        bool changed = false;
        auto contains = [&](u32 id) {
            for (u32 element_id : element_ids)
                if (element_id == id) return true;
            return false;
        };
        for (auto *item : _menu_base.owned_items())
        {
            if (!item) continue;
            const bool next_selected = contains(item->element_id());
            if (item->selected() != next_selected) changed = true;
            item->set_selected(next_selected);
        }
        if (!changed) return;
        if (mark_changed()) return;
        sync_popup_item_states();
        detail::get_context().dirty_flags |= dirty_flags::redraw;
        mark_host_refresh_request();
    }

    menu_bar::menu_item *menu_bar::append_item(const char *text, acul::unique_function<void(click_event &)> callback)
    {
        return append_item(string_view{text}, acul::move(callback));
    }

    menu_bar::menu_item *menu_bar::append_item(acul::string text, acul::unique_function<void(click_event &)> callback)
    {
        return append_item(string_view{text}, acul::move(callback));
    }

    menu_bar::menu_item *menu_bar::append_item(string_view text, acul::unique_function<void(click_event &)> callback)
    {
        _menu_base.root_layer().add_groups(1u);
        auto *item = _menu_base.root_layer()[0]->add_item(text);
        if (callback) item->bind().on_click(acul::move(callback));
        append_root_tab(item);
        rebuild_items();
        return item;
    }

    void menu_bar::add_items(u32 count)
    {
        _menu_base.root_layer().add_groups(1u);
        auto *group = _menu_base.root_layer()[0];
        if (!group) return;
        const size_t old_size = group->size();
        group->add_items(count);
        for (size_t i = old_size; i < group->size(); ++i) append_root_tab((*group)[i]);
        rebuild_items();
    }

    void menu_bar::add_items(const acul::vector<string_view> &items)
    {
        _menu_base.root_layer().add_groups(1u);
        auto *group = _menu_base.root_layer()[0];
        if (!group) return;
        const size_t old_size = group->size();
        group->add_items(items);
        for (size_t i = old_size; i < group->size(); ++i)
        {
            auto *item = (*group)[i];
            if (!item) continue;
            append_root_tab(item);
        }
        const auto selected = selected_ids();
        const u32 prev_selected = selected.empty() ? 0u : selected[0];
        const u32 prev_selected_index = find_index_by_element_id(prev_selected);
        if (prev_selected_index < _items.size() && _items[prev_selected_index].tab)
            _items[prev_selected_index].tab->set_selected(false);
        update_root_item_state(prev_selected);
        rebuild_items();
    }

    void menu_bar::add_items(acul::initializer_list<const char *> items) { add_items(make_string_views(items)); }

    acul::vector<menu_bar::serialized_item> menu_bar::serialized_items() const
    {
        acul::vector<serialized_item> out;
        out.reserve(_menu_base.owned_items().size());
        for (const auto *item : _menu_base.owned_items())
        {
            if (!item) continue;
            serialized_item serialized{};
            serialized.id = item->element_id();
            const auto source = item->source_text();
            serialized.text = source.str ? source.str : "";
            serialized.translated = source.translated;
            serialized.shortcut = item->shortcut();
            serialized.selected = item->selected();
            serialized.next_groups = group_layer_ids(item->group_layer());

            out.push_back(acul::move(serialized));
        }
        return out;
    }

    void menu_bar::restore_serialized_items(const acul::vector<u32> &root_ids,
                                            const acul::vector<serialized_item> &items)
    {
        release_root_tabs();
        _menu_base.reset();
        _menu_base.configure(this, _item_style_tag, _selected_item_style_tag);

        for (const auto &src : items)
        {
            auto *item = create_item(string_view{src.text.c_str(), src.translated});
            item->set_element_id(src.id);
            item->set_shortcut(src.shortcut);
            item->set_selected(src.selected);
            _menu_base.reserve_next_element_id(src.id);
        }

        for (const auto &src : items)
        {
            auto *item = find_item(src.id);
            if (!item) continue;
            auto *layer = item->add_group_layer(static_cast<u32>(src.next_groups.size()));
            for (u32 group_i = 0u; group_i < src.next_groups.size(); ++group_i)
            {
                const auto &group = src.next_groups[group_i];
                if (group.empty()) continue;
                auto *dst_group = (*layer)[group_i];
                if (!dst_group) continue;
                for (u32 child_id : group)
                {
                    if (auto *child = find_item(child_id)) _menu_base.add_existing_item(dst_group, child);
                }
            }
        }

        _menu_base.root_layer().add_groups(1u);
        auto *root_group = _menu_base.root_layer()[0];
        for (u32 root_id : root_ids)
        {
            auto *item = find_item(root_id);
            if (!item) continue;
            _menu_base.add_existing_item(root_group, item);
            append_root_tab(item);
        }
        rebuild_items();
    }

    acul::vector<u32> menu_bar::root_ids() const
    {
        acul::vector<u32> out;
        for (auto *group : _menu_base.root_layer().groups())
        {
            if (!group) continue;
            for (auto *item : group->items())
                if (item) out.push_back(item->element_id());
        }
        return out;
    }

    acul::vector<u32> menu_bar::element_ids() const { return root_ids(); }

    acul::vector<acul::vector<u32>> menu_bar::group_layer_ids(const menu_group_layer *layer) const
    {
        acul::vector<acul::vector<u32>> out;
        if (!layer) return out;
        for (auto *group : layer->groups())
        {
            if (!group || group->empty()) continue;
            acul::vector<u32> ids;
            ids.reserve(group->size());
            for (auto *item : group->items())
                if (item) ids.push_back(item->element_id());
            if (!ids.empty()) out.push_back(acul::move(ids));
        }
        return out;
    }

    widget *menu_bar::find_popup_child_by_transition_id(element_id id)
    {
        if (id.tag_id != AUIK_TAG_COMBO_BOX_ITEM) return nullptr;

        widget *fallback = nullptr;
        for (u32 i = static_cast<u32>(_popups.size()); i > 0u; --i)
        {
            auto *popup = _popups[i - 1u];
            if (!popup || !popup->visible()) continue;
            for (auto *popup_child : popup->children)
            {
                if (!popup_child) continue;
                const auto &rect = popup_child->rect();
                if (rect.id != id) continue;
                if (!fallback) fallback = popup_child;
                const enum style_state state = popup_child->style_state();
                if (state == style_state::hover || state == style_state::active) return popup_child;
            }
        }
        return fallback;
    }

    style_update_flags menu_bar::update_popup_transition(element_id id)
    {
        auto *child = find_popup_child_by_transition_id(id);
        if (!child) return {};
        const u32 item_id = popup_child_item_id(child);
        const enum style_state fallback = popup_item_focused(item_id) ? style_state::focus : style_state::normal;
        child->set_style_state(fallback);
        return child->update_style_invalidated();
    }

    style_state menu_bar::resolve_tab_item_state(u32 index,
                                                 const detail::widget_style_selector_transition &transition) const
    {
        const enum style_state transition_state = tabbar::resolve_tab_item_state(index, transition);
        if (index >= _items.size() || _open_path.empty()) return transition_state;

        const u32 element_id = _items[index].element_id;
        if (_open_path[0] != element_id) return transition_state;
        return style_state::focus;
    }

    style_update_flags menu_bar::update_style()
    {
        const auto transition = detail::get_widget_style_selector_transition(id());
        style_update_flags out = tabbar::update_style();
        style_update_flags popup_flags = style_update_flags::none;
        out |= resolve_style_selector(_menu_style, id(), parent() ? parent()->id() : 0u, style_state());
        const bool local_popup_transition =
            transition.prev_id.widget_id == id() || transition.current_id.widget_id == id();
        const bool touches_popup_item = transition.prev_id.tag_id == AUIK_TAG_COMBO_BOX_ITEM ||
                                        transition.current_id.tag_id == AUIK_TAG_COMBO_BOX_ITEM;
        const bool touches_popup_window =
            transition.prev_id.tag_id == AUIK_TAG_MENU_POPUP || transition.current_id.tag_id == AUIK_TAG_MENU_POPUP;

        if (!(local_popup_transition && (touches_popup_item || touches_popup_window)))
        {
            for (auto *popup : _popups)
            {
                if (!popup) continue;
                popup_flags |= popup->update_style_invalidated();
                for (auto *child : popup->children)
                {
                    if (!child) continue;
                    if (child->rect().id.tag_id == AUIK_TAG_COMBO_BOX_ITEM)
                    {
                        auto *item = static_cast<popup_item *>(child);
                        item->sync_selection_state(_selected_enabled, is_item_selected(popup_child_item_id(child)));
                    }
                    child->set_style_state(resolve_popup_item_state(child));
                    popup_flags |= child->update_style_invalidated();
                }
            }
        }

        popup_flags |= update_popup_transition(transition.prev_id);
        widget *current_transition_child = nullptr;
        if (transition.current_id.tag_id == AUIK_TAG_COMBO_BOX_ITEM)
        {
            auto *child = find_popup_child_by_transition_id(transition.current_id);
            if (child)
            {
                child->set_style_state(transition.current_state);
                popup_flags |= child->update_style_invalidated();
                current_transition_child = child;
            }
        }
        // transition prev_id may point to non-combo tag (e.g. popup background) while
        // a previous combo row still has hover/active visual state. normalize stale rows.
        for (u32 i = static_cast<u32>(_popups.size()); i > 0u; --i)
        {
            auto *popup = _popups[i - 1u];
            if (!popup || !popup->visible()) continue;
            for (auto *child : popup->children)
            {
                if (!child || child == current_transition_child) continue;
                if (child->rect().id.tag_id != AUIK_TAG_COMBO_BOX_ITEM) continue;
                const enum style_state state = child->style_state();
                if (state != style_state::hover && state != style_state::active) continue;
                const u32 item_id = popup_child_item_id(child);
                const enum style_state fallback =
                    popup_item_focused(item_id) ? style_state::focus : style_state::normal;
                child->set_style_state(fallback);
                popup_flags |= child->update_style_invalidated();
            }
        }
        if (popup_flags & (style_update_flags::layout | style_update_flags::parent_layout))
        {
            for (auto *popup : _popups)
                if (popup && popup->visible()) popup->update_layout(false);
            reposition_open_popups();
            detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
        }
        if (popup_flags & style_update_flags::redraw) out |= style_update_flags::redraw;
        return out;
    }

    void menu_bar::refresh_menu_clip_rects()
    {
        const amal::vec4 parent_clip = get_layout_parent_clip_rect();
        const amal::vec4 own_clip =
            detail::intersect_rects(parent_clip, {position().x, position().y, size().x, size().y});
        if (_full_clip_id != 0xFFFFu) update_clip_rect(_full_clip_id, own_clip);
        if (_content_clip_id != 0xFFFFu) update_clip_rect(_content_clip_id, own_clip);
        set_clip_id(_full_clip_id != 0xFFFFu ? _full_clip_id : get_layout_parent_clip_id());
    }

    u16 menu_bar::get_layout_parent_clip_id() const { return parent() ? parent()->content_clip_id() : clip_id(); }

    amal::vec4 menu_bar::get_layout_parent_clip_rect() const
    {
        return parent() ? parent()->content_clip_rect() : amal::vec4{position().x, position().y, size().x, size().y};
    }

    amal::vec4 menu_bar::get_popup_clip_rect(window *popup) const
    {
        if (!popup) return {};
        const amal::vec4 viewport_clip = get_popup_bounds_rect();
        return detail::intersect_rects(viewport_clip,
                                       {popup->position().x, popup->position().y, popup->size().x, popup->size().y});
    }

    void menu_bar::refresh_popup_clip_rect(window *popup)
    {
        if (!popup) return;
        const amal::vec4 popup_clip = get_popup_clip_rect(popup);
        popup->ensure_own_clip_rect(popup_clip);
        popup->override_content_clip_rect(popup_clip);
    }

    void menu_bar::update_layout(bool min_size_known)
    {
        tabbar::update_layout(min_size_known);
        refresh_menu_clip_rects();
        reposition_open_popups();
        for (auto *popup : _popups)
            if (popup && popup->visible()) popup->update_layout(false);
    }

    void menu_bar::invalidate_style()
    {
        tabbar::invalidate_style();
        for (auto *popup : _popups)
            if (popup) popup->invalidate_style();
    }

    bool menu_bar::update_locale()
    {
        bool changed = tabbar::update_locale();
        for (auto *popup : _popups)
            if (popup) changed |= popup->update_locale();
        return changed;
    }

    void menu_bar::reset_draw_records()
    {
        tabbar::reset_draw_records();
        _bg = {};
        for (auto *popup : _popups)
            if (popup) popup->reset_draw_records();
    }

    void menu_bar::update_depth(const amal::vec2 &depth_range)
    {
        tabbar::update_depth(depth_range);
        if (_popup_depth_mode != popup_depth_mode::workzone_overlay) return;
        const auto popup_range = get_menu_popup_depth_range(parent() ? parent()->depth_range() : this->depth_range());
        for (auto *popup : _popups)
            if (popup) popup->update_depth(popup_range);
    }

    void menu_bar::back_hit_depth()
    {
        tabbar::back_hit_depth();
        for (auto *popup : _popups)
            if (popup) static_cast<class widget *>(popup)->back_hit_depth();
    }

    void menu_bar::restore_hit_depth()
    {
        tabbar::restore_hit_depth();
        for (auto *popup : _popups)
            if (popup) static_cast<class widget *>(popup)->restore_hit_depth();
    }

    void menu_bar::translate(const amal::vec2 &delta)
    {
        tabbar::translate(delta);
        refresh_menu_clip_rects();
        for (auto *popup : _popups)
        {
            if (!popup || !popup->visible()) continue;
            static_cast<class widget *>(popup)->translate(delta);
            refresh_popup_clip_rect(popup);
        }
    }

    void menu_bar::reset_clip_rect_records()
    {
        tabbar::reset_clip_rect_records();
        for (auto *popup : _popups)
            if (popup) popup->reset_clip_rect_records();
    }

    void menu_bar::rebuild_clip_rects()
    {
        tabbar::rebuild_clip_rects();
        refresh_menu_clip_rects();
        invalidate_hit_rect(_bg);
        for (auto *popup : _popups)
        {
            if (!popup) continue;
            popup->rebuild_clip_rects();
            if (popup->visible()) refresh_popup_clip_rect(popup);
        }
    }

    void menu_bar::draw(draw_ctx &ctx)
    {
        draw_ctx menu_ctx = ctx;
        if (menu_ctx.reason == draw_reason_flags::none) menu_ctx.reason |= draw_reason_flags::external;

        auto *quads_stream = get_primary_quads_stream();
        quads_instance_data bg{};
        bg.rect = bounds();
        // the bar surface sits behind its tabs, including each tab's hover and active backgrounds.
        bg.z_order = depth_range().x;
        const bool visible = fill_quads_instance_by_style(get_theme()->get_style(_menu_style.id), clip_id(), bg);
        emit_quads_instance(menu_ctx, quads_stream, _bg, bg, rect(), visible, can_emit_hit(menu_ctx));
        tabbar::draw(menu_ctx);
        if (parent() && parent()->rect().id.tag_id == AUIK_TAG_WINDOW)
        {
            // window draws menu popups after its content during full redraws.
            // A direct menu_bar update has no such parent pass, so refresh popups here.
            if (!(menu_ctx.reason & (draw_reason_flags::record | draw_reason_flags::invalidate))) draw_popups(menu_ctx);
            return;
        }
        draw_popups(menu_ctx);
    }

    void menu_bar::draw_popups(draw_ctx &ctx)
    {
        for (u32 i = 0; i < _popups.size(); ++i)
        {
            auto *popup = _popups[i];
            if (!popup || !popup->visible()) continue;
            refresh_popup_clip_rect(popup);
            draw_ctx popup_ctx = ctx;
            popup->draw_local(popup_ctx);
        }
    }

    window *menu_bar::ensure_popup(u32 depth)
    {
        while (_popups.size() <= depth) _popups.push_back(nullptr);
        if (_popups[depth]) return _popups[depth];
        auto *popup = acul::alloc<window>(AUIK_TAG_MENU_POPUP, "", amal::rect{{0.0f, 0.0f}, {0.0f, 0.0f}},
                                          window_flags::none, widget_flags::visible | widget_flags::hittable);
        popup->rect().id.widget_id = id();
        popup->set_window_style_tag(AUIK_STYLE_TAG_MENU_POPUP);
        popup->set_dock_style_tag(0u);
        popup->set_auto_size(false, false);
        popup->set_focus_parent(this);
        popup->unset_visible();
        popup->sync_widget_flags();
        _popups[depth] = popup;
        return popup;
    }

    void menu_bar::reposition_open_popups()
    {
        if (_open_path.empty() || _open_path[0] == 0u) return;

        for (u32 depth = 0u; depth < _popups.size(); ++depth)
        {
            auto *popup = _popups[depth];
            if (!popup || !popup->visible()) continue;

            amal::rect anchor{};
            if (depth == 0u)
            {
                const u32 root_index = find_index_by_element_id(_open_path[0]);
                if (root_index >= _items.size() || !_items[root_index].tab) break;
                anchor = resolve_root_popup_anchor(_items[root_index].tab->bounds());
            }
            else
            {
                if (depth >= _open_path.size() || _open_path[depth] == 0u) break;
                auto *anchor_child = find_popup_child(_open_path[depth]);
                if (!anchor_child) break;
                anchor = anchor_child->bounds();
            }

            const amal::vec2 next_pos = resolve_popup_position(depth, anchor, popup->size(), popup->id());
            const amal::vec2 delta = next_pos - popup->position();
            if (delta.x != 0.0f || delta.y != 0.0f) static_cast<class widget *>(popup)->translate(delta);
            refresh_popup_clip_rect(popup);
        }
    }

    static f32 submenu_anchor_y(const amal::rect &anchor, const style &popup_style, u32 popup_id)
    {
        const auto &item_style = get_theme()->get_style(get_theme()->get_resolved_style(
            AUIK_STYLE_TAG_COMBO_BOX_ITEM, AUIK_TAG_COMBO_BOX_ITEM, popup_id, style_state::normal));
        return anchor.offset.y - popup_style.padding().y - item_style.margin().y;
    }

    amal::vec2 menu_bar::resolve_popup_position(u32 depth, const amal::rect &anchor, const amal::vec2 &popup_size,
                                                u32 popup_id) const
    {
        const amal::vec4 bounds = get_popup_bounds_rect();
        const f32 min_x = bounds.x;
        const f32 min_y = bounds.y;
        const f32 max_x = bounds.x + bounds.z;
        const f32 max_y = bounds.y + bounds.w;
        const f32 anchor_left = anchor.offset.x;
        const f32 anchor_bottom = anchor.offset.y + anchor.size.y;

        auto clamp = [&](amal::vec2 pos) {
            const f32 clamped_max_x = amal::max(max_x - popup_size.x, min_x);
            const f32 clamped_max_y = amal::max(max_y - popup_size.y, min_y);
            pos.x = amal::clamp(pos.x, min_x, clamped_max_x);
            pos.y = amal::clamp(pos.y, min_y, clamped_max_y);
            return pos;
        };

        if (depth == 0u) return clamp({anchor_left, anchor_bottom});

        const auto &popup_style = get_theme()->get_style(
            get_theme()->get_resolved_style(AUIK_STYLE_TAG_MENU_POPUP, popup_id, 0, style_state::normal));
        // The item bounds exclude the parent menu's padding and the row margins.
        const auto parent_box = _popups[depth - 1u]->bounds();
        const auto margin = popup_style.margin();
        const f32 right_x = parent_box.offset.x + parent_box.size.x + margin.x;
        const f32 left_x = parent_box.offset.x - popup_size.x - margin.z;
        const f32 popup_y = submenu_anchor_y(anchor, popup_style, popup_id);
        const bool fits_right = right_x + popup_size.x <= max_x;
        const bool fits_left = left_x >= min_x;
        const auto right = clamp({right_x, popup_y});
        const auto left = clamp({left_x, popup_y});
        if (fits_right && !fits_left) return right;
        if (fits_left && !fits_right) return left;

        auto overlap = [&](const amal::vec2 &pos) {
            f32 area = 0.0f;
            for (u32 i = 0u; i < depth && i < _popups.size(); ++i)
            {
                const auto *ancestor = _popups[i];
                if (!ancestor || !ancestor->visible()) continue;
                const auto box = ancestor->bounds();
                const f32 width =
                    amal::min(pos.x + popup_size.x, box.offset.x + box.size.x) - amal::max(pos.x, box.offset.x);
                const f32 height =
                    amal::min(pos.y + popup_size.y, box.offset.y + box.size.y) - amal::max(pos.y, box.offset.y);
                area += amal::max(width, 0.0f) * amal::max(height, 0.0f);
            }
            return area;
        };
        const f32 left_overlap = overlap(left), right_overlap = overlap(right);
        if (left_overlap < right_overlap) return left;
        if (right_overlap < left_overlap) return right;

        // continue the parent's opening direction instead of folding back over
        // an earlier level when both sides have room.
        if (depth > 1u && depth <= _popups.size() && _popups[depth - 1u] && _popups[depth - 2u])
        {
            const auto parent = _popups[depth - 1u]->bounds();
            const auto previous = _popups[depth - 2u]->bounds();
            if (parent.offset.x + parent.size.x * 0.5f < previous.offset.x + previous.size.x * 0.5f) return left;
        }
        return right;
    }

    void menu_bar::layout_popup(u32 depth, const amal::rect &anchor, const acul::vector<acul::vector<u32>> &groups)
    {
        widget *popup_owner = this;
        if (depth == 0u && !_open_path.empty() && _open_path[0] != 0u)
        {
            const u32 root_index = find_index_by_element_id(_open_path[0]);
            if (root_index < _items.size() && _items[root_index].tab) popup_owner = _items[root_index].tab;
        }
        else if (depth > 0u)
        {
            popup_owner = nullptr;
            if (depth < _open_path.size() && depth <= _popups.size())
                if (auto *parent_popup = _popups[depth - 1u]; parent_popup && parent_popup->visible())
                    for (auto *child : parent_popup->children)
                        if (child && child->visible() && child->rect().id.tag_id == AUIK_TAG_COMBO_BOX_ITEM &&
                            popup_child_item_id(child) == _open_path[depth])
                        {
                            popup_owner = child;
                            break;
                        }
            if (!popup_owner)
            {
                close_from_depth(depth);
                return;
            }
        }
        auto *popup = ensure_popup(depth);
        popup->set_focus_parent(popup_owner);
        prepare_overlay_window(popup);
        popup->set_parent(_popup_depth_mode == popup_depth_mode::workzone_overlay ? parent() : nullptr);
        if (popup->visible()) static_cast<class widget *>(popup)->invalidate_draw_commands();
        popup->clear_children();
        popup->update_style_invalidated();
        f32 content_w = 0.0f;
        f32 content_h = 0.0f;
        bool needs_separator = false;
        for (const auto &group : groups)
        {
            acul::vector<menu_item *> presented;
            for (u32 item_id : group)
                if (auto *item = find_item(item_id))
                {
                    item->prepare_presentation();
                    if (item->logically_visible()) presented.push_back(item);
                }
            if (presented.empty()) continue;
            if (needs_separator)
            {
                const auto &separator_style = get_theme()->get_style(get_theme()->get_resolved_style(
                    AUIK_STYLE_TAG_SEPARATOR, AUIK_TAG_SEPARATOR, popup->id(), style_state::normal));
                const f32 separator_top_margin = separator_style.margin().y;
                if (separator_top_margin > 0.0f)
                {
                    auto *top_margin = static_cast<class widget *>(acul::alloc<dummy>(
                        AUIK_TAG_DUMMY, amal::vec2{0.0f, separator_top_margin}, widget_flags::visible));
                    top_margin->set_size({AUIK_SIZE_X_FILL, separator_top_margin});
                    top_margin->update_layout_min_size();
                    content_w = amal::max(content_w, top_margin->required_size().x);
                    content_h += top_margin->required_size().y;
                    popup->add_child(top_margin);
                }
                auto *row = static_cast<class widget *>(acul::alloc<HSeparator>(widget_flags::visible));
                row->set_size({AUIK_SIZE_X_FILL, AUIK_SIZE_Y_FIT});
                row->rect().id.widget_id = id();
                row->set_focus_parent(popup);
                row->update_style_invalidated();
                row->update_layout_min_size();
                content_w = amal::max(content_w, row->required_size().x);
                content_h += row->required_size().y;
                popup->add_child(row);
            }
            for (auto *item : presented)
            {
                const u32 item_id = item->element_id();
                auto *row = static_cast<class widget *>(acul::alloc<popup_item>(id(), item_id, item_id, item, popup));
                row->set_size({AUIK_SIZE_X_FILL, AUIK_SIZE_Y_FIT});
                row->set_focus_parent(popup);
                auto *popup_item = static_cast<class popup_item *>(row);
                popup_item->sync_selection_state(_selected_enabled, is_item_selected(item_id));
                row->set_style_state(popup_item_focused(item_id) ? style_state::focus : style_state::normal);
                row->update_style_invalidated();
                row->update_layout_min_size();
                content_w = amal::max(content_w, row->required_size().x);
                content_h += row->required_size().y;
                popup->add_child(row);
            }
            needs_separator = true;
        }
        const auto &popup_style = get_theme()->get_style(
            get_theme()->get_resolved_style(AUIK_STYLE_TAG_MENU_POPUP, popup->id(), 0, style_state::normal));
        const amal::vec4 padding = popup_style.padding();
        // A reused popup still has the previous menu's explicit frame size.
        popup->set_size(AUIK_SIZE_FIT);
        popup->update_layout_min_size_force();
        const auto measured = popup->required_size();
        const f32 popup_w = amal::ceil(amal::max(content_w + padding.x + padding.z, measured.x));
        const amal::vec4 popup_bounds = get_popup_bounds_rect();
        const f32 popup_y = depth == 0u ? anchor.offset.y + anchor.size.y
                                        : submenu_anchor_y(anchor, popup_style, popup->id());
        const f32 border_thickness = amal::max(popup_style.border_thickness(), 0.0f);
        const u32 border_mask = popup_style.border_mask();
        const f32 border_top = (border_mask & AUIK_BORDER_TOP_BIT) ? border_thickness : 0.0f;
        const f32 border_bottom = (border_mask & AUIK_BORDER_BOTTOM_BIT) ? border_thickness : 0.0f;
        const f32 body_h = amal::ceil(content_h + padding.y + padding.w);
        const f32 top = amal::max(popup_y, popup_bounds.y);
        const f32 bottom = popup_bounds.y + popup_bounds.w;
        const f32 body_top = amal::ceil(top + border_top);
        f32 desired_popup_h = amal::ceil(amal::max(amal::max(body_top + body_h + border_bottom - top, measured.y),
                                                   AUIK_MENU_POPUP_ITEM_FALLBACK_HEIGHT));
        // When placement pins the frame to the bottom, window layout rounds inward from that edge.
        if (top + desired_popup_h > bottom)
        {
            const f32 body_bottom = amal::floor(bottom - border_bottom);
            desired_popup_h = amal::max(desired_popup_h, amal::ceil(bottom - body_bottom + body_h + border_top));
        }
        // placement can move the complete menu upward. only constrain its
        // height when it cannot fit anywhere in the available viewport.
        const f32 popup_h = amal::min(desired_popup_h, amal::max(popup_bounds.w, 0.0f));
        popup->window_flags = window_flags::none;
        popup->set_visible();
        popup->sync_widget_flags();
        popup->update_style_invalidated();
        const amal::vec2 popup_size{popup_w, popup_h};
        popup->attach_to_viewport(get_popup_viewport());
        const auto viewport = get_widget_viewport_rect(popup);
        // anchors are already in absolute viewport coordinates, including on the first layout.
        popup->set_root_viewport_origin({viewport.x, viewport.y});
        popup->set_auto_position(false, false);
        popup->set_position(resolve_popup_position(depth, anchor, popup_size, popup->id()));
        popup->set_size(popup_size);
        if (_popup_depth_mode == popup_depth_mode::workzone_overlay)
            popup->update_depth(get_menu_popup_depth_range(parent() ? parent()->depth_range() : this->depth_range()));
        else
        {
            add_overlay_window(popup, popup->focus_parent());
            if (!is_overlay_window(popup))
            {
                popup->set_focus_parent(this);
                close_from_depth(depth);
                return;
            }
        }
        refresh_popup_clip_rect(popup);
        popup->update_layout(false);
        refresh_popup_clip_rect(popup);
        // reopening may reuse an attached popup after its retained records were
        // invalidated. A redraw request alone does not record its new contents.
        popup->update_draw_commands(draw_reason_flags::layout);
        detail::get_context().dirty_flags |= dirty_flags::redraw;
    }

    amal::rect menu_bar::resolve_root_popup_anchor(const amal::rect &anchor) const
    {
        amal::rect out = anchor;
        if (_popup_parent)
        {
            const amal::rect parent_bounds = _popup_parent->bounds();
            out.offset.y = parent_bounds.offset.y;
            out.size.y = parent_bounds.size.y;
        }
        else if (parent() && parent()->rect().id.tag_id == AUIK_TAG_TITLEBAR)
        {
            out.offset.y = parent()->position().y;
            out.size.y = parent()->size().y;
        }
        return out;
    }

    void menu_bar::open_root(u32 element_id)
    {
        const u32 index = find_index_by_element_id(element_id);
        if (index >= _items.size() || !_items[index].tab) return;
        auto *item = find_item(element_id);
        auto groups = group_layer_ids(item ? item->group_layer() : nullptr);
        if (!item || !has_menu_child_groups(groups)) return;
        close_from_depth(0);
        _open_path.clear();
        _open_path.push_back(element_id);
        layout_popup(0, resolve_root_popup_anchor(_items[index].tab->bounds()), groups);
        update_root_item_state(element_id);
        sync_popup_item_states();
        request_redraw();
    }

    bool menu_bar::open_root_at(u32 element_id, const amal::rect &anchor)
    {
        auto *item = find_item(element_id);
        auto groups = group_layer_ids(item ? item->group_layer() : nullptr);
        if (!item || !has_menu_child_groups(groups)) return false;
        close_from_depth(0);
        _open_path.clear();
        _open_path.push_back(element_id);
        layout_popup(0, anchor, groups);
        update_root_item_state(element_id);
        sync_popup_item_states();
        request_redraw();
        return true;
    }

    bool menu_bar::open_content_at(const amal::vec2 &position)
    {
        if (_menu_base.root_layer().empty() || _menu_base.root_layer()[0]->empty()) return false;
        menu_group_layer content(&_menu_base);
        auto *group = content.add_group();
        for (auto *item : _menu_base.root_layer()[0]->items()) _menu_base.add_existing_item(group, item);
        return open_root_items_at({position, {0.0f, 0.0f}}, &content);
    }

    bool menu_bar::open_root_items_at(const amal::rect &anchor, menu_group_layer *layer)
    {
        auto groups = group_layer_ids(layer);
        if (!has_menu_child_groups(groups)) return false;
        close_from_depth(0);
        _open_path.clear();
        _open_path.push_back(0u);
        layout_popup(0, anchor, groups);
        sync_popup_item_states();
        request_redraw();
        return true;
    }

    bool menu_bar::open_next(u32 element_id, u32 depth, const amal::rect &anchor)
    {
        const bool had_open_path_tail = _open_path.size() > depth;
        bool had_visible_tail = false;
        for (u32 i = depth; i < _popups.size(); ++i)
        {
            if (_popups[i] && _popups[i]->visible())
            {
                had_visible_tail = true;
                break;
            }
        }

        auto *item = find_item(element_id);
        auto groups = group_layer_ids(item ? item->group_layer() : nullptr);
        if (!item || !has_menu_child_groups(groups))
        {
            if (!had_open_path_tail && !had_visible_tail) return false;
            close_from_depth(depth);
            return true;
        }

        bool has_visible_deeper = false;
        for (u32 i = depth + 1u; i < _popups.size(); ++i)
        {
            if (_popups[i] && _popups[i]->visible())
            {
                has_visible_deeper = true;
                break;
            }
        }
        const bool same_item_open = depth < _open_path.size() && _open_path[depth] == element_id;
        const bool popup_visible = depth < _popups.size() && _popups[depth] && _popups[depth]->visible();
        const bool has_deeper_path = _open_path.size() > depth + 1u;
        if (same_item_open && popup_visible && !has_deeper_path && !has_visible_deeper) return false;

        close_from_depth(depth);
        while (_open_path.size() <= depth) _open_path.push_back(0u);
        _open_path[depth] = element_id;
        layout_popup(depth, anchor, groups);
        sync_popup_item_states();
        request_redraw();
        return true;
    }

    void menu_bar::close_from_depth(u32 depth)
    {
        const u32 prev_root_id = !_open_path.empty() ? _open_path[0] : 0u;
        for (u32 i = depth; i < _popups.size(); ++i)
        {
            if (!_popups[i]) continue;
            if (_popups[i]->visible())
            {
                static_cast<class widget *>(_popups[i])->invalidate_draw_commands(draw_reason_flags::full_redraw);
            }
            _popups[i]->unset_visible();
            _popups[i]->sync_widget_flags();
        }
        if (_open_path.size() > depth) _open_path.erase(_open_path.begin() + depth, _open_path.end());
        if (depth == 0u) update_root_item_state(prev_root_id);
        sync_popup_item_states();
        request_redraw();
    }

    void menu_bar::close_all()
    {
        close_from_depth(0);
        _open_path.clear();
        sync_popup_item_states();
        request_redraw();
    }

    void menu_bar::discard_popups()
    {
        for (auto *popup : _popups)
            if (popup)
            {
                if (popup->visible() && !(detail::get_context().dirty_flags & dirty_flags::destroying))
                    static_cast<class widget *>(popup)->invalidate_draw_commands(draw_reason_flags::full_redraw);
                popup->unset_visible();
                popup->sync_widget_flags();
            }
        _open_path.clear();
    }

    void menu_bar::request_redraw()
    {
        detail::get_context().dirty_flags |= dirty_flags::redraw;
        mark_host_refresh_request();
    }

    style_update_flags menu_bar::update_root_item_state(u32 element_id)
    {
        if (element_id == 0u) return style_update_flags::none;
        const u32 index = find_index_by_element_id(element_id);
        if (index >= _items.size() || !_items[index].tab) return style_update_flags::none;

        const auto transition = detail::get_widget_style_selector_transition(id());
        auto *tab = _items[index].tab;
        tab->set_style_state(resolve_tab_item_state(index, transition));
        return tab->update_style_invalidated();
    }

    bool menu_bar::is_item_open(u32 element_id) const
    {
        for (u32 open_id : _open_path)
            if (open_id == element_id) return true;
        return false;
    }

    bool menu_bar::popup_item_focused(u32 element_id) const { return is_item_open(element_id); }

    style_state menu_bar::resolve_popup_item_state(widget *child) const
    {
        if (!child) return style_state::normal;
        const auto transition = detail::get_widget_style_selector_transition(id());
        if (transition.current_id.tag_id == AUIK_TAG_COMBO_BOX_ITEM &&
            transition.current_id.element_id == child->rect().id.element_id)
            return transition.current_state;
        return popup_item_focused(popup_child_item_id(child)) ? style_state::focus : style_state::normal;
    }

    void menu_bar::sync_popup_item_states()
    {
        for (auto *popup : _popups)
        {
            if (!popup) continue;
            for (auto *child : popup->children)
            {
                if (!child) continue;
                if (child->rect().id.tag_id == AUIK_TAG_COMBO_BOX_ITEM)
                {
                    auto *item = static_cast<popup_item *>(child);
                    item->sync_selection_state(_selected_enabled, is_item_selected(popup_child_item_id(child)));
                }
                child->set_style_state(resolve_popup_item_state(child));
                child->update_style_invalidated();
            }
        }
    }

    widget *menu_bar::find_popup_child(u32 element_id) const
    {
        for (u32 i = static_cast<u32>(_popups.size()); i > 0u; --i)
        {
            auto *popup = _popups[i - 1u];
            if (!popup || !popup->visible()) continue;
            for (auto *child : popup->children)
            {
                if (!child || !child->visible()) continue;
                if (popup_child_item_id(child) == element_id) return child;
            }
        }
        return nullptr;
    }

    widget *menu_bar::find_popup_child_with_depth(u32 element_id, u32 *out_depth) const
    {
        for (u32 i = static_cast<u32>(_popups.size()); i > 0u; --i)
        {
            const u32 depth = i - 1u;
            auto *popup = _popups[depth];
            if (!popup || !popup->visible()) continue;
            for (auto *child : popup->children)
            {
                if (!child || !child->visible()) continue;
                if (child->rect().id.element_id != element_id) continue;
                if (out_depth) *out_depth = depth;
                return child;
            }
        }
        return nullptr;
    }

    u32 menu_bar::popup_child_item_id(const widget *child) const
    {
        if (!child || child->rect().id.tag_id != AUIK_TAG_COMBO_BOX_ITEM) return 0u;
        return static_cast<const popup_item *>(child)->item_id();
    }

    void menu_bar::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        (void)click_count;
        if (key != mouse_key::left || state != key_press_state::press) return;
        const auto hover_id = detail::get_context().hover_id;
        if (hover_id.widget_id != id()) return;
        if (hover_id.tag_id == _item_style_tag)
        {
            const u32 root_id = hover_id.element_id;
            if (root_id == 0u) return;
            add_render_command<detail::click_event_traits>(this, [this, element_id = root_id]() {
                if (!_open_path.empty() && _open_path[0] == element_id) close_all();
                else open_root(element_id);
                update_draw_commands(draw_reason_flags::external);
            });
            request_redraw();
            return;
        }
        if (hover_id.tag_id == AUIK_TAG_COMBO_BOX_ITEM)
        {
            auto *hovered_child = find_popup_child_with_depth(hover_id.element_id);
            if (!hovered_child || hovered_child->read_only() || hovered_child->disabled()) return;
            const u32 clicked_item_id = popup_child_item_id(hovered_child);
            auto *item = find_item(clicked_item_id);
            if (!item || item->read_only() || item->disabled()) return;
            if (has_menu_child_groups(group_layer_ids(item->group_layer()))) return;

            const u32 owner_id = id();
            widget *owner_parent = parent();
            item->dispatch_click(mouse_key::left, key_press_state::press, 1u);

            const auto &ctx = detail::get_context();
            const auto it = ctx.id_map.find(owner_id);
            if (it == ctx.id_map.end() || it->second != this) return;
            auto *menu = static_cast<menu_bar *>(it->second);
            if (menu->parent() != owner_parent) return;
            auto *popup = dynamic_cast<popup_menu *>(menu->focus_parent());
            if (popup && popup->menu_model() == menu)
            {
                popup->set_open(false);
                popup->update_draw_commands(draw_reason_flags::external);
            }
            else
            {
                menu->close_all();
                menu->update_draw_commands(draw_reason_flags::external);
            }
            request_redraw();
        }
    }

    void menu_bar::on_hover(hover_state state)
    {
        tabbar::on_hover(state);
        if (_open_path.empty() || state == hover_state::leave) return;
        const auto hover_id = detail::get_context().hover_id;
        if (hover_id.widget_id != id()) return;

        if (hover_id.tag_id == _item_style_tag && hover_id.element_id != 0u && hover_id.element_id != _open_path[0])
        {
            add_render_command<detail::hover_event_traits>(this, [this, element_id = hover_id.element_id]() {
                open_root(element_id);
                update_draw_commands(draw_reason_flags::external);
            });
            request_redraw();
            return;
        }
        if (hover_id.tag_id == AUIK_TAG_COMBO_BOX_ITEM)
        {
            if (!find_popup_child_with_depth(hover_id.element_id)) return;
            add_render_command<detail::hover_event_traits>(this, [this, element_id = hover_id.element_id]() {
                u32 depth = 0u;
                auto *child = find_popup_child_with_depth(element_id, &depth);
                if (!child) return;
                const u32 item_id = popup_child_item_id(child);
                auto *item = find_item(item_id);
                if (!item) return;
                if (!has_menu_child_groups(group_layer_ids(item->group_layer())))
                {
                    bool has_deeper_open = _open_path.size() > depth + 1u;
                    if (!has_deeper_open)
                    {
                        for (u32 i = depth + 1u; i < _popups.size(); ++i)
                        {
                            if (_popups[i] && _popups[i]->visible())
                            {
                                has_deeper_open = true;
                                break;
                            }
                        }
                    }
                    if (has_deeper_open)
                    {
                        close_from_depth(depth + 1u);
                        update_draw_commands(draw_reason_flags::external);
                    }
                    return;
                }
                if (open_next(item_id, depth + 1u, child->bounds())) update_draw_commands(draw_reason_flags::external);
            });
            request_redraw();
        }
    }

    void menu_bar::on_focus(bool focused)
    {
        if (!focused)
        {
            const auto hover_id = detail::get_context().hover_id;
            if (auto *owner = focus_parent(); owner && hover_id.widget_id == owner->id()) return;
            add_render_command<detail::focus_event_traits>(this, [this]() {
                close_all();
                update_draw_commands(draw_reason_flags::external);
                redraw_all_commands();
            });
            request_redraw();
        }
    }

    popup_menu::popup_menu(u32 id, const acul::vector<string_view> &items, struct widget_flags widget_flags,
                           bool selected_enabled)
        : widget(id, widget_flags | widget_flags::hittable, event_flags::click | event_flags::focus,
                 {{0.0f, 0.0f}, AUIK_SIZE_INHERIT}, AUIK_TAG_POPUP_MENU),
          _button(AUIK_STYLE_TAG_DOCK_TABBAR_MENU, AUIK_TAG_POPUP_MENU_BUTTON, AUIK_ICON_MENU, AUIK_ICON_MENU, false),
          _menu(acul::alloc<menu_bar>(id + AUIK_TAG_MENU_POPUP, items))
    {
        set_button_update_target(this);
        set_button_hit_id(make_element_id(id, AUIK_TAG_POPUP_MENU_BUTTON, 0u));
        _button.set_element_id(0u);
        _menu->set_focus_parent(this);
        _menu->set_popup_depth_mode(menu_bar::popup_depth_mode::root_overlay_next);
        _menu->set_selected_enabled(selected_enabled);
        _menu->set_position({0.0f, 0.0f});
        _menu->set_layout_size({0.0f, 0.0f});
    }

    popup_menu::popup_menu(menu_bar *menu, struct widget_flags widget_flags, bool selected_enabled)
        : popup_menu(menu ? menu->id() + AUIK_TAG_MENU_POPUP : AUIK_TAG_POPUP_MENU, menu, widget_flags,
                     selected_enabled)
    {
    }

    popup_menu::popup_menu(u32 id, menu_bar *menu, struct widget_flags widget_flags, bool selected_enabled)
        : widget(id, widget_flags | widget_flags::hittable, event_flags::click | event_flags::focus,
                 {{0.0f, 0.0f}, AUIK_SIZE_INHERIT}, AUIK_TAG_POPUP_MENU),
          _button(AUIK_STYLE_TAG_DOCK_TABBAR_MENU, AUIK_TAG_POPUP_MENU_BUTTON, AUIK_ICON_MENU, AUIK_ICON_MENU, false),
          _menu(menu ? menu : acul::alloc<menu_bar>(AUIK_TAG_MENU_POPUP, acul::vector<string_view>{}))
    {
        set_button_update_target(this);
        set_button_hit_id(make_element_id(id, AUIK_TAG_POPUP_MENU_BUTTON, 0u));
        _button.set_element_id(0u);
        _menu->set_focus_parent(this);
        _menu->set_popup_depth_mode(menu_bar::popup_depth_mode::root_overlay_next);
        _menu->set_selected_enabled(selected_enabled || _menu->selected_enabled());
        _menu->set_position({0.0f, 0.0f});
        _menu->set_layout_size({0.0f, 0.0f});
    }

    popup_menu::~popup_menu()
    {
        if (_menu) acul::release(_menu);
    }

    menu_bar::menu_group_layer *popup_menu::root_items() { return _menu ? &_menu->_menu_base.root_layer() : nullptr; }

    bool popup_menu::open_context_at(const amal::vec2 &position)
    {
        auto *root = root_items();
        if (!root || root->empty() || (*root)[0]->empty()) return false;
        _context_position = position;
        _context_open = true;
        if (_open) open_menu();
        else set_open(true);
        return true;
    }

    void popup_menu::set_open(bool value)
    {
        if (_open == value) return;
        _open = value;
        if (!value) _context_open = false;
        _button.set_open(value);
        if (_open) open_menu();
        else
        {
            if (_menu) _menu->close_all();
            if (_menu && detail::get_context().focus_id == _menu->id()) focus_widget(nullptr);
            detach_menu_from_popup();
        }
    }

    void popup_menu::discard_popup()
    {
        _open = false;
        _context_open = false;
        _button.set_open(false);
        if (_menu) _menu->discard_popups();
        if (_menu && detail::get_context().focus_id == _menu->id()) focus_widget(nullptr);
        detach_menu_from_popup();
    }

    void popup_menu::set_popup_anchor_override(const amal::rect &anchor)
    {
        if (_popup_anchor_overridden && _popup_anchor_override.offset.x == anchor.offset.x &&
            _popup_anchor_override.offset.y == anchor.offset.y && _popup_anchor_override.size.x == anchor.size.x &&
            _popup_anchor_override.size.y == anchor.size.y)
            return;
        _popup_anchor_override = anchor;
        _popup_anchor_overridden = true;
        if (_open) open_menu();
    }

    void popup_menu::clear_popup_anchor_override()
    {
        _popup_anchor_overridden = false;
        if (_open) open_menu();
    }

    void popup_menu::open_menu()
    {
        if (!_menu) return;
        auto *ids = root_items();
        if (!ids || ids->empty())
        {
            set_open(false);
            return;
        }
        _menu->set_parent(parent());
        _menu->set_focus_parent(this);
        _menu->attach_to_viewport(this->viewport());
        _menu->set_position({0.0f, 0.0f});
        _menu->set_layout_size({0.0f, 0.0f});
        _menu->update_style_invalidated();
        _menu->update_layout_min_size();
        attach_menu_for_popup();
        _menu->update_depth(this->depth_range());
        if (_context_open) _menu->open_content_at(_context_position);
        else _menu->open_root_items_at(_popup_anchor_overridden ? _popup_anchor_override : _button.bounds(), ids);
        focus_widget(_menu);
    }

    style_update_flags popup_menu::update_style()
    {
        const auto state = resolve_button_state();
        style_update_flags out = _button.update_style(id(), parent() ? parent()->id() : 0u, state);
        if (_menu) out |= _menu->update_style_invalidated();
        return out;
    }

    void popup_menu::update_layout_min_size_force()
    {
        _button.update_layout_min_size_force({0.0f, 0.0f}, true);
        set_required_size(_button.required_size());
    }

    void popup_menu::update_layout(bool min_size_known)
    {
        if (parent()) set_clip_id(parent()->content_clip_id());
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();
        widget::update_layout(true);
        _button.update_layout(bounds(), clip_id());
        if (_open) open_menu();
    }

    u32 popup_menu::depth_requirement() const { return _button.depth_requirement(); }

    void popup_menu::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        _button.update_depth(this->depth_range());
        if (_menu) _menu->update_depth(this->depth_range());
    }

    void popup_menu::back_hit_depth()
    {
        widget::back_hit_depth();
        _button.back_hit_depth();
        if (_menu) _menu->back_hit_depth();
    }

    void popup_menu::restore_hit_depth()
    {
        widget::restore_hit_depth();
        _button.restore_hit_depth();
        if (_menu) _menu->restore_hit_depth();
    }

    void popup_menu::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        _button.translate(delta);
        if (_open) open_menu();
    }

    void popup_menu::reset_clip_rect_records()
    {
        widget::reset_clip_rect_records();
        if (_menu) _menu->reset_clip_rect_records();
    }

    void popup_menu::rebuild_clip_rects()
    {
        if (parent()) set_clip_id(parent()->content_clip_id());
        _button.rebuild_clip_rects(clip_id());
        if (_menu) _menu->rebuild_clip_rects();
    }

    void popup_menu::reset_draw_records()
    {
        _button.reset_draw_records();
        if (_menu) _menu->reset_draw_records();
    }

    void popup_menu::draw_button(draw_ctx &ctx)
    {
        draw_ctx button_ctx = ctx;
        button_ctx.hit_allowed = true;
        _button.draw(button_ctx, can_emit_hit(button_ctx));
    }

    void popup_menu::draw_popups(draw_ctx &ctx)
    {
        if (!_menu) return;
        _menu->draw_popups(ctx);
    }

    void popup_menu::draw(draw_ctx &ctx)
    {
        draw_button(ctx);
        draw_popups(ctx);
    }

    void popup_menu::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        (void)click_count;
        if (key != mouse_key::left || state != key_press_state::press) return;
        const auto hover_id = detail::get_context().hover_id;
        if (!is_button_hit(hover_id)) return;
        add_render_command<detail::click_event_traits>(this, [this]() { set_open(!_open); });
        mark_host_refresh_request();
    }

    void popup_menu::on_focus(bool focused)
    {
        if (focused) return;
        if (is_button_hit(detail::get_context().hover_id)) return;
        if (_menu && detail::get_context().focus_id == _menu->id()) return;
        add_render_command<detail::focus_event_traits>(this, [this]() {
            set_open(false);
            redraw_all_commands();
        });
        mark_host_refresh_request();
    }

    void popup_menu::on_attach()
    {
        widget::on_attach();
        if (_open) attach_menu_for_popup();
    }

    void popup_menu::on_detach()
    {
        detach_menu_from_popup();
        widget::on_detach();
    }

    namespace
    {
        void write_menu_items(acul::bin_stream &stream, const acul::vector<menu_bar::serialized_item> &items)
        {
            stream.write(static_cast<u32>(items.size()));
            for (const auto &item : items)
            {
                stream.write(item.id);
                detail::write_localized_string(stream, item.text, item.translated);
                stream.write(item.shortcut);
                stream.write(static_cast<u32>(item.next_groups.size()));
                for (const auto &group : item.next_groups)
                {
                    stream.write(static_cast<u32>(group.size()));
                    if (!group.empty()) stream.write(group.data(), group.size());
                }
                stream.write(item.selected);
            }
        }

        acul::vector<menu_bar::serialized_item> read_menu_items(acul::bin_stream &stream)
        {
            u32 count = 0u;
            stream.read(count);
            acul::vector<menu_bar::serialized_item> out;
            out.reserve(count);
            for (u32 i = 0u; i < count; ++i)
            {
                menu_bar::serialized_item item{};
                stream.read(item.id);
                auto text = detail::read_localized_string(stream);
                item.text = acul::move(text.text);
                item.translated = text.translated;
                stream.read(item.shortcut);
                u32 group_count = 0u;
                stream.read(group_count);
                item.next_groups.reserve(group_count);
                for (u32 group_i = 0u; group_i < group_count; ++group_i)
                {
                    u32 item_count = 0u;
                    stream.read(item_count);
                    acul::vector<u32> group;
                    group.resize(item_count);
                    if (!group.empty()) stream.read(group.data(), group.size());
                    item.next_groups.push_back(acul::move(group));
                }
                stream.read(item.selected);
                out.push_back(acul::move(item));
            }
            return out;
        }

        void write_menu_bar(acul::bin_stream &stream, umbf::block *block)
        {
            auto *menu = static_cast<menu_bar *>(block);
            detail::write_widget_common_data(stream, *menu);
            const auto &root_ids = menu->element_ids();
            stream.write(static_cast<u32>(root_ids.size()));
            if (!root_ids.empty()) stream.write(root_ids.data(), root_ids.size());
            stream.write(menu->menu_style_tag())
                .write(menu->menu_item_style_tag())
                .write(static_cast<u32>(menu->popup_depth_mode()))
                .write(menu->selected_enabled());
            write_menu_items(stream, menu->serialized_items());
        }

        umbf::block *read_menu_bar(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            u32 root_id_count = 0u;
            stream.read(root_id_count);
            acul::vector<u32> root_ids;
            root_ids.resize(root_id_count);
            if (!root_ids.empty()) stream.read(root_ids.data(), root_ids.size());

            u32 menu_style_tag = AUIK_STYLE_TAG_WINDOW_MENU_BAR;
            u32 menu_item_style_tag = AUIK_STYLE_TAG_MENU_BAR_ITEM;
            u32 popup_depth_mode = static_cast<u32>(menu_bar::popup_depth_mode::workzone_overlay);
            bool selected_enabled = false;
            stream.read(menu_style_tag).read(menu_item_style_tag).read(popup_depth_mode).read(selected_enabled);
            auto items = read_menu_items(stream);

            auto *menu = acul::alloc<menu_bar>(common.id, acul::vector<string_view>{}, common.inline_size,
                                               widget_flags(common.widget_flags));
            menu->set_menu_style_tag(menu_style_tag);
            menu->set_menu_item_style_tag(menu_item_style_tag);
            menu->set_popup_depth_mode(static_cast<enum menu_bar::popup_depth_mode>(popup_depth_mode));
            menu->set_selected_enabled(selected_enabled);
            menu->restore_serialized_items(root_ids, items);
            detail::apply_widget_common_data(menu, common);
            return menu;
        }

        void write_popup_menu(acul::bin_stream &stream, umbf::block *block)
        {
            auto *popup = static_cast<popup_menu *>(block);
            detail::write_widget_common_data(stream, *popup);
            acul::vector<class widget *> blocks;
            if (auto *menu = popup->menu_model()) blocks.push_back(menu);
            stream.write(blocks);
        }

        umbf::block *read_popup_menu(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            acul::vector<class widget *> blocks;
            stream.read(blocks);

            menu_bar *menu = nullptr;
            if (!blocks.empty())
            {
                menu = dynamic_cast<menu_bar *>(blocks[0]);
                if (!menu && blocks[0]) acul::release(blocks[0]);
            }
            for (size_t i = 1u; i < blocks.size(); ++i)
                if (blocks[i]) acul::release(blocks[i]);
            auto *popup = acul::alloc<popup_menu>(common.id, menu, widget_flags(common.widget_flags), false);
            detail::apply_widget_common_data(popup, common);
            return popup;
        }
    } // namespace

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream menu_bar{read_menu_bar, write_menu_bar};
        extern AUIK_EXPORT const umbf::registry::block_stream popup_menu{read_popup_menu, write_popup_menu};
    } // namespace streams
} // namespace auik
