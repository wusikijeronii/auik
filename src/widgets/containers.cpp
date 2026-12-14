#include <acul/assert.hpp>
#include <acul/memory/shared_ptr.hpp>
#include <auik/auik.hpp>
#include <auik/detail/depth.hpp>
#include <auik/detail/rect.hpp>
#include <auik/pipelines.hpp>
#include <auik/widgets/containers.hpp>
#include <auik/widgets/detail/draw_cull.hpp>
#include "../core/session_stream_utils.hpp"

namespace auik
{
    static amal::vec4 zero_vec4() { return {0.0f, 0.0f, 0.0f, 0.0f}; }

    static void activate_scrollbar_thumb_style(widget *owner, u32 thumb_tag_id)
    {
        if (!owner) return;
        const auto thumb_id = make_element_id(owner->id(), thumb_tag_id);
        if (!detail::set_style_selector(thumb_id, style_state::active)) return;
        const auto style_flags = owner->update_style_invalidated();
        if (style_flags & style_update_flags::redraw)
            owner->update_draw_commands(get_draw_reason_from_style_update(style_flags));
        detail::get_context().dirty_flags |= dirty_flags::redraw;
    }

    static f32 scrollbar_reserved_thickness(detail::scrollbar *scrollbar)
    {
        const auto margin = scrollbar->get_track_margin();
        return scrollbar->get_min_track_thickness() + margin.x + margin.z;
    }

    static inline void release_scrollbar(detail::scrollbar *&scrollbar)
    {
        if (!scrollbar) return;
        acul::release(scrollbar);
        scrollbar = nullptr;
    }

    static void ensure_styled_scrollbar(detail::scrollbar *&scrollbar, widget *parent, scroll_data *scroll,
                                        amal::axis axis, u32 track_style_tag, u32 thumb_style_tag)
    {
        if (scrollbar) return;
        const u32 id = axis == amal::axis::x ? AUIK_ID_SCROLLBAR_X : AUIK_ID_SCROLLBAR_Y;
        const u32 track_tag = axis == amal::axis::x ? AUIK_TAG_SCROLLBAR_TRACK_X : AUIK_TAG_SCROLLBAR_TRACK_Y;
        const u32 thumb_tag = axis == amal::axis::x ? AUIK_TAG_SCROLLBAR_THUMB_X : AUIK_TAG_SCROLLBAR_THUMB_Y;
        scrollbar = acul::alloc<detail::scrollbar>(id, track_tag, thumb_tag, parent, scroll, axis);
        scrollbar->set_track_style_tag(track_style_tag);
        scrollbar->set_thumb_style_tag(thumb_style_tag);
        scrollbar->unset_visible();
    }

    static inline u32 scrollbar_thumb_style_for_track(u32 track_style_tag)
    {
        if (track_style_tag == AUIK_STYLE_TAG_SCROLLBAR_TRACK_INTERNAL) return AUIK_STYLE_TAG_SCROLLBAR_THUMB_INTERNAL;
        return AUIK_STYLE_TAG_SCROLLBAR_THUMB;
    }

    static inline u32 depth_requirement_of(class widget *widget)
    {
        return widget ? amal::max(widget->depth_requirement(), 1u) : 0u;
    }

    namespace detail
    {
        static inline bool is_inline_layout(child_layout_flags flags) { return flags & child_layout_flags::linline; }
        static inline bool is_right_layout(child_layout_flags flags) { return flags & child_layout_flags::aright; }
        static inline bool is_hcenter_layout(child_layout_flags flags) { return flags & child_layout_flags::hcenter; }
        static inline bool is_top_layout(child_layout_flags flags) { return flags & child_layout_flags::top; }
        static inline bool is_center_layout(child_layout_flags flags) { return flags & child_layout_flags::vcenter; }
        static inline bool is_bottom_layout(child_layout_flags flags) { return flags & child_layout_flags::bottom; }
        struct resolved_child_layout_size
        {
            amal::vec2 layout_size{0.0f, 0.0f};
            amal::vec2 occupied_size{0.0f, 0.0f};
        };

        static inline resolved_child_layout_size resolve_child_layout_size(widget *child,
                                                                           const amal::vec2 &fallback_size,
                                                                           f32 available_width, f32 available_height,
                                                                           f32 fill_available_width)
        {
            if (!child) return {};
            const f32 safe_available = amal::max(available_width, 0.0f);
            const f32 safe_available_height = amal::max(available_height, 0.0f);
            const f32 safe_fill_available = amal::max(fill_available_width, 0.0f);
            const f32 requested_width = amal::max(fallback_size.x, 0.0f);
            const f32 occupied_width = child->width_fill()    ? amal::min(safe_fill_available, safe_available)
                                       : child->width_fixed() ? requested_width
                                                              : amal::min(requested_width, safe_available);
            const f32 occupied_height = child->height_fill() ? safe_available_height : amal::max(fallback_size.y, 0.0f);
            return {{occupied_width, occupied_height}, {occupied_width, occupied_height}};
        }

        amal::vec2 compute_children_layout_required_size(const acul::vector<class widget *> &children,
                                                         const acul::vector<child_layout_flags> &layouts,
                                                         f32 inline_spacing_x, f32 wrap_width, bool refresh_min_size)
        {
            f32 max_width = 0.0f;
            f32 total_height = 0.0f;
            f32 row_width = 0.0f;
            f32 row_height = 0.0f;
            const bool wrap_enabled = wrap_width > 0.0f;
            for (size_t i = 0; i < children.size(); ++i)
            {
                auto *child = children[i];
                if (!child) continue;
                if (!child->visible()) continue;
                if (refresh_min_size) child->update_layout_min_size();
                const child_layout_flags layout = i < layouts.size() ? layouts[i] : child_layout_flags::none;
                const amal::vec2 req = child->required_size();
                if (is_inline_layout(layout))
                {
                    const f32 gap_before = row_width > 0.0f ? inline_spacing_x : 0.0f;
                    if (wrap_enabled && row_height > 0.0f && row_width + gap_before + req.x > wrap_width)
                    {
                        max_width = amal::max(max_width, row_width);
                        total_height += row_height;
                        row_width = 0.0f;
                        row_height = 0.0f;
                    }
                    if (wrap_enabled && req.x > wrap_width)
                    {
                        if (row_height > 0.0f)
                        {
                            max_width = amal::max(max_width, row_width);
                            total_height += row_height;
                            row_width = 0.0f;
                            row_height = 0.0f;
                        }
                        max_width = amal::max(max_width, req.x);
                        total_height += req.y;
                        continue;
                    }
                    row_width += gap_before + req.x;
                    row_height = amal::max(row_height, req.y);
                    continue;
                }

                if (row_height > 0.0f)
                {
                    const f32 gap_before = inline_spacing_x;
                    if (!wrap_enabled || row_width + gap_before + req.x <= wrap_width)
                    {
                        row_width += gap_before + req.x;
                        row_height = amal::max(row_height, req.y);
                        max_width = amal::max(max_width, row_width);
                        total_height += row_height;
                        row_width = 0.0f;
                        row_height = 0.0f;
                        continue;
                    }

                    max_width = amal::max(max_width, row_width);
                    total_height += row_height;
                    row_width = 0.0f;
                    row_height = 0.0f;
                }
                // Fill consumes spare width without hiding the child's measured minimum.
                const f32 child_width = wrap_enabled && child->width_fill() ? amal::max(wrap_width, req.x) : req.x;
                max_width = amal::max(max_width, child_width);
                total_height += req.y;
            }
            if (row_height > 0.0f)
            {
                max_width = amal::max(max_width, row_width);
                total_height += row_height;
            }
            return {max_width, total_height};
        }

        static void align_inline_row_vertical(const acul::vector<class widget *> &children,
                                              const acul::vector<child_layout_flags> &layouts, size_t row_start,
                                              size_t row_end, f32 row_height)
        {
            for (size_t row_i = row_start; row_i < row_end; ++row_i)
            {
                auto *row_child = children[row_i];
                if (!row_child) continue;
                if (!row_child->visible()) continue;
                const child_layout_flags layout = row_i < layouts.size() ? layouts[row_i] : child_layout_flags::none;
                if (!is_top_layout(layout) && !is_center_layout(layout) && !is_bottom_layout(layout)) continue;
                const f32 child_h = amal::max(amal::max(row_child->required_size().y, row_child->size().y), 0.0f);
                f32 delta_y = 0.0f;
                if (is_center_layout(layout)) delta_y = amal::floor((row_height - child_h) * 0.5f);
                else if (is_bottom_layout(layout)) delta_y = amal::max(row_height - child_h, 0.0f);
                if (delta_y <= 0.0f) continue;
                row_child->translate({0.0f, delta_y});
            }
        }

        static f32 inline_row_overflow(const acul::vector<class widget *> &children,
                                       const acul::vector<child_layout_flags> &layouts, size_t row_start,
                                       size_t row_end, f32 available_width, f32 inline_spacing_x)
        {
            f32 required_width = 0.0f;
            size_t child_count = 0u;
            for (size_t i = row_start; i < row_end; ++i)
            {
                auto *child = children[i];
                const child_layout_flags layout = i < layouts.size() ? layouts[i] : child_layout_flags::none;
                if (!child || !child->visible()) continue;
                const bool terminal_child = i + 1u == row_end && !is_inline_layout(layout);
                if (!is_inline_layout(layout) && !terminal_child) continue;
                if (!child->width_fill()) required_width += amal::max(child->required_size().x, 0.0f);
                ++child_count;
            }
            if (child_count > 1u) required_width += inline_spacing_x * static_cast<f32>(child_count - 1u);
            return amal::max(required_width - available_width, 0.0f);
        }

        static void layout_inline_row(widget *layout_owner, const acul::vector<class widget *> &children,
                                      const acul::vector<child_layout_flags> &layouts, size_t row_start, size_t row_end,
                                      const amal::rect &content_rect, const amal::vec2 &row_pos, f32 inline_spacing_x,
                                      f32 fill_available_width, f32 &row_height)
        {
            const f32 available_width = content_rect.size.x;
            const f32 available_height = content_rect.offset.y + content_rect.size.y - row_pos.y;
            f32 left_x = row_pos.x;
            f32 right_x = row_pos.x + available_width +
                          inline_row_overflow(children, layouts, row_start, row_end, available_width, inline_spacing_x);
            row_height = 0.0f;

            for (size_t i = row_end; i > row_start; --i)
            {
                const size_t index = i - 1u;
                auto *child = children[index];
                if (!child || !child->visible()) continue;
                const child_layout_flags layout = index < layouts.size() ? layouts[index] : child_layout_flags::none;
                const bool terminal_child = index + 1u == row_end && !is_inline_layout(layout);
                if ((!is_inline_layout(layout) && !terminal_child) || !is_right_layout(layout)) continue;
                const amal::vec2 req = child->required_size();
                const auto resolved =
                    resolve_child_layout_size(child, req, right_x - left_x, available_height, fill_available_width);
                right_x -= resolved.occupied_size.x;
                child->set_position({right_x, row_pos.y});
                child->set_layout_size(resolved.layout_size);
                child->update_layout(true);
                row_height = amal::max(row_height, child->required_size().y);
                right_x -= inline_spacing_x;
            }

            for (size_t i = row_start; i < row_end; ++i)
            {
                auto *child = children[i];
                if (!child || !child->visible()) continue;
                const child_layout_flags layout = i < layouts.size() ? layouts[i] : child_layout_flags::none;
                const bool terminal_child = i + 1u == row_end && !is_inline_layout(layout);
                if ((!is_inline_layout(layout) && !terminal_child) || is_right_layout(layout)) continue;
                const amal::vec2 req = child->required_size();
                const auto resolved =
                    resolve_child_layout_size(child, req, right_x - left_x, available_height, fill_available_width);
                child->set_position({left_x, row_pos.y});
                child->set_layout_size(resolved.layout_size);
                child->update_layout(true);
                row_height = amal::max(row_height, child->required_size().y);
                left_x += resolved.occupied_size.x + inline_spacing_x;
            }

            align_inline_row_vertical(children, layouts, row_start, row_end, row_height);
        }

        void layout_child_widgets(widget *layout_owner, const acul::vector<class widget *> &children,
                                  const acul::vector<child_layout_flags> &layouts, const amal::rect &content_rect,
                                  f32 inline_spacing_x, f32 fill_available_width)
        {
            ACUL_ASSERT(layout_owner && "layout owner is null");
            const amal::vec2 content_pos = content_rect.offset;
            const f32 available_width = content_rect.size.x;
            amal::vec2 cursor = content_rect.offset;
            size_t inline_row_start = 0;
            bool inline_row_active = false;

            const auto flush_inline_row = [&](size_t row_end, amal::vec2 &cursor_ref, bool &active, size_t &start) {
                if (!active) return;
                f32 row_height = 0.0f;
                layout_inline_row(layout_owner, children, layouts, start, row_end, content_rect, cursor_ref,
                                  inline_spacing_x, fill_available_width, row_height);
                cursor_ref = {content_pos.x, cursor_ref.y + row_height};
                active = false;
                start = row_end;
            };

            for (size_t i = 0; i < children.size(); ++i)
            {
                auto *child = children[i];
                if (!child) continue;
                if (!child->visible()) continue;
                const child_layout_flags layout = i < layouts.size() ? layouts[i] : child_layout_flags::none;
                if (is_inline_layout(layout))
                {
                    if (!inline_row_active)
                    {
                        inline_row_start = i;
                        inline_row_active = true;
                    }
                    continue;
                }

                if (inline_row_active)
                {
                    flush_inline_row(i + 1u, cursor, inline_row_active, inline_row_start);
                    continue;
                }
                const amal::vec2 req = child->required_size();
                const f32 available_height = content_pos.y + content_rect.size.y - cursor.y;
                const auto resolved =
                    resolve_child_layout_size(child, req, available_width, available_height, fill_available_width);
                f32 child_x = cursor.x;
                f32 child_y = cursor.y;
                if (is_right_layout(layout))
                    child_x = content_pos.x + amal::max(available_width - resolved.occupied_size.x, 0.0f);
                else if (is_hcenter_layout(layout))
                    child_x =
                        content_pos.x + amal::floor(amal::max(available_width - resolved.occupied_size.x, 0.0f) * 0.5f);
                if (is_center_layout(layout))
                    child_y =
                        cursor.y + amal::floor(amal::max(available_height - resolved.occupied_size.y, 0.0f) * 0.5f);
                else if (is_bottom_layout(layout))
                    child_y = cursor.y + amal::max(available_height - resolved.occupied_size.y, 0.0f);
                child->set_position({child_x, child_y});
                child->set_layout_size(resolved.layout_size);
                child->update_layout(true);
                cursor = {content_pos.x, child_y + child->required_size().y};
            }

            flush_inline_row(children.size(), cursor, inline_row_active, inline_row_start);
        }

        void layout_child_widgets(widget *layout_owner, const acul::vector<class widget *> &children,
                                  const acul::vector<child_layout_flags> &layouts, const amal::rect &content_rect,
                                  f32 inline_spacing_x)
        {
            layout_child_widgets(layout_owner, children, layouts, content_rect, inline_spacing_x, content_rect.size.x);
        }

        static void update_child_layout_bounds(widget *child, const amal::rect &bounds)
        {
            if (!child) return;
            child->set_position(bounds.offset);
            child->set_layout_size(bounds.size);
            child->update_layout(true);
        }

        static void fast_update_inline_row(const acul::vector<class widget *> &children,
                                           const acul::vector<child_layout_flags> &layouts, size_t row_start,
                                           size_t row_end, const amal::rect &content_rect, const amal::vec2 &row_pos,
                                           f32 inline_spacing_x, f32 fill_available_width, f32 &row_height)
        {
            const f32 available_width = content_rect.size.x;
            const f32 available_height = content_rect.offset.y + content_rect.size.y - row_pos.y;
            f32 left_x = row_pos.x;
            f32 right_x = row_pos.x + available_width +
                          inline_row_overflow(children, layouts, row_start, row_end, available_width, inline_spacing_x);
            row_height = 0.0f;

            for (size_t i = row_end; i > row_start; --i)
            {
                const size_t index = i - 1u;
                auto *child = children[index];
                if (!child || !child->visible()) continue;
                const child_layout_flags layout = index < layouts.size() ? layouts[index] : child_layout_flags::none;
                const bool terminal_child = index + 1u == row_end && !is_inline_layout(layout);
                if ((!is_inline_layout(layout) && !terminal_child) || !is_right_layout(layout)) continue;
                const amal::vec2 req = child->required_size();
                const auto resolved =
                    resolve_child_layout_size(child, req, right_x - left_x, available_height, fill_available_width);
                right_x -= resolved.occupied_size.x;
                update_child_layout_bounds(child, {{right_x, row_pos.y}, resolved.layout_size});
                row_height = amal::max(row_height, req.y);
                right_x -= inline_spacing_x;
            }

            for (size_t i = row_start; i < row_end; ++i)
            {
                auto *child = children[i];
                if (!child || !child->visible()) continue;
                const child_layout_flags layout = i < layouts.size() ? layouts[i] : child_layout_flags::none;
                const bool terminal_child = i + 1u == row_end && !is_inline_layout(layout);
                if ((!is_inline_layout(layout) && !terminal_child) || is_right_layout(layout)) continue;
                const amal::vec2 req = child->required_size();
                const auto resolved =
                    resolve_child_layout_size(child, req, right_x - left_x, available_height, fill_available_width);
                update_child_layout_bounds(child, {{left_x, row_pos.y}, resolved.layout_size});
                row_height = amal::max(row_height, req.y);
                left_x += resolved.occupied_size.x + inline_spacing_x;
            }

            align_inline_row_vertical(children, layouts, row_start, row_end, row_height);
        }

        static void layout_child_widgets_fast_update(const acul::vector<class widget *> &children,
                                                     const acul::vector<child_layout_flags> &layouts,
                                                     const amal::rect &content_rect, f32 inline_spacing_x,
                                                     f32 fill_available_width)
        {
            const amal::vec2 content_pos = content_rect.offset;
            const f32 available_width = content_rect.size.x;
            amal::vec2 cursor = content_rect.offset;
            size_t inline_row_start = 0;
            bool inline_row_active = false;

            const auto flush_inline_row = [&](size_t row_end, amal::vec2 &cursor_ref, bool &active, size_t &start) {
                if (!active) return;
                f32 row_height = 0.0f;
                fast_update_inline_row(children, layouts, start, row_end, content_rect, cursor_ref, inline_spacing_x,
                                       fill_available_width, row_height);
                cursor_ref = {content_pos.x, cursor_ref.y + row_height};
                active = false;
                start = row_end;
            };

            for (size_t i = 0; i < children.size(); ++i)
            {
                auto *child = children[i];
                if (!child) continue;
                if (!child->visible()) continue;
                const child_layout_flags layout = i < layouts.size() ? layouts[i] : child_layout_flags::none;
                if (is_inline_layout(layout))
                {
                    if (!inline_row_active)
                    {
                        inline_row_start = i;
                        inline_row_active = true;
                    }
                    continue;
                }

                if (inline_row_active)
                {
                    flush_inline_row(i + 1u, cursor, inline_row_active, inline_row_start);
                    continue;
                }
                const amal::vec2 req = child->required_size();
                const f32 available_height = content_pos.y + content_rect.size.y - cursor.y;
                const auto resolved =
                    resolve_child_layout_size(child, req, available_width, available_height, fill_available_width);
                f32 child_x = cursor.x;
                f32 child_y = cursor.y;
                if (is_right_layout(layout))
                    child_x = content_pos.x + amal::max(available_width - resolved.occupied_size.x, 0.0f);
                else if (is_hcenter_layout(layout))
                    child_x =
                        content_pos.x + amal::floor(amal::max(available_width - resolved.occupied_size.x, 0.0f) * 0.5f);
                if (is_center_layout(layout))
                    child_y =
                        cursor.y + amal::floor(amal::max(available_height - resolved.occupied_size.y, 0.0f) * 0.5f);
                else if (is_bottom_layout(layout))
                    child_y = cursor.y + amal::max(available_height - resolved.occupied_size.y, 0.0f);
                update_child_layout_bounds(child, {{child_x, child_y}, resolved.layout_size});
                cursor = {content_pos.x, child_y + req.y};
            }

            flush_inline_row(children.size(), cursor, inline_row_active, inline_row_start);
        }

        static void collect_layer_children(const acul::vector<class widget *> &children,
                                           const acul::vector<child_layout_flags> &layouts, depth_zone layer,
                                           acul::vector<class widget *> &out_children,
                                           acul::vector<child_layout_flags> &out_layouts)
        {
            out_children.clear();
            out_layouts.clear();
            for (size_t i = 0u; i < children.size(); ++i)
            {
                auto *child = children[i];
                if (!child || child->depth_zone() != layer) continue;
                out_children.push_back(child);
                out_layouts.push_back(i < layouts.size() ? layouts[i] : default_child_layout_flags());
            }
        }

        static amal::vec2 compute_layer_children_required_size(const acul::vector<class widget *> &children,
                                                               const acul::vector<child_layout_flags> &layouts,
                                                               depth_zone layer, f32 inline_spacing_x, f32 wrap_width,
                                                               bool refresh_min_size)
        {
            acul::vector<class widget *> layer_children;
            acul::vector<child_layout_flags> layer_layouts;
            collect_layer_children(children, layouts, layer, layer_children, layer_layouts);
            return compute_children_layout_required_size(layer_children, layer_layouts, inline_spacing_x, wrap_width,
                                                         refresh_min_size);
        }

        static void layout_layer_children(widget *layout_owner, const acul::vector<class widget *> &children,
                                          const acul::vector<child_layout_flags> &layouts, depth_zone layer,
                                          const amal::rect &content_rect, f32 inline_spacing_x,
                                          f32 fill_available_width)
        {
            acul::vector<class widget *> layer_children;
            acul::vector<child_layout_flags> layer_layouts;
            collect_layer_children(children, layouts, layer, layer_children, layer_layouts);
            // the owning block measured this subtree before arrange. keep propagating the
            // min_size_known contract instead of starting a second recursive measure pass.
            layout_child_widgets(layout_owner, layer_children, layer_layouts, content_rect, inline_spacing_x,
                                 fill_available_width);
        }

        static void layout_layer_children_fast_update(const acul::vector<class widget *> &children,
                                                      const acul::vector<child_layout_flags> &layouts, depth_zone layer,
                                                      const amal::rect &content_rect, f32 inline_spacing_x,
                                                      f32 fill_available_width)
        {
            acul::vector<class widget *> layer_children;
            acul::vector<child_layout_flags> layer_layouts;
            collect_layer_children(children, layouts, layer, layer_children, layer_layouts);
            layout_child_widgets_fast_update(layer_children, layer_layouts, content_rect, inline_spacing_x,
                                             fill_available_width);
        }
    } // namespace detail

    static inline amal::vec4 sum_padding(const amal::vec4 &left, const amal::vec4 &right)
    {
        return {left.x + right.x, left.y + right.y, left.z + right.z, left.w + right.w};
    }

    f32 block::resolved_inline_spacing() const { return amal::max(_inline_spacing, 0.0f); }

    void block::erase_children(size_t first, size_t count)
    {
        if (first >= children.size() || count == 0u) return;
        const size_t last = first + amal::min(count, children.size() - first);
        invalidate_layout_measure();
        for (size_t i = first; i < last; ++i)
        {
            auto *child = children[i];
            if (!child) continue;
            if (child->attached())
            {
                child->on_detach();
                child->invalidate_draw_commands(draw_reason_flags::external);
            }
            child->set_parent(nullptr);
            child->set_focus_parent(nullptr);
            acul::release(child);
        }
        children.erase(children.begin() + first, children.begin() + last);
        _explicit_child_layouts.erase(_explicit_child_layouts.begin() + first, _explicit_child_layouts.begin() + last);
        _child_layouts.erase(_child_layouts.begin() + first, _child_layouts.begin() + last);
        request_children_update();
    }

    void block::add_child(widget *child, child_layout_flags layout)
    {
        add_child_to_layer(child, layout, depth_zone::work);
    }

    void block::add_children(const acul::vector<class widget *> &new_children,
                             const acul::vector<child_layout_flags> &layouts)
    {
        ACUL_ENSURE((layouts.empty() || layouts.size() == new_children.size()) && "child layout count mismatch");
        if (new_children.empty()) return;

        acul::vector<child_layout_flags> explicit_layouts;
        explicit_layouts.reserve(new_children.size());
        for (size_t i = 0u; i < new_children.size(); ++i)
            explicit_layouts.push_back(layouts.empty() ? default_child_layout_flags() : layouts[i]);

        bool inserted = false;
        size_t first = 0u;
        for (size_t end = 0u; end <= new_children.size(); ++end)
        {
            if (end != new_children.size() && new_children[end]) continue;
            if (first != end)
            {
                for (size_t i = first; i < end; ++i)
                {
                    auto *child = new_children[i];
                    child->set_depth_zone(depth_zone::work);
                    child->set_parent(this);
                    child->set_focus_parent(parent() && id() == parent()->id() ? parent() : this);
                    child->update_style_invalidated();
                }
                children.insert(children.end(), new_children.begin() + first, new_children.begin() + end);
                _explicit_child_layouts.insert(_explicit_child_layouts.end(), explicit_layouts.begin() + first,
                                               explicit_layouts.begin() + end);
                for (size_t i = first; i < end; ++i)
                    _child_layouts.push_back(merge_child_layout_flags(_content_layout, explicit_layouts[i]));
                inserted = true;
            }
            first = end + 1u;
        }

        if (!inserted) return;
        invalidate_layout_measure();
        request_children_update();
    }

    void block::add_child_to_background(widget *child, child_layout_flags layout)
    {
        add_child_to_layer(child, layout, depth_zone::background);
    }

    void block::add_child_to_foreground(widget *child, child_layout_flags layout)
    {
        add_child_to_layer(child, layout, depth_zone::foreground);
    }

    void block::add_child_to_layer(widget *child, child_layout_flags layout, auik::depth_zone layer)
    {
        ACUL_ASSERT(child && "child is null");
        child->set_depth_zone(layer);
        child->set_parent(this);
        child->set_focus_parent(parent() && id() == parent()->id() ? parent() : this);
        child->update_style_invalidated();
        children.push_back(child);
        _explicit_child_layouts.push_back(layout);
        _child_layouts.push_back(merge_child_layout_flags(_content_layout, layout));
        invalidate_layout_measure();
        request_children_update();
    }

    void block::set_child_layout(size_t index, child_layout_flags layout)
    {
        ACUL_ENSURE(index < _child_layouts.size() && "child index out of range");
        ACUL_ENSURE(index < _explicit_child_layouts.size() && "child explicit layout index out of range");
        _explicit_child_layouts[index] = layout;
        refresh_child_layout(index);
    }

    bool block::has_explicit_width() const { return !size_fit(_explicit_size.x); }

    bool block::has_explicit_height() const { return !size_fit(_explicit_size.y); }

    f32 block::resolved_explicit_width() const { return _explicit_size.x; }

    f32 block::resolved_explicit_height() const { return _explicit_size.y; }

    void block::refresh_child_layout(size_t index)
    {
        if (index >= children.size() || index >= _explicit_child_layouts.size() || index >= _child_layouts.size())
            return;
        _child_layouts[index] = merge_child_layout_flags(_content_layout, _explicit_child_layouts[index]);
    }

    void block::refresh_child_layouts()
    {
        for (size_t child_i = 0u; child_i < children.size(); ++child_i) refresh_child_layout(child_i);
    }

    void block::set_width(f32 value)
    {
        _explicit_size.x = (size_fit(value) || size_fill(value)) ? value : amal::max(value, 0.0f);
        widget::set_size({_explicit_size.x, style_size().y});
    }

    void block::set_height(f32 value)
    {
        _explicit_size.y = (size_fit(value) || size_fill(value)) ? value : amal::max(value, 0.0f);
        widget::set_size({style_size().x, _explicit_size.y});
    }

    void block::set_size(const amal::vec2 &value)
    {
        _explicit_size.x = (size_fit(value.x) || size_fill(value.x)) ? value.x : amal::max(value.x, 0.0f);
        _explicit_size.y = (size_fit(value.y) || size_fill(value.y)) ? value.y : amal::max(value.y, 0.0f);
        widget::set_size(_explicit_size);
    }

    style_update_flags block::update_style()
    {
        style_update_flags out = style_update_flags::none;
        for (size_t child_i = 0u; child_i < children.size(); ++child_i)
        {
            auto *child = children[child_i];
            if (!child || !child->visible()) continue;
            out |= child->update_style_invalidated();
            refresh_child_layout(child_i);
        }
        return out;
    }

    amal::vec2 block::compute_content_min_size()
    {
        return detail::compute_layer_children_required_size(children, _child_layouts, depth_zone::work,
                                                            resolved_inline_spacing(), 0.0f, true);
    }

    void block::layout_children(const amal::rect &content_rect)
    {
        detail::layout_layer_children(this, children, _child_layouts, depth_zone::background, content_rect,
                                      resolved_inline_spacing(), content_rect.size.x);
        detail::layout_layer_children(this, children, _child_layouts, depth_zone::work, content_rect,
                                      resolved_inline_spacing(), content_rect.size.x);
        detail::layout_layer_children(this, children, _child_layouts, depth_zone::foreground, content_rect,
                                      resolved_inline_spacing(), content_rect.size.x);
    }

    void block::update_layout_min_size_force() { update_layout_min_size_with(zero_vec4(), zero_vec4()); }

    void block::update_layout_min_size_with(const amal::vec4 &margin, const amal::vec4 &padding)
    {
        // overlay layers do not contribute to the block's required size, but their own
        // measurements must still be current before arrange. otherwise a child that has
        // just become visible is aligned using its stale (usually zero) required size.
        (void)detail::compute_layer_children_required_size(children, _child_layouts, depth_zone::background,
                                                           resolved_inline_spacing(), 0.0f, true);
        (void)detail::compute_layer_children_required_size(children, _child_layouts, depth_zone::foreground,
                                                           resolved_inline_spacing(), 0.0f, true);
        const amal::vec2 content_required = compute_content_min_size();
        amal::vec2 required{margin.x + margin.z + padding.x + padding.z + content_required.x,
                            margin.y + margin.w + padding.y + padding.w + content_required.y};
        const f32 fixed_width = size_concrete(resolved_explicit_width())
                                    ? resolved_explicit_width()
                                    : (width_fixed() ? style_size().x : AUIK_SIZE_X_FIT);
        const f32 fixed_height = size_concrete(resolved_explicit_height())
                                     ? resolved_explicit_height()
                                     : (height_fixed() ? style_size().y : AUIK_SIZE_Y_FIT);
        if (size_concrete(fixed_width)) required.x = amal::max(fixed_width, 0.0f) + margin.x + margin.z;
        if (size_concrete(fixed_height)) required.y = amal::max(fixed_height, 0.0f) + margin.y + margin.w;
        set_required_size(required);
    }

    void block::update_layout(bool min_size_known) { update_layout_with(min_size_known, zero_vec4(), zero_vec4()); }

    void block::update_layout_with(bool min_size_known, const amal::vec4 &margin, const amal::vec4 &padding)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_with(margin, padding);

        if (detail::is_fast_layout_update() && !fixed())
        {
            widget::update_layout(true);
            set_clip_id(content_clip_id());
            const amal::rect content_rect{position(), size()};
            detail::layout_layer_children_fast_update(children, _child_layouts, depth_zone::background, content_rect,
                                                      resolved_inline_spacing(), size().x);
            detail::layout_layer_children_fast_update(children, _child_layouts, depth_zone::work, content_rect,
                                                      resolved_inline_spacing(), size().x);
            detail::layout_layer_children_fast_update(children, _child_layouts, depth_zone::foreground, content_rect,
                                                      resolved_inline_spacing(), size().x);
            return;
        }

        const amal::vec2 layout_origin = position();
        const amal::vec2 inner_required = {amal::max(required_size().x - margin.x - margin.z, 0.0f),
                                           amal::max(required_size().y - margin.y - margin.w, 0.0f)};
        amal::vec2 inner_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                                 amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (size_concrete(resolved_explicit_width())) inner_size.x = amal::max(resolved_explicit_width(), 0.0f);
        else if (inner_size.x <= 0.0f) inner_size.x = inner_required.x;
        if (size_concrete(resolved_explicit_height())) inner_size.y = amal::max(resolved_explicit_height(), 0.0f);
        else if (inner_size.y <= 0.0f) inner_size.y = inner_required.y;

        set_position({layout_origin.x + margin.x, layout_origin.y + margin.y});
        widget::set_layout_size(inner_size);
        widget::update_layout(true);
        set_clip_id(content_clip_id());

        const amal::vec2 content_pos = position() + amal::vec2{padding.x, padding.y};
        const amal::vec2 content_size = {amal::max(size().x - padding.x - padding.z, 0.0f),
                                         amal::max(size().y - padding.y - padding.w, 0.0f)};
        layout_children({content_pos, content_size});
    }

    void block::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        for (auto *child : children)
        {
            if (!child) continue;
            child->translate(delta);
        }
    }

    void block::reset_clip_rect_records()
    {
        widget::reset_clip_rect_records();
        for (auto *child : children)
        {
            if (!child) continue;
            child->reset_clip_rect_records();
        }
    }

    void block::rebuild_clip_rects()
    {
        set_clip_id(content_clip_id());
        for (auto *child : children)
        {
            if (!child || !child->visible()) continue;
            child->rebuild_clip_rects();
        }
    }

    void block::reset_draw_records()
    {
        widget::reset_draw_records();
        for (auto *child : children)
        {
            if (!child) continue;
            child->reset_external_draw_cull_state();
            child->reset_draw_records();
        }
    }

    void block::invalidate_style()
    {
        widget::invalidate_style();
        for (auto *child : children)
            if (child) child->invalidate_style();
    }

    bool block::update_locale()
    {
        bool changed = widget::update_locale();
        for (auto *child : children)
            if (child) changed |= child->update_locale();
        return changed;
    }

    u32 block::depth_requirement() const
    {
        u32 requirement = 1u;
        auto add_layer = [&](auik::depth_zone layer) {
            for (size_t i = 0u; i < children.size(); ++i)
            {
                auto *child = children[i];
                if (!child || child->depth_zone() != layer || !child->visible()) continue;
                requirement += amal::max(child->depth_requirement(), 1u);
            }
        };
        add_layer(depth_zone::background);
        add_layer(depth_zone::work);
        add_layer(depth_zone::foreground);
        return requirement;
    }

    void block::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        detail::depth_cursor cursor(this->depth_range(), depth_requirement());
        cursor.next(1u);
        auto update_layer = [&](auik::depth_zone layer) {
            for (size_t i = 0u; i < children.size(); ++i)
            {
                auto *child = children[i];
                if (!child || !child->visible()) continue;
                if (child->depth_zone() != layer) continue;
                child->update_depth(cursor.next(depth_requirement_of(child)));
            }
        };
        update_layer(depth_zone::background);
        update_layer(depth_zone::work);
        update_layer(depth_zone::foreground);
    }

    void block::back_hit_depth()
    {
        widget::back_hit_depth();
        for (auto *child : children)
            if (child) child->back_hit_depth();
    }

    void block::restore_hit_depth()
    {
        widget::restore_hit_depth();
        for (auto *child : children)
            if (child) child->restore_hit_depth();
    }

    void block::draw(draw_ctx &ctx)
    {
        if (!visible() && !(ctx.reason & draw_reason_flags::invalidate)) return;
        const amal::vec4 content_clip = detail::child_culling_rect(*this, ctx);
        auto draw_layer = [&](auik::depth_zone layer) {
            for (size_t i = 0u; i < children.size(); ++i)
            {
                auto *child = children[i];
                if (!child || (!child->visible() && !(ctx.reason & draw_reason_flags::invalidate))) continue;
                if (child->depth_zone() != layer) continue;
                detail::draw_child_in_clip(child, ctx, content_clip);
            }
        };
        draw_layer(depth_zone::background);
        draw_layer(depth_zone::work);
        draw_layer(depth_zone::foreground);
    }

    void block::on_attach()
    {
        widget::on_attach();
        for (auto *child : children)
            if (child && !child->attached() && (child->widget_flags & widget_flags::attachable)) child->on_attach();
    }

    void block::on_detach()
    {
        for (auto *child : children)
            if (child && child->attached()) child->on_detach();
        widget::on_detach();
    }

    void block::add_state_flags_inherit(widget_state_flags flags)
    {
        widget::add_state_flags_inherit(flags);
        if ((flags & widget_state_flags::visible) && !visible()) flags &= ~widget_state_flags::visible;
        for (auto *child : children)
            if (child) child->add_state_flags_inherit(flags);
    }

    void block::remove_state_flags_inherit(widget_state_flags flags)
    {
        widget::remove_state_flags_inherit(flags);
        for (auto *child : children)
            if (child) child->remove_state_flags_inherit(flags);
    }

    void detail::scrollable_block::add_state_flags_inherit(widget_state_flags flags)
    {
        block::add_state_flags_inherit(flags);
        if ((flags & widget_state_flags::visible) && !visible()) flags &= ~widget_state_flags::visible;
        if (_scroll.scrollbar_x) _scroll.scrollbar_x->add_state_flags_inherit(flags);
        if (_scroll.scrollbar_y) _scroll.scrollbar_y->add_state_flags_inherit(flags);
    }

    void detail::scrollable_block::remove_state_flags_inherit(widget_state_flags flags)
    {
        block::remove_state_flags_inherit(flags);
        if (_scroll.scrollbar_x) _scroll.scrollbar_x->remove_state_flags_inherit(flags);
        if (_scroll.scrollbar_y) _scroll.scrollbar_y->remove_state_flags_inherit(flags);
    }

    bool block::request_children_update()
    {
        if (!attached()) return false;
        return add_render_command(
            [this]() {
                if (!attached()) return;
                for (auto *child : children)
                    if (child && !child->attached() && (child->widget_flags & widget_flags::attachable))
                        child->on_attach();

                // A pending full pass lays out the root first, including its clip records.
                widget *layout_target = resolve_parent_layout_update_target(this);
                if (!layout_target) layout_target = this;
                // newly attached children need their assigned depth even when layout
                // is deferred until the root has valid clip records.
                layout_target->update_depth(layout_target->depth_range());
                if ((detail::get_context().dirty_flags & dirty_flags::layout) && layout_target->clip_id() == 0xFFFFu)
                    return;
                layout_target->update_layout(false);
                layout_target->update_draw_commands(draw_reason_flags::layout);
                detail::get_context().dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
            },
            true);
    }

    void block::on_change(change_event &event)
    {
        if (event.target == id() && request_children_update()) event.prevent_default();
    }

    detail::scrollable_block::scrollable_block(u32 id, struct widget_flags widget_flags, u32 tag_id)
        : block(id, widget_flags, tag_id)
    {
        _scroll.widget = this;
        _scroll.on_scroll_to = scroll_to_callback;
    }

    void detail::scrollable_block::scroll_to_callback(scroll_data &data, amal::axis axis)
    {
        (void)axis;
        auto *self = static_cast<scrollable_block *>(data.widget);
        if (!self) return;
        self->request_scroll_layout_update(draw_reason_flags::layout);
    }

    draw_block::draw_block(u32 id, struct widget_flags widget_flags, u32 tag_id)
        : detail::scrollable_block(id, widget_flags, tag_id), _bg_rect(detail::make_rect_data(id, tag_id))
    {
    }

    detail::scrollable_block::~scrollable_block()
    {
        release_scrollbar(_scroll.scrollbar_x);
        release_scrollbar(_scroll.scrollbar_y);
    }

    void detail::scrollable_block::ensure_scrollbars()
    {
        const auto overflow = scroll_overflow();
        if (overflow.x == overflow_mode::auto_ || overflow.x == overflow_mode::scroll)
            ensure_styled_scrollbar(_scroll.scrollbar_x, this, &_scroll, amal::axis::x,
                                    _scroll.scrollbar_track_style_tag, _scroll.scrollbar_thumb_style_tag);
        if (overflow.y == overflow_mode::auto_ || overflow.y == overflow_mode::scroll)
            ensure_styled_scrollbar(_scroll.scrollbar_y, this, &_scroll, amal::axis::y,
                                    _scroll.scrollbar_track_style_tag, _scroll.scrollbar_thumb_style_tag);
        if (_scroll.scrollbar_x)
        {
            _scroll.scrollbar_x->set_clip_id(clip_id());
            _scroll.scrollbar_x->update_style_invalidated();
        }
        if (_scroll.scrollbar_y)
        {
            _scroll.scrollbar_y->set_clip_id(clip_id());
            _scroll.scrollbar_y->update_style_invalidated();
        }
    }

    void draw_block::set_style_tag(u32 tag_id)
    {
        if (_style_tag_id == tag_id) return;
        _style_tag_id = tag_id;
        _style = {theme::STYLE_ID_INVALID, tag_id};
    }

    const style *draw_block::draw_style() const
    {
        auto *theme = get_theme();
        const u32 parent_id = parent() ? parent()->id() : 0u;
        const style_id style_id = _style.id != theme::STYLE_ID_INVALID && _style.tag_id == _style_tag_id
                                      ? _style.id
                                      : theme->get_resolved_style(_style_tag_id, id(), parent_id, style_state());
        if (style_id == theme::STYLE_ID_INVALID) return nullptr;
        return &theme->get_style(style_id);
    }

    style_extra_overflow detail::scrollable_block::scroll_overflow() const
    {
        if (_scroll.style_id == theme::STYLE_ID_INVALID) return {};
        const auto *overflow = get_theme()->get_style(_scroll.style_id).overflow_settings();
        return overflow ? *overflow : style_extra_overflow{};
    }

    amal::vec4 draw_block::draw_margin() const
    {
        const auto *style = draw_style();
        return style ? style->margin() : zero_vec4();
    }

    amal::vec4 draw_block::draw_padding() const
    {
        const auto *style = draw_style();
        return style ? style->padding() : zero_vec4();
    }

    f32 draw_block::resolved_inline_spacing() const
    {
        const auto *style = draw_style();
        return style ? amal::max(style->inline_spacing(), 0.0f) : block::resolved_inline_spacing();
    }

    void draw_block::sync_draw_bounds()
    {
        _bg_rect.id = rect().id;
        _bg_rect.bounds = bounds();
        _bg_rect.clip_id = clip_id();
    }

    void detail::scrollable_block::set_scrollbar_style_tag(u32 track_tag_id)
    {
        set_scrollbar_style_tags(track_tag_id, scrollbar_thumb_style_for_track(track_tag_id));
    }

    void detail::scrollable_block::set_scrollbar_style_tags(u32 track_tag_id, u32 thumb_tag_id)
    {
        if (_scroll.scrollbar_track_style_tag == track_tag_id && _scroll.scrollbar_thumb_style_tag == thumb_tag_id)
            return;
        _scroll.scrollbar_track_style_tag = track_tag_id;
        _scroll.scrollbar_thumb_style_tag = thumb_tag_id;
        release_scrollbar(_scroll.scrollbar_x);
        release_scrollbar(_scroll.scrollbar_y);
    }

    void detail::scrollable_block::update_layout_min_size_force()
    {
        update_scroll_layout_min_size(zero_vec4(), _scroll.content_padding, {0.0f, 0.0f});
    }

    void detail::scrollable_block::update_scroll_layout_min_size(const amal::vec4 &margin,
                                                                 const amal::vec4 &base_padding,
                                                                 const amal::vec2 &style_min)
    {
        const auto overflow = scroll_overflow();
        amal::vec4 padding = base_padding;
        ensure_scrollbars();
        if (overflow.y == overflow_mode::scroll && _scroll.scrollbar_y)
            padding.z += scrollbar_reserved_thickness(_scroll.scrollbar_y);
        if (overflow.x == overflow_mode::scroll && _scroll.scrollbar_x)
            padding.w += scrollbar_reserved_thickness(_scroll.scrollbar_x);
        update_layout_min_size_with(margin, padding);
        auto required = required_size();
        required.x = amal::max(required.x, style_min.x + margin.x + margin.z);
        required.y = amal::max(required.y, style_min.y + margin.y + margin.w);

        // A stretched box with local overflow handling consumes the size assigned by its parent.
        // its content remains available to the scrollbar, but does not enlarge the parent on that axis.
        if (width_fill() && overflow.x != overflow_mode::visible) required.x = style_min.x + margin.x + margin.z;
        if (height_fill() && overflow.y != overflow_mode::visible) required.y = style_min.y + margin.y + margin.w;
        set_required_size(required);
    }

    void draw_block::update_layout_min_size_force()
    {
        const auto *style = draw_style();
        const amal::vec2 style_min =
            style ? amal::vec2{amal::max(style->min_width(), 0.0f), amal::max(style->min_height(), 0.0f)}
                  : amal::vec2{0.0f, 0.0f};
        update_scroll_layout_min_size(draw_margin(), sum_padding(draw_padding(), content_padding()), style_min);
    }

    void detail::scrollable_block::update_scroll_clip(const amal::vec2 &content_pos, const amal::vec2 &view_size)
    {
        const amal::vec4 own_clip = clip_id() != 0xFFFFu
                                        ? clip_rect(clip_id())
                                        : (parent() ? parent()->content_clip_rect() : get_main_viewport_rect());
        const auto overflow = scroll_overflow();
        amal::vec4 clip =
            _scroll.clip_rect_overridden
                ? _scroll.clip_rect_override
                : detail::intersect_rects(own_clip, {content_pos.x, content_pos.y, view_size.x, view_size.y});
        if (!_scroll.clip_rect_overridden && overflow.x == overflow_mode::visible)
        {
            clip.x = own_clip.x;
            clip.z = own_clip.z;
        }
        if (!_scroll.clip_rect_overridden && overflow.y == overflow_mode::visible)
        {
            clip.y = own_clip.y;
            clip.w = own_clip.w;
        }
        if (_scroll.content_clip_id == 0xFFFFu) _scroll.content_clip_id = push_clip_rect(clip);
        else update_clip_rect(_scroll.content_clip_id, clip);
        for (auto *child : children)
            if (child) child->set_clip_id(_scroll.content_clip_id);
    }

    void detail::scrollable_block::override_content_clip_rect(const amal::vec4 &rect)
    {
        _scroll.clip_rect_overridden = true;
        _scroll.clip_rect_override = rect;
        if (_scroll.content_clip_id == 0xFFFFu) _scroll.content_clip_id = push_clip_rect(rect);
        else update_clip_rect(_scroll.content_clip_id, rect);
        for (auto *child : children)
            if (child) child->set_clip_id(_scroll.content_clip_id);
    }

    void detail::scrollable_block::rebuild_scroll_clip_rect() { rebuild_scroll_clip_rect(_scroll.content_padding); }

    void detail::scrollable_block::rebuild_scroll_clip_rect(const amal::vec4 &padding)
    {
        if (clip_id() == 0xFFFFu) return;
        const amal::vec2 content_pos = position() + amal::vec2{padding.x, padding.y};
        const bool clip_ignores_padding_x = _scroll.flags & draw_block_flags::clip_ignores_padding_x;
        const bool clip_ignores_padding_y = _scroll.flags & draw_block_flags::clip_ignores_padding_y;
        const auto overflow = scroll_overflow();
        const bool scroll_x_enabled = overflow.x == overflow_mode::auto_ || overflow.x == overflow_mode::scroll;
        const bool scroll_y_enabled = overflow.y == overflow_mode::auto_ || overflow.y == overflow_mode::scroll;
        const f32 bar_w =
            has_visible_scrollbar_y() && _scroll.scrollbar_y ? scrollbar_reserved_thickness(_scroll.scrollbar_y) : 0.0f;
        const f32 bar_h =
            has_visible_scrollbar_x() && _scroll.scrollbar_x ? scrollbar_reserved_thickness(_scroll.scrollbar_x) : 0.0f;
        const amal::vec2 clip_pos{clip_ignores_padding_x ? position().x : content_pos.x,
                                  clip_ignores_padding_y ? position().y : content_pos.y};
        const amal::vec2 clip_view_size{
            clip_ignores_padding_x
                ? amal::max(size().x - bar_w, 0.0f)
                : (scroll_x_enabled ? _scroll.view_size.x : amal::max(size().x - padding.x - padding.z, 0.0f)),
            clip_ignores_padding_y
                ? amal::max(size().y - bar_h, 0.0f)
                : (scroll_y_enabled ? _scroll.view_size.y : amal::max(size().y - padding.y - padding.w, 0.0f))};
        update_scroll_clip(clip_pos, clip_view_size);
    }

    void detail::scrollable_block::request_scroll_layout_update(draw_reason_flags reason)
    {
        sync_clip_rect_cache();
        widget *layout_target = resolve_parent_layout_update_target(this);
        if (!layout_target) layout_target = this;
        layout_target->update_depth(layout_target->depth_range());
        layout_target->update_layout(false);
        layout_target->update_draw_commands(reason);
        auto &ctx = detail::get_context();
        ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
        mark_host_refresh_request();
    }

    style_update_flags detail::scrollable_block::update_style()
    {
        style_update_flags out = block::update_style();
        if (_scroll.scrollbar_x) out |= _scroll.scrollbar_x->update_style_invalidated();
        if (_scroll.scrollbar_y) out |= _scroll.scrollbar_y->update_style_invalidated();
        return out;
    }

    style_update_flags draw_block::update_style()
    {
        style_update_flags out = detail::scrollable_block::update_style();
        out |= resolve_style_selector(_style, id(), parent() ? parent()->id() : 0u, style_state());
        const auto &style = get_theme()->get_style(_style.id);
        _scroll.style_id = _style.id;
        const auto style_mask = style.mask();
        const auto *align = style.align_settings();
        set_content_layout(align ? child_layout_flags(align->flags) : default_child_layout_flags());
        amal::vec2 next_size = requested_size();

        // block owns an explicit size separately from widget's inline size. its default
        // fit-content value must not mask a width/height declared by the draw_block style.
        // an explicit block::set_width()/set_height() remains the highest-priority value.
        next_size.x = has_explicit_width()
                          ? resolved_explicit_width()
                          : ((style_mask & detail::style_property_flags::width) ? style.width() : AUIK_SIZE_X_FIT);
        next_size.y = has_explicit_height()
                          ? resolved_explicit_height()
                          : ((style_mask & detail::style_property_flags::height) ? style.height() : AUIK_SIZE_Y_FIT);
        set_requested_size(next_size);
        return out;
    }

    void detail::scrollable_block::update_layout(bool min_size_known)
    {
        update_scroll_layout(min_size_known, zero_vec4(), _scroll.content_padding, block::resolved_inline_spacing());
    }

    void detail::scrollable_block::update_scroll_layout(bool min_size_known, const amal::vec4 &margin,
                                                        const amal::vec4 &padding, f32 inline_spacing)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();

        const auto resolved_overflow = scroll_overflow();

        if (_scroll.clip_rect_overridden) ensure_own_clip_rect(_scroll.clip_rect_override);
        else if (parent()) set_clip_id(parent()->content_clip_id());

        const amal::vec2 layout_origin = position();
        if (detail::is_fast_layout_update() && !fixed())
        {
            const amal::vec2 inner_size = {
                amal::max(size().x - margin.x - margin.z, 0.0f),
                amal::max(size().y - margin.y - margin.w, 0.0f),
            };

            set_position({layout_origin.x + margin.x, layout_origin.y + margin.y});
            widget::set_layout_size(inner_size);
            widget::update_layout(true);

            const amal::vec2 content_pos = position() + amal::vec2{padding.x, padding.y};
            const amal::vec2 raw_available_size = {amal::max(size().x - padding.x - padding.z, 0.0f),
                                                   amal::max(size().y - padding.y - padding.w, 0.0f)};
            const amal::vec4 frame_clip = clip_rect(clip_id());
            const amal::vec4 visible_scroll_rect =
                detail::intersect_rects(frame_clip, {position().x, position().y, size().x, size().y});
            const bool scroll_x_enabled =
                resolved_overflow.x == overflow_mode::auto_ || resolved_overflow.x == overflow_mode::scroll;
            const bool scroll_y_enabled =
                resolved_overflow.y == overflow_mode::auto_ || resolved_overflow.y == overflow_mode::scroll;
            const bool need_scroll_y = scroll_y_enabled && _scroll.scrollbar_y && _scroll.scrollbar_y->visible();
            const bool need_scroll_x = scroll_x_enabled && _scroll.scrollbar_x && _scroll.scrollbar_x->visible();
            const f32 bar_w =
                need_scroll_y && _scroll.scrollbar_y ? scrollbar_reserved_thickness(_scroll.scrollbar_y) : 0.0f;
            const f32 bar_h =
                need_scroll_x && _scroll.scrollbar_x ? scrollbar_reserved_thickness(_scroll.scrollbar_x) : 0.0f;

            _scroll.view_size = {amal::max(raw_available_size.x - bar_w, 0.0f),
                                 amal::max(raw_available_size.y - bar_h, 0.0f)};
            const bool clip_ignores_padding_x = _scroll.flags & draw_block_flags::clip_ignores_padding_x;
            const bool clip_ignores_padding_y = _scroll.flags & draw_block_flags::clip_ignores_padding_y;
            const amal::vec2 clip_pos{clip_ignores_padding_x ? position().x : content_pos.x,
                                      clip_ignores_padding_y ? position().y : content_pos.y};
            const amal::vec2 clip_view_size{
                clip_ignores_padding_x ? amal::max(size().x - bar_w, 0.0f) : _scroll.view_size.x,
                clip_ignores_padding_y ? amal::max(size().y - bar_h, 0.0f) : _scroll.view_size.y};
            update_scroll_clip(clip_pos, clip_view_size);
            if (_scroll.clip_rect_overridden) ensure_own_clip_rect(_scroll.clip_rect_override);
            else set_clip_id(parent() ? parent()->content_clip_id() : clip_id());

            if (_scroll.scrollbar_y && _scroll.scrollbar_y->visible())
            {
                const amal::vec4 track_margin = _scroll.scrollbar_y->get_track_margin();
                const f32 track_w = _scroll.scrollbar_y->get_min_track_thickness();
                const f32 track_x =
                    visible_scroll_rect.x + amal::max(visible_scroll_rect.z - track_margin.z - track_w, 0.0f);
                const f32 track_y = visible_scroll_rect.y + track_margin.y;
                const f32 track_h = amal::max(visible_scroll_rect.w - track_margin.y - track_margin.w, 0.0f);
                _scroll.scrollbar_y->configure({track_x, track_y}, {track_w, track_h}, _scroll.content_size.y,
                                               _scroll.view_size.y);
            }
            if (_scroll.scrollbar_x && _scroll.scrollbar_x->visible())
            {
                const amal::vec4 track_margin = _scroll.scrollbar_x->get_track_margin();
                const f32 track_h = _scroll.scrollbar_x->get_min_track_thickness();
                const f32 track_x = visible_scroll_rect.x + track_margin.x;
                const f32 track_y =
                    visible_scroll_rect.y + amal::max(visible_scroll_rect.w - track_margin.w - track_h, 0.0f);
                const f32 track_w = amal::max(visible_scroll_rect.z - bar_w - track_margin.x - track_margin.z, 0.0f);
                _scroll.scrollbar_x->configure({track_x, track_y}, {track_w, track_h}, _scroll.content_size.x,
                                               _scroll.view_size.x);
            }

            _scroll.max_offset = {scroll_x_enabled && _scroll.scrollbar_x ? _scroll.scrollbar_x->max_scroll() : 0.0f,
                                  scroll_y_enabled && _scroll.scrollbar_y ? _scroll.scrollbar_y->max_scroll() : 0.0f};

            const amal::vec2 layout_view_size{need_scroll_x ? amal::max(_scroll.content_size.x, _scroll.view_size.x)
                                                            : _scroll.view_size.x,
                                              _scroll.view_size.y};
            detail::layout_layer_children_fast_update(children, _child_layouts, depth_zone::background,
                                                      {content_pos, _scroll.view_size}, inline_spacing,
                                                      _scroll.view_size.x);
            detail::layout_layer_children_fast_update(children, _child_layouts, depth_zone::work,
                                                      {content_pos - _scroll.content_offset, layout_view_size},
                                                      inline_spacing, _scroll.view_size.x);
            detail::layout_layer_children_fast_update(children, _child_layouts, depth_zone::foreground,
                                                      {content_pos, _scroll.view_size}, inline_spacing,
                                                      _scroll.view_size.x);
            return;
        }

        const amal::vec2 inner_required = {amal::max(required_size().x - margin.x - margin.z, 0.0f),
                                           amal::max(required_size().y - margin.y - margin.w, 0.0f)};
        amal::vec2 inner_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                                 amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (size_concrete(resolved_explicit_width())) inner_size.x = amal::max(resolved_explicit_width(), 0.0f);
        else if (inner_size.x <= 0.0f) inner_size.x = inner_required.x;
        if (size_concrete(resolved_explicit_height())) inner_size.y = amal::max(resolved_explicit_height(), 0.0f);
        else if (inner_size.y <= 0.0f) inner_size.y = inner_required.y;

        set_position({layout_origin.x + margin.x, layout_origin.y + margin.y});
        widget::set_layout_size(inner_size);
        widget::update_layout(true);

        const amal::vec2 content_pos = position() + amal::vec2{padding.x, padding.y};
        const amal::vec2 raw_available_size = {amal::max(size().x - padding.x - padding.z, 0.0f),
                                               amal::max(size().y - padding.y - padding.w, 0.0f)};
        const amal::vec4 frame_clip = clip_rect(clip_id());
        const amal::vec4 visible_scroll_rect =
            detail::intersect_rects(frame_clip, {position().x, position().y, size().x, size().y});
        const amal::vec2 available_size = raw_available_size;
        ensure_scrollbars();
        const overflow_mode overflow_x = resolved_overflow.x;
        const overflow_mode overflow_y = resolved_overflow.y;
        const bool scroll_x_enabled = overflow_x == overflow_mode::auto_ || overflow_x == overflow_mode::scroll;
        const bool scroll_y_enabled = overflow_y == overflow_mode::auto_ || overflow_y == overflow_mode::scroll;
        const f32 bar_w =
            scroll_y_enabled && _scroll.scrollbar_y ? scrollbar_reserved_thickness(_scroll.scrollbar_y) : 0.0f;
        const f32 bar_h =
            scroll_x_enabled && _scroll.scrollbar_x ? scrollbar_reserved_thickness(_scroll.scrollbar_x) : 0.0f;
        auto with_scroll_trailing_padding = [padding](const amal::vec2 &content_size, bool scroll_x, bool scroll_y) {
            return content_size + amal::vec2{scroll_x ? padding.z : 0.0f, scroll_y ? padding.w : 0.0f};
        };

        // child minimum sizes are part of the min_size_known contract. re-evaluate only the
        // container's wrapping with the cached child sizes; measuring every child again here
        // duplicated the full subtree traversal performed before arrange.
        amal::vec2 children_layout_size = detail::compute_layer_children_required_size(
            children, _child_layouts, depth_zone::work, inline_spacing, 0.0f, false);
        bool need_scroll_y = overflow_y == overflow_mode::scroll ||
                             (overflow_y == overflow_mode::auto_ && children_layout_size.y > available_size.y);
        bool need_scroll_x = overflow_x == overflow_mode::scroll ||
                             (overflow_x == overflow_mode::auto_ && children_layout_size.x > available_size.x);
        for (int i = 0; i < 2; ++i)
        {
            const f32 viewport_w = amal::max(available_size.x - (need_scroll_y ? bar_w : 0.0f), 0.0f);
            const f32 viewport_h = amal::max(available_size.y - (need_scroll_x ? bar_h : 0.0f), 0.0f);
            children_layout_size = detail::compute_layer_children_required_size(
                children, _child_layouts, depth_zone::work, inline_spacing, viewport_w, false);
            const bool next_y = overflow_y == overflow_mode::scroll ||
                                (overflow_y == overflow_mode::auto_ && children_layout_size.y > viewport_h);
            const bool next_x = overflow_x == overflow_mode::scroll ||
                                (overflow_x == overflow_mode::auto_ && children_layout_size.x > viewport_w);
            if (next_y == need_scroll_y && next_x == need_scroll_x) break;
            need_scroll_y = next_y;
            need_scroll_x = next_x;
        }

        _scroll.view_size = {amal::max(available_size.x - (need_scroll_y ? bar_w : 0.0f), 0.0f),
                             amal::max(available_size.y - (need_scroll_x ? bar_h : 0.0f), 0.0f)};
        _scroll.content_size = with_scroll_trailing_padding(children_layout_size, need_scroll_x, need_scroll_y);
        const bool clip_ignores_padding_x = _scroll.flags & draw_block_flags::clip_ignores_padding_x;
        const bool clip_ignores_padding_y = _scroll.flags & draw_block_flags::clip_ignores_padding_y;
        const amal::vec2 clip_pos{clip_ignores_padding_x ? position().x : content_pos.x,
                                  clip_ignores_padding_y ? position().y : content_pos.y};
        const amal::vec2 clip_view_size{
            clip_ignores_padding_x ? amal::max(size().x - (need_scroll_y ? bar_w : 0.0f), 0.0f) : _scroll.view_size.x,
            clip_ignores_padding_y ? amal::max(size().y - (need_scroll_x ? bar_h : 0.0f), 0.0f) : _scroll.view_size.y};
        update_scroll_clip(clip_pos, clip_view_size);
        if (_scroll.clip_rect_overridden) ensure_own_clip_rect(_scroll.clip_rect_override);
        else set_clip_id(parent() ? parent()->content_clip_id() : clip_id());

        // The provisional metrics can clamp a valid offset before overflow is resolved.
        const auto requested_offset = _scroll.content_offset;
        _scroll.set_metrics(_scroll.content_size.x, _scroll.view_size.x, amal::axis::x);
        _scroll.set_metrics(_scroll.content_size.y, _scroll.view_size.y, amal::axis::y);
        const amal::vec2 max_scroll{scroll_x_enabled && _scroll.scrollbar_x ? _scroll.scrollbar_x->max_scroll() : 0.0f,
                                    scroll_y_enabled && _scroll.scrollbar_y ? _scroll.scrollbar_y->max_scroll() : 0.0f};
        _scroll.max_offset = max_scroll;
        _scroll.content_offset = amal::clamp(requested_offset, amal::vec2{0.0f}, max_scroll);

        const amal::vec2 pre_layout_children_size = _scroll.content_size;
        amal::vec2 layout_view_size{need_scroll_x ? amal::max(_scroll.content_size.x, _scroll.view_size.x)
                                                  : _scroll.view_size.x,
                                    _scroll.view_size.y};
        detail::layout_layer_children(this, children, _child_layouts, depth_zone::background,
                                      {content_pos, _scroll.view_size}, inline_spacing, _scroll.view_size.x);
        detail::layout_layer_children(this, children, _child_layouts, depth_zone::work,
                                      {content_pos - _scroll.content_offset, layout_view_size}, inline_spacing,
                                      _scroll.view_size.x);
        detail::layout_layer_children(this, children, _child_layouts, depth_zone::foreground,
                                      {content_pos, _scroll.view_size}, inline_spacing, _scroll.view_size.x);
        const amal::vec2 laid_out_children_size = detail::compute_layer_children_required_size(
            children, _child_layouts, depth_zone::work, inline_spacing, layout_view_size.x, false);
        const amal::vec2 laid_out_scroll_content_size =
            with_scroll_trailing_padding(laid_out_children_size, need_scroll_x, need_scroll_y);
        if (laid_out_scroll_content_size != pre_layout_children_size)
        {
            children_layout_size = laid_out_children_size;
            bool refined_need_y = overflow_y == overflow_mode::scroll ||
                                  (overflow_y == overflow_mode::auto_ && children_layout_size.y > available_size.y);
            bool refined_need_x = overflow_x == overflow_mode::scroll ||
                                  (overflow_x == overflow_mode::auto_ && children_layout_size.x > available_size.x);
            for (int i = 0; i < 2; ++i)
            {
                const f32 viewport_w = amal::max(available_size.x - (refined_need_y ? bar_w : 0.0f), 0.0f);
                const f32 viewport_h = amal::max(available_size.y - (refined_need_x ? bar_h : 0.0f), 0.0f);
                const f32 layout_w = refined_need_x ? amal::max(children_layout_size.x, viewport_w) : viewport_w;
                detail::layout_layer_children(this, children, _child_layouts, depth_zone::background,
                                              {content_pos, _scroll.view_size}, inline_spacing, viewport_w);
                detail::layout_layer_children(this, children, _child_layouts, depth_zone::work,
                                              {content_pos - _scroll.content_offset, {layout_w, viewport_h}},
                                              inline_spacing, viewport_w);
                detail::layout_layer_children(this, children, _child_layouts, depth_zone::foreground,
                                              {content_pos, _scroll.view_size}, inline_spacing, viewport_w);
                children_layout_size = detail::compute_layer_children_required_size(
                    children, _child_layouts, depth_zone::work, inline_spacing, layout_w, false);
                const bool next_y = overflow_y == overflow_mode::scroll ||
                                    (overflow_y == overflow_mode::auto_ && children_layout_size.y > viewport_h);
                const bool next_x = overflow_x == overflow_mode::scroll ||
                                    (overflow_x == overflow_mode::auto_ && children_layout_size.x > viewport_w);
                if (next_y == refined_need_y && next_x == refined_need_x) break;
                refined_need_y = next_y;
                refined_need_x = next_x;
            }
            need_scroll_y = refined_need_y;
            need_scroll_x = refined_need_x;
            _scroll.content_size = with_scroll_trailing_padding(children_layout_size, need_scroll_x, need_scroll_y);
            _scroll.view_size = {amal::max(available_size.x - (need_scroll_y ? bar_w : 0.0f), 0.0f),
                                 amal::max(available_size.y - (need_scroll_x ? bar_h : 0.0f), 0.0f)};
            const amal::vec2 refined_clip_view_size{
                clip_ignores_padding_x ? amal::max(size().x - (need_scroll_y ? bar_w : 0.0f), 0.0f)
                                       : _scroll.view_size.x,
                clip_ignores_padding_y ? amal::max(size().y - (need_scroll_x ? bar_h : 0.0f), 0.0f)
                                       : _scroll.view_size.y};
            update_scroll_clip(clip_pos, refined_clip_view_size);
            _scroll.set_metrics(_scroll.content_size.x, _scroll.view_size.x, amal::axis::x);
            _scroll.set_metrics(_scroll.content_size.y, _scroll.view_size.y, amal::axis::y);
            const amal::vec2 refined_max_scroll{
                scroll_x_enabled && _scroll.scrollbar_x ? _scroll.scrollbar_x->max_scroll() : 0.0f,
                scroll_y_enabled && _scroll.scrollbar_y ? _scroll.scrollbar_y->max_scroll() : 0.0f};
            _scroll.max_offset = refined_max_scroll;
            _scroll.content_offset = amal::clamp(requested_offset, amal::vec2{0.0f}, refined_max_scroll);
            layout_view_size = {need_scroll_x ? amal::max(_scroll.content_size.x, _scroll.view_size.x)
                                              : _scroll.view_size.x,
                                _scroll.view_size.y};
            detail::layout_layer_children(this, children, _child_layouts, depth_zone::background,
                                          {content_pos, _scroll.view_size}, inline_spacing, _scroll.view_size.x);
            detail::layout_layer_children(this, children, _child_layouts, depth_zone::work,
                                          {content_pos - _scroll.content_offset, layout_view_size}, inline_spacing,
                                          _scroll.view_size.x);
            detail::layout_layer_children(this, children, _child_layouts, depth_zone::foreground,
                                          {content_pos, _scroll.view_size}, inline_spacing, _scroll.view_size.x);
        }

        const bool was_scrollbar_y_visible = _scroll.scrollbar_y && _scroll.scrollbar_y->visible();
        const bool was_scrollbar_x_visible = _scroll.scrollbar_x && _scroll.scrollbar_x->visible();
        if (need_scroll_y && _scroll.scrollbar_y)
        {
            const amal::vec4 track_margin = _scroll.scrollbar_y->get_track_margin();
            const f32 track_w = _scroll.scrollbar_y->get_min_track_thickness();
            const f32 track_x =
                visible_scroll_rect.x + amal::max(visible_scroll_rect.z - track_margin.z - track_w, 0.0f);
            const f32 track_y = visible_scroll_rect.y + track_margin.y;
            const f32 track_h = amal::max(visible_scroll_rect.w - track_margin.y - track_margin.w, 0.0f);
            const amal::vec2 track_pos = {track_x, track_y};
            const amal::vec2 track_size = {track_w, track_h};
            _scroll.scrollbar_y->set_visible();
            _scroll.scrollbar_y->sync_widget_flags();
            _scroll.scrollbar_y->set_clip_id(clip_id());
            _scroll.scrollbar_y->configure(track_pos, track_size, _scroll.content_size.y, _scroll.view_size.y);
        }
        else if (_scroll.scrollbar_y)
        {
            if (_scroll.scrollbar_y->visible())
                _scroll.scrollbar_y->invalidate_draw_commands(draw_reason_flags::layout);
            _scroll.scrollbar_y->unset_visible();
            _scroll.scrollbar_y->sync_widget_flags();
        }

        if (need_scroll_x && _scroll.scrollbar_x)
        {
            const amal::vec4 track_margin = _scroll.scrollbar_x->get_track_margin();
            const f32 track_h = _scroll.scrollbar_x->get_min_track_thickness();
            const f32 track_x = visible_scroll_rect.x + track_margin.x;
            const f32 track_y =
                visible_scroll_rect.y + amal::max(visible_scroll_rect.w - track_margin.w - track_h, 0.0f);
            const f32 track_w = amal::max(
                visible_scroll_rect.z - (need_scroll_y ? bar_w : 0.0f) - track_margin.x - track_margin.z, 0.0f);
            const amal::vec2 track_pos = {track_x, track_y};
            const amal::vec2 track_size = {track_w, track_h};
            _scroll.scrollbar_x->set_visible();
            _scroll.scrollbar_x->sync_widget_flags();
            _scroll.scrollbar_x->set_clip_id(clip_id());
            _scroll.scrollbar_x->configure(track_pos, track_size, _scroll.content_size.x, _scroll.view_size.x);
        }
        else if (_scroll.scrollbar_x)
        {
            if (_scroll.scrollbar_x->visible())
                _scroll.scrollbar_x->invalidate_draw_commands(draw_reason_flags::layout);
            _scroll.scrollbar_x->unset_visible();
            _scroll.scrollbar_x->sync_widget_flags();
        }

        const bool is_scrollbar_y_visible = _scroll.scrollbar_y && _scroll.scrollbar_y->visible();
        const bool is_scrollbar_x_visible = _scroll.scrollbar_x && _scroll.scrollbar_x->visible();
        const bool needs_scroll_events = is_scrollbar_y_visible || is_scrollbar_x_visible;
        const bool user_click = _user_bind && _user_bind->on_click_fn;
        const bool user_drag = _user_bind && _user_bind->on_drag_fn;
        const bool user_scroll = _user_bind && _user_bind->on_scroll_fn;
        if (focus_parent() || needs_scroll_events || user_click) add_event_flags(event_flags::click);
        else remove_event_flags(event_flags::click);
        if (needs_scroll_events || user_scroll) add_event_flags(event_flags::scroll);
        else remove_event_flags(event_flags::scroll);
        if (needs_scroll_events || user_drag) add_event_flags(event_flags::drag);
        else remove_event_flags(event_flags::drag);
        if (was_scrollbar_y_visible != is_scrollbar_y_visible || was_scrollbar_x_visible != is_scrollbar_x_visible)
        {
            auto &ctx = detail::get_context();
            ctx.dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
            mark_host_refresh_request();
        }
    }

    void draw_block::update_layout(bool min_size_known)
    {
        update_scroll_layout(min_size_known, draw_margin(), sum_padding(draw_padding(), content_padding()),
                             resolved_inline_spacing());
        sync_draw_bounds();
    }

    void detail::scrollable_block::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        if (_scroll.scrollbar_x) _scroll.scrollbar_x->translate(delta);
        if (_scroll.scrollbar_y) _scroll.scrollbar_y->translate(delta);
        if (_scroll.clip_rect_overridden)
        {
            _scroll.clip_rect_override.x += delta.x;
            _scroll.clip_rect_override.y += delta.y;
        }
        rebuild_scroll_clip_rect();
        for (auto *child : children)
        {
            if (!child || !child->visible()) continue;
            child->translate(delta);
        }
    }

    void draw_block::translate(const amal::vec2 &delta)
    {
        detail::scrollable_block::translate(delta);
        _bg_rect.bounds.offset += delta;
        rebuild_scroll_clip_rect(sum_padding(draw_padding(), content_padding()));
    }

    void detail::scrollable_block::reset_clip_rect_records()
    {
        block::reset_clip_rect_records();
        _scroll.content_clip_id = 0xFFFFu;
        if (_scroll.scrollbar_x) _scroll.scrollbar_x->reset_clip_rect_records();
        if (_scroll.scrollbar_y) _scroll.scrollbar_y->reset_clip_rect_records();
    }

    void draw_block::reset_clip_rect_records()
    {
        detail::scrollable_block::reset_clip_rect_records();
        _bg_rect.clip_id = 0xFFFFu;
    }

    void detail::scrollable_block::rebuild_clip_rects()
    {
        if (_scroll.clip_rect_overridden) ensure_own_clip_rect(_scroll.clip_rect_override);
        else if (parent()) set_clip_id(parent()->content_clip_id());
        rebuild_scroll_clip_rect();
        if (_scroll.scrollbar_x) _scroll.scrollbar_x->rebuild_clip_rects();
        if (_scroll.scrollbar_y) _scroll.scrollbar_y->rebuild_clip_rects();
        for (auto *child : children)
        {
            if (!child || !child->visible()) continue;
            child->rebuild_clip_rects();
        }
    }

    void draw_block::rebuild_clip_rects()
    {
        detail::scrollable_block::rebuild_clip_rects();
        _bg_rect.clip_id = clip_id();
        rebuild_scroll_clip_rect(sum_padding(draw_padding(), content_padding()));
    }

    void detail::scrollable_block::reset_draw_records()
    {
        block::reset_draw_records();
        if (_scroll.scrollbar_x) _scroll.scrollbar_x->reset_draw_records();
        if (_scroll.scrollbar_y) _scroll.scrollbar_y->reset_draw_records();
    }

    void draw_block::reset_draw_records()
    {
        detail::scrollable_block::reset_draw_records();
        _bg_draw_id = {};
    }

    void detail::scrollable_block::invalidate_style()
    {
        _scroll.style_id = theme::STYLE_ID_INVALID;
        block::invalidate_style();
        if (_scroll.scrollbar_x) _scroll.scrollbar_x->invalidate_style();
        if (_scroll.scrollbar_y) _scroll.scrollbar_y->invalidate_style();
    }

    u32 detail::scrollable_block::depth_requirement() const
    {
        u32 requirement = block::depth_requirement();
        const auto overflow = scroll_overflow();
        // reserve slots before layout decides whether the scrollbars are visible.
        if (_scroll.scrollbar_x || overflow.x == overflow_mode::auto_ || overflow.x == overflow_mode::scroll)
            ++requirement;
        if (_scroll.scrollbar_y || overflow.y == overflow_mode::auto_ || overflow.y == overflow_mode::scroll)
            ++requirement;
        return requirement;
    }

    void detail::scrollable_block::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        ensure_scrollbars();
        depth_cursor cursor(this->depth_range(), depth_requirement());
        cursor.next(1u);
        auto update_layer = [&](auik::depth_zone layer) {
            for (size_t i = 0u; i < children.size(); ++i)
            {
                auto *child = children[i];
                if (!child || !child->visible()) continue;
                if (child->depth_zone() != layer) continue;
                child->update_depth(cursor.next(depth_requirement_of(child)));
            }
        };
        update_layer(depth_zone::background);
        update_layer(depth_zone::work);
        update_layer(depth_zone::foreground);
        if (_scroll.scrollbar_x)
            _scroll.scrollbar_x->update_depth(cursor.next(_scroll.scrollbar_x->depth_requirement()));
        if (_scroll.scrollbar_y)
            _scroll.scrollbar_y->update_depth(cursor.next(_scroll.scrollbar_y->depth_requirement()));
    }

    void draw_block::update_depth(const amal::vec2 &depth_range)
    {
        detail::scrollable_block::update_depth(depth_range);
        detail::depth_cursor cursor(this->depth_range(), depth_requirement());
        _bg_rect.depth = detail::next_depth(cursor.next(1u));
        _bg_rect.hit_depth = _bg_rect.depth;
    }

    void detail::scrollable_block::back_hit_depth()
    {
        block::back_hit_depth();
        if (_scroll.scrollbar_x) _scroll.scrollbar_x->back_hit_depth();
        if (_scroll.scrollbar_y) _scroll.scrollbar_y->back_hit_depth();
    }

    void detail::scrollable_block::restore_hit_depth()
    {
        block::restore_hit_depth();
        if (_scroll.scrollbar_x) _scroll.scrollbar_x->restore_hit_depth();
        if (_scroll.scrollbar_y) _scroll.scrollbar_y->restore_hit_depth();
    }

    void detail::scrollable_block::draw(draw_ctx &ctx)
    {
        if (!visible() && !(ctx.reason & draw_reason_flags::invalidate)) return;
        block::draw(ctx);
        const bool invalidating = ctx.reason & draw_reason_flags::invalidate;
        if (_scroll.scrollbar_y && (_scroll.scrollbar_y->visible() || invalidating))
        {
            draw_ctx scrollbar_ctx = ctx;
            _scroll.scrollbar_y->draw_local(scrollbar_ctx);
        }
        if (_scroll.scrollbar_x && (_scroll.scrollbar_x->visible() || invalidating))
        {
            draw_ctx scrollbar_ctx = ctx;
            _scroll.scrollbar_x->draw_local(scrollbar_ctx);
        }
    }

    void draw_block::draw(draw_ctx &ctx)
    {
        if (!visible() && !(ctx.reason & draw_reason_flags::invalidate)) return;
        if (draw_style())
        {
            auto *quads_stream = get_primary_quads_stream();
            quads_instance_data bg{};
            bg.rect = _bg_rect.bounds;
            bg.z_order = _bg_rect.depth;
            const class style &style = *draw_style();
            const bool visible = fill_quads_instance_by_style(style, clip_id(), bg);
            set_quads_border_mask(bg, style.border_mask() & ~_border_mask_clear);
            emit_quads_instance(ctx, quads_stream, _bg_draw_id, bg, _bg_rect, visible, can_emit_hit(ctx));
        }
        detail::scrollable_block::draw(ctx);
    }

    widget_ref::widget_ref(widget *target, struct widget_flags widget_flags)
        : widget(AUIK_TAG_WIDGET_REF, widget_flags, event_flags::none, {{0.0f, 0.0f}, AUIK_SIZE_INHERIT},
                 AUIK_TAG_WIDGET_REF),
          _target(target)
    {
    }

    widget_ref::~widget_ref() { restore_target_layout(); }

    void widget_ref::set_target(widget *target)
    {
        if (_target == target) return;
        const bool was_active = _ref_active;
        if (was_active) _ref_active = false;
        restore_target_layout();
        _target = target;
        if (was_active)
        {
            _ref_active = true;
            save_target_layout();
        }
        detail::mark_layout_dirty();
        detail::get_context().dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
    }

    void widget_ref::set_ref_active(bool active)
    {
        if (_ref_active == active) return;
        _ref_active = active;
        if (!_ref_active) restore_target_layout();
        detail::mark_layout_dirty();
        detail::get_context().dirty_flags |= dirty_flags::redraw | dirty_flags::hit_rect_update;
    }

    void widget_ref::save_target_layout()
    {
        if (!_target || _saved_layout_valid) return;
        _saved_parent = _target->parent();
        _saved_position = _target->position();
        _saved_size = _target->size();
        _target->set_parent(this);
        _saved_layout_valid = true;
    }

    void widget_ref::restore_target_layout()
    {
        if (!_target) return;
        if (!_saved_layout_valid) return;
        _target->set_parent(_saved_parent);
        _target->set_position(_saved_position);
        _target->set_layout_size(_saved_size);
        _saved_parent = nullptr;
        _saved_layout_valid = false;
    }

    void widget_ref::apply_target_layout()
    {
        if (!_target || !_ref_active) return;
        save_target_layout();
        ensure_own_clip_rect({position().x, position().y, size().x, size().y});
        _target->set_position(position());
        _target->set_layout_size(size());
        _target->update_layout(true);
        _target->set_clip_id(content_clip_id());
    }

    style_update_flags widget_ref::update_style() { return style_update_flags::none; }

    void widget_ref::update_layout_min_size_force()
    {
        if (_target) _target->update_layout_min_size();
        set_required_size(_target ? _target->required_size() : amal::vec2{0.0f, 0.0f});
    }

    void widget_ref::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();
        set_layout_size(resolve_layout_size_from_required());
        widget::update_layout(true);
        ensure_own_clip_rect({position().x, position().y, size().x, size().y});
        apply_target_layout();
    }

    void widget_ref::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        ensure_own_clip_rect({position().x, position().y, size().x, size().y});
        if (_target && _ref_active) _target->translate(delta);
    }

    void widget_ref::reset_clip_rect_records()
    {
        widget::reset_clip_rect_records();
        if (_target && _ref_active) _target->reset_clip_rect_records();
    }

    void widget_ref::rebuild_clip_rects()
    {
        ensure_own_clip_rect({position().x, position().y, size().x, size().y});
        if (_target && _ref_active)
        {
            _target->rebuild_clip_rects();
            _target->set_clip_id(content_clip_id());
        }
    }

    void widget_ref::reset_draw_records()
    {
        widget::reset_draw_records();
        if (_target && _ref_active) _target->reset_draw_records();
    }

    void widget_ref::invalidate_style()
    {
        widget::invalidate_style();
        if (_target && _ref_active) _target->invalidate_style();
    }

    bool widget_ref::update_locale()
    {
        bool changed = widget::update_locale();
        if (_target && _ref_active) changed |= _target->update_locale();
        return changed;
    }

    u32 widget_ref::depth_requirement() const
    {
        return 1u + (_target && _ref_active ? amal::max(_target->depth_requirement(), 1u) : 0u);
    }

    void widget_ref::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        if (!_target || !_ref_active) return;
        detail::depth_cursor cursor(this->depth_range(), depth_requirement());
        cursor.next(1u);
        _target->update_depth(cursor.next(amal::max(_target->depth_requirement(), 1u)));
    }

    void widget_ref::back_hit_depth()
    {
        widget::back_hit_depth();
        if (_target && _ref_active) _target->back_hit_depth();
    }

    void widget_ref::restore_hit_depth()
    {
        widget::restore_hit_depth();
        if (_target && _ref_active) _target->restore_hit_depth();
    }

    void widget_ref::draw(draw_ctx &ctx)
    {
        if (!visible() && !(ctx.reason & draw_reason_flags::invalidate)) return;
        if (!_target || !_ref_active) return;
        detail::draw_child_in_clip(_target, ctx, {position().x, position().y, size().x, size().y});
    }

    amal::vec2 widget_ref::requested_size() const
    {
        return _target ? _target->requested_size() : widget::requested_size();
    }

    widget_stack::widget_stack(struct widget_flags widget_flags)
        : widget(AUIK_TAG_WIDGET_STACK, widget_flags, event_flags::none, {{0.0f, 0.0f}, AUIK_SIZE_INHERIT},
                 AUIK_TAG_WIDGET_STACK)
    {
    }

    widget_stack::~widget_stack() { clear_children(); }

    void widget_stack::clear_children()
    {
        if (!_children.empty()) invalidate_layout_measure();
        for (size_t i = _children.size(); i > 0u; --i)
        {
            auto *child = _children[i - 1u];
            if (!child) continue;
            set_child_ref_active(child, false);
            if (child->widget_flags & widget_flags::attachable) child->on_detach();
            acul::release(child);
        }
        _children.clear();
        _active_index = 0u;
    }

    void widget_stack::set_child_ref_active(widget *child, bool active)
    {
        if (!child || child->signature() != AUIK_TAG_WIDGET_REF) return;
        static_cast<widget_ref *>(child)->set_ref_active(active);
    }

    void widget_stack::add_layer_child(widget *child, enum depth_zone layer)
    {
        ACUL_ASSERT(child && "child is null");
        child->set_parent(this);
        child->set_focus_parent(parent() && id() == parent()->id() ? parent() : this);
        child->update_style_invalidated();
        child->set_depth_zone(layer);
        _children.push_back(child);
        if (layer == depth_zone::work && active_child() == child) set_child_ref_active(child, true);
        invalidate_layout_measure();
    }

    void widget_stack::add_child(widget *child) { add_layer_child(child, depth_zone::work); }

    void widget_stack::add_child_to_background(widget *child) { add_layer_child(child, depth_zone::background); }

    void widget_stack::add_child_to_foreground(widget *child) { add_layer_child(child, depth_zone::foreground); }

    widget *widget_stack::active_child() const
    {
        size_t work_index = 0u;
        for (size_t i = 0u; i < _children.size(); ++i)
        {
            auto *child = _children[i];
            if (!child || child->depth_zone() != depth_zone::work) continue;
            if (work_index == _active_index) return child;
            ++work_index;
        }
        return nullptr;
    }

    bool widget_stack::is_active_child(const widget *child) const { return child && active_child() == child; }

    bool widget_stack::accepts_child_style_update(const widget *child) const
    {
        for (size_t i = 0u; i < _children.size(); ++i)
        {
            if (_children[i] != child) continue;
            return child->depth_zone() != depth_zone::work || is_active_child(child);
        }
        return true;
    }

    void widget_stack::set_active_index(size_t index)
    {
        size_t work_count = 0u;
        for (size_t i = 0u; i < _children.size(); ++i)
        {
            auto *child = _children[i];
            if (child && child->depth_zone() == depth_zone::work) ++work_count;
        }
        if (index >= work_count || index == _active_index) return;
        set_child_ref_active(active_child(), false);
        _active_index = index;
        set_child_ref_active(active_child(), true);
        reset_clip_rect_records();
        detail::mark_layout_dirty();
        update_depth(depth_range());
        redraw_all_commands();
    }

    style_update_flags widget_stack::update_style()
    {
        style_update_flags out = style_update_flags::none;
        for (auto *child : _children)
            if (child && child->visible()) out |= child->update_style_invalidated();
        return out;
    }

    void widget_stack::update_layout_min_size_force()
    {
        if (auto *child = active_child())
        {
            child->update_layout_min_size();
            set_required_size(child->required_size());
        }
        else set_required_size({0.0f, 0.0f});
        for (size_t i = 0u; i < _children.size(); ++i)
        {
            auto *child = _children[i];
            if (!child || !child->visible()) continue;
            if (child->depth_zone() == depth_zone::work) continue;
            child->update_layout_min_size();
        }
    }

    void widget_stack::update_layer_layout(enum depth_zone layer)
    {
        for (size_t i = 0u; i < _children.size(); ++i)
        {
            auto *child = _children[i];
            if (!child || !child->visible()) continue;
            if (child->depth_zone() != layer) continue;
            child->set_position(position());
            child->set_layout_size(size());
            child->update_layout(true);
        }
    }

    void widget_stack::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();
        set_layout_size(resolve_layout_size_from_required());
        widget::update_layout(true);
        set_clip_id(content_clip_id());
        update_layer_layout(depth_zone::background);
        if (auto *child = active_child())
        {
            child->set_position(position());
            child->set_layout_size(size());
            child->update_layout(true);
        }
        update_layer_layout(depth_zone::foreground);
    }

    void widget_stack::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        if (auto *child = active_child()) child->translate(delta);
        for (size_t i = 0u; i < _children.size(); ++i)
        {
            auto *child = _children[i];
            if (!child || child == active_child()) continue;
            const auto zone = child->depth_zone();
            if (zone != depth_zone::background && zone != depth_zone::foreground) continue;
            child->translate(delta);
        }
    }

    void widget_stack::reset_clip_rect_records()
    {
        widget::reset_clip_rect_records();
        if (auto *child = active_child()) child->reset_clip_rect_records();
        for (size_t i = 0u; i < _children.size(); ++i)
        {
            auto *child = _children[i];
            if (!child || child == active_child()) continue;
            const auto zone = child->depth_zone();
            if (zone != depth_zone::background && zone != depth_zone::foreground) continue;
            child->reset_clip_rect_records();
        }
    }

    void widget_stack::rebuild_clip_rects()
    {
        set_clip_id(content_clip_id());
        for (size_t i = 0u; i < _children.size(); ++i)
        {
            auto *child = _children[i];
            if (!child || !child->visible()) continue;
            if (child->depth_zone() == depth_zone::background) child->rebuild_clip_rects();
        }
        if (auto *child = active_child()) child->rebuild_clip_rects();
        for (size_t i = 0u; i < _children.size(); ++i)
        {
            auto *child = _children[i];
            if (!child || !child->visible()) continue;
            if (child->depth_zone() == depth_zone::foreground) child->rebuild_clip_rects();
        }
    }

    void widget_stack::reset_draw_records()
    {
        widget::reset_draw_records();
        if (auto *child = active_child()) child->reset_draw_records();
        for (size_t i = 0u; i < _children.size(); ++i)
        {
            auto *child = _children[i];
            if (!child || child == active_child()) continue;
            const auto zone = child->depth_zone();
            if (zone != depth_zone::background && zone != depth_zone::foreground) continue;
            child->reset_draw_records();
        }
    }

    void widget_stack::invalidate_style()
    {
        widget::invalidate_style();
        for (auto *child : _children)
            if (child) child->invalidate_style();
    }

    bool widget_stack::update_locale()
    {
        bool changed = widget::update_locale();
        for (auto *child : _children)
            if (child) changed |= child->update_locale();
        return changed;
    }

    u32 widget_stack::depth_requirement() const
    {
        u32 requirement = 1u;
        auto add_layer = [&](enum depth_zone layer) {
            for (size_t i = 0u; i < _children.size(); ++i)
            {
                auto *child = _children[i];
                if (!child || child->depth_zone() != layer || !child->visible()) continue;
                if (layer == depth_zone::work && child != active_child()) continue;
                requirement += amal::max(child->depth_requirement(), 1u);
            }
        };
        add_layer(depth_zone::background);
        add_layer(depth_zone::work);
        add_layer(depth_zone::foreground);
        return requirement;
    }

    void widget_stack::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        detail::depth_cursor cursor(this->depth_range(), depth_requirement());
        cursor.next(1u);
        auto update_layer = [&](enum depth_zone layer) {
            for (size_t i = 0u; i < _children.size(); ++i)
            {
                auto *child = _children[i];
                if (!child || !child->visible()) continue;
                if (child->depth_zone() != layer) continue;
                if (layer == depth_zone::work && child != active_child()) continue;
                child->update_depth(cursor.next(amal::max(child->depth_requirement(), 1u)));
            }
        };
        update_layer(depth_zone::background);
        update_layer(depth_zone::work);
        update_layer(depth_zone::foreground);
    }

    void widget_stack::back_hit_depth()
    {
        widget::back_hit_depth();
        if (auto *child = active_child()) child->back_hit_depth();
        for (size_t i = 0u; i < _children.size(); ++i)
        {
            auto *child = _children[i];
            if (!child || child == active_child()) continue;
            const auto zone = child->depth_zone();
            if (zone != depth_zone::background && zone != depth_zone::foreground) continue;
            child->back_hit_depth();
        }
    }

    void widget_stack::restore_hit_depth()
    {
        widget::restore_hit_depth();
        if (auto *child = active_child()) child->restore_hit_depth();
        for (size_t i = 0u; i < _children.size(); ++i)
        {
            auto *child = _children[i];
            if (!child || child == active_child()) continue;
            const auto zone = child->depth_zone();
            if (zone != depth_zone::background && zone != depth_zone::foreground) continue;
            child->restore_hit_depth();
        }
    }

    void widget_stack::draw(draw_ctx &ctx)
    {
        if (!visible() && !(ctx.reason & draw_reason_flags::invalidate)) return;
        const auto content_clip = detail::child_culling_rect(*this, ctx);
        auto draw_layer = [&](enum depth_zone layer) {
            for (size_t i = 0u; i < _children.size(); ++i)
            {
                auto *child = _children[i];
                if (!child || (!child->visible() && !(ctx.reason & draw_reason_flags::invalidate))) continue;
                if (child->depth_zone() != layer) continue;
                if (layer == depth_zone::work && child != active_child()) continue;
                detail::draw_child_in_clip(child, ctx, content_clip);
            }
        };
        draw_layer(depth_zone::background);
        if (auto *child = active_child()) detail::draw_child_in_clip(child, ctx, content_clip);
        draw_layer(depth_zone::foreground);
    }

    void widget_stack::on_attach()
    {
        widget::on_attach();
        for (auto *child : _children)
            if (child && (child->widget_flags & widget_flags::attachable)) child->on_attach();
    }

    void widget_stack::on_detach()
    {
        for (auto *child : _children)
            if (child && (child->widget_flags & widget_flags::attachable)) child->on_detach();
        widget::on_detach();
    }

    void widget_stack::add_state_flags_inherit(widget_state_flags flags)
    {
        widget::add_state_flags_inherit(flags);
        if ((flags & widget_state_flags::visible) && !visible()) flags &= ~widget_state_flags::visible;
        for (auto *child : _children)
            if (child) child->add_state_flags_inherit(flags);
    }

    void widget_stack::remove_state_flags_inherit(widget_state_flags flags)
    {
        widget::remove_state_flags_inherit(flags);
        for (auto *child : _children)
            if (child) child->remove_state_flags_inherit(flags);
    }

    amal::vec2 widget_stack::requested_size() const
    {
        if (auto *child = active_child()) return child->requested_size();
        return widget::requested_size();
    }

    void detail::scrollable_block::on_scroll(const amal::vec2 &delta)
    {
        const amal::vec2 step = -delta * f32(AUIK_SCROLL_STEP);
        if (_scroll.scrollbar_y && _scroll.scrollbar_y->visible()) _scroll.scroll_by(step.y, amal::axis::y);
        if (_scroll.scrollbar_x && _scroll.scrollbar_x->visible()) _scroll.scroll_by(step.x, amal::axis::x);
    }

    void detail::scrollable_block::set_scroll_offset(const amal::vec2 &value)
    {
        const amal::vec2 max_scroll{_scroll.scrollbar_x ? _scroll.scrollbar_x->max_scroll() : 0.0f,
                                    _scroll.scrollbar_y ? _scroll.scrollbar_y->max_scroll() : 0.0f};
        _scroll.max_offset = max_scroll;
        const amal::vec2 next = amal::clamp(value, amal::vec2{0.0f}, max_scroll);
        if (next == _scroll.content_offset) return;
        _scroll.content_offset = next;
        request_scroll_layout_update(draw_reason_flags::layout);
    }

    void detail::scrollable_block::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        (void)click_count;
        if (key != mouse_key::left || state != key_press_state::press) return;

        auto &ctx = detail::get_context();
        if (!detail::is_scrollbar_tag(ctx.hover_id.tag_id))
        {
            if (focus_parent()) focus_widget(focus_parent());
            return;
        }

        bool is_offset_changed = false;
        if (_scroll.scrollbar_y && _scroll.scrollbar_y->visible() &&
            (ctx.hover_id.tag_id == AUIK_TAG_SCROLLBAR_TRACK_Y || ctx.hover_id.tag_id == AUIK_TAG_SCROLLBAR_THUMB_Y))
        {
            if (ctx.hover_id.tag_id == AUIK_TAG_SCROLLBAR_THUMB_Y)
                _scroll.scrollbar_y->begin_thumb_drag(ctx.io.mouse_pos);
            else
            {
                is_offset_changed = _scroll.scrollbar_y->scroll_to_track_click(ctx.io.mouse_pos) || is_offset_changed;
                activate_scrollbar_thumb_style(this, AUIK_TAG_SCROLLBAR_THUMB_Y);
            }
        }

        if (_scroll.scrollbar_x && _scroll.scrollbar_x->visible() &&
            (ctx.hover_id.tag_id == AUIK_TAG_SCROLLBAR_TRACK_X || ctx.hover_id.tag_id == AUIK_TAG_SCROLLBAR_THUMB_X))
        {
            if (ctx.hover_id.tag_id == AUIK_TAG_SCROLLBAR_THUMB_X)
                _scroll.scrollbar_x->begin_thumb_drag(ctx.io.mouse_pos);
            else
            {
                is_offset_changed = _scroll.scrollbar_x->scroll_to_track_click(ctx.io.mouse_pos) || is_offset_changed;
                activate_scrollbar_thumb_style(this, AUIK_TAG_SCROLLBAR_THUMB_X);
            }
        }

        (void)is_offset_changed;
    }

    void detail::scrollable_block::on_drag(const amal::vec2 &delta, key_press_state state)
    {
        auto &ctx = detail::get_context();
        const auto drag_id = ctx.io.drag_id;
        const bool drag_scrollbar_y = _scroll.scrollbar_y && _scroll.scrollbar_y->visible() &&
                                      detail::is_scrollbar_y_drag(drag_id, rect().id.widget_id);
        const bool drag_scrollbar_x = _scroll.scrollbar_x && _scroll.scrollbar_x->visible() &&
                                      detail::is_scrollbar_x_drag(drag_id, rect().id.widget_id);
        if (!drag_scrollbar_y && !drag_scrollbar_x) return;

        const bool thumb_drag = detail::is_scrollbar_thumb_drag(drag_id);
        if (state == key_press_state::release) return;
        // the click handler captures the grab offset before the first mouse movement.

        bool is_offset_changed = false;
        if (drag_scrollbar_y)
        {
            is_offset_changed = thumb_drag ? _scroll.scrollbar_y->scroll_thumb_to_mouse_pos(ctx.io.mouse_pos)
                                           : _scroll.scrollbar_y->scroll_thumb_by_drag_delta(delta);
        }
        if (drag_scrollbar_x)
        {
            is_offset_changed = thumb_drag ? _scroll.scrollbar_x->scroll_thumb_to_mouse_pos(ctx.io.mouse_pos)
                                           : _scroll.scrollbar_x->scroll_thumb_by_drag_delta(delta);
        }
        (void)is_offset_changed;
    }

    collapse_header::collapse_header(u32 id, string_view label, bool expanded, struct widget_flags widget_flags,
                                     u32 style_tag_id)
        : block(id, widget_flags, AUIK_TAG_COLLAPSE_HEADER),
          _style({theme::STYLE_ID_INVALID, style_tag_id}),
          _expanded(expanded)
    {
        set_size({AUIK_SIZE_X_FILL, AUIK_SIZE_Y_FIT});
        add_event_flags(event_flags::click);
        set_rect_tag_id(current_header_style_tag());
        _label = acul::alloc<text>(AUIK_TAG_TEXT, label, amal::vec2{0.0f, 0.0f}, widget_flags::visible,
                                   make_text_layout_flags(text_overflow_mode::ellipsis));
        _label->set_style_tag(AUIK_STYLE_TAG_NO_PAD);
        _label->set_parent(this);
        _trigger = acul::alloc<detail::popup_trigger>(_trigger_style_tag, AUIK_TAG_COLLAPSE_HEADER_TRIGGER,
                                                      AUIK_ICON_CHEVRON_RIGHT, AUIK_ICON_CHEVRON_DOWN, true,
                                                      amal::half_pi<f32>());
        _trigger->set_update_target(this);
        _trigger->set_hit_id(make_element_id(id, AUIK_TAG_COLLAPSE_HEADER_TRIGGER, 0u));
        _trigger->set_open(_expanded);
        _header_rect = detail::make_rect_data(id, current_header_style_tag());
        _content_rect = detail::make_rect_data(id, _content_style.tag_id);
    }

    collapse_header::~collapse_header()
    {
        if (_label)
        {
            acul::release(_label);
            _label = nullptr;
        }
        if (_trigger)
        {
            acul::release(_trigger);
            _trigger = nullptr;
        }
    }

    void collapse_header::set_label(string_view value)
    {
        if (!_label) return;
        const acul::string next = value.str ? value.str : "";
        if (_label->str() == next && (!value.translated || _label->translated_text())) return;
        _label->set_text(value);
        if (!mark_changed()) invalidate_layout();
    }

    const acul::string &collapse_header::label() const
    {
        static const acul::string empty;
        return _label ? _label->str() : empty;
    }

    void collapse_header::set_expanded(bool value)
    {
        if (_expanded == value) return;
        _expanded = value;
        invalidate_layout_measure();
    }

    void collapse_header::sync_expanded_state()
    {
        _style.id = theme::STYLE_ID_INVALID;
        if (_expanded) _content_style.id = theme::STYLE_ID_INVALID;
        set_rect_tag_id(current_header_style_tag());
        _header_rect.id.tag_id = current_header_style_tag();
        if (_trigger) _trigger->set_open(_expanded);
    }

    void collapse_header::set_style_tag(u32 tag_id)
    {
        if (_style.tag_id == tag_id) return;
        _style = {theme::STYLE_ID_INVALID, tag_id};
        set_rect_tag_id(current_header_style_tag());
        _header_rect.id.tag_id = current_header_style_tag();
        invalidate_layout();
    }

    void collapse_header::set_closed_style_tag(u32 tag_id)
    {
        if (_closed_style_tag == tag_id) return;
        _closed_style_tag = tag_id;
        if (!_expanded)
        {
            set_rect_tag_id(current_header_style_tag());
            _header_rect.id.tag_id = current_header_style_tag();
        }
        invalidate_layout();
    }

    void collapse_header::set_content_style_tag(u32 tag_id)
    {
        if (_content_style.tag_id == tag_id) return;
        _content_style = {theme::STYLE_ID_INVALID, tag_id};
        _content_rect.id.tag_id = tag_id;
        invalidate_layout();
    }

    void collapse_header::set_trigger_style_tag(u32 tag_id)
    {
        if (_trigger_style_tag == tag_id) return;
        _trigger_style_tag = tag_id;
        if (_trigger)
        {
            acul::release(_trigger);
            _trigger = acul::alloc<detail::popup_trigger>(_trigger_style_tag, AUIK_TAG_COLLAPSE_HEADER_TRIGGER,
                                                          AUIK_ICON_CHEVRON_RIGHT, AUIK_ICON_CHEVRON_DOWN, true,
                                                          amal::half_pi<f32>());
            _trigger->set_update_target(this);
            _trigger->set_hit_id(make_element_id(id(), AUIK_TAG_COLLAPSE_HEADER_TRIGGER, 0u));
            _trigger->set_open(_expanded);
        }
        invalidate_layout();
    }

    style_update_flags collapse_header::update_style()
    {
        const u32 parent_id = parent() ? parent()->id() : 0u;
        const u32 header_style_tag = current_header_style_tag();
        if (rect().id.tag_id != header_style_tag) set_rect_tag_id(header_style_tag);
        _header_rect.id.tag_id = header_style_tag;
        style_selector header_style{_style.id, header_style_tag};
        style_update_flags out = resolve_style_selector(header_style, id(), parent_id, style_state());
        _style.id = header_style.id;
        if (_label) out |= _label->update_style_invalidated();
        if (_trigger) out |= _trigger->update_style(id(), parent_id, style_state());
        if (_expanded) out |= resolve_style_selector(_content_style, _content_style.tag_id, id(), style_state::normal);
        if (_expanded)
        {
            for (auto *child : children)
                if (child && child->visible()) out |= child->update_style_invalidated();
        }
        return out;
    }

    amal::vec2 collapse_header::compute_content_min_size()
    {
        amal::vec2 required{0.0f, 0.0f};
        if (!_expanded) return required;
        for (auto *child : children)
        {
            if (!child || !child->visible()) continue;
            child->update_layout_min_size();
            const auto child_required = child->required_size();
            required.x = amal::max(required.x, child_required.x);
            required.y += child_required.y;
        }
        return required;
    }

    void collapse_header::update_layout_min_size_force()
    {
        if (_style.id == theme::STYLE_ID_INVALID || (_expanded && _content_style.id == theme::STYLE_ID_INVALID))
            update_style();
        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();
        amal::vec4 content_margin{0.0f};
        amal::vec4 content_padding{0.0f};
        if (_expanded)
        {
            const auto &content_style = get_theme()->get_style(_content_style.id);
            content_margin = content_style.margin();
            content_padding = content_style.padding();
        }

        if (_trigger) _trigger->update_layout_min_size_force({0.0f, 0.0f}, true);
        if (_label) _label->update_layout_min_size();
        const amal::vec2 trigger_required = _trigger ? _trigger->required_size() : amal::vec2{0.0f, 0.0f};
        const amal::vec2 label_required = _label ? _label->required_size() : amal::vec2{0.0f, 0.0f};
        const f32 spacing = amal::max(style.inline_spacing(), 0.0f);
        const f32 header_w = padding.x + padding.z + trigger_required.x + spacing + label_required.x;
        const f32 header_h =
            amal::max(style.min_height(), padding.y + padding.w + amal::max(trigger_required.y, label_required.y));

        const amal::vec2 content_required = compute_content_min_size();
        const amal::vec2 content_outer = _expanded
                                             ? amal::vec2{content_margin.x + content_margin.z + content_padding.x +
                                                              content_padding.z + content_required.x,
                                                          content_margin.y + content_margin.w + content_padding.y +
                                                              content_padding.w + content_required.y}
                                             : amal::vec2{0.0f, 0.0f};
        // stretch controls the arranged width, but the intrinsic width must still describe
        // the content. fit-content ancestors and horizontal overflow detection both rely on it.
        const f32 resolved_w = amal::max(header_w, content_outer.x);
        set_required_size({margin.x + margin.z + resolved_w, margin.y + margin.w + header_h + content_outer.y});
    }

    void collapse_header::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();
        if (_style.id == theme::STYLE_ID_INVALID || (_expanded && _content_style.id == theme::STYLE_ID_INVALID))
            update_style();

        const auto &style = get_theme()->get_style(_style.id);
        const amal::vec4 margin = style.margin();
        const amal::vec4 padding = style.padding();
        amal::vec4 content_margin{0.0f};
        amal::vec4 content_padding{0.0f};
        if (_expanded)
        {
            const auto &content_style = get_theme()->get_style(_content_style.id);
            content_margin = content_style.margin();
            content_padding = content_style.padding();
        }
        const f32 spacing = amal::max(style.inline_spacing(), 0.0f);
        const amal::vec2 layout_origin = position();
        const amal::vec2 inner_required = {amal::max(required_size().x - margin.x - margin.z, 0.0f),
                                           amal::max(required_size().y - margin.y - margin.w, 0.0f)};
        amal::vec2 inner_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                                 amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (width_fixed() || inner_size.x <= 0.0f) inner_size.x = amal::max(inner_size.x, inner_required.x);
        inner_size.y = amal::max(inner_size.y, inner_required.y);

        set_position({layout_origin.x + margin.x, layout_origin.y + margin.y});
        widget::set_layout_size(inner_size);
        widget::update_layout(true);
        set_clip_id(content_clip_id());

        const amal::vec2 trigger_required = _trigger ? _trigger->required_size() : amal::vec2{0.0f, 0.0f};
        const amal::vec2 label_required = _label ? _label->required_size() : amal::vec2{0.0f, 0.0f};
        const f32 header_h =
            amal::max(style.min_height(), padding.y + padding.w + amal::max(trigger_required.y, label_required.y));
        _header_rect.id = make_element_id(id(), current_header_style_tag());
        _header_rect.bounds = {position(), {size().x, header_h}};
        _header_rect.clip_id = clip_id();

        const f32 content_y = position().y + padding.y;
        f32 cursor_x = position().x + padding.x;
        if (_trigger)
        {
            const f32 trigger_y =
                content_y + amal::max((header_h - padding.y - padding.w - trigger_required.y) * 0.5f, 0.0f);
            _trigger->update_layout({{cursor_x, trigger_y}, trigger_required}, clip_id());
            cursor_x += trigger_required.x + spacing;
        }
        if (_label)
        {
            const f32 label_y =
                content_y + amal::max((header_h - padding.y - padding.w - label_required.y) * 0.5f, 0.0f);
            const f32 label_w = amal::max(size().x - padding.z - (cursor_x - position().x), 0.0f);
            _label->set_position({cursor_x, label_y});
            _label->set_layout_size({label_w, label_required.y});
            _label->update_layout(true);
        }

        if (_expanded)
        {
            const amal::vec2 content_pos{position().x + content_margin.x, position().y + header_h + content_margin.y};
            const amal::vec2 content_size{amal::max(size().x - content_margin.x - content_margin.z, 0.0f),
                                          amal::max(size().y - header_h - content_margin.y - content_margin.w, 0.0f)};
            _content_rect.id = make_element_id(id(), _content_style.tag_id);
            _content_rect.bounds = {content_pos, content_size};
            _content_rect.clip_id = clip_id();
            const amal::vec2 child_pos{content_pos.x + content_padding.x, content_pos.y + content_padding.y};
            const amal::vec2 child_size{amal::max(content_size.x - content_padding.x - content_padding.z, 0.0f),
                                        amal::max(content_size.y - content_padding.y - content_padding.w, 0.0f)};
            layout_children({child_pos, child_size});
        }
    }

    void collapse_header::layout_children(const amal::rect &content_rect)
    {
        detail::layout_child_widgets(this, children, _child_layouts, content_rect, resolved_inline_spacing());
    }

    void collapse_header::translate(const amal::vec2 &delta)
    {
        if (delta.x == 0.0f && delta.y == 0.0f) return;
        widget::translate(delta);
        _header_rect.bounds.offset += delta;
        _content_rect.bounds.offset += delta;
        if (_trigger) _trigger->translate(delta);
        if (_label) _label->translate(delta);
        if (_expanded)
        {
            for (auto *child : children)
                if (child && child->visible()) child->translate(delta);
        }
    }

    void collapse_header::rebuild_clip_rects()
    {
        set_clip_id(content_clip_id());
        _header_rect.clip_id = clip_id();
        _content_rect.clip_id = clip_id();
        if (_trigger) _trigger->rebuild_clip_rects(clip_id());
        if (_label)
        {
            _label->set_clip_id(content_clip_id());
            _label->rebuild_clip_rects();
        }
        if (_expanded)
        {
            for (auto *child : children)
                if (child && child->visible()) child->rebuild_clip_rects();
        }
    }

    void collapse_header::reset_draw_records()
    {
        _header_bg = {};
        _content_bg = {};
        if (_trigger) _trigger->reset_draw_records();
        if (_label) _label->reset_draw_records();
        for (auto *child : children)
            if (child) child->reset_draw_records();
    }

    void collapse_header::invalidate_style()
    {
        block::invalidate_style();
        if (_trigger) _trigger->invalidate_style();
        if (_label) _label->invalidate_style();
    }

    bool collapse_header::update_locale()
    {
        bool changed = block::update_locale();
        if (_label) changed |= _label->update_locale();
        return changed;
    }

    void collapse_header::update_depth(const amal::vec2 &depth_range)
    {
        widget::update_depth(depth_range);
        detail::depth_cursor cursor(this->depth_range(), 3u);
        const amal::vec2 content_range = cursor.next(1u);
        const amal::vec2 header_bg_range = cursor.next(1u);
        const amal::vec2 header_content_range = cursor.next(1u);
        if (_trigger)
        {
            _trigger->update_depth(header_content_range);
        }
        if (_label)
        {
            _label->update_depth(header_content_range);
        }
        for (auto *child : children)
        {
            if (!child || !child->visible()) continue;
            child->update_depth(content_range);
        }
        _header_rect.depth = detail::next_depth(detail::depth_background_range(header_bg_range));
        _header_rect.hit_depth = _header_rect.depth;
        _content_rect.depth = detail::next_depth(detail::depth_background_range(content_range));
        _content_rect.hit_depth = _content_rect.depth;
    }

    void collapse_header::back_hit_depth()
    {
        block::back_hit_depth();
        if (_trigger) _trigger->back_hit_depth();
        if (_label) _label->back_hit_depth();
        _header_rect.hit_depth = rect().hit_depth;
        _content_rect.hit_depth = _header_rect.hit_depth;
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
    }

    void collapse_header::restore_hit_depth()
    {
        block::restore_hit_depth();
        if (_trigger) _trigger->restore_hit_depth();
        if (_label) _label->restore_hit_depth();
        _header_rect.hit_depth = _header_rect.depth;
        _content_rect.hit_depth = _content_rect.depth;
        detail::get_context().dirty_flags |= dirty_flags::hit_rect_update;
    }

    void collapse_header::draw(draw_ctx &ctx)
    {
        if (!visible() && !(ctx.reason & draw_reason_flags::invalidate)) return;
        auto *quads_stream = get_primary_quads_stream();
        quads_instance_data bg{};
        bool bg_visible = true;
        if (!(ctx.reason & draw_reason_flags::invalidate))
        {
            bg.rect = _header_rect.bounds;
            bg.z_order = _header_rect.depth;
            bg_visible = fill_quads_instance_by_style(get_theme()->get_style(_style.id), clip_id(), bg);
        }
        emit_quads_instance(ctx, quads_stream, _header_bg, bg, _header_rect, bg_visible, can_emit_hit(ctx));
        if (_trigger) _trigger->draw(ctx, false);
        if (_label)
        {
            draw_ctx label_ctx = ctx;
            label_ctx.hit_allowed = false;
            _label->draw_local(label_ctx);
        }
        if (_expanded)
        {
            quads_instance_data content_bg{};
            bool content_bg_visible = true;
            if (!(ctx.reason & draw_reason_flags::invalidate))
            {
                content_bg.rect = _content_rect.bounds;
                content_bg.z_order = _content_rect.depth;
                content_bg_visible =
                    fill_quads_instance_by_style(get_theme()->get_style(_content_style.id), clip_id(), content_bg);
            }
            emit_quads_instance(ctx, quads_stream, _content_bg, content_bg, _content_rect, content_bg_visible, false);
            const amal::vec4 content_clip = detail::child_culling_rect(*this, ctx);
            for (auto *child : children)
            {
                if (!child || (!child->visible() && !(ctx.reason & draw_reason_flags::invalidate))) continue;
                detail::draw_child_in_clip(child, ctx, content_clip);
            }
        }
    }

    void collapse_header::on_click(mouse_key key, key_press_state state, u32 click_count)
    {
        (void)click_count;
        if (key != mouse_key::left || state != key_press_state::press) return;
        const auto hover = detail::get_context().hover_id;
        if (hover.widget_id != id() || hover.tag_id != current_header_style_tag()) return;
        add_render_command<detail::click_event_traits>(this, [this]() {
            toggle();
            mark_changed();
        });
        mark_host_refresh_request();
    }

    void collapse_header::on_change(change_event &event)
    {
        if (event.target != id() || !attached()) return;
        sync_expanded_state();
        if (!_expanded)
        {
            for (auto *child : children)
                if (child) child->invalidate_draw_commands(draw_reason_flags::layout);
            if (_content_bg.render_id != AUIK_INVALID_DRAW_DATA_ID)
            {
                if (auto *stream = get_primary_quads_stream(); stream && stream->invalidate_data_in_stream)
                    stream->invalidate_data_in_stream(stream, _content_bg);
                _content_bg = {};
            }
        }
        // An animation tick can redraw the header before the queued parent layout runs.
        update_style();
        if (_trigger) _trigger->start_icon_animation(_expanded);
        invalidate_layout();

        if (!(widget_flags & widget_flags::cache_global)) return;
        const auto state = detail::find_widget_global_cache(id());
        if (state && state->signature() == AUIK_TAG_COLLAPSE_HEADER_STATE)
            acul::static_pointer_cast<detail::collapse_header_state_data>(state)->expanded = _expanded;
    }

    u32 collapse_header::current_header_style_tag() const { return _expanded ? _style.tag_id : _closed_style_tag; }

    void collapse_header::on_attach()
    {
        if (widget_flags & widget_flags::cache_global)
        {
            const auto state = detail::find_widget_global_cache(id());
            if (state && state->signature() == AUIK_TAG_COLLAPSE_HEADER_STATE)
                set_expanded(acul::static_pointer_cast<detail::collapse_header_state_data>(state)->expanded);
            else
            {
                auto value = acul::make_shared<detail::collapse_header_state_data>();
                value->expanded = _expanded;
                detail::set_widget_global_cache(id(), value);
            }
        }
        sync_expanded_state();
        block::on_attach();
    }

    void collapse_header::on_detach() { block::on_detach(); }

    void collapse_header::invalidate_layout()
    {
        invalidate_layout_measure();
        auto *layout_parent = parent();
        if (!layout_parent || clip_id() == 0xFFFFu || layout_parent->clip_id() == 0xFFFFu) return;

        // arrange from the owning window so margins start from the parent's allocated bounds.
        sync_widget(style_update_flags::layout | style_update_flags::parent_layout | style_update_flags::redraw);
    }

    style_update_flags dummy::update_style()
    {
        if (_style_tag_id == 0u) return style_update_flags::none;
        const auto flags = resolve_style_selector(_style, id(), parent() ? parent()->id() : 0u, style_state());
        apply_style_layout(get_theme()->get_style(_style.id));
        return flags;
    }

    void dummy::update_layout_min_size_force()
    {
        amal::vec4 margin{0.0f};
        amal::vec4 padding{0.0f};
        if (_style_tag_id != 0u && _style.id != theme::STYLE_ID_INVALID)
        {
            const auto &style = get_theme()->get_style(_style.id);
            margin = style.margin();
            padding = style.padding();
        }
        set_required_size({margin.x + margin.z + padding.x + padding.z + size().x,
                           margin.y + margin.w + padding.y + padding.w + size().y});
    }

    void dummy::update_layout(bool min_size_known)
    {
        if (layout_measure_required(min_size_known)) update_layout_min_size_force();
        amal::vec4 margin{0.0f};
        if (_style_tag_id != 0u)
        {
            if (_style.id == theme::STYLE_ID_INVALID) update_style();
            margin = get_theme()->get_style(_style.id).margin();
        }
        const amal::vec2 min_size = {amal::max(required_size().x - margin.x - margin.z, 0.0f),
                                     amal::max(required_size().y - margin.y - margin.w, 0.0f)};
        amal::vec2 layout_size = {amal::max(size().x - margin.x - margin.z, 0.0f),
                                  amal::max(size().y - margin.y - margin.w, 0.0f)};
        if (width_fill() || width_fixed()) layout_size.x = amal::max(layout_size.x, min_size.x);
        else layout_size.x = min_size.x;
        if (height_fill() || height_fixed()) layout_size.y = amal::max(layout_size.y, min_size.y);
        else layout_size.y = min_size.y;
        if (parent()) set_position(position() + amal::vec2{margin.x, margin.y});
        set_layout_size(layout_size);
        widget::update_layout(true);
    }

    namespace
    {
        struct block_header_data
        {
            detail::widget_common_data common{};
            amal::vec2 explicit_size = AUIK_SIZE_FIT;
        };

        void write_block_children(acul::bin_stream &stream, const block &block)
        {
            acul::vector<class widget *> blocks;
            acul::vector<child_layout_flags> layouts;
            blocks.reserve(block.children.size());
            layouts.reserve(block.children.size());
            const auto &child_layouts = block.child_layouts();
            for (size_t child_i = 0u; child_i < block.children.size(); ++child_i)
            {
                auto *child = block.children[child_i];
                if (!child || !(child->widget_flags & widget_flags::cache_snapshot)) continue;
                blocks.push_back(child);
                layouts.push_back(child_i < child_layouts.size() ? child_layouts[child_i]
                                                                 : default_child_layout_flags());
            }
            stream.write(layouts);
            stream.write(blocks);
        }

        bool read_block_children(acul::bin_stream &stream, block *block)
        {
            acul::vector<class widget *> children;
            const auto initial_child_count = block->children.size();
            try
            {
                acul::vector<child_layout_flags> layouts;
                stream.read(layouts).read(children);
                if (children.size() != layouts.size())
                {
                    for (auto *child : children)
                        if (child) acul::release(child);
                    return false;
                }

                block->add_children(children, layouts);
                return true;
            }
            catch (...)
            {
                // add_children appends a prefix of the non-null children in input order.
                auto adopted_count = block->children.size() - initial_child_count;
                for (auto *child : children)
                {
                    if (!child) continue;
                    if (adopted_count != 0) --adopted_count;
                    else acul::release(child);
                }
                return false;
            }
        }

        void write_block_payload(acul::bin_stream &stream, const block &block)
        {
            detail::write_widget_common_data(stream, block);
            stream.write(block.explicit_size());
            write_block_children(stream, block);
        }

        block_header_data read_block_header_data(acul::bin_stream &stream)
        {
            block_header_data out{};
            out.common = detail::read_widget_common_data(stream);
            stream.read(out.explicit_size);
            return out;
        }

        void apply_block_header_data(block *block, const block_header_data &header)
        {
            detail::apply_widget_common_data(block, header.common);
            block->set_size(header.explicit_size);
        }

        static u16 serializable_widget_ref_flags(widget_flags flags)
        {
            return static_cast<u32>(flags) &
                   static_cast<u32>(widget_flags::visible | widget_flags::cache_snapshot | widget_flags::cache_global);
        }

        void write_widget_ref_common_data(acul::bin_stream &stream, const widget_ref &widget)
        {
            stream.write(widget.id())
                .write(serializable_widget_ref_flags(widget.widget_flags))
                .write(static_cast<u16>(widget.forward_to_parent))
                .write(widget.bounds().offset)
                .write(widget.bounds().size)
                .write(widget.inline_size());
        }

        void sanitize_widget_ref_common_data(detail::widget_common_data &common)
        {
            common.widget_flags = serializable_widget_ref_flags(widget_flags(common.widget_flags));
        }

        void write_block(acul::bin_stream &stream, umbf::block *block)
        {
            write_block_payload(stream, *static_cast<class block *>(block));
        }

        umbf::block *read_block(acul::bin_stream &stream)
        {
            const auto header = read_block_header_data(stream);
            auto *block =
                acul::alloc<class block>(header.common.id, widget_flags(header.common.widget_flags), AUIK_TAG_BLOCK);
            apply_block_header_data(block, header);
            if (!read_block_children(stream, block))
            {
                acul::release(block);
                throw acul::runtime_error("failed to read block children");
            }
            return block;
        }

        void write_draw_block(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<draw_block *>(block);
            write_block_payload(stream, *widget);
            stream.write(widget->style_tag())
                .write(static_cast<u32>(widget->draw_block_flags()))
                .write(widget->content_padding())
                .write(widget->scrollbar_track_style_tag())
                .write(widget->scrollbar_thumb_style_tag());
        }

        umbf::block *read_draw_block(acul::bin_stream &stream)
        {
            const auto header = read_block_header_data(stream);
            auto *widget = acul::alloc<draw_block>(header.common.id, widget_flags(header.common.widget_flags),
                                                   AUIK_TAG_DRAW_BLOCK);
            apply_block_header_data(widget, header);
            if (!read_block_children(stream, widget))
            {
                acul::release(widget);
                throw acul::runtime_error("failed to read draw block children");
            }

            u32 style_tag = 0u;
            u32 draw_flags = 0u;
            amal::vec4 content_padding{0.0f};
            u32 scrollbar_track_style_tag = AUIK_STYLE_TAG_SCROLLBAR_TRACK_INTERNAL;
            u32 scrollbar_thumb_style_tag = AUIK_STYLE_TAG_SCROLLBAR_THUMB_INTERNAL;
            stream.read(style_tag)
                .read(draw_flags)
                .read(content_padding)
                .read(scrollbar_track_style_tag)
                .read(scrollbar_thumb_style_tag);

            widget->set_style_tag(style_tag);
            widget->set_draw_block_flags(draw_block_flags(draw_flags));
            widget->set_content_padding(content_padding);
            widget->set_scrollbar_style_tags(scrollbar_track_style_tag, scrollbar_thumb_style_tag);
            return widget;
        }

        void write_widget_ref(acul::bin_stream &stream, umbf::block *block)
        {
            write_widget_ref_common_data(stream, *static_cast<widget_ref *>(block));
        }

        umbf::block *read_widget_ref(acul::bin_stream &stream)
        {
            auto common = detail::read_widget_common_data(stream);
            sanitize_widget_ref_common_data(common);
            auto *widget = acul::alloc<widget_ref>(nullptr, widget_flags(common.widget_flags));
            detail::apply_widget_common_data(widget, common);
            return widget;
        }

        struct stack_child_data
        {
            widget *block = nullptr;
            depth_zone layer = depth_zone::work;
        };

        acul::vector<stack_child_data> collect_stack_children(const widget_stack &stack)
        {
            acul::vector<stack_child_data> out;
            const auto &children = stack.children();
            for (size_t child_i = 0u; child_i < children.size(); ++child_i)
            {
                auto *child = children[child_i];
                if (!child || !(child->widget_flags & widget_flags::cache_snapshot)) continue;
                out.push_back({child, child->depth_zone()});
            }
            return out;
        }

        void write_widget_stack(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<widget_stack *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(static_cast<u32>(widget->active_index()));

            auto children = collect_stack_children(*widget);
            stream.write(static_cast<u32>(children.size()));

            acul::vector<class widget *> blocks;
            blocks.reserve(children.size());
            for (const auto &child : children)
            {
                stream.write(static_cast<u32>(child.layer));
                blocks.push_back(child.block);
            }
            stream.write(blocks);
        }

        umbf::block *read_widget_stack(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            u32 active_index = 0u;
            u32 child_count = 0u;
            stream.read(active_index).read(child_count);

            acul::vector<depth_zone> layers;
            layers.reserve(child_count);
            for (u32 child_i = 0u; child_i < child_count; ++child_i)
            {
                u32 layer = static_cast<u32>(depth_zone::work);
                stream.read(layer);
                layers.push_back(static_cast<depth_zone>(layer));
            }

            acul::vector<class widget *> children;
            stream.read(children);

            if (children.size() != layers.size())
            {
                for (auto *child : children)
                    if (child) acul::release(child);
                throw acul::runtime_error("invalid widget stack child count");
            }

            auto *widget = acul::alloc<widget_stack>(widget_flags(common.widget_flags));
            detail::apply_widget_common_data(widget, common);
            size_t restored_active_index = 0u;
            bool active_child_restored = false;
            for (u32 child_i = 0u; child_i < child_count; ++child_i)
            {
                auto *child = children[child_i];
                if (!child) continue;
                const size_t restored_index = widget->child_count();
                switch (child_i < layers.size() ? layers[child_i] : depth_zone::work)
                {
                    case depth_zone::background:
                        widget->add_child_to_background(child);
                        break;
                    case depth_zone::foreground:
                        widget->add_child_to_foreground(child);
                        break;
                    case depth_zone::work:
                    default:
                        widget->add_child(child);
                        break;
                }
                if (child_i == active_index)
                {
                    restored_active_index = restored_index;
                    active_child_restored = true;
                }
            }
            widget->set_active_index(active_child_restored ? restored_active_index : 0u);
            return widget;
        }

        void write_collapse_header(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<collapse_header *>(block);
            write_block_payload(stream, *widget);
            const bool translated = widget->translated_label();
            const char *literal = translated ? widget->label_literal() : nullptr;
            detail::write_localized_string(stream, translated ? acul::string(literal ? literal : "") : widget->label(),
                                           translated);
            stream.write(widget->expanded())
                .write(widget->style_tag())
                .write(widget->closed_style_tag())
                .write(widget->content_style_tag())
                .write(widget->trigger_style_tag());
        }

        void write_collapse_header_state(acul::bin_stream &stream, umbf::block *block)
        {
            const auto *state = static_cast<detail::collapse_header_state_data *>(block);
            stream.write(state->widget_id).write(state->expanded);
        }

        umbf::block *read_collapse_header_state(acul::bin_stream &stream)
        {
            auto *state = acul::alloc<detail::collapse_header_state_data>();
            stream.read(state->widget_id).read(state->expanded);
            return state;
        }

        umbf::block *read_collapse_header(acul::bin_stream &stream)
        {
            const auto header = read_block_header_data(stream);
            auto *widget =
                acul::alloc<collapse_header>(header.common.id, acul::string{}, true,
                                             widget_flags(header.common.widget_flags), AUIK_STYLE_TAG_COLLAPSE_HEADER);
            apply_block_header_data(widget, header);
            if (!read_block_children(stream, widget))
            {
                acul::release(widget);
                throw acul::runtime_error("failed to read collapse header children");
            }

            const auto label = detail::read_localized_string(stream);
            bool expanded = true;
            u32 style_tag = AUIK_STYLE_TAG_COLLAPSE_HEADER;
            u32 closed_style_tag = AUIK_STYLE_TAG_COLLAPSE_HEADER_CLOSED;
            u32 content_style_tag = AUIK_STYLE_TAG_COLLAPSE_HEADER_CONTENT;
            u32 trigger_style_tag = AUIK_STYLE_TAG_COLLAPSE_HEADER_TRIGGER;
            stream.read(expanded)
                .read(style_tag)
                .read(closed_style_tag)
                .read(content_style_tag)
                .read(trigger_style_tag);

            widget->set_label(string_view{label.text.c_str(), label.translated});
            widget->set_expanded(expanded);
            widget->set_style_tag(style_tag);
            widget->set_closed_style_tag(closed_style_tag);
            widget->set_content_style_tag(content_style_tag);
            widget->set_trigger_style_tag(trigger_style_tag);
            return widget;
        }

        void write_dummy(acul::bin_stream &stream, umbf::block *block)
        {
            auto *widget = static_cast<dummy *>(block);
            detail::write_widget_common_data(stream, *widget);
            stream.write(widget->style_tag());
        }

        umbf::block *read_dummy(acul::bin_stream &stream)
        {
            const auto common = detail::read_widget_common_data(stream);
            u32 style_tag = 0u;
            stream.read(style_tag);

            auto *widget = acul::alloc<dummy>(common.id, common.inline_size, widget_flags(common.widget_flags));
            widget->set_style_tag(style_tag);
            detail::apply_widget_common_data(widget, common);
            return widget;
        }
    } // namespace

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream block{read_block, write_block};
        extern AUIK_EXPORT const umbf::registry::block_stream draw_block{read_draw_block, write_draw_block};
        extern AUIK_EXPORT const umbf::registry::block_stream widget_stack{read_widget_stack, write_widget_stack};
        extern AUIK_EXPORT const umbf::registry::block_stream widget_ref{read_widget_ref, write_widget_ref};
        extern AUIK_EXPORT const umbf::registry::block_stream collapse_header{read_collapse_header,
                                                                              write_collapse_header};
        extern AUIK_EXPORT const umbf::registry::block_stream collapse_header_state{read_collapse_header_state,
                                                                                    write_collapse_header_state};
        extern AUIK_EXPORT const umbf::registry::block_stream dummy{read_dummy, write_dummy};
    } // namespace streams
} // namespace auik
