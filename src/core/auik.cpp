#include <acul/assert.hpp>
#include <acul/memory/unique_ptr.hpp>
#include <acul/utility.hpp>
#include <auik/auik.hpp>
#include <auik/detail/context.hpp>
#include <auik/detail/depth.hpp>
#include <auik/detail/events.hpp>
#include <auik/detail/root_registration.hpp>
#include <auik/drag_drop.hpp>
#include <auik/model.hpp>
#include <auik/string_view.hpp>

#define AUIK_MOUSE_DOUBLE_CLICK_TIME     0.45
#define AUIK_MOUSE_DOUBLE_CLICK_MAX_DIST 8.0
#define SHORTCUT_TAG_FIELD_ID            1u
#define SHORTCUT_ID_FIELD_ID             2u
#define SHORTCUT_CALLBACK_FIELD_ID       3u

namespace auik
{
    acul::string translate_string(const string_view &value)
    {
        const auto locale_cb = detail::get_default_string_locale_cb();
        if (!value.translated || !locale_cb) return acul::string(value.str ? value.str : "");
        const char *translated = locale_cb(value.str ? value.str : "");
        return acul::string(translated ? translated : "");
    }

    namespace
    {
        struct shortcut_callback_field final : model_field
        {
            explicit shortcut_callback_field(acul::unique_function<void()> value) : callback(acul::move(value))
            {
                id = SHORTCUT_CALLBACK_FIELD_ID;
            }

            acul::unique_function<void()> callback;

            void *data() override { return nullptr; }
            const void *data() const override { return nullptr; }
            u32 size() const override { return 0u; }
            void release() override { acul::release(this); }
        };

        model *shortcut_model(detail::IO &io)
        {
            return io.shortcut_model_db ? find_model(io.shortcut_model_db, io.shortcut_model_id) : nullptr;
        }

        const model *shortcut_model(const detail::IO &io)
        {
            return io.shortcut_model_db ? find_const_model(io.shortcut_model_db, io.shortcut_model_id) : nullptr;
        }

        shortcut_callback_field *shortcut_callback(model_record *record)
        {
            return record ? record->as<shortcut_callback_field>() : nullptr;
        }

        template <class T> const T *shortcut_field(const model_record &record, model_field_id field_id)
        {
            const auto *field = find_model_field(record, field_id);
            return field ? &static_cast<const model_value_field<T> *>(field)->value : nullptr;
        }

        void erase_shortcut_record(model &model, model_record_id record_id)
        {
            const u32 index = model.record_index(record_id);
            if (index >= model.records.size()) return;
            release_model_record_fields(model.records[index]);
            model.record_indices.erase(record_id);
            const u32 last = static_cast<u32>(model.records.size() - 1u);
            if (index != last)
            {
                model.records[index] = acul::move(model.records[last]);
                model.record_indices[model.records[index].id] = index;
            }
            model.records.erase(model.records.begin() + last);
        }

        void rebuild_shortcut_record_indices(model &model)
        {
            model.record_indices.clear();
            for (u32 index = 0u; index < model.records.size(); ++index)
                model.record_indices.emplace(model.records[index].id, index);
        }

        u32 change_shortcut_records(model &model, const acul::vector<model_record_id> &record_ids,
                                    const shortcut &shortcut)
        {
            struct target
            {
                model_record_id old_record_id = AUIK_MODEL_RECORD_ID_INVALID;
                model_record_id new_record_id = AUIK_MODEL_RECORD_ID_INVALID;
            };

            acul::vector<target> targets;
            targets.reserve(record_ids.size());
            acul::hashset<model_record_id> selected;
            selected.reserve(record_ids.size());
            for (model_record_id record_id : record_ids) selected.emplace(record_id);

            for (model_record_id record_id : record_ids)
            {
                const auto *record = model.find_record(record_id);
                const auto *id = record ? shortcut_field<u32>(*record, SHORTCUT_ID_FIELD_ID) : nullptr;
                if (!id) continue;
                targets.push_back({record_id, detail::make_shortcut_hash(shortcut, *id)});
            }
            if (targets.empty()) return 0u;

            for (size_t i = 0u; i < targets.size(); ++i)
            {
                for (size_t j = i + 1u; j < targets.size(); ++j)
                    if (targets[i].new_record_id == targets[j].new_record_id) return 0u;
                const auto *occupied = model.find_record(targets[i].new_record_id);
                if (occupied && selected.count(occupied->id) == 0u) return 0u;
            }

            for (const auto &target : targets)
            {
                auto *record = model.find_record(target.old_record_id);
                if (record) record->id = target.new_record_id;
            }
            rebuild_shortcut_record_indices(model);
            model.dispatch_records(model_records_event{model_records_op::reset});
            return static_cast<u32>(targets.size());
        }

        void erase_empty_widget_attach_bind(u32 id)
        {
            auto &binds = detail::get_context().widget_attach_binds;
            auto it = binds.find(id);
            if (it != binds.end() && !it->second.on_attach && !it->second.on_detach) binds.erase(it);
        }
    } // namespace

    void set_active_shortcut_context(u32 id) { detail::get_context().active_shortcut_context = id; }

    bool setup_shortcut_model(model_db *db)
    {
        auto &io = detail::get_context().io;
        if (io.shortcut_model_db == db && shortcut_model(io)) return true;
        if (io.shortcut_model_db && io.shortcut_model_id) unregister_model(io.shortcut_model_db, io.shortcut_model_id);
        io.shortcut_model_db = nullptr;
        io.shortcut_model_id = 0u;
        if (!db) return true;

        model model{};
        model.make_record_id_cb = make_generated_model_record_id;
        const model_id model_id = make_generated_model_id();
        if (!register_model(db, model_id, acul::move(model), destroy_model_fields)) return false;
        io.shortcut_model_db = db;
        io.shortcut_model_id = model_id;
        sync_model_db(db);
        return true;
    }

    void set_widget_attach_callback(u32 id, acul::unique_function<void(widget *)> callback)
    {
        auto &binds = detail::get_context().widget_attach_binds;
        if (callback) binds[id].on_attach = acul::move(callback);
        else
        {
            auto it = binds.find(id);
            if (it != binds.end()) it->second.on_attach = nullptr;
            erase_empty_widget_attach_bind(id);
        }
    }

    void set_widget_detach_callback(u32 id, acul::unique_function<void(widget *)> callback)
    {
        auto &binds = detail::get_context().widget_attach_binds;
        if (callback) binds[id].on_detach = acul::move(callback);
        else
        {
            auto it = binds.find(id);
            if (it != binds.end()) it->second.on_detach = nullptr;
            erase_empty_widget_attach_bind(id);
        }
    }

    namespace
    {
        bool is_at_drag_boundary(const detail::context &ctx)
        {
            constexpr f32 boundary_margin = 1.0f;
            const auto &position = ctx.io.mouse_pos;
            const auto &display_size = ctx.io.display_size;
            return position.x <= boundary_margin || position.y <= boundary_margin ||
                   position.x >= display_size.x - boundary_margin || position.y >= display_size.y - boundary_margin;
        }

        inline void try_begin_unbound_drag(detail::context &ctx, widget *widget)
        {
            if (!widget->allows_unbounded_drag() || !is_at_drag_boundary(ctx)) return;
            begin_unbound_drag();
        }

        void dispatch_drag(detail::context &ctx, u32 id, const amal::vec2 &delta, key_press_state state)
        {
            auto it = ctx.id_map.find(id);
            if (it == ctx.id_map.end() || !it->second->has_event_handler(event_flags::drag)) return;
            widget *widget = it->second;
            widget->dispatch_drag(delta, state);
            // user callbacks may erase widgets or rehash the ID map.
            if (ctx.io.drag_id.widget_id == id) try_begin_unbound_drag(ctx, widget);
        }

    } // namespace

    static void erase_user_data_tag(struct widget::user_data *&head, u32 tag)
    {
        struct widget::user_data *prev = nullptr;
        for (auto *node = head; node;)
        {
            auto *next = node->pNext;
            if (node->tag_id == tag)
            {
                if (prev) prev->pNext = next;
                else head = next;
                node->pNext = nullptr;
                if (node->destroy && node->handle) node->destroy(node->handle);
                acul::release(node);
                node = next;
                continue;
            }
            prev = node;
            node = next;
        }
    }

    static struct widget::user_data *make_user_data_ref_node(u32 tag, void *handle)
    {
        auto *node = acul::alloc<struct widget::user_data>();
        node->tag_id = tag;
        node->handle = handle;
        node->destroy = nullptr;
        node->pNext = nullptr;
        return node;
    }

    void widget::clear_user_data()
    {
        while (_user_data)
        {
            auto *next = _user_data->pNext;
            if (_user_data->destroy && _user_data->handle) _user_data->destroy(_user_data->handle);
            acul::release(_user_data);
            _user_data = next;
        }
    }

    void widget::pop_user_data_head(u32 expected_tag)
    {
        if (!_user_data || _user_data->tag_id != expected_tag) return;
        auto *next = _user_data->pNext;
        _user_data->pNext = nullptr;
        if (_user_data->destroy && _user_data->handle) _user_data->destroy(_user_data->handle);
        acul::release(_user_data);
        _user_data = next;
    }

    void widget::erase_user_data(u32 tag) { erase_user_data_tag(_user_data, tag); }

    void widget::emplace_user_data_ref_head(u32 tag, void *handle)
    {
        erase_user_data_tag(_user_data, tag);
        if (!handle) return;
        auto *node = make_user_data_ref_node(tag, handle);
        node->pNext = _user_data;
        _user_data = node;
    }

    void widget::emplace_user_data_ref_after_head(u32 tag, void *handle)
    {
        erase_user_data_tag(_user_data, tag);
        if (!handle) return;
        auto *node = make_user_data_ref_node(tag, handle);
        if (!_user_data)
        {
            _user_data = node;
            return;
        }
        node->pNext = _user_data->pNext;
        _user_data->pNext = node;
    }

    widget::~widget()
    {
        if (_deferred_update_live) *_deferred_update_live = false;
        if (_user_bind && detail::g_context && _user_bind->on_destroy_fn) _user_bind->on_destroy_fn(this);
        clear_post_effects();
        if (_user_bind)
        {
            acul::release(_user_bind);
            _user_bind = nullptr;
        }
        clear_user_data();
        if (detail::g_context)
        {
            cancel_delayed_tasks(id());
            auto &transient_cache = detail::g_context->transient_cache;
            for (size_t i = 0; i < transient_cache.size();)
            {
                if (transient_cache[i] == this) transient_cache.erase(transient_cache.begin() + i);
                else ++i;
            }
            if (requested_event_flags & event_flags::shortcut) detail::deregister_widget_shortcuts(id());
        }
    }

    void widget::sync_widget_flags(struct event_flags flags)
    {
        if (!attached() && !transient())
        {
            event_flags = flags;
            return;
        }
        const bool logical_visible_changed =
            static_cast<bool>(_synced_widget_flags & widget_flags::visible) != logically_visible();
        const bool was_visible = visible();
        if (logical_visible_changed)
        {
            if (logically_visible() && (!parent() || parent()->visible()))
                add_state_flags_inherit(widget_state_flags::visible);
            else remove_state_flags_inherit(widget_state_flags::visible);
        }
        const bool visible_changed = was_visible != visible();
        const bool disabled_changed = static_cast<bool>(_synced_widget_flags & widget_flags::disabled) != disabled();
        const bool read_only_changed = static_cast<bool>(_synced_widget_flags & widget_flags::read_only) != read_only();
        const bool hittable_changed = static_cast<bool>(_synced_widget_flags & widget_flags::hittable) != hittable();

        event_flags = flags;
        _synced_widget_flags = widget_flags;
        if (visible_changed && detail::sync_registered_visibility(this)) return;

        auto &ctx = detail::get_context();
        if (visible_changed || disabled_changed || read_only_changed || hittable_changed)
            ctx.dirty_flags |= dirty_flags::hit_rect_update;
        if (visible_changed) invalidate_layout_measure();

        const bool disabled_post_missing = disabled() && !_disabled_post_fx;
        if (disabled_changed || disabled_post_missing)
        {
            if (disabled()) apply_disabled_post_effect();
            else restore_pre_disabled_post_effect();
        }
        if (disabled_changed) on_disabled_changed(disabled());

        if (!(visible_changed || disabled_changed || disabled_post_missing)) return;
        if (ctx.dirty_flags & dirty_flags::destroying) return;

        widget *widget = this;
        detail::defer_widget_update(widget, [widget, visible_changed]() {
            auto &ctx = detail::get_context();
            if (ctx.dirty_flags & dirty_flags::destroying) return;
            class widget *refresh_owner = widget;
            if (visible_changed)
            {
                if (auto *layout_owner = resolve_parent_layout_update_target(widget, true))
                {
                    layout_owner->update_depth(layout_owner->depth_range());
                    layout_owner->update_layout(false);
                    refresh_owner = layout_owner;
                }
                else refresh_owner->update_depth(refresh_owner->depth_range());
            }

            if (!widget->visible())
            {
                auto is_hidden_widget = [&ctx](u32 id) {
                    if (!id) return false;
                    const auto it = ctx.id_map.find(id);
                    return it != ctx.id_map.end() && !it->second->visible();
                };
                auto is_hidden_element = [&](element_id id) { return id.widget_id && is_hidden_widget(id.widget_id); };
                if (is_hidden_widget(ctx.focus_id)) ctx.focus_id = 0u;
                if (is_hidden_widget(ctx.active_id)) ctx.active_id = 0u;
                if (is_hidden_element(ctx.hover_id)) ctx.hover_id = {};
                if (is_hidden_element(ctx.io.clicked_id)) ctx.io.clicked_id = {};
                if (is_hidden_element(ctx.io.drag_id))
                {
                    detail::cancel_unbounded_mouse_drag();
                    ctx.io.drag_id = {};
                    ctx.io.drag_key_flags = {};
                }
            }

            widget->reset_external_draw_cull_state();
            if (!widget->visible() && widget->attached()) widget->invalidate_draw_commands(draw_reason_flags::external);
            if (widget->visible())
            {
                if (refresh_owner->attached())
                    refresh_owner->update_draw_commands(visible_changed ? draw_reason_flags::layout
                                                                        : draw_reason_flags::external);
                if (widget->transient()) widget->update_draw_commands(draw_reason_flags::transient);
            }
            else
            {
                if (refresh_owner != widget && refresh_owner->attached())
                    refresh_owner->update_draw_commands(draw_reason_flags::layout);
                if (widget->transient()) widget->invalidate_draw_commands(draw_reason_flags::transient);
                if (widget->parent()) widget->set_position(AUIK_POS_UNDEFINED);
            }
            ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        });
        mark_host_refresh_request();
    }

    post_fx_chain *widget::add_post_effect(post_effect *effect, const void *instance_data, const void *post_data)
    {
        if (!effect) return nullptr;
        auto *chain = acul::alloc<post_fx_chain>();
        chain->post_effect = effect;
        chain->id = effect->push_instance ? effect->push_instance(effect, this, instance_data)
                                          : AUIK_INVALID_POST_EFFECT_DATA_ID;
        chain->post_data =
            post_data ? post_data : (chain->id != AUIK_INVALID_POST_EFFECT_DATA_ID ? &chain->id : nullptr);
        chain->next = nullptr;

        if (!_post_fx_chain)
        {
            _post_fx_chain = chain;
            return chain;
        }

        auto *tail = _post_fx_chain;
        while (tail->next) tail = tail->next;
        tail->next = chain;
        return chain;
    }

    bool widget::remove_post_effect(post_fx_chain *chain)
    {
        if (!chain) return false;
        post_fx_chain *prev = nullptr;
        for (auto *node = _post_fx_chain; node; node = node->next)
        {
            if (node != chain)
            {
                prev = node;
                continue;
            }

            if (prev) prev->next = node->next;
            else _post_fx_chain = node->next;
            if (_disabled_post_fx == node) _disabled_post_fx = nullptr;
            if (node->post_effect && node->post_effect->release_instance &&
                node->id != AUIK_INVALID_POST_EFFECT_DATA_ID)
                node->post_effect->release_instance(node->post_effect, node->id);
            node->next = nullptr;
            acul::release(node);
            return true;
        }
        return false;
    }

    void widget::clear_post_effects()
    {
        while (_post_fx_chain)
        {
            auto *node = _post_fx_chain;
            _post_fx_chain = node->next;
            if (node->post_effect && node->post_effect->release_instance &&
                node->id != AUIK_INVALID_POST_EFFECT_DATA_ID)
                node->post_effect->release_instance(node->post_effect, node->id);
            acul::release(node);
        }
        _disabled_post_fx = nullptr;
    }

    namespace detail
    {
        static bool accepts_style_update(class widget *widget)
        {
            for (auto *child = widget; child && child->parent(); child = child->parent())
            {
                auto *parent = child->parent();
                if (!parent->accepts_child_style_update(child)) return false;
            }
            return true;
        }

        template <class traits> static void enqueue_style_refresh(class widget *widget)
        {
            if (!widget) return;
            const u32 widget_id = widget->id();
            class widget *expected_widget = widget;
            add_render_command<traits>(widget, [widget_id, expected_widget]() {
                auto &ctx = detail::get_context();
                auto it = ctx.id_map.find(widget_id);
                if (it == ctx.id_map.end() || it->second != expected_widget) return;
                class widget *widget = it->second;
                if (!accepts_style_update(widget)) return;
                const auto style_flags = widget->update_style_invalidated();
                if (style_flags == style_update_flags::none) return;
                if (style_flags & style_update_flags::parent_layout)
                {
                    if (class widget *target = resolve_parent_layout_update_target(widget))
                    {
                        target->update_layout(false);
                        target->update_draw_commands(get_draw_reason_from_style_update(style_flags));
                    }
                    ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
                    return;
                }
                else if (style_flags & style_update_flags::layout) widget->update_layout(false);
                if (style_flags & style_update_flags::redraw)
                {
                    widget->update_draw_commands(get_draw_reason_from_style_update(style_flags));
                    ctx.dirty_flags |= dirty_flags::redraw;
                }
            });
            mark_host_refresh_request();
        }

        template <class traits> static void enqueue_style_refresh_by_id(context &ctx, u32 widget_id)
        {
            if (!widget_id) return;
            auto it = ctx.id_map.find(widget_id);
            if (it == ctx.id_map.end()) return;
            enqueue_style_refresh<traits>(it->second);
        }

        static void enqueue_hover_dispatch(class widget *widget, hover_state state)
        {
            if (!widget || !widget->has_event_handler(event_flags::hover)) return;
            const u32 widget_id = widget->id();
            class widget *expected_widget = widget;
            add_render_command<detail::hover_event_traits>(widget, [widget_id, expected_widget, state]() {
                auto &ctx = detail::get_context();
                auto it = ctx.id_map.find(widget_id);
                if (it == ctx.id_map.end() || it->second != expected_widget) return;
                it->second->dispatch_hover(state);
            });
        }

        static inline style_state resolve_focus_visual_state(class widget *widget)
        {
            ACUL_ASSERT(widget && "widget cannot be null");
            return resolve_widget_visual_state(*widget, style_state::focus);
        }

        AUIK_EXPORT void on_hover_id_updated(const element_id &prev_hover, const element_id &hover)
        {
            // the GPU picker is sampled whenever a frame is rendered, including frames caused by unrelated host
            // events. re-dispatching an unchanged hover queues deferred leave/enter events, which wake the host
            // again and create a self-sustaining render loop.
            if (prev_hover == hover) return;

            auto &ctx = get_context();
            ctx.last_hover_id = prev_hover;
            const bool dragging = ctx.io.mouse_down && ctx.io.drag_id;
            const u32 prev_widget_id = prev_hover.widget_id;
            const u32 widget_id = hover.widget_id;
            const bool selector_changed =
                !dragging && detail::set_style_selector(hover, hover ? style_state::hover : style_state::normal);
            auto dispatch_hover = [&](u32 id, hover_state state) {
                if (id == 0) return;
                auto it = ctx.id_map.find(id);
                if (it == ctx.id_map.end()) return;
                widget *widget = it->second;
                ACUL_ENSURE(widget && "widget is null");
                enqueue_hover_dispatch(widget, state);
                if (apply_hover_style_state(*widget, state)) enqueue_style_refresh<detail::hover_event_traits>(widget);
            };

            if (dragging)
            {
                auto accepts_drag_hover = [&](const element_id &id) -> widget * {
                    if (!id) return nullptr;
                    auto it = ctx.id_map.find(id.widget_id);
                    if (it == ctx.id_map.end()) return nullptr;
                    widget *widget = it->second;
                    if (!widget || !widget->accepts_drag_hover(ctx.io.drag_id, id)) return nullptr;
                    return widget;
                };

                widget *prev_widget = accepts_drag_hover(prev_hover);
                widget *widget = accepts_drag_hover(hover);
                const bool drag_widget_changed = prev_widget != widget;
                const bool drag_selector_changed = widget
                                                       ? detail::set_style_selector(hover, style_state::hover)
                                                       : (prev_widget && detail::get_style_selector_id() == prev_hover
                                                              ? detail::set_style_selector({}, style_state::normal)
                                                              : false);

                if (prev_hover != hover) dispatch_hover(prev_hover.widget_id, hover_state::leave);
                if (widget) dispatch_hover(hover.widget_id, hover_state::enter);

                if (drag_selector_changed)
                {
                    if (prev_widget) enqueue_style_refresh<detail::hover_event_traits>(prev_widget);
                    if (widget) enqueue_style_refresh<detail::hover_event_traits>(widget);
                }
                if (drag_widget_changed || drag_selector_changed) mark_host_refresh_request();
                return;
            }

            if (!dragging)
            {
                dispatch_hover(prev_widget_id, hover_state::leave);
                dispatch_hover(widget_id, hover_state::enter);
                if (selector_changed)
                {
                    enqueue_style_refresh_by_id<detail::hover_event_traits>(ctx, prev_widget_id);
                    if (widget_id != prev_widget_id)
                        enqueue_style_refresh_by_id<detail::hover_event_traits>(ctx, widget_id);
                }
                if (prev_hover != hover || selector_changed) mark_host_refresh_request();
            }
        }

        static inline widget *resolve_input_root(context &ctx)
        {
            widget *target = nullptr;
            if (ctx.io.active_mouse_buttons)
            {
                auto it = ctx.id_map.find(ctx.hover_id.widget_id);
                if (it != ctx.id_map.end()) target = it->second;
            }
            if (ctx.focus_id != 0)
            {
                auto it = ctx.id_map.find(ctx.focus_id);
                if (!target && it != ctx.id_map.end()) target = it->second;
            }
            if (!target && ctx.active_id != 0)
            {
                auto it = ctx.id_map.find(ctx.active_id);
                if (it != ctx.id_map.end()) target = it->second;
            }
            if (!target)
            {
                auto it = ctx.id_map.find(ctx.hover_id.widget_id);
                if (it != ctx.id_map.end()) target = it->second;
            }
            return target;
        }

        static inline widget *resolve_focus_event_target(context &ctx, struct event_flags event_flag)
        {
            widget *node = resolve_input_root(ctx);
            while (node)
            {
                if (node->has_event_handler(event_flag)) return node;
                node = node->focus_parent();
            }
            return nullptr;
        }

        static inline key_mode build_active_shortcut_mods(const IO &io)
        {
            key_mode mods = key_mode::none;
            if (io.active_mods & key_mode::alt) mods |= key_mode::alt;
            if (io.active_mods & key_mode::control) mods |= key_mode::control;
            if (io.active_mods & key_mode::shift) mods |= key_mode::shift;
            return mods;
        }

        static inline bool dispatch_shortcut(context &ctx, u32 editor_id = 0u)
        {
            auto &io = ctx.io;
            const key_mode mods = build_active_shortcut_mods(io);
            const shortcut shortcut{.mods = mods, .keys = io.active_keys, .mouse = io.active_mouse_buttons};
            if (shortcut.empty()) return false;
            auto *model = shortcut_model(io);
            if (!model) return false;
            auto invoke = [&](u32 id) {
                auto *callback = shortcut_callback(model->find_record(detail::make_shortcut_hash(shortcut, id)));
                if (!callback || !callback->callback) return false;
                callback->callback();
                return true;
            };

            if (editor_id) return invoke(editor_id);
            u32 active = shortcut.mouse ? 0u : ctx.active_shortcut_context;
            bool allow_global = true;
            for (auto *node = resolve_input_root(ctx); node; node = node->focus_parent())
            {
                if (node->has_event_handler(event_flags::shortcut) && invoke(node->id())) return true;
                if (active && (node->id() == active || !node->accepts_shortcut_context(active))) active = 0u;
                allow_global = allow_global && node->accepts_shortcut_context(AUIK_TAG_GLOBAL);
                if (!active && !allow_global) return false;
            }
            if (active)
            {
                auto *target = get_widget_by_id(active);
                if (target && target->visible() && !target->disabled() &&
                    target->has_event_handler(event_flags::shortcut) && invoke(active))
                    return true;
            }
            return allow_global && invoke(AUIK_TAG_GLOBAL);
        }

        static bool cancel_active_drag(context &ctx)
        {
            auto &io = ctx.io;
            if (!io.drag_id) return false;
            auto *source = get_widget_by_id(io.drag_id.widget_id);
            if (!source || !source->dispatch_drag_cancel(io.drag_id)) return false;

            end_unbound_drag();
            io.drag_id = {};
            io.drag_key_flags = {};
            // Keep the physical button state, but don't start another drag before mouse-up.
            io.clicked_id = {};
            ctx.frame_cache.drag_widget_id = 0;
            ctx.frame_cache.drag_delta = {};
            ctx.frame_cache.changes &= ~frame_change_flags::drag_delta;
            mark_host_refresh_request();
            return true;
        }

        AUIK_EXPORT void reset_event_state()
        {
            auto &ctx = get_context();
            auto &io = ctx.io;
            auto &frame_cache = ctx.frame_cache;
            const u32 prev_active_id = ctx.active_id;
            const auto prev_drag = io.drag_id;
            const auto prev_hover = ctx.hover_id;

            // focus loss/minimize may skip mouse-up event from backend.
            // force drag release to clear widget-local drag state (e.g. scrollbar thumb active).
            if (prev_drag.widget_id && !cancel_active_drag(ctx))
            {
                auto it = ctx.id_map.find(prev_drag.widget_id);
                if (it != ctx.id_map.end() && it->second->has_event_handler(event_flags::drag))
                    it->second->dispatch_drag({0.0f, 0.0f}, key_press_state::release);
            }
            end_unbound_drag();

            io.mouse_down = false;
            io.clicked_id = {};
            io.drag_id = {};
            io.drag_key_flags = {};
            frame_cache.changes = frame_change_flags::none;
            frame_cache.drag_widget_id = 0;
            frame_cache.drag_delta = {0.0f, 0.0f};
            frame_cache.scroll_delta = {0.0f, 0.0f};
            frame_cache.char_code = 0;
            frame_cache.char_repeat_count = 0;
            io.active_keys = {};
            io.active_mouse_buttons = {};
            io.active_mods = key_mode{};
            ctx.active_id = 0;
            ctx.last_hover_id = prev_hover;
            ctx.hover_id = {};
            detail::reset_style_selector();
            if (prev_active_id)
            {
                auto it = ctx.id_map.find(prev_active_id);
                if (it != ctx.id_map.end())
                {
                    if (it->second->id() == ctx.focus_id)
                        it->second->set_style_state(resolve_focus_visual_state(it->second));
                    else it->second->set_style_state(style_state::normal);
                    enqueue_style_refresh<detail::hover_event_traits>(it->second);
                }
            }
            if (prev_hover.widget_id)
            {
                auto it = ctx.id_map.find(prev_hover.widget_id);
                if (it != ctx.id_map.end())
                {
                    widget *widget = it->second;
                    ACUL_ASSERT(widget && "widget is null");
                    if (widget)
                    {
                        if (widget->has_event_handler(event_flags::hover)) widget->dispatch_hover(hover_state::leave);
                        if (apply_hover_style_state(*widget, hover_state::leave))
                            enqueue_style_refresh<detail::hover_event_traits>(widget);
                    }
                }
            }
            set_window_cursor(cursor::arrow, ctx.window_ctx);
        }

        AUIK_EXPORT void on_mouse_move(const amal::vec2 &delta)
        {
            auto &ctx = get_context();
            auto &io = ctx.io;

            // raw mouse events carry relative movement and may arrive several times
            // before the host renders the next frame. keep their accumulation in
            // auik so window backends only have to forward the native event.
            if (ctx.raw_mouse_mode)
            {
                if (!io.drag_id || delta == amal::vec2{0.0f}) return;
                auto &frame_cache = ctx.frame_cache;
                frame_cache.drag_widget_id = io.drag_id.widget_id;
                frame_cache.drag_delta += delta;
                frame_cache.changes |= frame_change_flags::drag_delta;
                mark_host_refresh_request();
                return;
            }

            if (!io.mouse_down || !io.clicked_id) return;
            if (!io.active_mouse_buttons) return;

            const auto action_mods =
                io.active_mods & (key_mode::shift | key_mode::control | key_mode::alt | key_mode::super);
            // keep a small, unmodified right-button movement as a context click.
            // do not advance last_drag_pos until a drag actually starts.
            if (!io.drag_id && io.active_mouse_buttons == mouse_key(mouse_key::right) && !action_mods &&
                amal::length(io.mouse_pos - io.last_drag_pos) < AUIK_MOUSE_DOUBLE_CLICK_MAX_DIST)
                return;

            amal::vec2 drag_delta = delta != amal::vec2{0.0f} ? delta : io.mouse_pos - io.last_drag_pos;
            if (drag_delta == amal::vec2{0.0f}) return;

            if (io.mouse_pos != io.last_drag_pos) io.last_drag_pos = io.mouse_pos;
            else io.last_drag_pos += drag_delta;

            const bool begin_drag = !io.drag_id;
            if (begin_drag)
            {
                auto it = ctx.id_map.find(io.clicked_id.widget_id);
                if (it == ctx.id_map.end()) return;
                drag_event event{};
                event.delta = drag_delta;
                event.state = key_press_state::press;
                event.origin = io.clicked_id;
                event.mods = io.active_mods;
                auto *owner = resolve_event_target(it->second, event);
                if (!owner) return;
                io.drag_id = owner->id() == io.clicked_id.widget_id ? io.clicked_id : owner->rect().id;
                io.drag_key_flags = io.active_mouse_buttons;
            }
            dispatch_drag(ctx, io.drag_id.widget_id, drag_delta,
                          begin_drag ? key_press_state::press : key_press_state::repeat);
            mark_host_refresh_request();
        }

        AUIK_EXPORT void cancel_unbounded_mouse_drag() { end_unbound_drag(); }

        AUIK_EXPORT void on_scroll_event(const amal::vec2 &pos)
        {
            auto &ctx = get_context();
            auto &frame_cache = ctx.frame_cache;
            frame_cache.scroll_delta += pos;
            frame_cache.changes |= frame_change_flags::scroll_delta;
            mark_host_refresh_request();
        }

        AUIK_EXPORT void on_key_event(key key, key_press_state state, key_mode mods)
        {
            auto &ctx = get_context();
            auto &io = ctx.io;
            io.active_mods = mods;
            if (key < key::caps_lock)
            {
                shortcut active{.keys = io.active_keys};
                active.set_key(key, state != key_press_state::release);
                io.active_keys = active.keys;
            }

            if (key == key::escape && state == key_press_state::press && cancel_active_drag(ctx)) return;
            widget *target = resolve_focus_event_target(ctx, event_flags::key_input);
            // Enter and Escape can move focus during on_key. Keep this key local to the editor.
            const u32 editor_id = target && target->editing_text() ? target->id() : 0u;
            if (target && target->dispatch_key(key, state, mods)) return;
            if (state != key_press_state::release) dispatch_shortcut(ctx, editor_id);
        }

        AUIK_EXPORT void on_char_event(u32 char_code)
        {
            auto &ctx = get_context();
            auto &frame_cache = ctx.frame_cache;
            if (frame_cache.char_repeat_count == 0)
            {
                frame_cache.char_code = char_code;
                frame_cache.char_repeat_count = 1;
            }
            else if (frame_cache.char_code == char_code) ++frame_cache.char_repeat_count;
            else
            {
                if (frame_cache.char_repeat_count > 0)
                {
                    widget *target = resolve_focus_event_target(ctx, event_flags::char_input);
                    if (target) target->dispatch_char(frame_cache.char_code, frame_cache.char_repeat_count);
                }
                frame_cache.char_code = char_code;
                frame_cache.char_repeat_count = 1;
            }
            frame_cache.changes |= frame_change_flags::char_input;
            mark_host_refresh_request();
        }

        AUIK_EXPORT void register_shortcut_record(const shortcut &shortcut, u32 id, u32 tag,
                                                  acul::unique_function<void()> callback)
        {
            const model_record_id record_id = make_shortcut_hash(shortcut, id);
            auto &io = get_context().io;
            auto *model = shortcut_model(io);
            ACUL_ASSERT(model && "shortcut model is not set up");
            if (!model) return;

            model_record record{};
            record.id = record_id;
            add_model_field(record, make_model_field<u32>(SHORTCUT_TAG_FIELD_ID, tag));
            add_model_field(record, make_model_field<u32>(SHORTCUT_ID_FIELD_ID, id));
            auto *callback_field = acul::alloc<shortcut_callback_field>(acul::move(callback));
            add_model_field(record, callback_field);
            record.data = callback_field;

            const u32 index = model->record_index(record_id);
            if (index < model->records.size())
            {
                release_model_record_fields(model->records[index]);
                model->records[index] = acul::move(record);
                return;
            }
            model->add_record(acul::move(record));
            sync_model_db(io.shortcut_model_db);
        }

        AUIK_EXPORT void deregister_shortcut_record(const shortcut &shortcut, u32 id)
        {
            const model_record_id record_id = make_shortcut_hash(shortcut, id);
            auto &io = get_context().io;
            if (auto *model = shortcut_model(io))
            {
                const bool exists = model->find_record(record_id) != nullptr;
                erase_shortcut_record(*model, record_id);
                if (exists)
                {
                    sync_model_db(io.shortcut_model_db);
                }
            }
        }

        AUIK_EXPORT bool has_widget_shortcuts(u32 widget_id)
        {
            const auto &io = get_context().io;
            const auto *model = shortcut_model(io);
            if (!model) return false;
            for (const auto &record : model->records)
            {
                const auto *id = shortcut_field<u32>(record, SHORTCUT_ID_FIELD_ID);
                if (id && *id == widget_id) return true;
            }
            return false;
        }

        AUIK_EXPORT void deregister_widget_shortcuts(u32 widget_id)
        {
            if (!widget_id) return;
            auto &io = get_context().io;
            auto *model = shortcut_model(io);
            if (!model) return;
            auto records = mqa::select_model_records(*model, mqa::equal<u32>(SHORTCUT_ID_FIELD_ID, widget_id));
            for (model_record_id record_id : records) erase_shortcut_record(*model, record_id);
            if (!records.empty())
            {
                sync_model_db(io.shortcut_model_db);
            }
        }

        template <class F> static inline void for_each_active_chain(context &ctx, u32 leaf_id, F &&fn)
        {
            auto it = ctx.id_map.find(leaf_id);
            if (it == ctx.id_map.end()) return;
            widget *node = it->second;
            while (node)
            {
                fn(node);
                node = node->focus_parent();
            }
        }

        static inline bool is_focus_chain_widget(context &ctx, const widget *widget)
        {
            if (!widget || ctx.focus_id == 0u) return false;
            auto it = ctx.id_map.find(ctx.focus_id);
            if (it == ctx.id_map.end()) return false;
            for (class widget *node = it->second; node; node = node->focus_parent())
                if (node == widget) return true;
            return false;
        }

        static inline void resolve_release_state(class widget *widget, u32 hovered_id)
        {
            ACUL_ASSERT(widget && "widget cannot be null");
            // focus visuals are managed in focus transition path (on_focus callbacks).
            // do not overwrite focused widgets during mouse release.
            auto &ctx = detail::get_context();
            if (is_focus_chain_widget(ctx, widget) && has_widget_state_style(*widget, style_state::focus))
                widget->set_style_state(style_state::focus);
            else if (widget->id() == hovered_id && has_widget_state_style(*widget, style_state::hover))
                widget->set_style_state(style_state::hover);
            else widget->set_style_state(style_state::normal);
        }

        static void route_click(widget *hit, mouse_key key, key_press_state state, u32 count)
        {
            auto event = make_click_event(key, state, count);
            if (auto *target = resolve_event_target(hit, event)) target->dispatch_click(event);
        }

        static void set_focus_target(context &ctx, widget *target)
        {
            const u32 next_focus_id = target ? target->id() : 0u;
            if (ctx.focus_id == next_focus_id) return;

            widget *old_leaf = get_widget_by_id(ctx.focus_id);
            constexpr int max_path = 64;
            widget *path_old[max_path];
            widget *path_new[max_path];
            int len_old = 0, len_new = 0;
            // include the leaves themselves. excluding them makes a focused owner
            // receive blur when focus moves into one of its own popup descendants.
            for (widget *w = old_leaf; w && len_old < max_path; w = w->focus_parent()) path_old[len_old++] = w;
            for (widget *w = target; w && len_new < max_path; w = w->focus_parent()) path_new[len_new++] = w;
            int i = len_old - 1, j = len_new - 1;
            while (i >= 0 && j >= 0 && path_old[i] == path_new[j])
            {
                --i;
                --j;
            }
            ctx.focus_id = next_focus_id;
            // shared ancestors retain focus. deliver loss/gain only to the parts
            // of the old/new chains outside their lowest common ancestor.
            for (int k = 0; k <= i; ++k)
            {
                widget *w = path_old[k];
                if (w->has_event_handler(event_flags::focus)) w->dispatch_focus(false);
                if (ctx.active_id != w->id()) w->set_style_state(style_state::normal);
                enqueue_style_refresh<detail::focus_event_traits>(w);
            }
            for (int k = j; k >= 0; --k)
            {
                widget *w = path_new[k];
                if (w->has_event_handler(event_flags::focus)) w->dispatch_focus(true);
                if (ctx.active_id != w->id()) w->set_style_state(resolve_focus_visual_state(w));
                enqueue_style_refresh<detail::focus_event_traits>(w);
            }
        }

        static void handle_left_mouse_press(context &ctx, IO &io)
        {
            io.mouse_down = true;
            const f64 now = ctx.window_ctx->time;
            const f64 multi_click_time = AUIK_MOUSE_DOUBLE_CLICK_TIME;
            const f32 multi_click_dist = AUIK_MOUSE_DOUBLE_CLICK_MAX_DIST;
            const f64 elapsed = now - io.last_click_time;
            const amal::vec2 click_delta = io.mouse_pos - io.last_click_pos;
            const f32 click_dist_sqr = click_delta.x * click_delta.x + click_delta.y * click_delta.y;
            const f32 click_eps_sqr = multi_click_dist * multi_click_dist;
            const bool is_multi_click =
                io.last_click_time >= 0.0 && elapsed <= multi_click_time && click_dist_sqr <= click_eps_sqr;

            io.click_streak = is_multi_click ? (io.click_streak + 1) : 1;
            io.click_count = io.click_streak;
            io.last_click_time = now;
            io.last_click_pos = io.mouse_pos;
            io.last_drag_pos = io.mouse_pos;

            if (!io.drag_id) io.clicked_id = ctx.hover_id;

            auto it = ctx.id_map.find(ctx.hover_id.widget_id);
            if (it != ctx.id_map.end())
            {
                if (it->second->accepts_focus_on_mouse_press(ctx.hover_id)) set_focus_target(ctx, it->second);
                // press transfers visual state from hover -> active immediately.
                // hover re-enter is restored later by hover update/release path.
                if (it->second->has_event_handler(event_flags::hover)) it->second->dispatch_hover(hover_state::leave);
                const u32 prev_active_id = ctx.active_id;
                const u32 next_active_id = it->second->id();
                const enum style_state prev_style_state = it->second->style_state();
                if (prev_active_id != next_active_id)
                    for_each_active_chain(ctx, prev_active_id, [&](widget *w) {
                        resolve_release_state(w, ctx.hover_id.widget_id);
                        enqueue_style_refresh<detail::click_event_traits>(w);
                    });
                ctx.active_id = next_active_id;
                const enum style_state prev_style = it->second->style_state();
                // pressed state has priority over focus for the duration of the press.
                // resolve_release_state() restores focus after release.
                style_state next_style = style_state::active;
                if (prev_style != next_style) it->second->set_style_state(next_style);
                // pressed element (tag-based selector target) should always enter active visuals,
                // even if owning widget keeps focus state.
                detail::set_style_selector(ctx.hover_id, ctx.hover_id ? style_state::active : style_state::normal);
                const bool active_changed = prev_active_id != ctx.active_id;
                const bool style_changed = it->second->style_state() != prev_style_state;
                if (active_changed || style_changed)
                    for_each_active_chain(ctx, ctx.active_id,
                                          [&](widget *w) { enqueue_style_refresh<detail::click_event_traits>(w); });
                route_click(it->second, mouse_key::left, key_press_state::press, io.click_count);
            }
            else set_focus_target(ctx, nullptr);
        }

        static void finish_drag(context &ctx, IO &io)
        {
            auto &frame_cache = ctx.frame_cache;
            const element_id drag_id = io.drag_id;
            const element_id hover_id = ctx.hover_id;

            const u32 pending_drag_widget_id = frame_cache.drag_widget_id;
            const amal::vec2 pending_drag_delta = frame_cache.drag_delta;

            frame_cache.drag_widget_id = 0;
            frame_cache.drag_delta = {0.0f, 0.0f};
            frame_cache.changes &= ~frame_change_flags::drag_delta;

            // raw relative movement is accumulated until sync_frame(). mouse-up may arrive first, so apply the
            // final delta before drop/release instead of losing the last input sample.
            if (pending_drag_widget_id == drag_id.widget_id && pending_drag_delta != amal::vec2{0.0f})
            {
                auto pending_it = ctx.id_map.find(pending_drag_widget_id);
                if (pending_it != ctx.id_map.end() && pending_it->second->has_event_handler(event_flags::drag))
                    pending_it->second->dispatch_drag(pending_drag_delta, key_press_state::repeat);
            }

            auto it = ctx.id_map.find(hover_id.widget_id);
            if (drag_id && hover_id && it != ctx.id_map.end())
            {
                if (auto *target = resolve_drop_target(it->second, drag_id, hover_id))
                    target->dispatch_drop(drag_id, hover_id);
            }

            it = ctx.id_map.find(drag_id.widget_id);
            if (drag_id && it != ctx.id_map.end() && it->second->has_event_handler(event_flags::drag))
                it->second->dispatch_drag({0.0f, 0.0f}, key_press_state::release);
            end_unbound_drag();

            io.drag_id = {};
            io.drag_key_flags = {};
            io.clicked_id = {};
        }

        static void handle_left_mouse_release(context &ctx, IO &io, bool finish_active_drag)
        {
            const element_id clicked_id = io.clicked_id;
            const element_id hover_id = ctx.hover_id;
            const u32 clicked_widget_id = clicked_id.widget_id;
            auto it = ctx.id_map.find(io.clicked_id.widget_id);
            if (it != ctx.id_map.end())
                route_click(it->second, mouse_key::left, key_press_state::release, io.click_count);

            if (finish_active_drag) finish_drag(ctx, io);

            if (ctx.active_id != 0)
            {
                const u32 prev_active_id = ctx.active_id;
                ctx.active_id = 0;
                detail::set_style_selector(ctx.hover_id, ctx.hover_id ? style_state::hover : style_state::normal);
                for_each_active_chain(ctx, prev_active_id, [&](widget *w) {
                    resolve_release_state(w, ctx.hover_id.widget_id);
                    enqueue_style_refresh<detail::hover_event_traits>(w);
                });
                mark_host_refresh_request();
            }

            if (clicked_widget_id != 0)
            {
                auto clicked_it = ctx.id_map.find(clicked_widget_id);
                if (clicked_it != ctx.id_map.end())
                {
                    const enum style_state prev_state = clicked_it->second->style_state();
                    resolve_release_state(clicked_it->second, ctx.hover_id.widget_id);
                    const bool style_changed = prev_state != clicked_it->second->style_state();
                    if (hover_id == clicked_id)
                    {
                        if (clicked_it->second->has_event_handler(event_flags::hover))
                            clicked_it->second->dispatch_hover(hover_state::enter);
                    }
                    else if (style_changed) enqueue_style_refresh<detail::hover_event_traits>(clicked_it->second);
                }
            }

            if (clicked_id || hover_id) on_hover_id_updated(clicked_id, hover_id);

            if (!io.active_mouse_buttons) io.clicked_id = {};
        }

        static void handle_aux_mouse_press(context &ctx, IO &io, mouse_key key)
        {
            io.mouse_down = true;
            io.last_drag_pos = io.mouse_pos;
            if (!io.clicked_id && !io.drag_id) io.clicked_id = ctx.hover_id;

            auto it = ctx.id_map.find(ctx.hover_id.widget_id);
            if (it == ctx.id_map.end()) return;
            route_click(it->second, key, key_press_state::press, 1);
        }

        static void handle_aux_mouse_release(context &ctx, IO &io, mouse_key key, bool finish_active_drag)
        {
            const auto clicked_id = io.clicked_id;
            auto it = ctx.id_map.find(clicked_id.widget_id);
            if (it != ctx.id_map.end()) route_click(it->second, key, key_press_state::release, 1);

            const auto action_mods =
                io.active_mods & (key_mode::shift | key_mode::control | key_mode::alt | key_mode::super);
            if (key == mouse_key::right && !finish_active_drag && !io.active_mouse_buttons && !action_mods &&
                ctx.hover_id == clicked_id && io.clicked_id == clicked_id &&
                amal::length(io.mouse_pos - io.last_drag_pos) < AUIK_MOUSE_DOUBLE_CLICK_MAX_DIST)
            {
                // A release callback may have removed the hit widget.
                auto event = make_click_event(key, key_press_state::release, 1);
                event.context_request = true;
                if (auto *target = resolve_event_target(get_widget_by_id(clicked_id.widget_id), event))
                    target->dispatch_click(event);
            }
            if (finish_active_drag) finish_drag(ctx, io);
            if (!io.active_mouse_buttons) io.clicked_id = {};
        }

        AUIK_EXPORT void on_mouse_click_event(mouse_key key, key_press_state state)
        {
            auto &ctx = get_context();
            auto &io = ctx.io;
            update_window_time(ctx.window_ctx);

            const mouse_key key_flags = mouse_key(key);
            if (state == key_press_state::release) io.active_mouse_buttons &= ~key_flags;
            else io.active_mouse_buttons |= key_flags;
            io.mouse_down = static_cast<bool>(io.active_mouse_buttons);
            const bool finish_active_drag = io.drag_id && (io.drag_key_flags & key_flags);

            if (key != mouse_key::left)
            {
                if (state == key_press_state::press)
                {
                    dispatch_shortcut(ctx);
                    handle_aux_mouse_press(ctx, io, key);
                }
                else if (state == key_press_state::release) handle_aux_mouse_release(ctx, io, key, finish_active_drag);
                return;
            }

            if (state == key_press_state::press)
            {
                dispatch_shortcut(ctx);
                handle_left_mouse_press(ctx, io);
                return;
            }

            if (state == key_press_state::release) handle_left_mouse_release(ctx, io, finish_active_drag);
        }

        AUIK_EXPORT void flush_frame_change_flags()
        {
            auto &ctx = get_context();
            auto &frame_cache = ctx.frame_cache;
            const frame_change_flags changes = frame_cache.changes;
            if (changes == frame_change_flags::none) return;

            if (changes & frame_change_flags::drag_delta)
            {
                const u32 drag_widget_id = frame_cache.drag_widget_id;
                const auto drag_delta = frame_cache.drag_delta;
                frame_cache.drag_widget_id = 0;
                frame_cache.drag_delta = {0.0f, 0.0f};
                if (drag_widget_id != 0 && drag_delta != amal::vec2{0.0f})
                    dispatch_drag(ctx, drag_widget_id, drag_delta, key_press_state::repeat);
            }

            if (changes & frame_change_flags::scroll_delta)
            {
                scroll_event event{};
                event.delta = frame_cache.scroll_delta;
                if (auto *target = resolve_event_target(get_widget_by_id(ctx.hover_id.widget_id), event))
                    target->dispatch_scroll(event.delta);
                frame_cache.scroll_delta = {0.0f, 0.0f};
            }

            if (changes & frame_change_flags::char_input)
            {
                if (frame_cache.char_repeat_count > 0)
                {
                    widget *target = resolve_focus_event_target(ctx, event_flags::char_input);
                    if (target) target->dispatch_char(frame_cache.char_code, frame_cache.char_repeat_count);
                }
                frame_cache.char_code = 0;
                frame_cache.char_repeat_count = 0;
            }

            frame_cache.changes = frame_change_flags::none;
        }

    } // namespace detail

    u32 change_shortcut(u32 tag, const shortcut &value)
    {
        if (tag == 0u) return 0u;
        auto &io = detail::get_context().io;
        auto *model = shortcut_model(io);
        if (!model) return 0u;
        auto records = mqa::select_model_records(*model, mqa::equal<u32>(SHORTCUT_TAG_FIELD_ID, tag));
        return change_shortcut_records(*model, records, value);
    }

    bool change_shortcut(u32 id, u32 tag, const shortcut &value)
    {
        auto &io = detail::get_context().io;
        auto *model = shortcut_model(io);
        if (!model || tag == 0u) return false;
        auto records = mqa::select_model_records(
            *model, mqa::all(mqa::equal<u32>(SHORTCUT_TAG_FIELD_ID, tag), mqa::equal<u32>(SHORTCUT_ID_FIELD_ID, id)));
        return change_shortcut_records(*model, records, value) != 0u;
    }

    bool change_shortcut(u32 id, const struct shortcut &shortcut, const struct shortcut &value)
    {
        auto &io = detail::get_context().io;
        auto *model = shortcut_model(io);
        if (!model) return false;
        const model_record_id record_id = detail::make_shortcut_hash(shortcut, id);
        if (!model->find_record(record_id)) return false;
        return change_shortcut_records(*model, acul::vector<model_record_id>{record_id}, value) != 0u;
    }

    AUIK_EXPORT bool begin_unbound_drag()
    {
        auto &ctx = detail::get_context();
        ACUL_ASSERT(ctx.window_ctx && "begin_unbound_drag: no window context");
        if (!ctx.window_ctx || !ctx.window_ctx->set_unbounded_mouse_drag) return false;
        if (ctx.window_ctx->is_unbound_mode) return true;
        const amal::vec2 cursor_position = detail::set_unbounded_mouse_drag(true, ctx.window_ctx);
        ctx.io.mouse_pos = cursor_position;
        ctx.io.last_drag_pos = cursor_position;
        ctx.raw_mouse_mode = true;
        ctx.window_ctx->is_unbound_mode = true;
        return true;
    }

    AUIK_EXPORT void end_unbound_drag()
    {
        auto &ctx = detail::get_context();
        ACUL_ASSERT(ctx.window_ctx && "end_unbound_drag: no window context");
        if (!ctx.window_ctx->is_unbound_mode) return;
        ctx.raw_mouse_mode = false;
        ctx.window_ctx->is_unbound_mode = false;
        if (!ctx.window_ctx->set_unbounded_mouse_drag) return;
        const amal::vec2 cursor_position = detail::set_unbounded_mouse_drag(false, ctx.window_ctx);
        ctx.io.mouse_pos = cursor_position;
        ctx.io.last_drag_pos = cursor_position;
    }

    AUIK_EXPORT void detail::request_style_refresh(class widget *widget)
    {
        if (!widget || !detail::g_context) return;
        auto &ctx = detail::get_context();
        if (ctx.dirty_flags & dirty_flags::destroying) return;

        const auto attached = ctx.id_map.find(widget->id());
        if (attached == ctx.id_map.end() || attached->second != widget) return;

        // A delayed hover-leave can arrive after an ancestor has been hidden.
        // measuring that subtree would cache zero sizes because all its children
        // are effectively invisible. resolve it when the subtree is shown again.
        if (!widget->visible())
        {
            widget->invalidate_style();
            widget->invalidate_layout_measure();
            return;
        }
        const auto style_flags = widget->update_style_invalidated();
        if (style_flags == style_update_flags::none) return;

        class widget *owner = nullptr;
        if (style_flags & style_update_flags::parent_layout) owner = resolve_parent_layout_update_target(widget);
        else owner = widget;

        for (auto *candidate = owner; candidate; candidate = candidate->parent())
        {
            auto it = ctx.id_map.find(candidate->id());
            if (it == ctx.id_map.end() || it->second != candidate) continue;
            owner = candidate;
            break;
        }
        auto owner_it = ctx.id_map.find(owner->id());
        if (owner_it == ctx.id_map.end() || owner_it->second != owner) return;

        const u32 owner_id = owner->id();
        class widget *expected_owner = owner;
        add_render_command([owner_id, expected_owner, style_flags]() {
            auto &ctx = detail::get_context();
            auto it = ctx.id_map.find(owner_id);
            if (it == ctx.id_map.end() || it->second != expected_owner) return;

            if (!expected_owner->visible())
            {
                expected_owner->invalidate_layout_measure();
                return;
            }
            const bool layout_dirty = style_flags & (style_update_flags::layout | style_update_flags::parent_layout);
            if (layout_dirty) expected_owner->update_layout(false);
            expected_owner->update_draw_commands(layout_dirty ? draw_reason_flags::layout
                                                              : draw_reason_flags::external);
            ctx.dirty_flags |= dirty_flags::redraw;
            if (layout_dirty) ctx.dirty_flags |= dirty_flags::hit_rect_update;
        });
    }

    AUIK_EXPORT void detail::request_widget_refresh(class widget *widget, style_update_flags flags)
    {
        if (!widget || !detail::g_context || flags == style_update_flags::none) return;
        auto &ctx = detail::get_context();
        if (ctx.dirty_flags & dirty_flags::destroying) return;
        const auto attached = ctx.id_map.find(widget->id());
        if (attached == ctx.id_map.end() || attached->second != widget) return;

        class widget *owner =
            flags & style_update_flags::parent_layout ? resolve_parent_layout_update_target(widget) : widget;
        if (!owner) return;
        if (flags & (style_update_flags::layout | style_update_flags::parent_layout))
            widget->invalidate_layout_measure();
        const u32 owner_id = owner->id();
        class widget *expected_owner = owner;
        add_render_command([owner_id, expected_owner, flags]() {
            auto &ctx = detail::get_context();
            const auto current = ctx.id_map.find(owner_id);
            if (current == ctx.id_map.end() || current->second != expected_owner) return;
            const bool layout_dirty = flags & (style_update_flags::layout | style_update_flags::parent_layout);
            if (layout_dirty) expected_owner->update_layout(false);
            expected_owner->update_draw_commands(layout_dirty ? draw_reason_flags::layout
                                                              : draw_reason_flags::external);
            ctx.dirty_flags |= dirty_flags::redraw;
            if (layout_dirty) ctx.dirty_flags |= dirty_flags::hit_rect_update;
            mark_host_refresh_request();
        });
    }

    AUIK_EXPORT void set_cursor(cursor cursor)
    {
        auto &ctx = detail::get_context();
        detail::set_window_cursor(cursor, ctx.window_ctx);
    }

    AUIK_EXPORT bool is_widget_focused(const widget *widget, bool include_descendants)
    {
        auto &ctx = detail::get_context();
        if (include_descendants) return detail::is_focus_chain_widget(ctx, widget);
        return widget && ctx.focus_id == widget->id();
    }

    AUIK_EXPORT bool is_widget_hovered(const widget *widget)
    {
        return widget && detail::get_context().hover_id.widget_id == widget->id();
    }

    AUIK_EXPORT void focus_widget(class widget *widget) { detail::set_focus_target(detail::get_context(), widget); }
} // namespace auik

namespace acul
{
    template <> bin_stream &bin_stream::write(auik::widget *widget)
    {
        auto *block = widget ? widget->as_snapshot_block() : nullptr;
        if (!block) write(0ULL);
        else umbf::write_block_to_stream(*this, *block);
        return *this;
    }

    template <> bin_stream &bin_stream::read(auik::widget *&widget)
    {
        widget = nullptr;
        acul::unique_ptr<umbf::block> block;
        if (!umbf::read_block_from_stream(*this, block) || !block) return *this;
        widget = dynamic_cast<auik::widget *>(block.get());
        if (!widget) return *this;
        block.release();
        return *this;
    }
} // namespace acul
