#pragma once

#include <acul/hash/hashmap.hpp>
#include <acul/io/path.hpp>
#include <acul/memory/shared_ptr.hpp>
#include <auik/symbol_export.h>
#include <umbf/umbf.hpp>

#define AUIK_VENDOR_ID           0xA01C3Du
#define AUIK_SIGN_TYPE_CACHE     0xA11Cu
#define AUIK_TAG_SNAPSHOT_TREE   0x616451F3u
#define AUIK_TAG_GLOBAL_UI_CACHE 0x6BF4CE12u

namespace auik
{
    class widget;

    AUIK_EXPORT void insert_umbf_streams(umbf::registry::hashmap_resolver &resolver);
    AUIK_EXPORT acul::shared_ptr<umbf::write_descriptor> make_cache();
    AUIK_EXPORT bool assign_snapshot(const acul::shared_ptr<umbf::read_descriptor> &cache);
    AUIK_EXPORT bool assign_global_cache(const acul::shared_ptr<umbf::read_descriptor> &cache);
    AUIK_EXPORT acul::shared_ptr<umbf::read_descriptor> load_cache(const acul::path &path);

    namespace detail
    {
        struct snapshot_tree final : umbf::block
        {
            acul::vector<class widget *> roots;
            bool owns_roots = true;

            AUIK_EXPORT ~snapshot_tree();
            AUIK_EXPORT void clear();
            AUIK_EXPORT acul::vector<class widget *> take_roots();

            u32 signature() const noexcept override { return AUIK_TAG_SNAPSHOT_TREE; }
        };

        struct widget_state_data : umbf::block
        {
            u32 widget_id = 0u;
            virtual ~widget_state_data() = default;
            virtual u32 signature() const noexcept = 0;
        };

        struct global_cache final : umbf::block
        {
            acul::vector<acul::shared_ptr<widget_state_data>> entries;

            u32 signature() const noexcept override { return AUIK_TAG_GLOBAL_UI_CACHE; }
        };
    } // namespace detail

    namespace streams
    {
        extern AUIK_EXPORT const umbf::registry::block_stream snapshot_tree;
        extern AUIK_EXPORT const umbf::registry::block_stream global_cache;
    } // namespace streams
} // namespace auik
