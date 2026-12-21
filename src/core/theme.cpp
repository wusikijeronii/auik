#include <acul/utility.hpp>
#include <auik/theme.hpp>

namespace auik
{
    using namespace detail;
    constexpr style_property_flags g_style_inheritable_mask =
        style_property_flags::text_color | style_property_flags::text_size | style_property_flags::font |
        style_property_flags::inline_spacing;
    constexpr style_property_flags g_style_all_mask = acul::flag_traits<style_property_flags>::all_flags;
    constexpr style_property_flags g_style_non_inheritable_mask = g_style_all_mask & ~g_style_inheritable_mask;

    struct resolved_style_desc
    {
        const class style *style = nullptr;
        style_property_flags take = style_property_flags::none;
    };

    static inline void apply_desc_masked(style &out, const style &d, style_property_flags take)
    {
        if (take & style_property_flags::padding) out.padding(d.padding());
        if (take & style_property_flags::margin) out.margin(d.margin());
        if (take & style_property_flags::background_color) out.background_color(d.background_color());
        if (take & style_property_flags::text_color) out.text_color(d.text_color());
        if (take & style_property_flags::border_color) out.border_color(d.border_color());
        if (take & style_property_flags::border_radius) out.border_radius(d.border_radius());
        if (take & style_property_flags::border_thickness) out.border_thickness(d.border_thickness());
        if (take & style_property_flags::border_mask) out.border_mask(d.border_mask());
        if (take & style_property_flags::corner_mask) out.corner_mask(d.corner_mask());
        if (take & style_property_flags::text_size) out.text_size(d.text_size());
        if (take & style_property_flags::font) out.font(d.font());
        if (take & style_property_flags::inline_spacing) out.inline_spacing(d.inline_spacing());
        if (take & style_property_flags::width) out.width(d.width());
        if (take & style_property_flags::height) out.height(d.height());
        if (take & style_property_flags::min_width) out.min_width(d.min_width());
        if (take & style_property_flags::min_height) out.min_height(d.min_height());
        if (take & style_property_flags::max_width) out.max_width(d.max_width());
        if (take & style_property_flags::max_height) out.max_height(d.max_height());
        if (take & style_property_flags::extra)
        {
            for (const style_extra *extra = d.extra(); extra; extra = extra->next)
                out.copy_extra(*extra, style::extra_data(extra));
        }
    }

    style_id theme::get_resolved_style(u32 type, u32 id, u32 parent, enum style_state state)
    {
        detail::style_property_flags need_inh = g_style_inheritable_mask;
        detail::style_property_flags need_non_inh = g_style_non_inheritable_mask;
        const bool use_normal_fallback = state != style_state::normal;
        size_t resolve_seed = 0;
        resolved_style_desc chain[8u]{};
        u32 chain_count = 0u;

        const auto push_chain = [&](const style *desc, style_property_flags take) {
            if (!desc || static_cast<u32>(take) == 0u) return;
            ACUL_ASSERT(chain_count < 8u && "resolved style chain overflow");
            chain[chain_count++] = {desc, take};
        };

        const auto collect_from_desc = [&](const style *desc) {
            if (!desc) return;

            const auto take_non_inh = desc->mask() & need_non_inh;
            const auto take_inh = desc->mask() & need_inh;
            const auto disable_non_inh = desc->disabled_mask() & need_non_inh;
            const auto disable_inh = desc->disabled_mask() & need_inh;
            push_chain(desc, take_non_inh | take_inh);
            need_non_inh &= ~(take_non_inh | disable_non_inh);
            need_inh &= ~(take_inh | disable_inh);
        };

        const auto collect_inheritable_only_desc = [&](const style *desc) {
            if (!desc) return;
            const auto take_inh = desc->mask() & need_inh;
            const auto disable_inh = desc->disabled_mask() & need_inh;
            push_chain(desc, take_inh);
            need_inh &= ~(take_inh | disable_inh);
        };

        const auto apply_from_key = [&](u32 key, bool inheritable_only, u8 source_id) {
            auto consume_cache_key = [&](const style *desc, style_state source_state) {
                if (!desc) return;
                const auto prev_non_inh = need_non_inh;
                const auto prev_inh = need_inh;
                if (inheritable_only) collect_inheritable_only_desc(desc);
                else collect_from_desc(desc);

                const auto used_non_inh = prev_non_inh & ~need_non_inh;
                const auto used_inh = prev_inh & ~need_inh;
                const style_property_flags used = used_non_inh | used_inh;
                if (static_cast<u32>(used) == 0) return;

                acul::hash_combine(resolve_seed, source_id);
                acul::hash_combine(resolve_seed, key);
                acul::hash_combine(resolve_seed, static_cast<u8>(source_state));
                acul::hash_combine(resolve_seed, static_cast<u32>(used));
            };

            const style *desc_state = get_desc_style(key, state);
            consume_cache_key(desc_state, state);

            if (!use_normal_fallback) return;
            const style *desc_normal = get_desc_style(key, style_state::normal);
            consume_cache_key(desc_normal, style_state::normal);
        };

        // non-inheritable: id -> type -> global
        // inheritable: id -> type -> parent -> global
        if (id != 0u) apply_from_key(id, false, 1);
        if (type != 0u) apply_from_key(type, false, 2);
        if (parent != 0u) apply_from_key(parent, true, 3);
        apply_from_key(AUIK_STYLE_TAG_GLOBAL, false, 4);

        const u64 cache_key = static_cast<u64>(resolve_seed);
        auto it_cache = _resolved.find(cache_key);
        if (it_cache != _resolved.end()) return it_cache->second;

        size_t extra_storage_size = 0u;
        for (u32 i = 0u; i < chain_count; ++i)
        {
            if (!(chain[i].take & style_property_flags::extra)) continue;
            for (const style_extra *extra = chain[i].style->extra(); extra; extra = extra->next)
                extra_storage_size += style::extra_storage_size(extra->size);
        }

        const style_id resolved_id = static_cast<style_id>(_resolved_pool.size());
        auto *resolved = acul::alloc<style>(extra_storage_size);
        for (u32 i = 0u; i < chain_count; ++i) apply_desc_masked(*resolved, *chain[i].style, chain[i].take);
        _resolved_pool.push_back(resolved);
        _resolved.emplace(cache_key, resolved_id);
        return resolved_id;
    }

    style_id theme::add_desc(u32 key, style &&style, enum style_state state)
    {
        const u64 full_key = make_theme_key(key, state);
        auto it = _style_options.find(full_key);
        if (it != _style_options.end())
        {
            *_style_options_pool[it->second] = acul::move(style);
            clear_resolved_cache();
            return it->second;
        }
        const style_id id = static_cast<style_id>(_style_options_pool.size());
        _style_options_pool.push_back(acul::alloc<class style>(acul::move(style)));
        _style_options.emplace(full_key, id);
        clear_resolved_cache();
        return id;
    }
} // namespace auik
